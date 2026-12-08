//! The C ABI the C++ shim links against.
//!
//! Every function is panic-guarded: this library is linked into the game process, and a Rust panic
//! that crossed the boundary would unwind through C++ frames. A guarded call returns its fallback
//! instead, so a logic bug degrades one readout rather than the session.
//!
//! String out-parameters are `(buffer, capacity)`. The return value is the number of bytes written
//! without the terminator; when the buffer is too small nothing is written and the required length
//! is returned, so a caller can resize and retry.

use std::ffi::{c_char, CStr};
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::path::PathBuf;
use std::sync::{Mutex, MutexGuard};

use crate::catalog::{self, Kind};
use crate::cps::{Burst, RateLimiter};
use crate::pacing::{self, PacingAction, PacingRequest};
use crate::profiles;
use crate::stats::FrameStats;
use crate::store::{Store, Value};
use crate::targets;

struct State {
    store: Store,
    path: PathBuf,
    stats: FrameStats,
    limiter: RateLimiter,
    burst: Burst,
    loaded: bool,
}

static STATE: Mutex<Option<State>> = Mutex::new(None);

fn state() -> MutexGuard<'static, Option<State>> {
    STATE.lock().unwrap_or_else(|e| e.into_inner())
}

fn with_state<R: Clone>(fallback: R, f: impl FnOnce(&mut State) -> R) -> R {
    catch_unwind(AssertUnwindSafe(|| {
        let mut guard = state();
        match guard.as_mut() {
            Some(state) => f(state),
            None => fallback.clone(),
        }
    }))
    .unwrap_or(fallback)
}

fn ensure_state() -> &'static Mutex<Option<State>> {
    let mut guard = state();
    if guard.is_none() {
        let mut store = Store::new();
        profiles::seed_defaults(&mut store);
        *guard = Some(State {
            store,
            path: PathBuf::new(),
            stats: FrameStats::new(),
            limiter: RateLimiter::new(12.0),
            burst: Burst::new(16.0, 0.25, 0x5EED_1234),
            loaded: false,
        });
    }
    &STATE
}

unsafe fn write_out(text: &str, buf: *mut c_char, cap: usize) -> usize {
    let bytes = text.as_bytes();
    if buf.is_null() || cap == 0 {
        return bytes.len();
    }
    if bytes.len() + 1 > cap {
        return bytes.len();
    }
    std::ptr::copy_nonoverlapping(bytes.as_ptr(), buf as *mut u8, bytes.len());
    *buf.add(bytes.len()) = 0;
    bytes.len()
}

unsafe fn read_str<'a>(ptr: *const c_char) -> Option<&'a str> {
    if ptr.is_null() {
        return None;
    }
    CStr::from_ptr(ptr).to_str().ok()
}

fn save_locked(state: &mut State) -> bool {
    if state.path.as_os_str().is_empty() {
        // Nothing to persist to (a host test or a launcher that passed no path): the in-memory
        // state is still authoritative, so this is a successful no-op rather than an error.
        state.store.mark_clean();
        return true;
    }
    if let Some(parent) = state.path.parent() {
        if !parent.as_os_str().is_empty() {
            let _ = std::fs::create_dir_all(parent);
        }
    }
    let text = state.store.to_json();
    let tmp = state.path.with_extension("json.tmp");
    if std::fs::write(&tmp, text).is_err() {
        return false;
    }
    if std::fs::rename(&tmp, &state.path).is_err() {
        let _ = std::fs::remove_file(&tmp);
        return false;
    }
    state.store.mark_clean();
    true
}

// ---------------------------------------------------------------------------- lifecycle

#[no_mangle]
pub extern "C" fn pl_core_init(path: *const c_char) -> i32 {
    let Some(path) = (unsafe { read_str(path) }) else {
        return -1;
    };
    let path = PathBuf::from(path);
    catch_unwind(AssertUnwindSafe(|| {
        let mut guard = state();
        if guard.is_none() {
            let mut store = Store::new();
            profiles::seed_defaults(&mut store);
            *guard = Some(State {
                store,
                path: path.clone(),
                stats: FrameStats::new(),
                limiter: RateLimiter::new(12.0),
                burst: Burst::new(16.0, 0.25, 0x5EED_1234),
                loaded: false,
            });
        }
        let state = guard.as_mut().unwrap();
        state.path = path;
        match std::fs::read_to_string(&state.path) {
            Ok(text) => {
                // A corrupt file must not lose the defaults: seed, then overlay whatever parsed.
                let mut store = Store::new();
                profiles::seed_defaults(&mut store);
                match store.load_json(&text) {
                    Ok(()) => {
                        state.store = store;
                        state.loaded = true;
                        1
                    }
                    Err(_) => {
                        state.store = store;
                        let _ = save_locked(state);
                        0
                    }
                }
            }
            Err(_) => {
                let _ = save_locked(state);
                0
            }
        }
    }))
    .unwrap_or(-1)
}

#[no_mangle]
pub extern "C" fn pl_core_loaded() -> i32 {
    with_state(0, |s| i32::from(s.loaded))
}

#[no_mangle]
pub extern "C" fn pl_core_save() -> i32 {
    with_state(0, |s| i32::from(save_locked(s)))
}

#[no_mangle]
pub extern "C" fn pl_core_dirty() -> i32 {
    with_state(0, |s| i32::from(s.store.is_dirty()))
}

#[no_mangle]
pub extern "C" fn pl_core_flush_if_dirty() -> i32 {
    with_state(0, |s| {
        if s.store.is_dirty() {
            i32::from(save_locked(s))
        } else {
            1
        }
    })
}

#[no_mangle]
pub extern "C" fn pl_reset_defaults() -> i32 {
    with_state(0, |s| {
        let mut store = Store::new();
        profiles::seed_defaults(&mut store);
        s.store = store;
        i32::from(save_locked(s))
    })
}

// ------------------------------------------------------------------------------ catalogue

#[no_mangle]
pub extern "C" fn pl_module_count() -> u32 {
    catalog::MODULES.len() as u32
}

#[no_mangle]
pub extern "C" fn pl_module_category(index: u32) -> i32 {
    catalog::MODULES
        .get(index as usize)
        .map(|m| m.category.code())
        .unwrap_or(-1)
}

#[no_mangle]
pub extern "C" fn pl_module_default_on(index: u32) -> i32 {
    catalog::MODULES
        .get(index as usize)
        .map(|m| i32::from(m.default_on))
        .unwrap_or(0)
}

/// `field`: 0 id, 1 name, 2 description.
#[no_mangle]
pub unsafe extern "C" fn pl_module_get(
    index: u32,
    field: i32,
    buf: *mut c_char,
    cap: usize,
) -> usize {
    let Some(module) = catalog::MODULES.get(index as usize) else {
        return 0;
    };
    let text = match field {
        0 => module.id,
        1 => module.name,
        2 => module.description,
        _ => "",
    };
    write_out(text, buf, cap)
}

#[no_mangle]
pub extern "C" fn pl_module_config_count(index: u32) -> u32 {
    catalog::MODULES
        .get(index as usize)
        .map(|m| m.configs.len() as u32)
        .unwrap_or(0)
}

#[no_mangle]
pub extern "C" fn pl_config_kind(index: u32, config: u32) -> i32 {
    catalog::MODULES
        .get(index as usize)
        .and_then(|m| m.configs.get(config as usize))
        .map(|c| c.kind.code())
        .unwrap_or(-1)
}

/// `field`: 0 key, 1 name, 2 default, 3 min, 4 max.
#[no_mangle]
pub unsafe extern "C" fn pl_config_get(
    index: u32,
    config: u32,
    field: i32,
    buf: *mut c_char,
    cap: usize,
) -> usize {
    let Some(entry) = catalog::MODULES
        .get(index as usize)
        .and_then(|m| m.configs.get(config as usize))
    else {
        return 0;
    };
    let text = match field {
        0 => entry.key,
        1 => entry.name,
        2 => entry.default,
        3 => entry.min,
        4 => entry.max,
        _ => "",
    };
    write_out(text, buf, cap)
}

#[no_mangle]
pub extern "C" fn pl_config_option_count(index: u32, config: u32) -> u32 {
    catalog::MODULES
        .get(index as usize)
        .and_then(|m| m.configs.get(config as usize))
        .map(|c| c.options.len() as u32)
        .unwrap_or(0)
}

#[no_mangle]
pub unsafe extern "C" fn pl_config_option(
    index: u32,
    config: u32,
    option: u32,
    buf: *mut c_char,
    cap: usize,
) -> usize {
    let Some(text) = catalog::MODULES
        .get(index as usize)
        .and_then(|m| m.configs.get(config as usize))
        .and_then(|c| c.options.get(option as usize))
    else {
        return 0;
    };
    write_out(text, buf, cap)
}

// ---------------------------------------------------------------------------------- store

#[no_mangle]
pub extern "C" fn pl_get_bool(key: *const c_char, fallback: i32) -> i32 {
    let Some(key) = (unsafe { read_str(key) }) else {
        return fallback;
    };
    with_state(fallback, |s| i32::from(s.store.bool(key, fallback != 0)))
}

#[no_mangle]
pub extern "C" fn pl_get_i64(key: *const c_char, fallback: i64) -> i64 {
    let Some(key) = (unsafe { read_str(key) }) else {
        return fallback;
    };
    with_state(fallback, |s| s.store.i64(key, fallback))
}

#[no_mangle]
pub extern "C" fn pl_get_f64(key: *const c_char, fallback: f64) -> f64 {
    let Some(key) = (unsafe { read_str(key) }) else {
        return fallback;
    };
    with_state(fallback, |s| s.store.f64(key, fallback))
}

#[no_mangle]
pub unsafe extern "C" fn pl_get_text(key: *const c_char, buf: *mut c_char, cap: usize) -> usize {
    let Some(key) = read_str(key) else {
        return 0;
    };
    let text = with_state(String::new(), |s| s.store.text(key, ""));
    write_out(&text, buf, cap)
}

#[no_mangle]
pub extern "C" fn pl_set_bool(key: *const c_char, value: i32) -> i32 {
    let Some(key) = (unsafe { read_str(key) }) else {
        return 0;
    };
    with_state(0, |s| i32::from(s.store.set_bool(key, value != 0)))
}

#[no_mangle]
pub extern "C" fn pl_set_i64(key: *const c_char, value: i64) -> i32 {
    let Some(key) = (unsafe { read_str(key) }) else {
        return 0;
    };
    with_state(0, |s| i32::from(s.store.set_i64(key, value)))
}

#[no_mangle]
pub extern "C" fn pl_set_f64(key: *const c_char, value: f64) -> i32 {
    let Some(key) = (unsafe { read_str(key) }) else {
        return 0;
    };
    with_state(0, |s| i32::from(s.store.set_f64(key, value)))
}

#[no_mangle]
pub extern "C" fn pl_set_text(key: *const c_char, value: *const c_char) -> i32 {
    let (Some(key), Some(value)) = (unsafe { read_str(key) }, unsafe { read_str(value) }) else {
        return 0;
    };
    with_state(0, |s| {
        let changed = s.store.set_raw(key, value, Value::Text(String::new()));
        i32::from(changed)
    })
}

/// Writes a menu value for `<module id>/<config key>` using the type the catalogue declares.
#[no_mangle]
pub extern "C" fn pl_set_module_config(
    module: *const c_char,
    key: *const c_char,
    value: *const c_char,
) -> i32 {
    let (Some(module), Some(key), Some(value)) = (
        unsafe { read_str(module) },
        unsafe { read_str(key) },
        unsafe { read_str(value) },
    ) else {
        return 0;
    };
    let Some(entry) = catalog::find(module).and_then(|m| m.configs.iter().find(|c| c.key == key))
    else {
        return 0;
    };
    let full = catalog::config_key(module, key);
    with_state(0, |s| {
        let fallback = match entry.kind {
            Kind::Toggle => Value::Bool(false),
            Kind::Int => Value::Int(0),
            Kind::Float => Value::Float(0.0),
            _ => Value::Text(String::new()),
        };
        i32::from(s.store.set_raw(&full, value, fallback))
    })
}

// ------------------------------------------------------------------------------- profiles

#[no_mangle]
pub extern "C" fn pl_profile_count() -> u32 {
    profiles::PROFILES.len() as u32
}

/// `field`: 0 id, 1 name, 2 description.
#[no_mangle]
pub unsafe extern "C" fn pl_profile_get(
    index: u32,
    field: i32,
    buf: *mut c_char,
    cap: usize,
) -> usize {
    let Some(profile) = profiles::PROFILES.get(index as usize) else {
        return 0;
    };
    let text = match field {
        0 => profile.id,
        1 => profile.name,
        2 => profile.description,
        _ => "",
    };
    write_out(text, buf, cap)
}

#[no_mangle]
pub extern "C" fn pl_profile_apply(id: *const c_char) -> i32 {
    let Some(id) = (unsafe { read_str(id) }) else {
        return 0;
    };
    with_state(0, |s| i32::from(profiles::apply(&mut s.store, id)))
}

// --------------------------------------------------------------------------------- pacing

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct PlPacingRequest {
    pub uncap: i32,
    pub cap_fps: i32,
    pub strict: i32,
    pub adaptive: i32,
    pub thermal_level: i32,
    pub battery_pct: i32,
    pub thermal_reduce_pct: i32,
    pub battery_floor_pct: i32,
    pub min_fps: i32,
    pub display_hz: f32,
}

impl PlPacingRequest {
    fn to_request(self) -> PacingRequest {
        PacingRequest {
            uncap: self.uncap != 0,
            cap_fps: self.cap_fps,
            strict: self.strict != 0,
            adaptive: self.adaptive != 0,
            thermal_level: self.thermal_level,
            battery_pct: self.battery_pct,
            thermal_reduce_pct: self.thermal_reduce_pct,
            battery_floor_pct: self.battery_floor_pct,
            min_fps: self.min_fps,
            display_hz: self.display_hz,
        }
    }
}

/// Returns -1 to leave pacing alone, -2 to uncap, otherwise the period in nanoseconds.
#[no_mangle]
pub extern "C" fn pl_pace_decision(req: *const PlPacingRequest) -> i64 {
    if req.is_null() {
        return -1;
    }
    let request = unsafe { *req }.to_request();
    match pacing::decide(&request) {
        PacingAction::Leave => -1,
        PacingAction::NoCap => -2,
        PacingAction::Period(p) => p.min(i64::MAX as u64) as i64,
    }
}

#[no_mangle]
pub extern "C" fn pl_effective_cap(req: *const PlPacingRequest) -> i32 {
    if req.is_null() {
        return 0;
    }
    pacing::effective_cap(&unsafe { *req }.to_request())
}

// ------------------------------------------------------------------------------------ cps

#[no_mangle]
pub extern "C" fn pl_cps_configure(cap: f32, target: f32, jitter: f32) {
    with_state((), |s| {
        s.limiter.set_cap(cap);
        s.burst.set_target(target);
        s.burst.set_jitter(jitter);
    });
}

#[no_mangle]
pub extern "C" fn pl_cps_allow(now_us: i64) -> i32 {
    with_state(1, |s| i32::from(s.limiter.allow(now_us)))
}

#[no_mangle]
pub extern "C" fn pl_cps_burst_start(now_us: i64) {
    with_state((), |s| s.burst.start(now_us));
}

#[no_mangle]
pub extern "C" fn pl_cps_burst_stop() {
    with_state((), |s| s.burst.stop());
}

#[no_mangle]
pub extern "C" fn pl_cps_burst_active() -> i32 {
    with_state(0, |s| i32::from(s.burst.is_active()))
}

#[no_mangle]
pub extern "C" fn pl_cps_burst_due(now_us: i64) -> u32 {
    with_state(0, |s| s.burst.due(now_us))
}

#[no_mangle]
pub extern "C" fn pl_cps_burst_target() -> f32 {
    with_state(0.0, |s| s.burst.target())
}

// ---------------------------------------------------------------------------------- stats

#[no_mangle]
pub extern "C" fn pl_stats_push(dt_us: i64) {
    with_state((), |s| s.stats.push(dt_us));
}

#[no_mangle]
pub extern "C" fn pl_stats_reset() {
    with_state((), |s| s.stats.reset());
}

#[no_mangle]
pub extern "C" fn pl_stats_fps() -> f64 {
    with_state(0.0, |s| s.stats.fps())
}

#[no_mangle]
pub extern "C" fn pl_stats_last_us() -> i64 {
    with_state(0, |s| s.stats.last_us())
}

#[no_mangle]
pub extern "C" fn pl_stats_frametime_ms() -> f64 {
    with_state(0.0, |s| s.stats.average_us() / 1000.0)
}

#[no_mangle]
pub extern "C" fn pl_stats_low1() -> f64 {
    with_state(0.0, |s| s.stats.low1_fps())
}

#[no_mangle]
pub extern "C" fn pl_stats_low01() -> f64 {
    with_state(0.0, |s| s.stats.low01_fps())
}

#[no_mangle]
pub extern "C" fn pl_stats_min_us() -> i64 {
    with_state(0, |s| s.stats.min_us())
}

#[no_mangle]
pub extern "C" fn pl_stats_max_us() -> i64 {
    with_state(0, |s| s.stats.max_us())
}

#[no_mangle]
pub extern "C" fn pl_stats_jitter_ms() -> f64 {
    with_state(0.0, |s| s.stats.jitter_us() / 1000.0)
}

#[no_mangle]
pub extern "C" fn pl_stats_hitches() -> i32 {
    with_state(0, |s| s.stats.hitches_per_minute())
}

#[no_mangle]
pub extern "C" fn pl_stats_frames() -> u64 {
    with_state(0, |s| s.stats.total_frames())
}

#[no_mangle]
pub extern "C" fn pl_stats_samples() -> u32 {
    with_state(0, |s| s.stats.samples() as u32)
}

#[no_mangle]
pub extern "C" fn pl_stats_percentile(q: i32) -> i64 {
    with_state(0, |s| {
        let (p50, p95, p99) = s.stats.percentiles();
        match q {
            50 => p50,
            95 => p95,
            _ => p99,
        }
    })
}

#[no_mangle]
pub unsafe extern "C" fn pl_stats_recent(buf: *mut i64, count: usize) -> usize {
    if buf.is_null() {
        return 0;
    }
    with_state(0, |s| {
        let slice = std::slice::from_raw_parts_mut(buf, count);
        s.stats.recent(count, slice)
    })
}

// -------------------------------------------------------------------------------- targets

#[no_mangle]
pub extern "C" fn pl_target_count() -> u32 {
    targets::TARGETS.len() as u32
}

/// `field`: 0 id, 1 symbol, 2 note.
#[no_mangle]
pub unsafe extern "C" fn pl_target_get(
    index: u32,
    field: i32,
    buf: *mut c_char,
    cap: usize,
) -> usize {
    let Some(target) = targets::TARGETS.get(index as usize) else {
        return 0;
    };
    let text = match field {
        0 => target.id,
        1 => target.symbol,
        2 => target.note,
        _ => "",
    };
    write_out(text, buf, cap)
}

#[no_mangle]
pub extern "C" fn pl_target_rva(index: u32) -> u64 {
    targets::TARGETS
        .get(index as usize)
        .map(|t| t.rva)
        .unwrap_or(0)
}

#[no_mangle]
pub extern "C" fn pl_target_registered(index: u32) -> i32 {
    targets::TARGETS
        .get(index as usize)
        .map(|t| i32::from(t.registered))
        .unwrap_or(0)
}

#[no_mangle]
pub extern "C" fn pl_fingerprint_count() -> u32 {
    targets::FINGERPRINTS.len() as u32
}

#[no_mangle]
pub unsafe extern "C" fn pl_fingerprint_symbol(index: u32, buf: *mut c_char, cap: usize) -> usize {
    match targets::FINGERPRINTS.get(index as usize) {
        Some(f) => write_out(f.symbol, buf, cap),
        None => 0,
    }
}

#[no_mangle]
pub extern "C" fn pl_fingerprint_rva(index: u32) -> u64 {
    targets::FINGERPRINTS
        .get(index as usize)
        .map(|f| f.rva)
        .unwrap_or(0)
}

#[no_mangle]
pub unsafe extern "C" fn pl_archived_version(buf: *mut c_char, cap: usize) -> usize {
    write_out(targets::ARCHIVED_VERSION, buf, cap)
}

#[no_mangle]
pub unsafe extern "C" fn pl_archived_sha256(buf: *mut c_char, cap: usize) -> usize {
    write_out(targets::ARCHIVED_LIBRARY_SHA256, buf, cap)
}

#[no_mangle]
pub extern "C" fn pl_archived_build_id(buf: *mut c_char, cap: usize) -> usize {
    unsafe { write_out(targets::ARCHIVED_BUILD_ID, buf, cap) }
}

/// Kept so the linker cannot drop the state initialiser in a build that only reads the catalogue.
#[no_mangle]
pub extern "C" fn pl_core_warm() {
    let _ = ensure_state();
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::ffi::CString;

    fn c(text: &str) -> CString {
        CString::new(text).unwrap()
    }

    #[test]
    fn a_fresh_store_reports_catalogue_defaults() {
        pl_core_warm();
        assert_eq!(pl_get_bool(c("platinum.fps.uncap").as_ptr(), 0), 1);
        assert_eq!(pl_get_i64(c("platinum.fps.cap/fps").as_ptr(), 0), 120);
        assert_eq!(pl_get_bool(c("platinum.fps.cap").as_ptr(), 1), 0);
    }

    #[test]
    fn setting_a_module_config_uses_its_declared_type() {
        pl_core_warm();
        let module = c("platinum.pvp.cps_cap");
        let key = c("cap");
        assert_eq!(pl_set_module_config(module.as_ptr(), key.as_ptr(), c("20").as_ptr()), 1);
        assert!((pl_get_f64(c("platinum.pvp.cps_cap/cap").as_ptr(), 0.0) - 20.0).abs() < 1e-9);
    }

    #[test]
    fn an_unknown_module_config_is_ignored() {
        pl_core_warm();
        assert_eq!(
            pl_set_module_config(c("nope").as_ptr(), c("x").as_ptr(), c("1").as_ptr()),
            0
        );
    }

    #[test]
    fn catalogue_accessors_agree_on_length() {
        let count = pl_module_count();
        assert!(count >= 70);
        for index in 0..count {
            let mut buf = [0 as c_char; 512];
            let len = unsafe { pl_module_get(index, 0, buf.as_mut_ptr(), buf.len()) };
            assert!(len > 0);
            assert!(pl_module_category(index) >= 0);
        }
    }

    #[test]
    fn text_round_trips_through_the_buffer() {
        pl_core_warm();
        let mut buf = [0 as c_char; 64];
        let len = unsafe { pl_get_text(c("platinum.sys.profile/name").as_ptr(), buf.as_mut_ptr(), buf.len()) };
        assert!(len > 0);
        let text = unsafe { CStr::from_ptr(buf.as_ptr()) }.to_str().unwrap();
        assert_eq!(text, "Balanced");
    }

    #[test]
    fn a_short_buffer_reports_the_needed_length_and_writes_nothing() {
        let mut buf = [0x7f as c_char; 4];
        let len = unsafe { pl_archived_sha256(buf.as_mut_ptr(), buf.len()) };
        assert_eq!(len, 64);
        assert_eq!(buf[0], 0x7f);
    }

    #[test]
    fn pacing_decision_maps_onto_the_abi() {
        let req = PlPacingRequest {
            cap_fps: 60,
            display_hz: 120.0,
            min_fps: 60,
            ..Default::default()
        };
        assert_eq!(pl_pace_decision(&req), 16_666_667);
        let uncap = PlPacingRequest {
            uncap: 1,
            ..Default::default()
        };
        assert_eq!(pl_pace_decision(&uncap), -2);
    }

    #[test]
    fn profile_apply_moves_the_store() {
        pl_core_warm();
        assert_eq!(pl_profile_apply(c("Battery Saver").as_ptr()), 1);
        assert_eq!(pl_get_i64(c("platinum.fps.cap/fps").as_ptr(), 0), 60);
        assert_eq!(pl_reset_defaults(), 1);
        assert_eq!(pl_get_i64(c("platinum.fps.cap/fps").as_ptr(), 0), 120);
    }
}
