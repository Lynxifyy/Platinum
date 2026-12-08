#include "InputHooks.hpp"

#include "HookRuntime.hpp"
#include "PlatinumCore.hpp"

#include <android/log.h>

#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <time.h>

#define ILOG(...) __android_log_print(ANDROID_LOG_INFO, "Platinum", __VA_ARGS__)

namespace platinum::input {
namespace {

using TouchFn = jboolean (*)(JNIEnv*, jobject, jobject);
using KeyFn = jboolean (*)(JNIEnv*, jobject, jint, jint);
using KeyEventFn = jboolean (*)(JNIEnv*, jobject, jobject);

TouchFn g_orig_touch = nullptr;
KeyFn g_orig_key = nullptr;      // MainActivity.nativeKeyHandler(int, int)
KeyEventFn g_orig_key_down = nullptr;
KeyEventFn g_orig_key_up = nullptr;

int g_index_touch = -1;
int g_index_key = -1;
int g_index_key_down = -1;
int g_index_key_up = -1;

std::atomic<bool> g_touch_live{false};
std::atomic<bool> g_key_live{false};
std::atomic<int> g_installed{0};

// --- time -------------------------------------------------------------------------------------

std::int64_t now_us() {
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return static_cast<std::int64_t>(ts.tv_sec) * 1'000'000 + ts.tv_nsec / 1000;
}

// --- MotionEvent JNI --------------------------------------------------------------------------

struct MotionApi {
  bool ready = false;
  bool failed = false;
  jclass cls = nullptr;
  jmethodID get_action = nullptr;
  jmethodID get_pointers = nullptr;
  jmethodID get_x = nullptr;
  jmethodID get_y = nullptr;
  jmethodID get_down_time = nullptr;
  jmethodID get_event_time = nullptr;
  jmethodID get_meta = nullptr;
  jmethodID recycle = nullptr;
  jmethodID obtain = nullptr;
};

MotionApi g_motion;

bool ensure_motion_api(JNIEnv* env) {
  if (g_motion.ready) return true;
  if (g_motion.failed || env == nullptr) return false;

  jclass local = env->FindClass("android/view/MotionEvent");
  if (local == nullptr) {
    env->ExceptionClear();
    g_motion.failed = true;
    return false;
  }
  g_motion.cls = static_cast<jclass>(env->NewGlobalRef(local));
  env->DeleteLocalRef(local);
  if (g_motion.cls == nullptr) {
    env->ExceptionClear();
    g_motion.failed = true;
    return false;
  }

  g_motion.get_action = env->GetMethodID(g_motion.cls, "getActionMasked", "()I");
  g_motion.get_pointers = env->GetMethodID(g_motion.cls, "getPointerCount", "()I");
  g_motion.get_x = env->GetMethodID(g_motion.cls, "getX", "()F");
  g_motion.get_y = env->GetMethodID(g_motion.cls, "getY", "()F");
  g_motion.get_down_time = env->GetMethodID(g_motion.cls, "getDownTime", "()J");
  g_motion.get_event_time = env->GetMethodID(g_motion.cls, "getEventTime", "()J");
  g_motion.get_meta = env->GetMethodID(g_motion.cls, "getMetaState", "()I");
  g_motion.recycle = env->GetMethodID(g_motion.cls, "recycle", "()V");
  g_motion.obtain = env->GetStaticMethodID(g_motion.cls, "obtain",
                                           "(JJIFFI)Landroid/view/MotionEvent;");

  if (env->ExceptionCheck()) {
    env->ExceptionClear();
    g_motion.failed = true;
    return false;
  }
  if (!g_motion.get_action || !g_motion.get_pointers || !g_motion.get_x || !g_motion.get_y ||
      !g_motion.get_down_time || !g_motion.get_event_time || !g_motion.get_meta ||
      !g_motion.recycle || !g_motion.obtain) {
    g_motion.failed = true;
    return false;
  }
  g_motion.ready = true;
  ILOG("input: MotionEvent API resolved");
  return true;
}

jobject make_event(JNIEnv* env, jlong down_time, jlong event_time, jint action, jfloat x, jfloat y,
                   jint meta) {
  if (!g_motion.ready) return nullptr;
  jobject ev = env->CallStaticObjectMethod(g_motion.cls, g_motion.obtain, down_time, event_time,
                                           action, x, y, meta);
  if (env->ExceptionCheck()) {
    env->ExceptionClear();
    return nullptr;
  }
  return ev;
}

// --- settings snapshot ------------------------------------------------------------------------

struct InputSettings {
  bool cps_cap = false;
  float cps_cap_value = 12.0f;
  bool cps_boost = false;
  float boost_target = 16.0f;
  float boost_jitter = 0.25f;
  bool hold_to_attack = false;
  int attack_keycode = -1;
  bool sensitivity = false;
  float sensitivity_mult = 1.0f;
  bool deadzone = false;
  float deadzone_px = 0.0f;
  bool debounce = false;
  int debounce_ms = 0;
  bool tap_marker = false;
};

InputSettings read_settings() {
  InputSettings s;
  s.cps_cap = pc::module_on("platinum.pvp.cps_cap");
  s.cps_cap_value = static_cast<float>(pc::module_number("platinum.pvp.cps_cap", "cap", 12));
  s.cps_boost = pc::module_on("platinum.pvp.cps_boost");
  s.boost_target = static_cast<float>(pc::module_number("platinum.pvp.cps_boost", "target", 16));
  s.boost_jitter = static_cast<float>(pc::module_number("platinum.pvp.cps_boost", "jitter", 0.25));
  s.hold_to_attack = pc::module_on("platinum.pvp.hold_to_attack");
  s.attack_keycode = parse_keycode(pc::module_text("platinum.pvp.hold_to_attack", "key"));
  s.sensitivity = pc::module_on("platinum.pvp.sensitivity");
  s.sensitivity_mult = static_cast<float>(pc::module_number("platinum.pvp.sensitivity", "multiplier", 1.0));
  s.deadzone = pc::module_on("platinum.pvp.deadzone");
  s.deadzone_px = static_cast<float>(pc::module_number("platinum.pvp.deadzone", "px", 0));
  s.debounce = pc::module_on("platinum.pvp.tap_debounce");
  s.debounce_ms = static_cast<int>(pc::module_int("platinum.pvp.tap_debounce", "ms", 60));
  s.tap_marker = pc::module_on("platinum.pvp.tap_marker");
  return s;
}

// --- tap statistics ---------------------------------------------------------------------------

constexpr int kTapRing = 64;
std::array<std::atomic<std::int64_t>, kTapRing> g_taps{};
std::atomic<int> g_tap_next{0};
std::atomic<int> g_tap_count{0};
std::atomic<std::int64_t> g_last_event{0};
std::atomic<std::int64_t> g_last_down{0};
std::atomic<std::int64_t> g_last_tap_published{0};
std::atomic<float> g_last_tap_x{0.0f};
std::atomic<float> g_last_tap_y{0.0f};

// --- touch rewriting state --------------------------------------------------------------------

std::atomic<bool> g_have_last{false};
std::atomic<float> g_last_x{0.0f};
std::atomic<float> g_last_y{0.0f};
std::atomic<std::int64_t> g_last_down_time_ms{0};

// --- burst state ------------------------------------------------------------------------------

std::atomic<int> g_burst_mode{0};  // 0 none, 1 touch, 2 key
std::atomic<float> g_burst_x{0.0f};
std::atomic<float> g_burst_y{0.0f};
std::atomic<int> g_burst_key{0};
std::atomic<jobject> g_burst_thiz{nullptr};

void set_burst_thiz(JNIEnv* env, jobject thiz) {
  jobject previous = g_burst_thiz.exchange(nullptr);
  if (previous != nullptr && env != nullptr) env->DeleteGlobalRef(previous);
  if (env != nullptr && thiz != nullptr) g_burst_thiz.store(env->NewGlobalRef(thiz));
}

// --- keystrokes -------------------------------------------------------------------------------

constexpr int kMaxKeys = 16;
std::array<std::atomic<int>, kMaxKeys> g_keys{};
std::atomic<int> g_held{0};

void note_key(int keycode, bool down) {
  if (down) {
    for (auto& slot : g_keys) {
      if (slot.load() == keycode) return;
    }
    for (auto& slot : g_keys) {
      int expected = 0;
      if (slot.compare_exchange_strong(expected, keycode)) {
        g_held.fetch_add(1);
        return;
      }
    }
    return;
  }
  for (auto& slot : g_keys) {
    if (slot.load() == keycode) {
      slot.store(0);
      g_held.fetch_sub(1);
      return;
    }
  }
}

void note_tap(float x, float y, std::int64_t now) {
  const int slot = g_tap_next.fetch_add(1) % kTapRing;
  g_taps[slot].store(now);
  if (g_tap_count.load() < kTapRing) g_tap_count.fetch_add(1);
  g_last_tap_published.store(now);
  g_last_tap_x.store(x);
  g_last_tap_y.store(y);
}

void inject_touch_tap(JNIEnv* env) {
  if (env == nullptr || !g_motion.ready || g_orig_touch == nullptr) return;
  jobject thiz = g_burst_thiz.load();
  if (thiz == nullptr) return;
  const jfloat x = g_burst_x.load();
  const jfloat y = g_burst_y.load();
  const jlong now_ms = now_us() / 1000;
  jobject down = make_event(env, now_ms, now_ms, 0, x, y, 0);
  if (down != nullptr) {
    g_orig_touch(env, thiz, down);
    env->DeleteLocalRef(down);
  }
  jobject up = make_event(env, now_ms, now_ms + 1, 1, x, y, 0);
  if (up != nullptr) {
    g_orig_touch(env, thiz, up);
    env->DeleteLocalRef(up);
  }
}

void inject_key_tap(JNIEnv* env) {
  if (env == nullptr || g_orig_key == nullptr) return;
  jobject thiz = g_burst_thiz.load();
  const jint code = g_burst_key.load();
  g_orig_key(env, thiz, code, 0);
  g_orig_key(env, thiz, code, 1);
}

}  // namespace

int parse_keycode(const std::string& name) {
  if (name.empty()) return -1;
  // A raw Android keycode is accepted directly.
  char* end = nullptr;
  const long numeric = std::strtol(name.c_str(), &end, 10);
  if (end != nullptr && *end == '\0' && numeric > 0 && numeric < 1000) {
    return static_cast<int>(numeric);
  }
  struct Named {
    const char* name;
    int code;
  };
  static const Named kNames[] = {
      {"MOUSE_LEFT", 0},      {"BUTTON_A", 96},      {"BUTTON_B", 97},
      {"BUTTON_X", 99},       {"BUTTON_Y", 100},     {"BUTTON_L1", 102},
      {"BUTTON_R1", 103},     {"BUTTON_L2", 104},    {"BUTTON_R2", 105},
      {"SPACE", 62},          {"SHIFT_LEFT", 59},    {"CTRL_LEFT", 113},
      {"F", 34},              {"R", 46},             {"V", 50},
      {"E", 33},              {"Q", 45},             {"TAB", 61},
  };
  for (const auto& entry : kNames) {
    if (name == entry.name) return entry.code;
  }
  return -1;
}

namespace {

std::atomic<int> g_viewport_w{0};
std::atomic<int> g_viewport_h{0};

bool in_attack_zone(float x, float y) {
  // The attack control sits in the lower right of the default layout. A tap elsewhere is movement
  // or camera, so the cap and the boost never touch it. Until the render seam has reported a
  // viewport the zone cannot be normalised, and every tap is treated as a candidate.
  const int w = g_viewport_w.load();
  const int h = g_viewport_h.load();
  if (w <= 0 || h <= 0) return true;
  return x > static_cast<float>(w) * 0.5f && y > static_cast<float>(h) * 0.5f;
}

jboolean detour_touch(JNIEnv* env, jobject thiz, jobject event) {
  if (g_orig_touch == nullptr) return JNI_FALSE;
  const InputSettings s = read_settings();
  const bool needs = s.cps_cap || s.cps_boost || s.sensitivity || s.deadzone || s.debounce ||
                     s.tap_marker;
  if (!needs || event == nullptr || !ensure_motion_api(env)) {
    return g_orig_touch(env, thiz, event);
  }

  const jint action = env->CallIntMethod(event, g_motion.get_action);
  const jint pointers = env->CallIntMethod(event, g_motion.get_pointers);
  const jfloat x = env->CallFloatMethod(event, g_motion.get_x);
  const jfloat y = env->CallFloatMethod(event, g_motion.get_y);
  if (env->ExceptionCheck()) {
    env->ExceptionClear();
    return g_orig_touch(env, thiz, event);
  }

  const std::int64_t now = now_us();
  g_last_event.store(now);

  if (action == 0) {  // ACTION_DOWN
    const std::int64_t last = g_last_down.load();
    if (s.debounce && s.debounce_ms > 0 && last != 0 && (now - last) < s.debounce_ms * 1000LL) {
      return JNI_TRUE;  // consumed: a second tap inside the window
    }
    g_last_down.store(now);
    g_last_down_time_ms.store(now / 1000);
    g_have_last.store(true);
    g_last_x.store(x);
    g_last_y.store(y);
    if (in_attack_zone(x, y)) {
      if (s.tap_marker) note_tap(x, y, now);
      if (s.cps_cap && !pl_cps_allow(now)) return JNI_TRUE;
      if (s.cps_boost) {
        g_burst_mode.store(1);
        g_burst_x.store(x);
        g_burst_y.store(y);
        set_burst_thiz(env, thiz);
        pl_cps_configure(s.cps_cap_value, s.boost_target, s.boost_jitter);
        pl_cps_burst_start(now);
      }
    }
  } else if (action == 1 || action == 3) {  // ACTION_UP / ACTION_CANCEL
    g_have_last.store(false);
    g_burst_mode.store(0);
    pl_cps_burst_stop();
  } else if (action == 2 && pointers == 1 && (s.deadzone || s.sensitivity)) {
    // ACTION_MOVE
    if (!g_have_last.load()) {
      g_last_x.store(x);
      g_last_y.store(y);
      g_have_last.store(true);
    }
    const float lx = g_last_x.load();
    const float ly = g_last_y.load();
    const float dx = x - lx;
    const float dy = y - ly;
    const float dist = std::sqrt(dx * dx + dy * dy);
    if (s.deadzone && s.deadzone_px > 0.0f && dist < s.deadzone_px) {
      return JNI_TRUE;  // consumed: inside the deadzone, so the camera does not drift
    }
    if (s.sensitivity && std::fabs(s.sensitivity_mult - 1.0f) > 0.001f) {
      const float nx = lx + dx * s.sensitivity_mult;
      const float ny = ly + dy * s.sensitivity_mult;
      const jlong down_ms = env->CallLongMethod(event, g_motion.get_down_time);
      const jlong event_ms = env->CallLongMethod(event, g_motion.get_event_time);
      const jint meta = env->CallIntMethod(event, g_motion.get_meta);
      if (env->ExceptionCheck()) {
        env->ExceptionClear();
        return g_orig_touch(env, thiz, event);
      }
      jobject synth = make_event(env, down_ms, event_ms, action, nx, ny, meta);
      if (synth != nullptr) {
        const jboolean result = g_orig_touch(env, thiz, synth);
        env->DeleteLocalRef(synth);
        g_last_x.store(nx);
        g_last_y.store(ny);
        return result;
      }
    }
    g_last_x.store(x);
    g_last_y.store(y);
  }

  return g_orig_touch(env, thiz, event);
}

jboolean detour_key(JNIEnv* env, jobject thiz, jint keycode, jint action) {
  if (g_orig_key == nullptr) return JNI_FALSE;
  const InputSettings s = read_settings();
  const bool down = action == 0;
  note_key(keycode, down);
  const std::int64_t now = now_us();
  g_last_event.store(now);

  if (s.hold_to_attack && s.attack_keycode == keycode) {
    if (down) {
      g_burst_mode.store(2);
      g_burst_key.store(keycode);
      set_burst_thiz(env, thiz);
      pl_cps_configure(s.cps_cap_value, static_cast<float>(pc::module_number(
                                            "platinum.pvp.hold_to_attack", "cps", 10)),
                       s.boost_jitter);
      pl_cps_burst_start(now);
    } else {
      g_burst_mode.store(0);
      pl_cps_burst_stop();
    }
  }

  if (s.cps_cap && down && s.attack_keycode == keycode) {
    if (!pl_cps_allow(now)) return JNI_TRUE;
  }
  return g_orig_key(env, thiz, keycode, action);
}

// GameActivity's own key path: observe only. The KeyEvent class is not cached, so the readout
// stays empty rather than guessing a keycode; the hook still proves the seam is alive.
jboolean detour_key_down(JNIEnv* env, jobject thiz, jobject event) {
  if (g_orig_key_down == nullptr) return JNI_FALSE;
  g_last_event.store(now_us());
  return g_orig_key_down(env, thiz, event);
}

jboolean detour_key_up(JNIEnv* env, jobject thiz, jobject event) {
  if (g_orig_key_up == nullptr) return JNI_FALSE;
  g_last_event.store(now_us());
  return g_orig_key_up(env, thiz, event);
}

}  // namespace

int install() {
  if (!hookrt::initialize()) return 0;
  g_index_touch = hookrt::index_of("input.touch_event");
  g_index_key = hookrt::index_of("input.key_handler");
  g_index_key_down = hookrt::index_of("input.key_down");
  g_index_key_up = hookrt::index_of("input.key_up");

  int count = 0;
  if (g_index_touch >= 0 &&
      hookrt::install(static_cast<uint32_t>(g_index_touch),
                      reinterpret_cast<void*>(&detour_touch),
                      reinterpret_cast<void**>(&g_orig_touch), "PlatinumTouch")) {
    g_touch_live.store(true);
    ++count;
  }
  if (g_index_key >= 0 &&
      hookrt::install(static_cast<uint32_t>(g_index_key), reinterpret_cast<void*>(&detour_key),
                      reinterpret_cast<void**>(&g_orig_key), "PlatinumKeyHandler")) {
    g_key_live.store(true);
    ++count;
  }
  if (g_index_key_down >= 0 &&
      hookrt::install(static_cast<uint32_t>(g_index_key_down),
                      reinterpret_cast<void*>(&detour_key_down),
                      reinterpret_cast<void**>(&g_orig_key_down), "PlatinumKeyDown")) {
    ++count;
  }
  if (g_index_key_up >= 0 &&
      hookrt::install(static_cast<uint32_t>(g_index_key_up),
                      reinterpret_cast<void*>(&detour_key_up),
                      reinterpret_cast<void**>(&g_orig_key_up), "PlatinumKeyUp")) {
    ++count;
  }
  g_installed.store(count);
  ILOG("input: %d hooks installed", count);
  return count;
}

void uninstall() {
  if (g_index_touch >= 0) hookrt::uninstall(static_cast<uint32_t>(g_index_touch),
                                            reinterpret_cast<void*>(&detour_touch));
  if (g_index_key >= 0) hookrt::uninstall(static_cast<uint32_t>(g_index_key),
                                          reinterpret_cast<void*>(&detour_key));
  if (g_index_key_down >= 0) hookrt::uninstall(static_cast<uint32_t>(g_index_key_down),
                                               reinterpret_cast<void*>(&detour_key_down));
  if (g_index_key_up >= 0) hookrt::uninstall(static_cast<uint32_t>(g_index_key_up),
                                             reinterpret_cast<void*>(&detour_key_up));
  pl_cps_burst_stop();
  g_orig_touch = nullptr;
  g_orig_key = nullptr;
  g_orig_key_down = nullptr;
  g_orig_key_up = nullptr;
  g_touch_live.store(false);
  g_key_live.store(false);
  g_installed.store(0);
}

void on_frame(JNIEnv* env) {
  const int mode = g_burst_mode.load();
  if (mode == 0) return;
  const std::int64_t now = now_us();
  const std::uint32_t due = pl_cps_burst_due(now);
  for (std::uint32_t i = 0; i < due; ++i) {
    if (mode == 1) {
      inject_touch_tap(env);
    } else {
      inject_key_tap(env);
    }
  }
}

void set_viewport(int width, int height) {
  g_viewport_w.store(width);
  g_viewport_h.store(height);
}

double cps() {
  const int count = g_tap_count.load();
  if (count == 0) return 0.0;
  const std::int64_t now = now_us();
  int recent = 0;
  for (int i = 0; i < count; ++i) {
    if (now - g_taps[i].load() <= 1'000'000) ++recent;
  }
  return recent;
}

std::int64_t last_event_us() { return g_last_event.load(); }

std::int64_t last_tap_us() { return g_last_tap_published.load(); }
float last_tap_x() { return g_last_tap_x.load(); }
float last_tap_y() { return g_last_tap_y.load(); }

bool key_down(int keycode) {
  for (const auto& slot : g_keys) {
    if (slot.load() == keycode && keycode != 0) return true;
  }
  return false;
}

int held_keys() { return g_held.load(); }

bool live() { return g_touch_live.load() || g_key_live.load(); }

const char* status() {
  static thread_local char buf[128];
  std::snprintf(buf, sizeof(buf), "input: %d hooks (touch %s, key %s)", g_installed.load(),
                g_touch_live.load() ? "on" : "off", g_key_live.load() ? "on" : "off");
  return buf;
}

}  // namespace platinum::input
