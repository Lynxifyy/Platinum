// Platinum native mod (preload-native).
//
// Built against the public SweetLoader mod SDK headers. The implementation of
// every pl:: symbol lives in the client's resident libsweetloader.so; this
// library is linked with unresolved symbols allowed and is loaded after the
// launcher has already loaded the SDK.
//
// What this build actually does is listed in README.md. The short version:
// real frame statistics, real EGL swap-interval control, the present-frame
// motion-blur/frame-smoothing seam, a HUD, a crosshair and tap feedback.
// Nothing here reads blocks, entities or inventory: the SDK does not expose
// those seams.

#include "FrameStats.hpp"
#include "PlatinumSettings.hpp"

#include <pl/Export.hpp>
#include <pl/Input.hpp>
#include <pl/ModMenu.hpp>
#include <pl/Render.hpp>
#include <pl/render/PresentFrameEffect.hpp>

#include <android/log.h>
#include <dlfcn.h>
#include <time.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#define PLOG(...) __android_log_print(ANDROID_LOG_INFO, "Platinum", __VA_ARGS__)

namespace platinum {

// ---------------------------------------------------------------------------
// Registration ABI
// ---------------------------------------------------------------------------
//
// pl/Mod.hpp pulls in fmt (via pl/Logger.hpp). The registration layout is the
// only thing this mod needs from it, so it is mirrored here exactly. The
// lifecycle functions ignore the context argument.

namespace pmod {
class ModContext;
using LifecycleFunction = bool (*)(void* instance, ModContext& context);
struct ModRegistration {
  void* instance{};
  LifecycleFunction load{};
  LifecycleFunction enable{};
  LifecycleFunction disable{};
  LifecycleFunction unload{};
};
} // namespace pmod

namespace {

using pl::modmenu::ConfigType;
using pl::modmenu::DrawCommand;
using pl::modmenu::DrawCommandType;

// ---------------------------------------------------------------------------
// Module ids
// ---------------------------------------------------------------------------

constexpr const char* kHudPanel = "platinum.hud.panel";
constexpr const char* kCrosshair = "platinum.visual.crosshair";
constexpr const char* kLantern = "platinum.visual.lantern";
constexpr const char* kTapMarker = "platinum.pvp.tap_marker";
constexpr const char* kProfile = "platinum.perf.profile";

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------

std::mutex g_mutex;
Settings g_settings;
FrameStats g_stats;
std::vector<std::string> g_moduleIds;
std::atomic<bool> g_active{false};
bool g_modulesRegistered = false;
bool g_renderRegistered = false;
bool g_touchRegistered = false;
bool g_presentSeam = false;
bool g_eglApplied = false;
long long g_lastLogUs = 0;

// Local player.
bool g_playerValid = false;
float g_playerPos[3] = {0, 0, 0};
float g_playerRot[2] = {0, 0};
float g_lastPlayerPos[3] = {0, 0, 0};
long long g_lastPlayerUs = 0;
float g_playerSpeed = 0.0f;

// Tap feedback.
constexpr std::size_t kTapWindow = 64;
std::array<long long, kTapWindow> g_taps{};
std::size_t g_tapNext = 0;
std::size_t g_tapCount = 0;
long long g_lastTapUs = 0;
long long g_tapStartUs = 0;
long long g_tapUntilUs = 0;
float g_tapX = 0.0f;
float g_tapY = 0.0f;

// System info, refreshed once a second.
struct SysInfo {
  int memMb = 0;
  int threads = 0;
  int cores = 0;
  std::string cpu = "ARM64";
  bool valid = false;
};
SysInfo g_sys;
long long g_lastSysUs = 0;

// Hitch flash.
long long g_hitchUntilUs = 0;

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------

long long nowUs() {
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return static_cast<long long>(ts.tv_sec) * 1'000'000LL + ts.tv_nsec / 1000LL;
}

Settings snapshot() {
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_settings;
}

void setBool(bool Settings::*field, bool value) {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_settings.*field = value;
}

float clampf(float v, float lo, float hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}

float parseFloat(std::string_view text, float fallback) {
  std::string owned(text);
  char* end = nullptr;
  const float parsed = std::strtof(owned.c_str(), &end);
  return end != owned.c_str() ? parsed : fallback;
}

int parseInt(std::string_view text, int fallback) {
  std::string owned(text);
  char* end = nullptr;
  const long parsed = std::strtol(owned.c_str(), &end, 10);
  return end != owned.c_str() ? static_cast<int>(parsed) : fallback;
}

bool parseBool(std::string_view text, bool fallback) {
  if (text == "true" || text == "1" || text == "on") return true;
  if (text == "false" || text == "0" || text == "off") return false;
  return fallback;
}

std::uint32_t hsvToArgb(float h, float s, float v) {
  h = std::fmod(h, 1.0f);
  if (h < 0.0f) h += 1.0f;
  const float sector = std::floor(h * 6.0f);
  const float f = h * 6.0f - sector;
  const float p = v * (1.0f - s);
  const float q = v * (1.0f - f * s);
  const float t = v * (1.0f - (1.0f - f) * s);
  float r = 0, g = 0, b = 0;
  switch (static_cast<int>(sector) % 6) {
    case 0: r = v; g = t; b = p; break;
    case 1: r = q; g = v; b = p; break;
    case 2: r = p; g = v; b = t; break;
    case 3: r = p; g = q; b = v; break;
    case 4: r = t; g = p; b = v; break;
    default: r = v; g = p; b = q; break;
  }
  return 0xFF000000u | (static_cast<std::uint32_t>(r * 255.0f) << 16) |
         (static_cast<std::uint32_t>(g * 255.0f) << 8) |
         static_cast<std::uint32_t>(b * 255.0f);
}

float estimateWidth(const std::string& text, float size) {
  return static_cast<float>(text.size()) * size * 0.54f;
}

// ---------------------------------------------------------------------------
// DrawCommand builders
// ---------------------------------------------------------------------------

DrawCommand makeLine(float x, float y, float x2, float y2, float thickness,
                     std::uint32_t color) {
  DrawCommand c{};
  c.type = DrawCommandType::Line;
  c.x = x;
  c.y = y;
  c.w = x2 - x;
  c.h = y2 - y;
  c.size = thickness;
  c.color = color;
  return c;
}

DrawCommand makeRect(float x, float y, float w, float h, float radius,
                     std::uint32_t color) {
  DrawCommand c{};
  c.type = DrawCommandType::Rect;
  c.x = x;
  c.y = y;
  c.w = w;
  c.h = h;
  c.x3 = radius;
  c.color = color;
  return c;
}

DrawCommand makeRectFilled(float x, float y, float w, float h, float radius,
                           std::uint32_t color) {
  DrawCommand c{};
  c.type = DrawCommandType::RectFilled;
  c.x = x;
  c.y = y;
  c.w = w;
  c.h = h;
  c.x3 = radius;
  c.color = color;
  return c;
}

DrawCommand makeCircle(float x, float y, float radius, std::uint32_t color) {
  DrawCommand c{};
  c.type = DrawCommandType::CircleFilled;
  c.x = x;
  c.y = y;
  c.size = radius;
  c.color = color;
  return c;
}

DrawCommand makeText(float x, float y, float size, std::uint32_t color,
                     std::string text) {
  DrawCommand c{};
  c.type = DrawCommandType::Text;
  c.x = x;
  c.y = y;
  c.size = size;
  c.color = color;
  c.text = std::move(text);
  return c;
}

void submit(const char* id, const std::vector<DrawCommand>& commands) {
  pl::modmenu::submitDrawCommands(id, std::span<const DrawCommand>(commands));
}

void clear(const char* id) {
  pl::modmenu::submitDrawCommands(id, std::span<const DrawCommand>());
}

// ---------------------------------------------------------------------------
// EGL swap interval (the actual "uncap FPS" lever)
// ---------------------------------------------------------------------------

namespace egl {

using EGLDisplay = void*;
using EGLint = std::int32_t;
using EGLBoolean = std::uint32_t;
using GetCurrentDisplayFn = EGLDisplay (*)();
using SwapIntervalFn = EGLBoolean (*)(EGLDisplay, EGLint);

GetCurrentDisplayFn g_getDisplay = nullptr;
SwapIntervalFn g_swapInterval = nullptr;
bool g_tried = false;
bool g_ok = false;
int g_lastSet = -1;

void ensure() {
  if (g_tried) return;
  g_tried = true;
  void* handle = dlopen("libEGL.so", RTLD_NOW | RTLD_LOCAL);
  if (handle == nullptr) return;
  g_getDisplay = reinterpret_cast<GetCurrentDisplayFn>(
      dlsym(handle, "eglGetCurrentDisplay"));
  g_swapInterval = reinterpret_cast<SwapIntervalFn>(
      dlsym(handle, "eglSwapInterval"));
  g_ok = g_getDisplay != nullptr && g_swapInterval != nullptr;
  if (!g_ok) {
    PLOG("EGL: eglGetCurrentDisplay/eglSwapInterval unavailable");
  }
}

bool available() {
  ensure();
  return g_ok;
}

bool setInterval(int interval) {
  ensure();
  if (!g_ok) return false;
  EGLDisplay display = g_getDisplay();
  if (display == nullptr) return false;
  if (g_swapInterval(display, interval) == 0) return false;
  g_lastSet = interval;
  return true;
}

int lastSet() { return g_lastSet; }

} // namespace egl

// ---------------------------------------------------------------------------
// GL strings (GPU diagnostics)
// ---------------------------------------------------------------------------

namespace gpu {

using GLenum = std::uint32_t;
using GetStringFn = const unsigned char* (*)(GLenum);

constexpr GLenum kGlVendor = 0x1F00;
constexpr GLenum kGlRenderer = 0x1F01;
constexpr GLenum kGlVersion = 0x1F02;

GetStringFn g_getString = nullptr;
bool g_tried = false;
bool g_ok = false;
std::string g_vendor;
std::string g_renderer;
std::string g_version;

void ensure() {
  if (g_tried) return;
  g_tried = true;
  void* handle = dlopen("libGLESv2.so", RTLD_NOW | RTLD_LOCAL);
  if (handle == nullptr) return;
  g_getString = reinterpret_cast<GetStringFn>(dlsym(handle, "glGetString"));
  g_ok = g_getString != nullptr;
}

void readOnce() {
  ensure();
  if (!g_ok || !g_renderer.empty()) return;
  if (const auto* vendor = g_getString(kGlVendor)) {
    g_vendor = reinterpret_cast<const char*>(vendor);
  }
  if (const auto* renderer = g_getString(kGlRenderer)) {
    g_renderer = reinterpret_cast<const char*>(renderer);
  }
  if (const auto* version = g_getString(kGlVersion)) {
    g_version = reinterpret_cast<const char*>(version);
  }
}

bool available() { return g_ok && !g_renderer.empty(); }

std::string summary() {
  if (!available()) return "unavailable";
  return g_renderer;
}

} // namespace gpu

// ---------------------------------------------------------------------------
// System info
// ---------------------------------------------------------------------------

std::string trimValue(std::string line) {
  const std::size_t colon = line.find(':');
  if (colon != std::string::npos) line.erase(0, colon + 1);
  while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) {
    line.erase(line.begin());
  }
  while (!line.empty() && (line.back() == '\n' || line.back() == '\r' ||
                           line.back() == ' ' || line.back() == '\t')) {
    line.pop_back();
  }
  return line;
}

void updateSys(long long t) {
  if (t - g_lastSysUs < 1'000'000) return;
  g_lastSysUs = t;

  std::ifstream status("/proc/self/status");
  std::string line;
  while (std::getline(status, line)) {
    if (line.rfind("VmRSS:", 0) == 0) {
      g_sys.memMb = parseInt(trimValue(line), g_sys.memMb) / 1024;
    } else if (line.rfind("Threads:", 0) == 0) {
      g_sys.threads = parseInt(trimValue(line), g_sys.threads);
    }
  }

  if (g_sys.cores == 0 || g_sys.cpu == "ARM64") {
    std::ifstream cpu("/proc/cpuinfo");
    int cores = 0;
    std::string hardware;
    while (std::getline(cpu, line)) {
      if (line.rfind("processor", 0) == 0) {
        ++cores;
      } else if (line.rfind("Hardware", 0) == 0 ||
                 line.rfind("model name", 0) == 0) {
        hardware = trimValue(line);
      }
    }
    if (cores > 0) g_sys.cores = cores;
    if (!hardware.empty()) g_sys.cpu = hardware;
  }
  g_sys.valid = true;
}

// ---------------------------------------------------------------------------
// Player + tap input
// ---------------------------------------------------------------------------

void updatePlayer(long long t) {
  float pos[3] = {0, 0, 0};
  float rot[2] = {0, 0};
  const bool hasPos = pl::render::ReadLocalPlayerPosition(pos);
  const bool hasRot = pl::render::ReadLocalPlayerRotation(rot);
  if (!hasPos && !hasRot) {
    g_playerValid = g_lastPlayerUs != 0 && (t - g_lastPlayerUs) < 2'000'000;
    return;
  }
  if (hasPos) {
    if (g_lastPlayerUs != 0 && t > g_lastPlayerUs) {
      const float dt = static_cast<float>(t - g_lastPlayerUs) / 1'000'000.0f;
      if (dt > 0.0f && dt < 1.0f) {
        const float dx = pos[0] - g_lastPlayerPos[0];
        const float dy = pos[1] - g_lastPlayerPos[1];
        const float dz = pos[2] - g_lastPlayerPos[2];
        const float speed = std::sqrt(dx * dx + dy * dy + dz * dz) / dt;
        g_playerSpeed = g_playerSpeed * 0.90f + speed * 0.10f;
      }
    }
    g_playerPos[0] = pos[0];
    g_playerPos[1] = pos[1];
    g_playerPos[2] = pos[2];
    g_lastPlayerPos[0] = pos[0];
    g_lastPlayerPos[1] = pos[1];
    g_lastPlayerPos[2] = pos[2];
  }
  if (hasRot) {
    g_playerRot[0] = rot[0];
    g_playerRot[1] = rot[1];
  }
  g_lastPlayerUs = t;
  g_playerValid = true;
}

bool onTouch(const pl::input::TouchEvent& event) {
  if (!g_active.load(std::memory_order_relaxed)) return false;
  // ACTION_DOWN and ACTION_POINTER_DOWN.
  if (event.action != 0 && event.action != 5) return false;

  const long long t = nowUs();
  const Settings s = snapshot();
  g_tapX = event.x;
  g_tapY = event.y;
  g_tapStartUs = t;
  g_tapUntilUs = t + static_cast<long long>(s.tapMarkerDuration * 1'000'000.0f);
  g_lastTapUs = t;

  g_taps[g_tapNext] = t;
  g_tapNext = (g_tapNext + 1) % kTapWindow;
  if (g_tapCount < kTapWindow) ++g_tapCount;
  return false;
}

float tapsPerSecond(long long t) {
  int count = 0;
  for (std::size_t i = 0; i < g_tapCount; ++i) {
    if (t - g_taps[i] <= 1'000'000) ++count;
  }
  return static_cast<float>(count);
}

float inputToFrameMs(long long t) {
  if (g_lastTapUs == 0 || t - g_lastTapUs > 1'000'000) return -1.0f;
  return static_cast<float>(t - g_lastTapUs) / 1000.0f;
}

// ---------------------------------------------------------------------------
// HUD
// ---------------------------------------------------------------------------

struct HudLine {
  std::string text;
  std::uint32_t color;
};

std::string format(const char* fmt, ...) {
  char buffer[256];
  va_list args;
  va_start(args, fmt);
  std::vsnprintf(buffer, sizeof(buffer), fmt, args);
  va_end(args);
  return std::string(buffer);
}

std::string formatSession(double seconds) {
  const int total = static_cast<int>(seconds);
  const int h = total / 3600;
  const int m = (total / 60) % 60;
  const int s = total % 60;
  return format("%02d:%02d:%02d", h, m, s);
}

void drawHud(const Settings& s, const pl::render::RenderContext& ctx,
             long long t) {
  if (!s.hudPanel) {
    clear(kHudPanel);
    return;
  }

  const FrameSnapshot snap = g_stats.snapshot();
  const float scale = s.hudScale;
  const float textSize = s.textSize * scale;
  const float lineH = textSize * 1.45f;
  const float pad = 8.0f * scale;

  std::vector<HudLine> lines;
  const auto add = [&](bool enabled, std::string text,
                       std::uint32_t color = 0xFFEAF0FFu) {
    if (enabled) lines.push_back({std::move(text), color});
  };

  add(s.showProfile, format("Profile: %s", profileName(s.profile)), 0xFFF5A742u);
  add(s.showFps, format("FPS: %.1f", snap.fps), 0xFF6BFF9Eu);
  add(s.showFrameTime, format("Frame: %.2f ms", snap.ms));
  add(s.showLow1, format("1%% low: %.1f FPS", snap.low1), 0xFFFFD166u);
  add(s.showLow01, format("0.1%% low: %.1f FPS", snap.low01), 0xFFFF8C69u);
  add(s.showMinMax, format("Min %.0f / Max %.0f FPS", snap.minFps, snap.maxFps));
  add(s.showAvg, format("Avg: %.1f FPS", snap.avgFps));
  add(s.showPercentiles,
      format("p50 %.2f / p95 %.2f / p99 %.2f ms", snap.p50ms, snap.p95ms,
             snap.p99ms));
  add(s.showJitter, format("Jitter: %.2f ms", snap.jitterMs));
  add(s.showHitches, format("Hitches: %d / min", snap.hitchesPerMin));
  add(s.showSession, format("Session: %s", formatSession(snap.sessionSeconds).c_str()));
  add(s.showFrames, format("Frames: %llu",
                           static_cast<unsigned long long>(snap.frames)));
  add(s.showResolution,
      format("Viewport: %dx%d", ctx.viewportWidth, ctx.viewportHeight));
  add(s.showGpu, "GPU: " + gpu::summary());
  if (s.showMemory || s.showThreads) {
    std::string memory;
    if (s.showMemory) memory += format("RAM %d MB", g_sys.memMb);
    if (s.showThreads) {
      if (!memory.empty()) memory += "  ";
      memory += format("Threads %d", g_sys.threads);
    }
    add(true, std::move(memory));
  }
  add(s.showCpu, format("CPU: %s (%d cores)", g_sys.cpu.c_str(), g_sys.cores));
  if (s.showCoords) {
    if (g_playerValid) {
      add(true, format("XYZ %.1f / %.1f / %.1f  Yaw %.1f  Pitch %.1f",
                       g_playerPos[0], g_playerPos[1], g_playerPos[2],
                       g_playerRot[0], g_playerRot[1]));
    } else {
      add(true, "XYZ: waiting for world");
    }
  }
  if (s.showActive) {
    std::string active;
    const auto push = [&](bool on, const char* name) {
      if (!on) return;
      if (!active.empty()) active += ", ";
      active += name;
    };
    push(s.uncapFps, "Uncap");
    push(s.motionBlur, "Blur");
    push(s.frameSmoothing, "Smooth");
    push(s.crosshair, "Cross");
    push(s.lantern, "Lantern");
    push(s.tapMarker, "Tap");
    add(true, "Active: " + (active.empty() ? std::string("none") : active));
  }
  add(s.showEgl, "EGL: " + (egl::available()
                                ? format("interval %d", egl::lastSet())
                                : std::string("unavailable")));
  add(s.showVsync, s.uncapFps ? "VSync: off (uncap)" : "VSync: on/default");
  if (s.showCps) add(true, format("Taps/s: %.1f", tapsPerSecond(t)));
  if (s.showLatency) {
    const float latency = inputToFrameMs(t);
    add(true, latency >= 0.0f ? format("Input->Frame: %.1f ms", latency)
                              : std::string("Input->Frame: --"));
  }

  if (lines.empty() && !s.showGraph) {
    clear(kHudPanel);
    return;
  }

  float maxWidth = 120.0f * scale;
  for (const auto& line : lines) {
    maxWidth = std::max(maxWidth, estimateWidth(line.text, textSize));
  }
  const float graphH = s.showGraph ? 42.0f * scale : 0.0f;
  const float panelW = maxWidth + pad * 2.0f;
  const float panelH = static_cast<float>(lines.size()) * lineH + graphH +
                       pad * 2.0f;
  const float x = s.hudX;
  const float y = s.hudY;

  const std::uint32_t alpha =
      static_cast<std::uint32_t>(clampf(s.hudOpacity, 0.0f, 1.0f) * 255.0f)
      << 24;
  std::vector<DrawCommand> commands;
  commands.reserve(lines.size() + 8 + 120);
  commands.push_back(makeRectFilled(x, y, panelW, panelH, 8.0f * scale,
                                    alpha | 0x0A0F1Au));
  commands.push_back(makeRect(x, y, panelW, panelH, 8.0f * scale,
                              (alpha | 0x60F5A742u)));

  float ty = y + pad + textSize;
  for (const auto& line : lines) {
    commands.push_back(makeText(x + pad, ty, textSize, line.color, line.text));
    ty += lineH;
  }

  if (s.showGraph) {
    const float gx = x + pad;
    const float gy = ty + 2.0f * scale;
    const float gw = panelW - pad * 2.0f;
    const float gh = graphH - 6.0f * scale;
    commands.push_back(makeRectFilled(gx, gy, gw, gh, 4.0f * scale,
                                      0x44000000u));

    const std::size_t n = std::min<std::size_t>(g_stats.count(), 120);
    if (n > 1) {
      const auto& ring = g_stats.ring();
      const std::size_t start =
          (g_stats.next() + FrameStats::kWindow - n) % FrameStats::kWindow;
      long long maxUs = 1;
      for (std::size_t i = 0; i < n; ++i) {
        maxUs = std::max(maxUs, ring[(start + i) % FrameStats::kWindow]);
      }
      maxUs = std::max<long long>(maxUs, 16'667);
      float prevX = gx;
      float prevY = gy + gh;
      for (std::size_t i = 0; i < n; ++i) {
        const long long dt = ring[(start + i) % FrameStats::kWindow];
        const float px = gx + gw * static_cast<float>(i) /
                                  static_cast<float>(n - 1);
        const float py = gy + gh - gh * clampf(
                                      static_cast<float>(dt) /
                                          static_cast<float>(maxUs),
                                      0.0f, 1.0f);
        if (i > 0) {
          const std::uint32_t color =
              dt <= 16'667 ? 0xFF57D98Au
                           : (dt <= 33'333 ? 0xFFFFD166u : 0xFFFF6B6Bu);
          commands.push_back(makeLine(prevX, prevY, px, py, 1.5f * scale, color));
        }
        prevX = px;
        prevY = py;
      }
    }
  }

  if (s.hitchAlert && t < g_hitchUntilUs) {
    const auto surface = pl::modmenu::getHudSurfaceSize();
    if (surface.width > 4.0f && surface.height > 4.0f) {
      commands.push_back(makeRect(2.0f, 2.0f, surface.width - 4.0f,
                                  surface.height - 4.0f, 0.0f,
                                  0xCCFF4D4Du));
    }
  }

  submit(kHudPanel, commands);
}

// ---------------------------------------------------------------------------
// Crosshair
// ---------------------------------------------------------------------------

void addCrosshair(std::vector<DrawCommand>& out, float cx, float cy, float size,
                  float gap, float thickness, std::uint32_t color, int style) {
  if (style == 1) {
    out.push_back(makeCircle(cx, cy, std::max(1.0f, thickness), color));
    return;
  }
  if (style == 2) {
    constexpr int kSegments = 24;
    constexpr float kPi = 3.14159265358979323846f;
    float px = cx + size;
    float py = cy;
    for (int i = 1; i <= kSegments; ++i) {
      const float a = (static_cast<float>(i) / kSegments) * 2.0f * kPi;
      const float qx = cx + std::cos(a) * size;
      const float qy = cy + std::sin(a) * size;
      out.push_back(makeLine(px, py, qx, qy, thickness, color));
      px = qx;
      py = qy;
    }
    return;
  }
  out.push_back(makeLine(cx - gap - size, cy, cx - gap, cy, thickness, color));
  out.push_back(makeLine(cx + gap, cy, cx + gap + size, cy, thickness, color));
  out.push_back(makeLine(cx, cy - gap - size, cx, cy - gap, thickness, color));
  out.push_back(makeLine(cx, cy + gap, cx, cy + gap + size, thickness, color));
}

void drawCrosshair(const Settings& s, const pl::render::RenderContext&,
                   long long t) {
  const auto surface = pl::modmenu::getHudSurfaceSize();
  if (!s.crosshair || surface.width <= 0.0f || surface.height <= 0.0f) {
    clear(kCrosshair);
    return;
  }
  const float cx = surface.width * 0.5f;
  const float cy = surface.height * 0.5f;
  const float size = s.crosshairSize * s.hudScale;
  const float gap = s.crosshairGap * s.hudScale;
  const float thickness = s.crosshairThickness * s.hudScale;
  const float hue = std::fmod(
      static_cast<float>(t % 6'000'000) / 6'000'000.0f * s.rgbSpeed, 1.0f);
  const std::uint32_t color = hsvToArgb(hue, 0.85f, 1.0f);

  std::vector<DrawCommand> commands;
  commands.reserve(32);
  if (s.crosshairOutline) {
    addCrosshair(commands, cx, cy, size, gap, thickness + 2.0f, 0xCC000000u,
                 s.crosshairStyle);
  }
  addCrosshair(commands, cx, cy, size, gap, thickness, color, s.crosshairStyle);
  submit(kCrosshair, commands);
}

// ---------------------------------------------------------------------------
// Lantern (screen-space cosmetic)
// ---------------------------------------------------------------------------

void drawLantern(const Settings& s, const pl::render::RenderContext&,
                 long long t) {
  const auto surface = pl::modmenu::getHudSurfaceSize();
  if (!s.lantern || !g_playerValid || surface.width <= 0.0f ||
      surface.height <= 0.0f) {
    clear(kLantern);
    return;
  }
  const float scale = s.hudScale;
  const float sway =
      std::sin(static_cast<float>(t) * 0.004f) *
      (1.5f + std::min(g_playerSpeed, 8.0f) * 1.5f) * scale;
  const float lx = surface.width * 0.14f + sway;
  const float ly = surface.height * 0.78f;

  std::vector<DrawCommand> commands;
  commands.reserve(10);
  commands.push_back(makeCircle(lx, ly, 42.0f * scale, 0x22FFAA33u));
  commands.push_back(makeLine(lx, ly - 30.0f * scale, lx, ly - 18.0f * scale,
                              2.0f * scale, 0xFFFFCC66u));
  commands.push_back(makeRectFilled(lx - 11.0f * scale, ly - 20.0f * scale,
                                    22.0f * scale, 5.0f * scale, 2.0f * scale,
                                    0xFF6B4A1Eu));
  commands.push_back(makeRectFilled(lx - 9.0f * scale, ly - 16.0f * scale,
                                    18.0f * scale, 26.0f * scale, 4.0f * scale,
                                    0xCC2A1A0Au));
  commands.push_back(makeRect(lx - 9.0f * scale, ly - 16.0f * scale,
                              18.0f * scale, 26.0f * scale, 4.0f * scale,
                              0xFFFFCC66u));
  commands.push_back(makeCircle(lx, ly - 3.0f * scale, 4.0f * scale,
                                0xFFFFE08Au));
  submit(kLantern, commands);
}

// ---------------------------------------------------------------------------
// Tap marker
// ---------------------------------------------------------------------------

void drawTapMarker(const Settings& s, long long t) {
  if (!s.tapMarker || t >= g_tapUntilUs || g_tapUntilUs <= g_tapStartUs) {
    clear(kTapMarker);
    return;
  }
  const float duration =
      static_cast<float>(g_tapUntilUs - g_tapStartUs) / 1'000'000.0f;
  const float remaining =
      static_cast<float>(g_tapUntilUs - t) / 1'000'000.0f;
  const float fade = clampf(remaining / std::max(duration, 0.01f), 0.0f, 1.0f);
  const std::uint32_t alpha =
      static_cast<std::uint32_t>(fade * 255.0f) << 24;
  const float size = s.tapMarkerSize;
  std::vector<DrawCommand> commands;
  commands.reserve(4);
  commands.push_back(makeLine(g_tapX - size, g_tapY - size, g_tapX + size,
                              g_tapY + size, 3.0f,
                              alpha | 0xFF5577u));
  commands.push_back(makeLine(g_tapX + size, g_tapY - size, g_tapX - size,
                              g_tapY + size, 3.0f,
                              alpha | 0xFF5577u));
  submit(kTapMarker, commands);
}

// ---------------------------------------------------------------------------
// Present effects + EGL
// ---------------------------------------------------------------------------

void applyEgl(const Settings& s) {
  if (s.uncapFps) {
    if (egl::setInterval(0)) g_eglApplied = true;
  } else if (g_eglApplied) {
    egl::setInterval(1);
    g_eglApplied = false;
  }
}

void applyPresent(const Settings& s) {
  if (!g_presentSeam) return;
  pl::render::PresentFramePlan plan;
  plan.motionBlurEnabled = s.motionBlur;
  plan.blurStrength = s.blurStrength;
  plan.blurBudget = s.blurBudget;
  plan.weightByViewSpeed = s.weightBlurBySpeed;
  plan.frameGenerationEnabled = s.frameSmoothing;
  plan.interpolationStrength = s.smoothStrength;
  plan.reduceEdgeArtifacts = true;
  pl::render::SetPresentFramePlan(plan);
}

void logStats(const Settings& s, long long t) {
  if (!s.logStats) return;
  const long long interval =
      static_cast<long long>(std::max(1, s.logInterval)) * 1'000'000LL;
  if (g_lastLogUs != 0 && t - g_lastLogUs < interval) return;
  g_lastLogUs = t;
  const FrameSnapshot snap = g_stats.snapshot();
  PLOG("fps=%.1f 1%%low=%.1f ms=%.2f p99=%.2f jitter=%.2f hitches=%d frames=%llu",
       snap.fps, snap.low1, snap.ms, snap.p99ms, snap.jitterMs,
       snap.hitchesPerMin, static_cast<unsigned long long>(snap.frames));
}

// ---------------------------------------------------------------------------
// Frame callback
// ---------------------------------------------------------------------------

void onFrame(const pl::render::RenderContext& ctx) {
  const long long t = nowUs();
  g_stats.onFrame(t);

  Settings s = snapshot();
  if (s.safeMode) {
    s.uncapFps = false;
    s.motionBlur = false;
    s.frameSmoothing = false;
    s.crosshair = false;
    s.lantern = false;
    s.tapMarker = false;
    s.showGraph = false;
    s.showActive = false;
    s.showFps = true;
    s.showProfile = true;
  }

  applyEgl(s);
  applyPresent(s);
  updatePlayer(t);
  updateSys(t);
  gpu::readOnce();

  // Hitch flash: a frame above 2.5x the current average, or above 33 ms.
  const FrameSnapshot snap = g_stats.snapshot();
  if (s.hitchAlert && snap.ms > 0.0 &&
      g_stats.lastDtUs() > static_cast<long long>(snap.ms * 2500.0) &&
      g_stats.lastDtUs() > 33'000) {
    g_hitchUntilUs = t + 300'000;
  }

  drawHud(s, ctx, t);
  drawCrosshair(s, ctx, t);
  drawLantern(s, ctx, t);
  drawTapMarker(s, t);
  logStats(s, t);
}

// ---------------------------------------------------------------------------
// Module registration
// ---------------------------------------------------------------------------

void onConfig(std::string_view moduleId, std::string_view key,
              std::string_view value);

struct BoolModule {
  const char* id;
  bool Settings::*field;
};

constexpr BoolModule kBoolModules[] = {
    {"platinum.fps.uncap", &Settings::uncapFps},
    {"platinum.fps.motion_blur", &Settings::motionBlur},
    {"platinum.fps.frame_smoothing", &Settings::frameSmoothing},
    {kHudPanel, &Settings::hudPanel},
    {"platinum.hud.fps", &Settings::showFps},
    {"platinum.hud.frametime", &Settings::showFrameTime},
    {"platinum.hud.low1", &Settings::showLow1},
    {"platinum.hud.low01", &Settings::showLow01},
    {"platinum.hud.minmax", &Settings::showMinMax},
    {"platinum.hud.avg", &Settings::showAvg},
    {"platinum.hud.graph", &Settings::showGraph},
    {"platinum.hud.percentiles", &Settings::showPercentiles},
    {"platinum.hud.jitter", &Settings::showJitter},
    {"platinum.hud.hitches", &Settings::showHitches},
    {"platinum.hud.session", &Settings::showSession},
    {"platinum.hud.frames", &Settings::showFrames},
    {"platinum.hud.resolution", &Settings::showResolution},
    {"platinum.hud.gpu", &Settings::showGpu},
    {"platinum.hud.memory", &Settings::showMemory},
    {"platinum.hud.threads", &Settings::showThreads},
    {"platinum.hud.cpu", &Settings::showCpu},
    {"platinum.hud.coords", &Settings::showCoords},
    {"platinum.hud.active", &Settings::showActive},
    {"platinum.hud.profile", &Settings::showProfile},
    {"platinum.hud.egl", &Settings::showEgl},
    {"platinum.hud.vsync", &Settings::showVsync},
    {kCrosshair, &Settings::crosshair},
    {"platinum.visual.crosshair_outline", &Settings::crosshairOutline},
    {kLantern, &Settings::lantern},
    {kTapMarker, &Settings::tapMarker},
    {"platinum.pvp.cps", &Settings::showCps},
    {"platinum.pvp.latency", &Settings::showLatency},
    {"platinum.perf.hitch_alert", &Settings::hitchAlert},
    {"platinum.perf.log", &Settings::logStats},
    {"platinum.perf.safe_mode", &Settings::safeMode},
};

pl::modmenu::ModuleBuilder makeToggle(const char* id, const char* name,
                                      const char* description,
                                      bool Settings::*field, bool defaultOn) {
  pl::modmenu::ModuleBuilder builder(id, name);
  builder.description(description)
      .defaultEnabled(defaultOn)
      .onToggle([field](std::string_view, bool enabled) {
        setBool(field, enabled);
      });
  return builder;
}

void registerModules() {
  if (g_modulesRegistered) return;
  g_modulesRegistered = true;

  {
    auto b = makeToggle(
        "platinum.fps.uncap", "Uncap FPS",
        "Calls eglSwapInterval(0) every frame. Removes the vsync cap when the "
        "driver honours it; it cannot draw frames the GPU cannot finish.",
        &Settings::uncapFps, true);
    (void)b.registerModule();
    g_moduleIds.emplace_back("platinum.fps.uncap");
  }
  {
    auto b = makeToggle(
        "platinum.fps.motion_blur", "Motion Blur",
        "Blends the previous presented frame through the present-frame seam. "
        "Requires the seam; reports unavailable in the log if it cannot install.",
        &Settings::motionBlur, false);
    b.config("strength", "Strength", ConfigType::SliderFloat, "0.35", "0", "1")
        .config("budget", "Budget", ConfigType::SliderFloat, "0.30", "0", "1")
        .config("weightBySpeed", "Weight by view speed", ConfigType::Toggle,
                "true")
        .onConfigChanged(onConfig);
    (void)b.registerModule();
    g_moduleIds.emplace_back("platinum.fps.motion_blur");
  }
  {
    auto b = makeToggle(
        "platinum.fps.frame_smoothing", "Frame Smoothing",
        "Blends the previous frame into the current one. It does not insert a "
        "frame and does not raise FPS; it is an image-smoothing effect.",
        &Settings::frameSmoothing, false);
    b.config("strength", "Strength", ConfigType::SliderFloat, "0.50", "0", "1")
        .onConfigChanged(onConfig);
    (void)b.registerModule();
    g_moduleIds.emplace_back("platinum.fps.frame_smoothing");
  }

  {
    auto b = makeToggle(kHudPanel, "HUD Panel",
                        "Master switch for the Platinum HUD. Individual "
                        "readouts below only draw while this is on.",
                        &Settings::hudPanel, true);
    b.config("scale", "HUD scale", ConfigType::SliderFloat, "1.0", "0.6", "2.0")
        .config("opacity", "HUD opacity", ConfigType::SliderFloat, "0.72", "0.2",
                "1.0")
        .config("x", "HUD X", ConfigType::SliderInt, "14", "0", "2000")
        .config("y", "HUD Y", ConfigType::SliderInt, "14", "0", "2000")
        .config("textSize", "Text size", ConfigType::SliderFloat, "14", "10",
                "32")
        .onConfigChanged(onConfig);
    (void)b.registerModule();
    g_moduleIds.emplace_back(kHudPanel);
  }

  struct HudToggle {
    const char* id;
    const char* name;
    const char* description;
    bool Settings::*field;
    bool defaultOn;
  };
  const HudToggle hudToggles[] = {
      {"platinum.hud.fps", "FPS Counter", "Average frames per second.", &Settings::showFps, true},
      {"platinum.hud.frametime", "Frame Time", "Average frame time in milliseconds.", &Settings::showFrameTime, true},
      {"platinum.hud.low1", "1% Low", "1% low FPS, from the 99th percentile frame time.", &Settings::showLow1, true},
      {"platinum.hud.low01", "0.1% Low", "0.1% low FPS, from the worst frame in the window.", &Settings::showLow01, false},
      {"platinum.hud.minmax", "Min / Max FPS", "Worst and best frame in the window.", &Settings::showMinMax, false},
      {"platinum.hud.avg", "Average FPS", "Average over the current window.", &Settings::showAvg, false},
      {"platinum.hud.graph", "Frame Graph", "A rolling graph of the last 120 frame intervals.", &Settings::showGraph, true},
      {"platinum.hud.percentiles", "P50 / P95 / P99", "Frame-time percentiles.", &Settings::showPercentiles, false},
      {"platinum.hud.jitter", "Jitter", "Standard deviation of the frame interval.", &Settings::showJitter, false},
      {"platinum.hud.hitches", "Hitch Counter", "Frames above twice the median, per minute.", &Settings::showHitches, false},
      {"platinum.hud.session", "Session Time", "Time since the first rendered frame.", &Settings::showSession, false},
      {"platinum.hud.frames", "Frame Count", "Frames measured this session.", &Settings::showFrames, false},
      {"platinum.hud.resolution", "Viewport", "The render viewport reported by the render seam.", &Settings::showResolution, false},
      {"platinum.hud.gpu", "GPU Name", "GL renderer string, read once with a current context.", &Settings::showGpu, false},
      {"platinum.hud.memory", "Memory", "Process RSS from /proc/self/status.", &Settings::showMemory, false},
      {"platinum.hud.threads", "Thread Count", "Process thread count from /proc/self/status.", &Settings::showThreads, false},
      {"platinum.hud.cpu", "CPU Info", "CPU name and core count from /proc/cpuinfo.", &Settings::showCpu, false},
      {"platinum.hud.coords", "Coordinates", "Local player position and view rotation.", &Settings::showCoords, true},
      {"platinum.hud.active", "Active Modules", "The effects currently on.", &Settings::showActive, false},
      {"platinum.hud.profile", "Profile Name", "The selected performance profile.", &Settings::showProfile, true},
      {"platinum.hud.egl", "EGL Status", "The last eglSwapInterval value applied.", &Settings::showEgl, false},
      {"platinum.hud.vsync", "VSync Status", "Whether uncap has asked for swap interval 0.", &Settings::showVsync, false},
      {"platinum.pvp.cps", "Tap Rate", "All touch-downs per second (not only attacks).", &Settings::showCps, false},
      {"platinum.pvp.latency", "Input to Frame", "Time from the last touch-down to this frame.", &Settings::showLatency, false},
      {"platinum.perf.hitch_alert", "Hitch Flash", "Flashes a red border when a frame is 2.5x the average.", &Settings::hitchAlert, true},
      {"platinum.perf.safe_mode", "Safe Mode", "Turns every effect off and leaves a minimal FPS readout.", &Settings::safeMode, false},
  };
  for (const auto& entry : hudToggles) {
    auto b = makeToggle(entry.id, entry.name, entry.description, entry.field,
                        entry.defaultOn);
    (void)b.registerModule();
    g_moduleIds.emplace_back(entry.id);
  }

  {
    auto b = makeToggle(kCrosshair, "RGB Crosshair",
                        "A screen-space crosshair with an RGB cycle. It is not "
                        "the game's block-selection outline.",
                        &Settings::crosshair, true);
    b.config("size", "Arm length", ConfigType::SliderFloat, "10", "2", "40")
        .config("gap", "Center gap", ConfigType::SliderFloat, "4", "0", "20")
        .config("thickness", "Thickness", ConfigType::SliderFloat, "2", "1", "8")
        .config("rgbSpeed", "RGB speed", ConfigType::SliderFloat, "1.0", "0.1",
                "5.0")
        .config("style", "Style", ConfigType::Radio, "cross", "cross,dot,circle")
        .onConfigChanged(onConfig);
    (void)b.registerModule();
    g_moduleIds.emplace_back(kCrosshair);
  }
  {
    auto b = makeToggle("platinum.visual.crosshair_outline",
                        "Crosshair Outline",
                        "Adds a dark outline behind the RGB crosshair for "
                        "contrast.",
                        &Settings::crosshairOutline, false);
    (void)b.registerModule();
    g_moduleIds.emplace_back("platinum.visual.crosshair_outline");
  }
  {
    auto b = makeToggle(
        kLantern, "Traveler's Lantern (HUD)",
        "A screen-space belt lantern that sways with movement. It is a HUD "
        "cosmetic, not a dynamic world light.",
        &Settings::lantern, false);
    (void)b.registerModule();
    g_moduleIds.emplace_back(kLantern);
  }
  {
    auto b = makeToggle(kTapMarker, "Tap Marker",
                        "Draws a fading marker at each touch-down so you can "
                        "see where the input landed.",
                        &Settings::tapMarker, false);
    b.config("size", "Marker size", ConfigType::SliderFloat, "28", "10", "80")
        .config("duration", "Fade time", ConfigType::SliderFloat, "0.35", "0.1",
                "1.0")
        .onConfigChanged(onConfig);
    (void)b.registerModule();
    g_moduleIds.emplace_back(kTapMarker);
  }
  {
    auto b = makeToggle("platinum.perf.log", "Performance Log",
                        "Writes an FPS / low / frame-time line to Logcat every "
                        "N seconds.",
                        &Settings::logStats, false);
    b.config("interval", "Log every (s)", ConfigType::SliderInt, "5", "1", "60")
        .onConfigChanged(onConfig);
    (void)b.registerModule();
    g_moduleIds.emplace_back("platinum.perf.log");
  }
  {
    pl::modmenu::ModuleBuilder b(kProfile, "Performance Profile");
    b.description(
         "Applies a bundle of the settings above. Competitive favours response, "
         "Balanced is the default, Cinematic enables the present effects, and "
         "Battery Saver turns the effects off.")
        .defaultEnabled(true)
        .config("profile", "Profile", ConfigType::Radio, "balanced",
                "competitive,balanced,cinematic,battery,custom")
        .onConfigChanged(onConfig);
    (void)b.registerModule();
    g_moduleIds.emplace_back(kProfile);
  }

  PLOG("registered %zu modules", g_moduleIds.size());
}

void unregisterModules() {
  for (const auto& id : g_moduleIds) {
    pl::modmenu::unregisterModule(id);
  }
  g_moduleIds.clear();
  g_modulesRegistered = false;
}

// ---------------------------------------------------------------------------
// Config handling
// ---------------------------------------------------------------------------

void applyProfileAndSync(Profile profile) {
  Settings next;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    applyProfile(g_settings, profile);
    next = g_settings;
  }
  for (const auto& module : kBoolModules) {
    pl::modmenu::setModuleEnabled(module.id, next.*(module.field));
  }
}

void onConfig(std::string_view moduleId, std::string_view key,
              std::string_view value) {
  const std::string id(moduleId);
  const std::string k(key);
  const std::string v(value);

  if (id == kProfile && k == "profile") {
    Profile profile = Profile::Custom;
    if (v == "competitive") profile = Profile::Competitive;
    else if (v == "balanced") profile = Profile::Balanced;
    else if (v == "cinematic") profile = Profile::Cinematic;
    else if (v == "battery") profile = Profile::Battery;
    applyProfileAndSync(profile);
    return;
  }

  std::lock_guard<std::mutex> lock(g_mutex);
  if (id == "platinum.hud.panel") {
    if (k == "scale") g_settings.hudScale = clampf(parseFloat(v, 1.0f), 0.6f, 2.0f);
    else if (k == "opacity") g_settings.hudOpacity = clampf(parseFloat(v, 0.72f), 0.2f, 1.0f);
    else if (k == "x") g_settings.hudX = static_cast<float>(parseInt(v, 14));
    else if (k == "y") g_settings.hudY = static_cast<float>(parseInt(v, 14));
    else if (k == "textSize") g_settings.textSize = clampf(parseFloat(v, 14.0f), 10.0f, 32.0f);
  } else if (id == "platinum.fps.motion_blur") {
    if (k == "strength") g_settings.blurStrength = clampf(parseFloat(v, 0.35f), 0.0f, 1.0f);
    else if (k == "budget") g_settings.blurBudget = clampf(parseFloat(v, 0.30f), 0.0f, 1.0f);
    else if (k == "weightBySpeed") g_settings.weightBlurBySpeed = parseBool(v, true);
  } else if (id == "platinum.fps.frame_smoothing") {
    if (k == "strength") g_settings.smoothStrength = clampf(parseFloat(v, 0.5f), 0.0f, 1.0f);
  } else if (id == kCrosshair) {
    if (k == "size") g_settings.crosshairSize = clampf(parseFloat(v, 10.0f), 2.0f, 40.0f);
    else if (k == "gap") g_settings.crosshairGap = clampf(parseFloat(v, 4.0f), 0.0f, 20.0f);
    else if (k == "thickness") g_settings.crosshairThickness = clampf(parseFloat(v, 2.0f), 1.0f, 8.0f);
    else if (k == "rgbSpeed") g_settings.rgbSpeed = clampf(parseFloat(v, 1.0f), 0.1f, 5.0f);
    else if (k == "style") {
      g_settings.crosshairStyle = v == "dot" ? 1 : (v == "circle" ? 2 : 0);
    }
  } else if (id == kTapMarker) {
    if (k == "size") g_settings.tapMarkerSize = clampf(parseFloat(v, 28.0f), 10.0f, 80.0f);
    else if (k == "duration") g_settings.tapMarkerDuration = clampf(parseFloat(v, 0.35f), 0.1f, 1.0f);
  } else if (id == "platinum.perf.log") {
    if (k == "interval") g_settings.logInterval = std::max(1, std::min(60, parseInt(v, 5)));
  }
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

bool enableMod() {
  g_active.store(true, std::memory_order_relaxed);
  registerModules();
  if (!g_renderRegistered) {
    g_renderRegistered = pl::render::RegisterRenderCallback(onFrame);
    if (!g_renderRegistered) {
      PLOG("render callback registration failed");
    }
  }
  if (!g_touchRegistered) {
    pl::input::registerTouchCallback(onTouch);
    g_touchRegistered = true;
  }
  g_presentSeam = pl::render::InstallPresentFrameEffect();
  if (!g_presentSeam) {
    PLOG("present-frame seam unavailable; motion blur and smoothing are inert");
  }
  PLOG("enabled");
  return true;
}

void disableMod() {
  g_active.store(false, std::memory_order_relaxed);
  if (g_renderRegistered) {
    pl::render::UnregisterRenderCallbacks(true);
    g_renderRegistered = false;
  }
  pl::render::SetPresentFramePlan(pl::render::PresentFramePlan{});
  if (g_eglApplied) {
    egl::setInterval(1);
    g_eglApplied = false;
  }
  clear(kHudPanel);
  clear(kCrosshair);
  clear(kLantern);
  clear(kTapMarker);
  unregisterModules();
  PLOG("disabled");
}

} // namespace

bool platinumLoad(void*, pmod::ModContext&) {
  PLOG("loaded");
  return true;
}

bool platinumEnable(void*, pmod::ModContext&) { return enableMod(); }

bool platinumDisable(void*, pmod::ModContext&) {
  disableMod();
  return true;
}

bool platinumUnload(void*, pmod::ModContext&) {
  PLOG("unloaded");
  return true;
}

} // namespace platinum

extern "C" PL_EXPORT ::platinum::pmod::ModRegistration* PLGetModRegistration() {
  static ::platinum::pmod::ModRegistration registration{
      nullptr,
      &::platinum::platinumLoad,
      &::platinum::platinumEnable,
      &::platinum::platinumDisable,
      &::platinum::platinumUnload,
  };
  return &registration;
}
