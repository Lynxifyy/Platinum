#pragma once

/**
 * @file Modules.hpp
 * @brief Turns the Rust catalogue into Mod Menu entries.
 *
 * Four overlays are registered as their own modules because the launcher only draws the commands of
 * an enabled module. Everything else lives on one "Platinum" module whose V2 config schema is
 * generated from the catalogue, so the whole mod reads as one page with FPS / Visual / HUD / PvP /
 * System categories instead of a flat list of eighty switches.
 */

#include <cstdint>
#include <string>

namespace platinum::modules {

bool register_all();
void unregister_all();

/// Mirrors a profile (or a reset) onto the launcher's module switches.
void sync_overlay_modules();

/// Applies a named profile and records it.
bool apply_profile(const std::string& name);

/// The current profile name.
std::string current_profile();

/// Human-readable name for the catalogue entry, prefixed with its category.
std::string display_name(uint32_t index);

}  // namespace platinum::modules
