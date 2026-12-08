#pragma once

/**
 * @file PlatinumCore.hpp
 * @brief The C ABI of `platinum_core` plus small C++ conveniences.
 *
 * The declarations mirror `core/src/ffi.rs` exactly. A mismatch here is a link error at worst and
 * a wrong number at best, so they are kept in one place and the Rust side is the authority.
 */

#include <cstdint>
#include <cstring>
#include <string>

extern "C" {
// lifecycle
int pl_core_init(const char* configPath);
int pl_core_loaded();
int pl_core_save();
int pl_core_dirty();
int pl_core_flush_if_dirty();
int pl_reset_defaults();
void pl_core_warm();

// catalogue
uint32_t pl_module_count();
int32_t pl_module_category(uint32_t index);
int32_t pl_module_default_on(uint32_t index);
uintptr_t pl_module_get(uint32_t index, int32_t field, char* buf, uintptr_t cap);
uint32_t pl_module_config_count(uint32_t index);
int32_t pl_config_kind(uint32_t index, uint32_t config);
uintptr_t pl_config_get(uint32_t index, uint32_t config, int32_t field, char* buf, uintptr_t cap);
uint32_t pl_config_option_count(uint32_t index, uint32_t config);
uintptr_t pl_config_option(uint32_t index, uint32_t config, uint32_t option, char* buf,
                           uintptr_t cap);

// store
int32_t pl_get_bool(const char* key, int32_t fallback);
int64_t pl_get_i64(const char* key, int64_t fallback);
double pl_get_f64(const char* key, double fallback);
uintptr_t pl_get_text(const char* key, char* buf, uintptr_t cap);
int32_t pl_set_bool(const char* key, int32_t value);
int32_t pl_set_i64(const char* key, int64_t value);
int32_t pl_set_f64(const char* key, double value);
int32_t pl_set_text(const char* key, const char* value);
int32_t pl_set_module_config(const char* module, const char* key, const char* value);

// profiles
uint32_t pl_profile_count();
uintptr_t pl_profile_get(uint32_t index, int32_t field, char* buf, uintptr_t cap);
int32_t pl_profile_apply(const char* id);

// pacing
struct PlPacingRequest {
  int32_t uncap;
  int32_t cap_fps;
  int32_t strict;
  int32_t adaptive;
  int32_t thermal_level;
  int32_t battery_pct;
  int32_t thermal_reduce_pct;
  int32_t battery_floor_pct;
  int32_t min_fps;
  float display_hz;
};

int64_t pl_pace_decision(const PlPacingRequest* request);
int32_t pl_effective_cap(const PlPacingRequest* request);

// input scheduling
void pl_cps_configure(float cap, float target, float jitter);
int32_t pl_cps_allow(int64_t nowUs);
void pl_cps_burst_start(int64_t nowUs);
void pl_cps_burst_stop();
int32_t pl_cps_burst_active();
uint32_t pl_cps_burst_due(int64_t nowUs);
float pl_cps_burst_target();

// frame statistics
void pl_stats_push(int64_t dtUs);
void pl_stats_reset();
double pl_stats_fps();
double pl_stats_frametime_ms();
int64_t pl_stats_last_us();
double pl_stats_low1();
double pl_stats_low01();
int64_t pl_stats_min_us();
int64_t pl_stats_max_us();
double pl_stats_jitter_ms();
int32_t pl_stats_hitches();
uint64_t pl_stats_frames();
uint32_t pl_stats_samples();
int64_t pl_stats_percentile(int32_t q);
uintptr_t pl_stats_recent(int64_t* buf, uintptr_t count);

// generated target table
uint32_t pl_target_count();
uintptr_t pl_target_get(uint32_t index, int32_t field, char* buf, uintptr_t cap);
uint64_t pl_target_rva(uint32_t index);
int32_t pl_target_registered(uint32_t index);
uint32_t pl_fingerprint_count();
uintptr_t pl_fingerprint_symbol(uint32_t index, char* buf, uintptr_t cap);
uint64_t pl_fingerprint_rva(uint32_t index);
uintptr_t pl_archived_version(char* buf, uintptr_t cap);
uintptr_t pl_archived_sha256(char* buf, uintptr_t cap);
uintptr_t pl_archived_build_id(char* buf, uintptr_t cap);
}

namespace pc {

/// Reads one of the Rust string accessors into a std::string.
inline std::string read_string(uintptr_t (*fn)(uint32_t, int32_t, char*, uintptr_t), uint32_t index,
                               int32_t field) {
  char small[256];
  const uintptr_t needed = fn(index, field, small, sizeof(small));
  if (needed == 0) return {};
  if (needed < sizeof(small)) return std::string(small, needed);
  std::string out(needed, '\0');
  fn(index, field, out.data(), out.size() + 1);
  return out;
}

inline std::string module_id(uint32_t index) { return read_string(pl_module_get, index, 0); }
inline std::string module_name(uint32_t index) { return read_string(pl_module_get, index, 1); }
inline std::string module_description(uint32_t index) {
  return read_string(pl_module_get, index, 2);
}

inline std::string config_field(uint32_t module, uint32_t config, int32_t field) {
  char small[256];
  const uintptr_t needed = pl_config_get(module, config, field, small, sizeof(small));
  if (needed == 0) return {};
  if (needed < sizeof(small)) return std::string(small, needed);
  std::string out(needed, '\0');
  pl_config_get(module, config, field, out.data(), out.size() + 1);
  return out;
}

inline std::string config_option(uint32_t module, uint32_t config, uint32_t option) {
  char small[96];
  const uintptr_t needed = pl_config_option(module, config, option, small, sizeof(small));
  if (needed == 0) return {};
  if (needed < sizeof(small)) return std::string(small, needed);
  std::string out(needed, '\0');
  pl_config_option(module, config, option, out.data(), out.size() + 1);
  return out;
}

inline std::string profile_field(uint32_t index, int32_t field) {
  char small[128];
  const uintptr_t needed = pl_profile_get(index, field, small, sizeof(small));
  if (needed == 0) return {};
  if (needed < sizeof(small)) return std::string(small, needed);
  std::string out(needed, '\0');
  pl_profile_get(index, field, out.data(), out.size() + 1);
  return out;
}

inline std::string target_field(uint32_t index, int32_t field) {
  char small[256];
  const uintptr_t needed = pl_target_get(index, field, small, sizeof(small));
  if (needed == 0) return {};
  if (needed < sizeof(small)) return std::string(small, needed);
  std::string out(needed, '\0');
  pl_target_get(index, field, out.data(), out.size() + 1);
  return out;
}

inline std::string fingerprint_symbol(uint32_t index) {
  char small[256];
  const uintptr_t needed = pl_fingerprint_symbol(index, small, sizeof(small));
  if (needed == 0) return {};
  if (needed < sizeof(small)) return std::string(small, needed);
  std::string out(needed, '\0');
  pl_fingerprint_symbol(index, out.data(), out.size() + 1);
  return out;
}

inline std::string archived_version() {
  char buf[64];
  const uintptr_t n = pl_archived_version(buf, sizeof(buf));
  return std::string(buf, n < sizeof(buf) ? n : 0);
}

inline std::string archived_sha256() {
  char buf[96];
  const uintptr_t n = pl_archived_sha256(buf, sizeof(buf));
  return std::string(buf, n < sizeof(buf) ? n : 0);
}

inline std::string archived_build_id() {
  char buf[96];
  const uintptr_t n = pl_archived_build_id(buf, sizeof(buf));
  return std::string(buf, n < sizeof(buf) ? n : 0);
}

/// Safe Mode forces every effect off while leaving the System and HUD pages alone, so one switch
/// is a complete panic button.
inline bool safe_mode_active() { return pl_get_bool("platinum.sys.safe_mode", 0) != 0; }

/// Reads a module's on/off switch, honouring Safe Mode.
inline bool module_on(const char* id) {
  if (safe_mode_active() && std::strncmp(id, "platinum.sys.", 13) != 0 &&
      std::strncmp(id, "platinum.hud.", 13) != 0) {
    return false;
  }
  return pl_get_bool(id, 0) != 0;
}

/// Reads one of a module's numeric settings.
inline double module_number(const char* id, const char* key, double fallback) {
  const std::string full = std::string(id) + "/" + key;
  return pl_get_f64(full.c_str(), fallback);
}

inline int64_t module_int(const char* id, const char* key, int64_t fallback) {
  const std::string full = std::string(id) + "/" + key;
  return pl_get_i64(full.c_str(), fallback);
}

inline bool module_flag(const char* id, const char* key, bool fallback) {
  const std::string full = std::string(id) + "/" + key;
  return pl_get_bool(full.c_str(), fallback ? 1 : 0) != 0;
}

inline std::string module_text(const char* id, const char* key) {
  const std::string full = std::string(id) + "/" + key;
  char buf[128];
  const uintptr_t n = pl_get_text(full.c_str(), buf, sizeof(buf));
  return std::string(buf, n < sizeof(buf) ? n : 0);
}

inline void set_module_config(const char* id, const char* key, const std::string& value) {
  pl_set_module_config(id, key, value.c_str());
}

}  // namespace pc
