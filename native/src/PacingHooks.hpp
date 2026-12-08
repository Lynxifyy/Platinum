#pragma once

/**
 * @file PacingHooks.hpp
 * @brief The frame-pacing seam: Swappy's refresh period, the Choreographer tick and the device
 *        telemetry the adaptive cap reacts to.
 *
 * All of these are JNI entry points exported by `libminecraftpe.so`, so they are resolved by name
 * (see `HookRuntime`). The period Swappy is told to pace to is the one real frame-rate lever a
 * native mod has on Bedrock, and it is the mechanism behind Uncap, FPS Cap and Adaptive Cap.
 */

#include <cstdint>

namespace platinum::pacing {

/// Installs every pacing hook. Returns the number installed.
int install();

/// Removes the hooks.
void uninstall();

/// Called once per rendered frame from the render callback. Applies the EGL swap interval when it
/// changed and pushes a new Swappy period when the settings changed.
void on_frame();

/// The period Platinum currently asks for, in nanoseconds; 0 when pacing is left alone.
std::int64_t desired_period_ns();

/// The effective cap in FPS, 0 when uncapped or untouched.
int effective_cap();

/// The last display period the engine reported, in nanoseconds (0 before the first callback).
std::int64_t display_period_ns();

/// Display refresh rate derived from `display_period_ns`, 0 when unknown.
double display_hz();

/// Android thermal status as last reported to the game: 0 none .. 6 shutdown, -1 unknown.
int thermal_level();

/// Battery percentage as last reported, -1 unknown.
int battery_pct();

/// Whether Android is in power-save mode as last reported.
bool power_save();

/// Swappy/Choreographer frame ticks observed.
std::uint64_t ticks();

/// True when at least the refresh-period hook installed.
bool live();

/// A short status line for the diagnostics page.
const char* status();

}  // namespace platinum::pacing
