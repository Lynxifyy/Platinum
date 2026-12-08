#pragma once

/**
 * @file InputHooks.hpp
 * @brief The input seam: touch, keyboard, CPS scheduling, sensitivity and deadzone.
 *
 * Two entry points are used:
 *
 *  * `onTouchEventNative` (a registered native, reachable only at `base + rva`) receives the
 *    `MotionEvent` before the engine does. It can consume an event, forward it, or forward a
 *    rewritten one.
 *  * `nativeKeyHandler` (exported, resolved by name) receives `(keycode, action)` from
 *    `MainActivity.dispatchKeyEvent`.
 *
 * Every assist is off by default. The rewriting path allocates a `MotionEvent` per move, so it only
 * runs when the user asked for it, and it falls back to pass-through the first time any JNI call
 * fails.
 */

#include <jni.h>

#include <cstdint>
#include <string>

namespace platinum::input {

int install();
void uninstall();

/// Maps a Mod Menu keybind value to an Android keycode, or -1.
int parse_keycode(const std::string& name);

/// The render seam reports the viewport so the attack zone can be normalised.
void set_viewport(int width, int height);

/// Called once per frame on the UI thread (from the Choreographer detour) with a valid JNIEnv, so a
/// held attack can be repeated without a timer thread.
void on_frame(JNIEnv* env);

/// Taps per second over the last second.
double cps();

/// Monotonic timestamp of the last touch/key event, in microseconds.
std::int64_t last_event_us();

/// The most recent tap Platinum published (x, y in screen pixels, time in microseconds).
std::int64_t last_tap_us();
float last_tap_x();
float last_tap_y();

/// Whether a key is currently held (for the keystrokes readout).
bool key_down(int keycode);

/// Number of keys currently held.
int held_keys();

/// True when at least one input hook installed.
bool live();

const char* status();

}  // namespace platinum::input
