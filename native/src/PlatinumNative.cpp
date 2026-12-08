// Platinum 2.0 — native mod for Minecraft Bedrock 1.26.60.4 on CaramelClient.
//
// The Rust core (`core/`) owns the settings, the catalogue, the profiles, the pacing decision and
// the input schedule. This file owns the platform: the Mod Menu registration, the render callback,
// the present-frame plan and the hook lifecycle. `README.md` and `docs/FEATURES.md` state exactly
// what each module does and which requested features are still blocked.

#include "Effects.hpp"
#include "HookRuntime.hpp"
#include "Hud.hpp"
#include "InputHooks.hpp"
#include "Modules.hpp"
#include "PacingHooks.hpp"
#include "PlatinumCore.hpp"

#include <pl/Export.hpp>
#include <pl/Input.hpp>
#include <pl/ModMenu.hpp>
#include <pl/Render.hpp>
#include <pl/render/PresentFrameEffect.hpp>

#include <android/log.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <time.h>

#define PLOG(...) __android_log_print(ANDROID_LOG_INFO, "Platinum", __VA_ARGS__)

namespace platinum {

// ---------------------------------------------------------------------------
// Registration ABI
// ---------------------------------------------------------------------------
//
// pl/Mod.hpp pulls in fmt through pl/Logger.hpp. The registration layout is the only thing this
// mod needs from it, so it is mirrored here exactly; the lifecycle functions ignore the context.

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
}  // namespace pmod

namespace {

std::atomic<bool> g_enabled{false};
bool g_render_registered = false;
bool g_touch_registered = false;
bool g_modules_registered = false;
long long g_last_log_us = 0;
long long g_last_save_us = 0;

long long now_us() {
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return static_cast<long long>(ts.tv_sec) * 1'000'000 + ts.tv_nsec / 1000;
}

std::string package_name() {
  std::ifstream cmdline("/proc/self/cmdline", std::ios::binary);
  std::string value;
  std::getline(cmdline, value, '\0');
  if (value.empty()) return "com.mojang.minecraftpe";
  // A secondary process is named "<package>:<suffix>".
  const auto colon = value.find(':');
  if (colon != std::string::npos) value = value.substr(0, colon);
  return value;
}

std::string config_path() {
  // An explicit override keeps the host harness and a shared-device test off the real profile.
  if (const char* override = std::getenv("PLATINUM_CONFIG"); override != nullptr && *override != '\0') {
    return override;
  }
  const std::string package = package_name();
  const std::string internal_dir = "/data/data/" + package + "/files/platinum";
  std::error_code ec;
  std::filesystem::create_directories(internal_dir, ec);
  if (!ec) return internal_dir + "/config.json";
  return "/sdcard/Android/data/" + package + "/files/platinum/config.json";
}

bool on_touch(const pl::input::TouchEvent& event) {
  // The launcher's touch callback is registered only so the launcher knows a consumer exists; the
  // JNI seam is the one that can rewrite or consume an event.
  (void)event;
  return false;
}

void apply_present_plan() {
  pl::render::PresentFramePlan plan{};
  plan.motionBlurEnabled = pc::module_on("platinum.fps.motion_blur");
  plan.blurStrength = static_cast<float>(pc::module_number("platinum.fps.motion_blur", "strength", 0.35));
  plan.blurBudget = static_cast<float>(pc::module_number("platinum.fps.motion_blur", "budget", 0.30));
  plan.weightByViewSpeed = pc::module_flag("platinum.fps.motion_blur", "weightBySpeed", true);
  plan.frameGenerationEnabled = pc::module_on("platinum.fps.frame_smoothing");
  plan.interpolationStrength =
      static_cast<float>(pc::module_number("platinum.fps.frame_smoothing", "strength", 0.5));
  pl::render::SetPresentFramePlan(plan);
}

void log_stats(long long now) {
  if (!pc::module_on("platinum.sys.log")) return;
  const long long interval = pc::module_int("platinum.sys.log", "interval", 5) * 1'000'000;
  if (interval <= 0 || now - g_last_log_us < interval) return;
  g_last_log_us = now;
  PLOG("fps=%.0f frame=%.2fms low1=%.0f low01=%.0f cap=%d thermal=%d battery=%d hooks=%s",
       pl_stats_fps(), pl_stats_frametime_ms(), pl_stats_low1(), pl_stats_low01(),
       pacing::effective_cap(), pacing::thermal_level(), pacing::battery_pct(),
       hookrt::summary().c_str());
}

void on_render(const pl::render::RenderContext& context) {
  const long long now = now_us();
  static long long last_frame = 0;
  if (last_frame != 0) pl_stats_push(now - last_frame);
  last_frame = now;

  input::set_viewport(context.viewportWidth, context.viewportHeight);
  effects::on_frame(context);
  pacing::on_frame();
  apply_present_plan();

  hud::draw_panel();
  hud::draw_crosshair();
  hud::draw_tap_marker();
  hud::draw_lantern();
  hud::draw_hit_flash();

  log_stats(now);
  if (now - g_last_save_us > 2'000'000) {
    g_last_save_us = now;
    pl_core_flush_if_dirty();
  }
}

bool enable_mod() {
  if (g_enabled.exchange(true)) return true;

  if (!hookrt::initialize()) {
    PLOG("enable: libminecraftpe.so is not mapped yet; hooks will report unavailable");
  }
  const int pacing_hooks = pacing::install();
  const int input_hooks = input::install();
  PLOG("enable: %d pacing hooks, %d input hooks", pacing_hooks, input_hooks);

  hud::begin_session();

  if (!g_modules_registered) {
    g_modules_registered = modules::register_all();
    if (!g_modules_registered) PLOG("enable: module registration failed");
  }

  if (!g_render_registered) {
    g_render_registered = pl::render::RegisterRenderCallback(on_render);
    PLOG("enable: render callback %s", g_render_registered ? "registered" : "refused");
  }
  if (!g_touch_registered) {
    pl::input::registerTouchCallback(on_touch);
    g_touch_registered = true;
  }

  if (pl::render::InstallPresentFrameEffect()) {
    apply_present_plan();
    PLOG("enable: present-frame seam live");
  } else {
    PLOG("enable: present-frame seam unavailable; motion blur and smoothing are inert");
  }

  PLOG("enable: profile=%s targets=%s", modules::current_profile().c_str(),
       hookrt::summary().c_str());
  return true;
}

bool disable_mod() {
  if (!g_enabled.exchange(false)) return true;
  pl::render::UnregisterRenderCallbacks(true);
  g_render_registered = false;
  pacing::uninstall();
  input::uninstall();
  hud::clear_all();
  effects::shutdown();
  pl_core_save();
  PLOG("disable: hooks removed, config saved");
  return true;
}

bool platinum_load(void*, pmod::ModContext&) {
  const std::string path = config_path();
  const int loaded = pl_core_init(path.c_str());
  PLOG("load: config %s (%s)", path.c_str(), loaded == 1 ? "loaded" : "created");
  if (loaded == 1) modules::sync_overlay_modules();
  return true;
}

bool platinum_enable(void*, pmod::ModContext&) { return enable_mod(); }

bool platinum_disable(void*, pmod::ModContext&) { return disable_mod(); }

bool platinum_unload(void*, pmod::ModContext&) {
  disable_mod();
  modules::unregister_all();
  g_modules_registered = false;
  effects::shutdown();
  PLOG("unload");
  return true;
}

}  // namespace

}  // namespace platinum

extern "C" PL_EXPORT ::platinum::pmod::ModRegistration* PLGetModRegistration() {
  static ::platinum::pmod::ModRegistration registration{
      nullptr,
      &::platinum::platinum_load,
      &::platinum::platinum_enable,
      &::platinum::platinum_disable,
      &::platinum::platinum_unload,
  };
  return &registration;
}
