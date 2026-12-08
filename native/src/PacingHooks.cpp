#include "PacingHooks.hpp"

#include "HookRuntime.hpp"
#include "InputHooks.hpp"
#include "PlatinumCore.hpp"

#include <jni.h>

#include <android/log.h>
#include <dlfcn.h>
#include <sched.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <atomic>
#include <cstdio>
#include <fstream>
#include <vector>
#include <cmath>
#include <cstring>
#include <string>

#define PLOG(...) __android_log_print(ANDROID_LOG_INFO, "Platinum", __VA_ARGS__)

namespace platinum::pacing {
namespace {

// Resolved from the generated table by id, so reordering the table cannot hook the wrong entry.
struct TargetIndexes {
  int refresh_period = -1;
  int supported_periods = -1;
  int choreographer = -1;
  int thermal = -1;
  int power_save = -1;
  int battery = -1;
};

TargetIndexes g_indexes;

bool bind_indexes() {
  g_indexes.refresh_period = hookrt::index_of("swappy.refresh_period");
  g_indexes.supported_periods = hookrt::index_of("swappy.supported_periods");
  g_indexes.choreographer = hookrt::index_of("frame.choreographer");
  g_indexes.thermal = hookrt::index_of("telemetry.thermal");
  g_indexes.power_save = hookrt::index_of("telemetry.power_save");
  g_indexes.battery = hookrt::index_of("telemetry.battery");
  return g_indexes.refresh_period >= 0;
}

using RefreshPeriodFn = void (*)(JNIEnv*, jclass, jlong);
using SupportedPeriodsFn = void (*)(JNIEnv*, jclass, jlongArray);
using ChoreographerFn = void (*)(JNIEnv*, jclass, jlong);
using IntStatusFn = void (*)(JNIEnv*, jobject, jint);
using BoolStatusFn = void (*)(JNIEnv*, jobject, jboolean);
using BatteryStatusFn = void (*)(JNIEnv*, jobject, jint, jint);

RefreshPeriodFn g_orig_refresh = nullptr;
SupportedPeriodsFn g_orig_supported = nullptr;
ChoreographerFn g_orig_choreographer = nullptr;
IntStatusFn g_orig_thermal = nullptr;
BoolStatusFn g_orig_power = nullptr;
BatteryStatusFn g_orig_battery = nullptr;

std::atomic<std::int64_t> g_display_period_ns{0};
std::atomic<std::int64_t> g_desired_period_ns{0};
std::atomic<std::int64_t> g_pushed_period_ns{-1};
std::atomic<int> g_thermal{-1};
std::atomic<int> g_battery{-1};
std::atomic<bool> g_power_save{false};
std::atomic<std::uint64_t> g_ticks{0};
std::atomic<int> g_installed{0};
std::atomic<int> g_last_egl_interval{-99};
std::atomic<bool> g_egl_ok{false};
std::atomic<bool> g_logged_nocap{false};

using EglGetCurrentDisplayFn = void* (*)();
using EglSwapIntervalFn = int (*)(void*, int);

EglGetCurrentDisplayFn g_egl_display = nullptr;
EglSwapIntervalFn g_egl_interval = nullptr;

void resolve_egl() {
  static std::atomic<bool> tried{false};
  bool expected = false;
  if (!tried.compare_exchange_strong(expected, true)) return;
  void* handle = dlopen("libEGL.so", RTLD_NOW | RTLD_NOLOAD);
  if (handle == nullptr) handle = dlopen("libEGL.so", RTLD_NOW);
  if (handle == nullptr) return;
  g_egl_display = reinterpret_cast<EglGetCurrentDisplayFn>(dlsym(handle, "eglGetCurrentDisplay"));
  g_egl_interval = reinterpret_cast<EglSwapIntervalFn>(dlsym(handle, "eglSwapInterval"));
  g_egl_ok.store(g_egl_display != nullptr && g_egl_interval != nullptr);
}

/// Builds the pacing request from the current settings and the last telemetry.
PlPacingRequest build_request() {
  PlPacingRequest req{};
  req.uncap = pc::module_on("platinum.fps.uncap") ? 1 : 0;
  req.cap_fps = static_cast<int32_t>(pc::module_int("platinum.fps.cap", "fps", 0));
  req.strict = pc::module_flag("platinum.fps.cap", "strict", false) ? 1 : 0;
  req.adaptive = pc::module_on("platinum.fps.adaptive") ? 1 : 0;
  req.thermal_level = g_thermal.load();
  req.battery_pct = g_battery.load();
  req.thermal_reduce_pct = static_cast<int32_t>(pc::module_int("platinum.fps.adaptive", "thermal_reduce", 20));
  req.battery_floor_pct = static_cast<int32_t>(pc::module_int("platinum.fps.adaptive", "battery_floor", 25));
  req.min_fps = static_cast<int32_t>(pc::module_int("platinum.fps.adaptive", "min_fps", 60));
  const double hz = display_hz();
  req.display_hz = static_cast<float>(hz);
  return req;
}

/// The period to hand Swappy, or 0 when pacing is untouched.
std::int64_t compute_period() {
  PlPacingRequest req = build_request();
  const std::int64_t decision = pl_pace_decision(&req);
  if (decision == -1) return 0;
  if (decision == -2) {
    // Uncap: pace to the fastest period the display reported. Combined with a zero swap interval
    // this removes the software cap; it cannot exceed what the GPU can draw.
    const std::int64_t display = g_display_period_ns.load();
    if (!g_logged_nocap.exchange(true)) {
      PLOG("uncap: pacing to the display period (%lld ns)", static_cast<long long>(display));
    }
    return display > 0 ? display : 0;
  }
  return decision;
}

/// The fastest CPU cluster, as the kernel's own cpufreq table reports it.
int fastest_cluster_cpus(std::vector<int>& cpus) {
  long best = -1;
  for (int cpu = 0; cpu < 32; ++cpu) {
    char path[128];
    std::snprintf(path, sizeof(path),
                  "/sys/devices/system/cpu/cpu%d/cpufreq/cpuinfo_max_freq", cpu);
    std::ifstream table(path);
    long khz = 0;
    if (!(table >> khz) || khz <= 0) continue;
    if (khz > best) {
      best = khz;
      cpus.assign(1, cpu);
    } else if (khz == best) {
      cpus.push_back(cpu);
    }
  }
  return best > 0 ? static_cast<int>(cpus.size()) : 0;
}

/// Applies the two thread-level modules to the calling thread (the render thread).
void apply_thread_tuning() {
  static int applied_nice = INT32_MIN;
  static int applied_affinity = -1;
  const long tid = static_cast<long>(syscall(SYS_gettid));

  const bool priority = pc::module_on("platinum.fps.render_priority");
  const int nice = static_cast<int>(pc::module_int("platinum.fps.render_priority", "nice", -10));
  if (priority && nice != applied_nice) {
    if (setpriority(PRIO_PROCESS, static_cast<id_t>(tid), nice) == 0) applied_nice = nice;
  } else if (!priority && applied_nice != INT32_MIN) {
    setpriority(PRIO_PROCESS, static_cast<id_t>(tid), 0);
    applied_nice = INT32_MIN;
  }

  const bool big = pc::module_on("platinum.fps.big_cores");
  if (big && applied_affinity != 1) {
    std::vector<int> cpus;
    if (fastest_cluster_cpus(cpus) > 0) {
      cpu_set_t set;
      CPU_ZERO(&set);
      for (int cpu : cpus) CPU_SET(cpu, &set);
      if (sched_setaffinity(0, sizeof(set), &set) == 0) applied_affinity = 1;
    }
  } else if (!big && applied_affinity == 1) {
    cpu_set_t set;
    CPU_ZERO(&set);
    const long count = sysconf(_SC_NPROCESSORS_ONLN);
    for (long cpu = 0; cpu < count; ++cpu) CPU_SET(static_cast<int>(cpu), &set);
    sched_setaffinity(0, sizeof(set), &set);
    applied_affinity = 0;
  }
}

void maybe_push_period(JNIEnv* env) {
  const std::int64_t desired = compute_period();
  g_desired_period_ns.store(desired);
  if (desired <= 0 || g_orig_refresh == nullptr) return;
  if (g_pushed_period_ns.load() == desired) return;
  g_pushed_period_ns.store(desired);
  // Calling the engine's own handler with the value we want is the same path the display change
  // takes, so Swappy recomputes its pacing exactly as it would on a mode switch.
  g_orig_refresh(env, nullptr, static_cast<jlong>(desired));
}

void detour_refresh(JNIEnv* env, jclass cls, jlong period) {
  if (period > 0) g_display_period_ns.store(static_cast<std::int64_t>(period));
  const std::int64_t desired = compute_period();
  g_desired_period_ns.store(desired);
  if (desired > 0) {
    g_pushed_period_ns.store(desired);
    if (g_orig_refresh) g_orig_refresh(env, cls, static_cast<jlong>(desired));
    return;
  }
  if (g_orig_refresh) g_orig_refresh(env, cls, period);
}

void detour_supported(JNIEnv* env, jclass cls, jlongArray periods) {
  if (!pc::module_on("platinum.fps.swappy_extend") || periods == nullptr) {
    if (g_orig_supported) g_orig_supported(env, cls, periods);
    return;
  }
  const int32_t target_hz = static_cast<int32_t>(pc::module_int("platinum.fps.swappy_extend", "hz", 120));
  if (target_hz < 30 || target_hz > 480) {
    if (g_orig_supported) g_orig_supported(env, cls, periods);
    return;
  }
  const jsize count = env->GetArrayLength(periods);
  if (count <= 0 || count > 64) {
    if (g_orig_supported) g_orig_supported(env, cls, periods);
    return;
  }
  jlong values[65];
  env->GetLongArrayRegion(periods, 0, count, values);
  const jlong wanted = static_cast<jlong>(1'000'000'000LL / target_hz);
  for (jsize i = 0; i < count; ++i) {
    if (values[i] == wanted) {
      if (g_orig_supported) g_orig_supported(env, cls, periods);
      return;
    }
  }
  values[count] = wanted;
  jlongArray extended = env->NewLongArray(count + 1);
  if (extended == nullptr) {
    env->ExceptionClear();
    if (g_orig_supported) g_orig_supported(env, cls, periods);
    return;
  }
  env->SetLongArrayRegion(extended, 0, count + 1, values);
  if (g_orig_supported) g_orig_supported(env, cls, extended);
  env->DeleteLocalRef(extended);
}

void detour_choreographer(JNIEnv* env, jclass cls, jlong frame_time) {
  g_ticks.fetch_add(1, std::memory_order_relaxed);
  // The Choreographer callback is the only reliable place to call back into Swappy from a JNI
  // thread, so a settings change is pushed from here. It is also the only place a held attack can
  // be repeated with a valid JNIEnv on the UI thread, which is where touch events are delivered.
  maybe_push_period(env);
  input::on_frame(env);
  if (g_orig_choreographer) g_orig_choreographer(env, cls, frame_time);
}

void detour_thermal(JNIEnv* env, jobject obj, jint status) {
  g_thermal.store(status);
  if (g_orig_thermal) g_orig_thermal(env, obj, status);
}

void detour_power(JNIEnv* env, jobject obj, jboolean on) {
  g_power_save.store(on != JNI_FALSE);
  if (g_orig_power) g_orig_power(env, obj, on);
}

void detour_battery(JNIEnv* env, jobject obj, jint level, jint scale) {
  if (scale > 0) {
    g_battery.store(static_cast<int>(static_cast<long long>(level) * 100 / scale));
  } else if (level >= 0 && level <= 100) {
    g_battery.store(level);
  }
  if (g_orig_battery) g_orig_battery(env, obj, level, scale);
}

}  // namespace

int install() {
  if (!hookrt::initialize()) return 0;
  if (!bind_indexes()) {
    PLOG("pacing: the target table has no swappy.refresh_period entry");
    return 0;
  }
  resolve_egl();
  int count = 0;
  if (hookrt::install(static_cast<uint32_t>(g_indexes.refresh_period), reinterpret_cast<void*>(&detour_refresh),
                      reinterpret_cast<void**>(&g_orig_refresh), "PlatinumSwappyPeriod")) {
    ++count;
  }
  if (hookrt::install(static_cast<uint32_t>(g_indexes.supported_periods), reinterpret_cast<void*>(&detour_supported),
                      reinterpret_cast<void**>(&g_orig_supported), "PlatinumSwappyPeriods")) {
    ++count;
  }
  if (hookrt::install(static_cast<uint32_t>(g_indexes.choreographer), reinterpret_cast<void*>(&detour_choreographer),
                      reinterpret_cast<void**>(&g_orig_choreographer), "PlatinumChoreographer")) {
    ++count;
  }
  if (hookrt::install(static_cast<uint32_t>(g_indexes.thermal), reinterpret_cast<void*>(&detour_thermal),
                      reinterpret_cast<void**>(&g_orig_thermal), "PlatinumThermal")) {
    ++count;
  }
  if (hookrt::install(static_cast<uint32_t>(g_indexes.power_save), reinterpret_cast<void*>(&detour_power),
                      reinterpret_cast<void**>(&g_orig_power), "PlatinumPowerSave")) {
    ++count;
  }
  if (hookrt::install(static_cast<uint32_t>(g_indexes.battery), reinterpret_cast<void*>(&detour_battery),
                      reinterpret_cast<void**>(&g_orig_battery), "PlatinumBattery")) {
    ++count;
  }
  g_installed.store(count);
  g_pushed_period_ns.store(-1);
  PLOG("pacing: %d hooks installed", count);
  return count;
}

void uninstall() {
  hookrt::uninstall(static_cast<uint32_t>(g_indexes.refresh_period), reinterpret_cast<void*>(&detour_refresh));
  hookrt::uninstall(static_cast<uint32_t>(g_indexes.supported_periods), reinterpret_cast<void*>(&detour_supported));
  hookrt::uninstall(static_cast<uint32_t>(g_indexes.choreographer), reinterpret_cast<void*>(&detour_choreographer));
  hookrt::uninstall(static_cast<uint32_t>(g_indexes.thermal), reinterpret_cast<void*>(&detour_thermal));
  hookrt::uninstall(static_cast<uint32_t>(g_indexes.power_save), reinterpret_cast<void*>(&detour_power));
  hookrt::uninstall(static_cast<uint32_t>(g_indexes.battery), reinterpret_cast<void*>(&detour_battery));
  g_orig_refresh = nullptr;
  g_orig_supported = nullptr;
  g_orig_choreographer = nullptr;
  g_orig_thermal = nullptr;
  g_orig_power = nullptr;
  g_orig_battery = nullptr;
  g_installed.store(0);
}

void on_frame() {
  // EGL swap interval: applied only when the requested value changes, so the driver is not asked to
  // re-evaluate it every frame.
  int want = -99;
  if (pc::module_on("platinum.fps.egl_interval")) {
    want = static_cast<int>(pc::module_int("platinum.fps.egl_interval", "interval", 0));
  } else if (pc::module_on("platinum.fps.uncap")) {
    want = 0;
  }
  if (want != -99 && want != g_last_egl_interval.load() && g_egl_ok.load()) {
    void* display = g_egl_display ? g_egl_display() : nullptr;
    if (display != nullptr && g_egl_interval) {
      g_egl_interval(display, want);
      g_last_egl_interval.store(want);
    }
  }
  apply_thread_tuning();
  // A settings change (cap slider, adaptive toggle) is picked up on the next Choreographer tick;
  // this call keeps the readout honest between ticks.
  g_desired_period_ns.store(compute_period());
}

std::int64_t desired_period_ns() { return g_desired_period_ns.load(); }

int effective_cap() {
  PlPacingRequest req = build_request();
  return pl_effective_cap(&req);
}

std::int64_t display_period_ns() { return g_display_period_ns.load(); }

double display_hz() {
  const std::int64_t period = g_display_period_ns.load();
  if (period <= 0) return 0.0;
  return 1'000'000'000.0 / static_cast<double>(period);
}

int thermal_level() { return g_thermal.load(); }
int battery_pct() { return g_battery.load(); }
bool power_save() { return g_power_save.load(); }
std::uint64_t ticks() { return g_ticks.load(); }
bool live() { return g_orig_refresh != nullptr; }

const char* status() {
  static thread_local char buf[160];
  const int installed = g_installed.load();
  const double hz = display_hz();
  const int cap = effective_cap();
  if (installed == 0) return "pacing: no hooks (build not matched)";
  if (cap > 0) {
    std::snprintf(buf, sizeof(buf), "pacing: %d hooks, %.0f Hz, cap %d", installed, hz, cap);
  } else {
    std::snprintf(buf, sizeof(buf), "pacing: %d hooks, %.0f Hz, cap off", installed, hz);
  }
  return buf;
}

}  // namespace platinum::pacing
