#include "Hud.hpp"

#include "InputHooks.hpp"
#include "HookRuntime.hpp"
#include "PacingHooks.hpp"
#include "PlatinumCore.hpp"

#include <pl/ModMenu.hpp>
#include <pl/Render.hpp>

#include <android/log.h>

#include <array>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <fstream>
#include <span>
#include <string>
#include <vector>

namespace platinum::hud {
namespace {

using pl::modmenu::ConfigType;
using pl::modmenu::DrawCommand;
using pl::modmenu::DrawCommandType;

constexpr const char* kPanel = "platinum.hud.panel";
constexpr const char* kCrosshair = "platinum.visual.crosshair";
constexpr const char* kTapMarker = "platinum.pvp.tap_marker";
constexpr const char* kLantern = "platinum.visual.lantern";
constexpr const char* kHitFlash = "platinum.visual.hit_flash";

std::atomic<long long> g_session_start_us{0};

std::uint32_t argb(int a, int r, int g, int b) {
  return (static_cast<std::uint32_t>(a & 0xff) << 24) | (static_cast<std::uint32_t>(r & 0xff) << 16) |
         (static_cast<std::uint32_t>(g & 0xff) << 8) | static_cast<std::uint32_t>(b & 0xff);
}

std::uint32_t hsv(float h, float s, float v) {
  h = std::fmod(h, 1.0f);
  if (h < 0) h += 1.0f;
  const float c = v * s;
  const float x = c * (1.0f - std::fabs(std::fmod(h * 6.0f, 2.0f) - 1.0f));
  const float m = v - c;
  float r = 0, g = 0, b = 0;
  const int seg = static_cast<int>(h * 6.0f) % 6;
  switch (seg) {
    case 0: r = c; g = x; break;
    case 1: r = x; g = c; break;
    case 2: g = c; b = x; break;
    case 3: g = x; b = c; break;
    case 4: r = x; b = c; break;
    default: r = c; b = x; break;
  }
  return argb(255, static_cast<int>((r + m) * 255), static_cast<int>((g + m) * 255),
              static_cast<int>((b + m) * 255));
}

long long now_us() {
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return static_cast<long long>(ts.tv_sec) * 1'000'000 + ts.tv_nsec / 1000;
}

std::string format(const char* fmt, ...) {
  char buf[256];
  va_list args;
  va_start(args, fmt);
  std::vsnprintf(buf, sizeof(buf), fmt, args);
  va_end(args);
  return buf;
}

// --- process info, refreshed once a second -----------------------------------------------------

struct ProcInfo {
  int mem_mb = 0;
  int threads = 0;
  double cpu_percent = 0.0;
  std::string cpu_name;
  int cpu_cores = 0;
  long long last_refresh_us = 0;
  unsigned long long last_ticks = 0;
};

ProcInfo g_proc;

void refresh_proc() {
  const long long now = now_us();
  if (now - g_proc.last_refresh_us < 1'000'000) return;
  g_proc.last_refresh_us = now;

  {
    std::ifstream status("/proc/self/status");
    std::string line;
    while (std::getline(status, line)) {
      if (line.rfind("VmRSS:", 0) == 0) {
        long kb = 0;
        std::sscanf(line.c_str(), "VmRSS: %ld", &kb);
        g_proc.mem_mb = static_cast<int>(kb / 1024);
      } else if (line.rfind("Threads:", 0) == 0) {
        int n = 0;
        std::sscanf(line.c_str(), "Threads: %d", &n);
        g_proc.threads = n;
      }
    }
  }
  {
    std::ifstream stat("/proc/self/stat");
    std::string content;
    std::getline(stat, content);
    const auto close = content.rfind(')');
    if (close != std::string::npos) {
      unsigned long long utime = 0, stime = 0;
      // utime and stime are fields 14 and 15; after the comm field they are 11th and 12th.
      const char* p = content.c_str() + close + 2;
      int field = 3;
      while (p != nullptr && *p != '\0' && field <= 15) {
        while (*p == ' ') ++p;
        const char* start = p;
        while (*p != ' ' && *p != '\0') ++p;
        const unsigned long long value = std::strtoull(std::string(start, p).c_str(), nullptr, 10);
        if (field == 14) utime = value;
        if (field == 15) stime = value;
        ++field;
      }
      const unsigned long long total = utime + stime;
      if (g_proc.last_ticks != 0) {
        const double delta = static_cast<double>(total - g_proc.last_ticks);
        // USER_HZ is 100 on Android; one second is 100 ticks.
        g_proc.cpu_percent = delta;
      }
      g_proc.last_ticks = total;
    }
  }
  if (g_proc.cpu_name.empty()) {
    std::ifstream cpuinfo("/proc/cpuinfo");
    std::string line;
    int cores = 0;
    while (std::getline(cpuinfo, line)) {
      if (line.rfind("processor", 0) == 0) ++cores;
      if (g_proc.cpu_name.empty() && line.rfind("Hardware", 0) == 0) {
        const auto colon = line.find(':');
        if (colon != std::string::npos) {
          g_proc.cpu_name = line.substr(colon + 1);
          while (!g_proc.cpu_name.empty() && g_proc.cpu_name.front() == ' ') g_proc.cpu_name.erase(0, 1);
        }
      }
    }
    g_proc.cpu_cores = cores;
  }
}

// --- drawing helpers --------------------------------------------------------------------------

DrawCommand text(float x, float y, float size, std::uint32_t color, std::string value) {
  DrawCommand cmd{};
  cmd.type = DrawCommandType::Text;
  cmd.x = x;
  cmd.y = y;
  cmd.size = size;
  cmd.color = color;
  cmd.text = std::move(value);
  return cmd;
}

DrawCommand rect(float x, float y, float w, float h, std::uint32_t color) {
  DrawCommand cmd{};
  cmd.type = DrawCommandType::RectFilled;
  cmd.x = x;
  cmd.y = y;
  cmd.w = w;
  cmd.h = h;
  cmd.color = color;
  return cmd;
}

DrawCommand line(float x, float y, float x2, float y2, float thickness, std::uint32_t color) {
  DrawCommand cmd{};
  cmd.type = DrawCommandType::Line;
  cmd.x = x;
  cmd.y = y;
  cmd.x3 = x2;
  cmd.y3 = y2;
  cmd.size = thickness;
  cmd.color = color;
  return cmd;
}

DrawCommand circle(float x, float y, float radius, std::uint32_t color) {
  DrawCommand cmd{};
  cmd.type = DrawCommandType::CircleFilled;
  cmd.x = x;
  cmd.y = y;
  cmd.size = radius;
  cmd.color = color;
  return cmd;
}

std::string session_text() {
  const long long start = g_session_start_us.load();
  if (start == 0) return "0:00";
  const long long seconds = (now_us() - start) / 1'000'000;
  return format("%lld:%02lld", seconds / 60, seconds % 60);
}

const std::string& gpu_name() {
  static std::string cached;
  static bool tried = false;
  if (tried) return cached;
  tried = true;
  void* handle = dlopen("libGLESv2.so", RTLD_NOW | RTLD_NOLOAD);
  if (handle == nullptr) handle = dlopen("libGLESv2.so", RTLD_NOW);
  if (handle == nullptr) return cached;
  using GetStringFn = const unsigned char* (*)(unsigned int);
  auto get_string = reinterpret_cast<GetStringFn>(dlsym(handle, "glGetString"));
  if (get_string == nullptr) return cached;
  const unsigned char* value = get_string(0x1F01);  // GL_RENDERER
  if (value != nullptr) cached = reinterpret_cast<const char*>(value);
  return cached;
}

std::string active_modules() {
  int count = 0;
  const uint32_t total = pl_module_count();
  for (uint32_t i = 0; i < total; ++i) {
    const std::string id = pc::module_id(i);
    if (pc::module_on(id.c_str())) ++count;
  }
  return format("%d / %u", count, total);
}

void draw_graph(std::vector<DrawCommand>& out, float x, float y, float width) {
  constexpr int kPoints = 120;
  std::array<std::int64_t, kPoints> intervals{};
  const std::uintptr_t n = pl_stats_recent(intervals.data(), kPoints);
  if (n < 2) return;
  const float height = 34.0f;
  const float step = width / static_cast<float>(kPoints - 1);
  float prev_x = x;
  float prev_y = y + height;
  for (std::uintptr_t i = 0; i < n; ++i) {
    const long long us = intervals[i];
    if (us <= 0) continue;
    // 40 ms is full height; anything slower is clamped so the graph stays readable.
    const float norm = std::fmin(1.0f, static_cast<float>(us) / 40'000.0f);
    const float px = x + static_cast<float>(i) * step;
    const float py = y + height - norm * height;
    const std::uint32_t color = us <= 16'700 ? argb(220, 90, 220, 120)
                                             : (us <= 33'300 ? argb(220, 240, 200, 80)
                                                             : argb(220, 235, 90, 90));
    out.push_back(line(prev_x, prev_y, px, py, 1.5f, color));
    prev_x = px;
    prev_y = py;
  }
}

}  // namespace

void begin_session() { g_session_start_us.store(now_us()); }

void draw_panel() {
  if (!pc::module_on(kPanel)) {
    pl::modmenu::submitDrawCommands(kPanel, std::span<const DrawCommand>());
    return;
  }
  refresh_proc();

  const float scale = static_cast<float>(pc::module_number(kPanel, "scale", 1.0));
  const float opacity = static_cast<float>(pc::module_number(kPanel, "opacity", 0.72));
  const float base_x = static_cast<float>(pc::module_int(kPanel, "x", 14));
  const float base_y = static_cast<float>(pc::module_int(kPanel, "y", 14));
  const float size = static_cast<float>(pc::module_number(kPanel, "textSize", 14)) * scale;
  const bool background = pc::module_flag(kPanel, "background", true);
  const float line_height = size * 1.32f;
  const float padding = 6.0f * scale;

  std::vector<std::string> lines;
  lines.reserve(24);
  const double fps = pl_stats_fps();
  const double ms = pl_stats_frametime_ms();

  if (pc::module_on("platinum.hud.fps")) lines.push_back(format("FPS %.0f", fps));
  if (pc::module_on("platinum.hud.frametime")) lines.push_back(format("Frame %.2f ms", ms));
  if (pc::module_on("platinum.hud.low1")) lines.push_back(format("1%% low %.0f", pl_stats_low1()));
  if (pc::module_on("platinum.hud.low01")) lines.push_back(format("0.1%% low %.0f", pl_stats_low01()));
  if (pc::module_on("platinum.hud.minmax")) {
    const double min_fps = pl_stats_max_us() > 0 ? 1e6 / pl_stats_max_us() : 0.0;
    const double max_fps = pl_stats_min_us() > 0 ? 1e6 / pl_stats_min_us() : 0.0;
    lines.push_back(format("Min %.0f  Max %.0f", min_fps, max_fps));
  }
  if (pc::module_on("platinum.hud.avg")) {
    const double avg = pl_stats_samples() > 0 ? pl_stats_fps() : 0.0;
    lines.push_back(format("Avg %.0f", avg));
  }
  if (pc::module_on("platinum.hud.percentiles")) {
    lines.push_back(format("P50 %.1f  P95 %.1f  P99 %.1f",
                           pl_stats_percentile(50) / 1000.0, pl_stats_percentile(95) / 1000.0,
                           pl_stats_percentile(99) / 1000.0));
  }
  if (pc::module_on("platinum.hud.jitter")) lines.push_back(format("Jitter %.2f ms", pl_stats_jitter_ms()));
  if (pc::module_on("platinum.hud.hitches")) lines.push_back(format("Hitches %d/min", pl_stats_hitches()));
  if (pc::module_on("platinum.hud.session")) lines.push_back("Session " + session_text());
  if (pc::module_on("platinum.hud.frames")) lines.push_back(format("Frames %llu", static_cast<unsigned long long>(pl_stats_frames())));

  const auto surface = pl::modmenu::getHudSurfaceSize();
  if (pc::module_on("platinum.hud.resolution")) {
    lines.push_back(format("Viewport %.0fx%.0f", surface.width, surface.height));
  }
  if (pc::module_on("platinum.hud.gpu")) {
    const std::string& gpu = gpu_name();
    lines.push_back(gpu.empty() ? std::string("GPU unavailable") : ("GPU " + gpu));
  }
  if (pc::module_on("platinum.hud.memory")) lines.push_back(format("RAM %d MB", g_proc.mem_mb));
  if (pc::module_on("platinum.hud.threads")) lines.push_back(format("Threads %d", g_proc.threads));
  if (pc::module_on("platinum.hud.cpu")) {
    lines.push_back(g_proc.cpu_name.empty() ? format("CPU %d cores", g_proc.cpu_cores)
                                            : format("%s (%d)", g_proc.cpu_name.c_str(), g_proc.cpu_cores));
  }
  if (pc::module_on("platinum.hud.cpu_usage")) lines.push_back(format("CPU %.0f%%", g_proc.cpu_percent));
  if (pc::module_on("platinum.hud.coords")) {
    float pos[3] = {0, 0, 0};
    if (pl::render::ReadLocalPlayerPosition(pos)) {
      lines.push_back(format("XYZ %.1f %.1f %.1f", pos[0], pos[1], pos[2]));
    } else {
      lines.push_back("XYZ unavailable");
    }
  }
  if (pc::module_on("platinum.hud.rotation")) {
    float rot[2] = {0, 0};
    if (pl::render::ReadLocalPlayerRotation(rot)) {
      lines.push_back(format("Yaw %.0f  Pitch %.0f", rot[0], rot[1]));
    }
  }
  if (pc::module_on("platinum.hud.speed")) {
    static float last[3] = {0, 0, 0};
    static long long last_us = 0;
    float pos[3] = {0, 0, 0};
    const long long now = now_us();
    if (pl::render::ReadLocalPlayerPosition(pos) && last_us != 0 && now > last_us) {
      const float dx = pos[0] - last[0];
      const float dy = pos[1] - last[1];
      const float dz = pos[2] - last[2];
      const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
      const double seconds = (now - last_us) / 1e6;
      if (seconds > 0.001) lines.push_back(format("Speed %.2f b/s", dist / seconds));
    }
    std::memcpy(last, pos, sizeof(last));
    last_us = now;
  }
  if (pc::module_on("platinum.hud.active")) lines.push_back("Modules " + active_modules());
  if (pc::module_on("platinum.hud.profile")) {
    lines.push_back("Profile " + pc::module_text("platinum.sys.profile", "name"));
  }
  if (pc::module_on("platinum.hud.refresh")) {
    const double hz = pacing::display_hz();
    lines.push_back(hz > 0 ? format("Display %.0f Hz", hz) : std::string("Display ? Hz"));
  }
  if (pc::module_on("platinum.hud.pacing")) {
    const int cap = pacing::effective_cap();
    lines.push_back(cap > 0 ? format("Cap %d FPS", cap) : std::string("Cap off"));
  }
  if (pc::module_on("platinum.hud.thermal")) {
    const int level = pacing::thermal_level();
    lines.push_back(level < 0 ? std::string("Thermal unknown") : format("Thermal %d", level));
  }
  if (pc::module_on("platinum.hud.battery")) {
    const int battery = pacing::battery_pct();
    lines.push_back(battery < 0 ? std::string("Battery unknown") : format("Battery %d%%", battery));
  }
  if (pc::module_on("platinum.hud.egl")) {
    lines.push_back(pacing::live() ? "EGL hooked" : "EGL unavailable");
  }
  if (pc::module_on("platinum.hud.vsync")) {
    lines.push_back(pc::module_on("platinum.fps.uncap") ? "VSync off requested" : "VSync default");
  }
  if (pc::module_on("platinum.hud.hooks")) lines.push_back("Hooks " + hookrt::summary());
  if (pc::module_on("platinum.pvp.cps")) lines.push_back(format("CPS %.0f", input::cps()));
  if (pc::module_on("platinum.pvp.input_latency")) {
    const long long last = input::last_event_us();
    if (last != 0) {
      const double latency_ms = (now_us() - last) / 1000.0;
      lines.push_back(format("Input->frame %.1f ms", latency_ms));
    }
  }
  if (pc::module_on("platinum.pvp.keystrokes")) {
    lines.push_back(format("Keys held %d", input::held_keys()));
  }

  std::vector<DrawCommand> out;
  out.reserve(lines.size() + 8);
  float max_width = 0.0f;
  for (const auto& l : lines) max_width = std::fmax(max_width, static_cast<float>(l.size()) * size * 0.55f);
  if (background && !lines.empty()) {
    out.push_back(rect(base_x - padding, base_y - padding, max_width + padding * 2,
                       static_cast<float>(lines.size()) * line_height + padding * 2,
                       argb(static_cast<int>(120 * opacity), 8, 10, 14)));
  }
  float y = base_y;
  for (const auto& l : lines) {
    out.push_back(text(base_x, y, size, argb(static_cast<int>(255 * opacity), 235, 240, 245), l));
    y += line_height;
  }
  if (pc::module_on("platinum.hud.graph")) {
    const float width = static_cast<float>(pc::module_int("platinum.hud.graph", "width", 150)) * scale;
    draw_graph(out, base_x, y + 4.0f, width);
  }
  pl::modmenu::submitDrawCommands(kPanel, out);
}

void draw_crosshair() {
  if (!pc::module_on(kCrosshair)) {
    pl::modmenu::submitDrawCommands(kCrosshair, std::span<const DrawCommand>());
    return;
  }
  const auto surface = pl::modmenu::getHudSurfaceSize();
  if (surface.width <= 0 || surface.height <= 0) return;
  const float cx = surface.width * 0.5f;
  const float cy = surface.height * 0.5f;
  const float size = static_cast<float>(pc::module_number(kCrosshair, "size", 10));
  const float gap = static_cast<float>(pc::module_number(kCrosshair, "gap", 4));
  const float thickness = static_cast<float>(pc::module_number(kCrosshair, "thickness", 2));
  const int style = static_cast<int>(pc::module_int(kCrosshair, "style", 0));
  const bool rgb = pc::module_flag(kCrosshair, "rgb", true);
  const float speed = static_cast<float>(pc::module_number(kCrosshair, "rgbSpeed", 1.0));
  const long long t = now_us();
  const float hue = rgb ? static_cast<float>(std::fmod(t / 1e6 * speed * 0.12, 1.0)) : 0.0f;
  std::uint32_t color = rgb ? hsv(hue, 0.85f, 1.0f)
                            : static_cast<std::uint32_t>(pc::module_int(kCrosshair, "color", -1));
  if (!rgb && color == 0xffffffffu) color = argb(255, 255, 255, 255);
  const bool outline = pc::module_on("platinum.visual.crosshair_outline");
  std::vector<DrawCommand> out;
  out.reserve(10);
  const auto arm = [&](float x1, float y1, float x2, float y2, std::uint32_t c, float w) {
    out.push_back(line(x1, y1, x2, y2, w, c));
  };
  if (style == 0 || style == 3) {
    if (outline) {
      const std::uint32_t dark = argb(170, 0, 0, 0);
      arm(cx - gap - size, cy, cx - gap, cy, dark, thickness + 2);
      arm(cx + gap, cy, cx + gap + size, cy, dark, thickness + 2);
      arm(cx, cy - gap - size, cx, cy - gap, dark, thickness + 2);
      arm(cx, cy + gap, cx, cy + gap + size, dark, thickness + 2);
    }
    arm(cx - gap - size, cy, cx - gap, cy, color, thickness);
    arm(cx + gap, cy, cx + gap + size, cy, color, thickness);
    arm(cx, cy - gap - size, cx, cy - gap, color, thickness);
    arm(cx, cy + gap, cx, cy + gap + size, color, thickness);
  }
  if (style == 1 || style == 3) {
    if (outline) out.push_back(circle(cx, cy, thickness + 1.5f, argb(170, 0, 0, 0)));
    out.push_back(circle(cx, cy, thickness, color));
  }
  if (style == 2) {
    if (outline) out.push_back(circle(cx, cy, size + 1.5f, argb(170, 0, 0, 0)));
    out.push_back(circle(cx, cy, size, color));
  }
  pl::modmenu::submitDrawCommands(kCrosshair, out);
}

void draw_tap_marker() {
  if (!pc::module_on(kTapMarker)) {
    pl::modmenu::submitDrawCommands(kTapMarker, std::span<const DrawCommand>());
    return;
  }
  const long long last = input::last_tap_us();
  if (last == 0) return;
  const double duration = pc::module_number(kTapMarker, "duration", 0.35);
  const double age = (now_us() - last) / 1e6;
  if (age < 0 || age > duration) {
    pl::modmenu::submitDrawCommands(kTapMarker, std::span<const DrawCommand>());
    return;
  }
  const float fade = static_cast<float>(1.0 - age / duration);
  const float size = static_cast<float>(pc::module_number(kTapMarker, "size", 28));
  std::vector<DrawCommand> out;
  out.push_back(circle(input::last_tap_x(), input::last_tap_y(), size * (1.0f - fade * 0.4f),
                       argb(static_cast<int>(200 * fade), 255, 255, 255)));
  pl::modmenu::submitDrawCommands(kTapMarker, out);
}

void draw_lantern() {
  if (!pc::module_on(kLantern)) {
    pl::modmenu::submitDrawCommands(kLantern, std::span<const DrawCommand>());
    return;
  }
  const auto surface = pl::modmenu::getHudSurfaceSize();
  if (surface.width <= 0) return;
  const float size = static_cast<float>(pc::module_number(kLantern, "size", 26));
  const float sway = std::sin(static_cast<float>(now_us() / 1e6) * 1.6f) * size * 0.18f;
  const float x = surface.width * 0.5f + sway;
  const float y = surface.height - size * 1.8f;
  std::vector<DrawCommand> out;
  out.push_back(line(x, y - size, x, y - size * 0.4f, 2.0f, argb(200, 40, 30, 20)));
  out.push_back(circle(x, y, size * 0.5f, argb(70, 255, 190, 90)));
  out.push_back(circle(x, y, size * 0.32f, argb(230, 255, 214, 140)));
  pl::modmenu::submitDrawCommands(kLantern, out);
}

void draw_hit_flash() {
  if (!pc::module_on(kHitFlash)) {
    pl::modmenu::submitDrawCommands(kHitFlash, std::span<const DrawCommand>());
    return;
  }
  const auto surface = pl::modmenu::getHudSurfaceSize();
  if (surface.width <= 0 || surface.height <= 0) return;
  const double threshold = pc::module_number(kHitFlash, "threshold", 2.5);
  const double average = pl_stats_frametime_ms();
  const double last = pl_stats_last_us() / 1000.0;
  static long long flash_until = 0;
  const long long now = now_us();
  if (average > 0.5 && last > average * threshold) flash_until = now + 140'000;
  if (now >= flash_until) {
    pl::modmenu::submitDrawCommands(kHitFlash, std::span<const DrawCommand>());
    return;
  }
  const float alpha = static_cast<float>(flash_until - now) / 140'000.0f;
  const float thickness = 6.0f;
  std::vector<DrawCommand> out;
  const std::uint32_t color = argb(static_cast<int>(170 * alpha), 220, 40, 40);
  out.push_back(rect(0, 0, surface.width, thickness, color));
  out.push_back(rect(0, surface.height - thickness, surface.width, thickness, color));
  out.push_back(rect(0, 0, thickness, surface.height, color));
  out.push_back(rect(surface.width - thickness, 0, thickness, surface.height, color));
  pl::modmenu::submitDrawCommands(kHitFlash, out);
}

void clear_all() {
  pl::modmenu::submitDrawCommands(kPanel, std::span<const DrawCommand>());
  pl::modmenu::submitDrawCommands(kCrosshair, std::span<const DrawCommand>());
  pl::modmenu::submitDrawCommands(kTapMarker, std::span<const DrawCommand>());
  pl::modmenu::submitDrawCommands(kLantern, std::span<const DrawCommand>());
  pl::modmenu::submitDrawCommands(kHitFlash, std::span<const DrawCommand>());
}

}  // namespace platinum::hud
