//! Frame-pacing decisions.
//!
//! The engine paces frames with Swappy. Its refresh period is a value this mod can override, so a
//! cap, an uncap and a thermal-adaptive cap are all the same decision: what period should Swappy be
//! told to use. Everything here is pure arithmetic, so the rules are tested off-device and the
//! Android side only has to apply the result.

/// What the pacing hook should do this frame.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PacingAction {
    /// Do not touch the engine's period.
    Leave,
    /// Stop pacing to a display period (uncapped).
    NoCap,
    /// Pace to `1e9 / fps` nanoseconds.
    Period(u64),
}

#[derive(Clone, Copy, Debug)]
pub struct PacingRequest {
    /// The uncap module is on.
    pub uncap: bool,
    /// Configured cap in FPS; 0 means none.
    pub cap_fps: i32,
    /// Drop frames rather than catching up.
    pub strict: bool,
    /// The adaptive module is on.
    pub adaptive: bool,
    /// Android thermal status: 0 none, 1 light, 2 moderate, 3 severe, 4 critical, 5 emergency, 6 shutdown.
    pub thermal_level: i32,
    /// Battery percentage, 0 when unknown.
    pub battery_pct: i32,
    /// Percent to remove from the cap per thermal step.
    pub thermal_reduce_pct: i32,
    /// At or below this battery percentage the cap is reduced further.
    pub battery_floor_pct: i32,
    /// The adaptive module never goes below this.
    pub min_fps: i32,
    /// The display's current rate in Hz, 0 when unknown.
    pub display_hz: f32,
}

impl Default for PacingRequest {
    fn default() -> Self {
        Self {
            uncap: false,
            cap_fps: 0,
            strict: false,
            adaptive: false,
            thermal_level: 0,
            battery_pct: 0,
            thermal_reduce_pct: 20,
            battery_floor_pct: 25,
            min_fps: 60,
            display_hz: 0.0,
        }
    }
}

/// The cap after thermal and battery adaptation, in FPS. 0 means "no cap".
pub fn effective_cap(req: &PacingRequest) -> i32 {
    let mut cap = req.cap_fps.max(0);
    if req.adaptive {
        let step = req.thermal_reduce_pct.clamp(0, 60);
        // Light thermal pressure already costs one step: the point of the module is to react
        // before the device throttles hard.
        let steps = req.thermal_level.clamp(0, 4);
        if cap > 0 {
            for _ in 0..steps {
                cap = cap - (cap * step / 100).max(1);
            }
        }
        if req.battery_pct > 0 && req.battery_pct <= req.battery_floor_pct {
            cap = if cap > 0 {
                cap - (cap / 4).max(1)
            } else {
                // No explicit cap: impose the adaptive floor rather than letting the device
                // decide under thermal pressure.
                req.min_fps
            };
        }
        if cap > 0 {
            cap = cap.max(req.min_fps.clamp(1, 480));
        }
    }
    cap
}

/// The decision for this frame.
pub fn decide(req: &PacingRequest) -> PacingAction {
    let cap = effective_cap(req);
    if cap <= 0 {
        return if req.uncap {
            PacingAction::NoCap
        } else {
            PacingAction::Leave
        };
    }
    let display = if req.display_hz.is_finite() && req.display_hz > 1.0 {
        req.display_hz.round() as i32
    } else {
        0
    };
    // Asking for more than the panel can show only makes the pacer's own bookkeeping wrong, so a
    // cap above the display rate is clamped to it. An uncap is exempt: it removes the cap instead.
    let mut target = cap;
    if !req.uncap && display > 0 && target > display {
        target = display;
    }
    if target <= 0 {
        return PacingAction::Leave;
    }
    let period = (1_000_000_000.0 / target as f64).round() as u64;
    PacingAction::Period(period.max(1))
}

#[cfg(test)]
mod tests {
    use super::*;

    fn base() -> PacingRequest {
        PacingRequest {
            display_hz: 120.0,
            min_fps: 60,
            ..PacingRequest::default()
        }
    }

    #[test]
    fn leaving_pacing_alone_when_nothing_is_enabled() {
        assert_eq!(decide(&base()), PacingAction::Leave);
    }

    #[test]
    fn uncap_asks_for_no_period() {
        let req = PacingRequest {
            uncap: true,
            ..base()
        };
        assert_eq!(decide(&req), PacingAction::NoCap);
    }

    #[test]
    fn a_cap_produces_the_matching_period() {
        let req = PacingRequest {
            cap_fps: 90,
            ..base()
        };
        assert_eq!(decide(&req), PacingAction::Period(11_111_111));
    }

    #[test]
    fn a_cap_above_the_panel_is_clamped() {
        let req = PacingRequest {
            cap_fps: 240,
            display_hz: 120.0,
            ..base()
        };
        assert_eq!(decide(&req), PacingAction::Period(8_333_333));
    }

    #[test]
    fn an_uncap_does_not_clamp_a_cap() {
        let req = PacingRequest {
            uncap: true,
            cap_fps: 240,
            display_hz: 120.0,
            ..base()
        };
        assert_eq!(decide(&req), PacingAction::Period(4_166_667));
    }

    #[test]
    fn thermal_pressure_lowers_the_cap_step_by_step() {
        let req = PacingRequest {
            cap_fps: 120,
            adaptive: true,
            thermal_level: 2,
            thermal_reduce_pct: 20,
            ..base()
        };
        // 120 -> 96 -> 77 (integer division), never below the floor.
        assert_eq!(effective_cap(&req), 77);
    }

    #[test]
    fn the_floor_holds_under_severe_thermal_pressure() {
        let req = PacingRequest {
            cap_fps: 120,
            adaptive: true,
            thermal_level: 4,
            thermal_reduce_pct: 60,
            min_fps: 60,
            ..base()
        };
        assert_eq!(effective_cap(&req), 60);
    }

    #[test]
    fn low_battery_imposes_the_adaptive_floor_when_no_cap_is_set() {
        let req = PacingRequest {
            cap_fps: 0,
            adaptive: true,
            battery_pct: 10,
            battery_floor_pct: 25,
            min_fps: 45,
            uncap: true,
            ..base()
        };
        assert_eq!(effective_cap(&req), 45);
        assert_eq!(decide(&req), PacingAction::Period(22_222_222));
    }

    #[test]
    fn an_unknown_display_rate_does_not_clamp() {
        let req = PacingRequest {
            cap_fps: 144,
            display_hz: 0.0,
            ..base()
        };
        assert_eq!(decide(&req), PacingAction::Period(6_944_444));
    }

    #[test]
    fn a_nonsense_display_rate_is_ignored() {
        let req = PacingRequest {
            cap_fps: 144,
            display_hz: f32::NAN,
            ..base()
        };
        assert_eq!(decide(&req), PacingAction::Period(6_944_444));
    }

    #[test]
    fn the_period_never_rounds_to_zero() {
        let req = PacingRequest {
            cap_fps: 480,
            display_hz: 0.0,
            ..base()
        };
        match decide(&req) {
            PacingAction::Period(p) => assert!(p >= 1),
            other => panic!("unexpected {other:?}"),
        }
    }
}
