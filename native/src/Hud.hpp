#pragma once

/**
 * @file Hud.hpp
 * @brief The overlay: HUD readouts, crosshair, tap marker and the lantern.
 *
 * Everything is submitted through `pl::modmenu::submitDrawCommands`, so the launcher owns the
 * renderer, the font and the scaling. This file only decides what to draw.
 */

#include <cstdint>

namespace platinum::hud {

/// Records the enable time so the session readout has an origin.
void begin_session();

/// Submits the HUD panel (all enabled readouts).
void draw_panel();

/// Submits the screen-space crosshair.
void draw_crosshair();

/// Submits the fading tap marker for the most recent tap.
void draw_tap_marker();

/// Submits the belt lantern.
void draw_lantern();

/// Submits the hitch border when the newest frame ran far over the recent average.
void draw_hit_flash();

/// Submits an empty command list for every overlay this mod owns.
void clear_all();

}  // namespace platinum::hud
