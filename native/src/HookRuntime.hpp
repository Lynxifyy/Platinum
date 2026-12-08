#pragma once

/**
 * @file HookRuntime.hpp
 * @brief Locating, verifying and installing the engine entry points Platinum uses.
 *
 * Every entry point comes from the generated table in `generated/PlatinumTargets.hpp`, which is
 * emitted from the 1.26.60.4 offsets archive. Resolution is deliberately two-stage:
 *
 *  1. Exported symbols are resolved by name. That survives a game update that keeps the name, and
 *     it is the only thing a mod can trust across builds.
 *  2. Entry points with no exported symbol (natives installed through `RegisterNatives`) are
 *     reachable only at `module base + rva`, so they are installed **only** when the loaded
 *     library fingerprints exactly as the archived build: three exported symbols must sit at their
 *     archived RVAs. A different build disables those targets with a reason instead of patching a
 *     guessed address.
 *
 * Nothing here writes memory until the target passed the checks, and every failure is recorded so
 * the Mod Menu's Hook Health readout can show which seam is missing and why.
 */

#include <cstdint>
#include <string>
#include <vector>

namespace platinum::hookrt {

struct TargetState {
  std::string id;
  std::string symbol;
  uintptr_t address = 0;
  bool resolved = false;
  bool installed = false;
  std::string reason;
};

/// Finds the game module and fingerprints it. Idempotent; safe to call from `enable`.
bool initialize();

/// True when the loaded library matches the archived build's fingerprint symbols.
bool exact_build();

uintptr_t module_base();
const std::string& module_path();

/// The address of an exported symbol inside the game module, or 0.
uintptr_t symbol_address(const char* name);

/// The table index of a target id, or -1 when the id is not in the table.
int index_of(const char* id);

/// Resolves target `index` from the generated table, recording why it failed.
uintptr_t resolve(uint32_t index, std::string* reason);

/// Resolves and hooks target `index`. On success `*original` receives the trampoline.
bool install(uint32_t index, void* detour, void** original, const char* label);

/// Removes a hook installed by `install`.
void uninstall(uint32_t index, void* detour);

const std::vector<TargetState>& targets();
int installed_count();
int resolved_count();

/// A one-line summary for the HUD, e.g. "9/12 hooks live, exact build".
std::string summary();

/// True when `address` is instruction-aligned inside an executable mapping of the game module.
bool is_executable_in_module(uintptr_t address);

}  // namespace platinum::hookrt
