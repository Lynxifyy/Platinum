//! Profiles: named sets of overrides applied on top of the catalogue defaults.

use crate::store::{Store, Value};

pub struct Profile {
    pub id: &'static str,
    pub name: &'static str,
    pub description: &'static str,
    /// `(key, value)` pairs. A key is either a module id (its switch) or `<id>/<config>`.
    pub overrides: &'static [(&'static str, Value)],
}

const fn on(id: &'static str) -> (&'static str, Value) {
    (id, Value::Bool(true))
}

const fn off(id: &'static str) -> (&'static str, Value) {
    (id, Value::Bool(false))
}

const fn num(key: &'static str, v: i64) -> (&'static str, Value) {
    (key, Value::Int(v))
}

const fn dec(key: &'static str, v: f64) -> (&'static str, Value) {
    (key, Value::Float(v))
}

pub const PROFILES: &[Profile] = &[
    Profile {
        id: "Competitive",
        name: "Competitive",
        description: "Lowest latency: uncapped pacing, no post effects, crosshair and input \
                      readouts only.",
        overrides: &[
            on("platinum.fps.uncap"),
            off("platinum.fps.cap"),
            off("platinum.fps.adaptive"),
            off("platinum.fps.motion_blur"),
            off("platinum.fps.frame_smoothing"),
            off("platinum.fps.render_priority"),
            off("platinum.fps.big_cores"),
            on("platinum.visual.crosshair"),
            on("platinum.visual.crosshair_outline"),
            off("platinum.visual.lantern"),
            off("platinum.visual.saturation"),
            off("platinum.visual.contrast"),
            off("platinum.visual.brightness"),
            off("platinum.visual.gamma"),
            off("platinum.visual.sharpen"),
            off("platinum.visual.vignette"),
            off("platinum.visual.grain"),
            off("platinum.visual.scanlines"),
            off("platinum.visual.chroma"),
            off("platinum.visual.grayscale"),
            off("platinum.visual.night_vision"),
            off("platinum.visual.invert"),
            off("platinum.visual.sepia"),
            off("platinum.visual.hue"),
            off("platinum.visual.posterize"),
            off("platinum.visual.colorblind_protan"),
            off("platinum.visual.colorblind_deutan"),
            off("platinum.visual.colorblind_tritan"),
            off("platinum.visual.letterbox"),
            on("platinum.visual.hit_flash"),
            on("platinum.hud.panel"),
            on("platinum.hud.fps"),
            on("platinum.hud.frametime"),
            on("platinum.hud.low1"),
            off("platinum.hud.graph"),
            on("platinum.hud.coords"),
            off("platinum.hud.gpu"),
            off("platinum.hud.memory"),
            on("platinum.hud.profile"),
            on("platinum.hud.hooks"),
            on("platinum.hud.refresh"),
            on("platinum.hud.pacing"),
            on("platinum.pvp.cps"),
            on("platinum.pvp.input_latency"),
            off("platinum.pvp.tap_marker"),
            off("platinum.pvp.keystrokes"),
            num("platinum.pvp.cps_cap/cap", 12),
            off("platinum.pvp.cps_cap"),
        ],
    },
    Profile {
        id: "Balanced",
        name: "Balanced",
        description: "Uncapped pacing with an adaptive cap, a compact HUD and no colour grading.",
        overrides: &[
            on("platinum.fps.uncap"),
            off("platinum.fps.cap"),
            on("platinum.fps.adaptive"),
            off("platinum.fps.motion_blur"),
            off("platinum.fps.frame_smoothing"),
            on("platinum.visual.crosshair"),
            off("platinum.visual.crosshair_outline"),
            on("platinum.hud.panel"),
            on("platinum.hud.fps"),
            on("platinum.hud.frametime"),
            on("platinum.hud.low1"),
            on("platinum.hud.graph"),
            on("platinum.hud.coords"),
            on("platinum.hud.profile"),
            on("platinum.hud.hooks"),
            on("platinum.hud.refresh"),
            on("platinum.hud.pacing"),
        ],
    },
    Profile {
        id: "Cinematic",
        name: "Cinematic",
        description: "Uncapped pacing, motion blur, frame smoothing and a graded image. No HUD.",
        overrides: &[
            on("platinum.fps.uncap"),
            off("platinum.fps.cap"),
            off("platinum.fps.adaptive"),
            on("platinum.fps.motion_blur"),
            on("platinum.fps.frame_smoothing"),
            dec("platinum.fps.motion_blur/strength", 0.45),
            on("platinum.visual.saturation"),
            dec("platinum.visual.saturation/amount", 1.15),
            on("platinum.visual.contrast"),
            dec("platinum.visual.contrast/amount", 1.08),
            on("platinum.visual.sharpen"),
            dec("platinum.visual.sharpen/amount", 0.45),
            on("platinum.visual.vignette"),
            dec("platinum.visual.vignette/amount", 0.25),
            on("platinum.visual.lantern"),
            off("platinum.visual.crosshair"),
            off("platinum.hud.panel"),
            off("platinum.pvp.cps"),
            off("platinum.pvp.input_latency"),
        ],
    },
    Profile {
        id: "Battery Saver",
        name: "Battery Saver",
        description: "Capped at 60, no effects, minimal HUD.",
        overrides: &[
            off("platinum.fps.uncap"),
            on("platinum.fps.cap"),
            num("platinum.fps.cap/fps", 60),
            on("platinum.fps.adaptive"),
            num("platinum.fps.adaptive/min_fps", 45),
            off("platinum.fps.motion_blur"),
            off("platinum.fps.frame_smoothing"),
            off("platinum.fps.render_priority"),
            off("platinum.fps.big_cores"),
            off("platinum.visual.crosshair"),
            off("platinum.visual.crosshair_outline"),
            off("platinum.visual.lantern"),
            off("platinum.visual.saturation"),
            off("platinum.visual.contrast"),
            off("platinum.visual.brightness"),
            off("platinum.visual.gamma"),
            off("platinum.visual.sharpen"),
            off("platinum.visual.vignette"),
            off("platinum.visual.grain"),
            off("platinum.visual.scanlines"),
            off("platinum.visual.chroma"),
            off("platinum.visual.grayscale"),
            off("platinum.visual.night_vision"),
            off("platinum.visual.invert"),
            off("platinum.visual.sepia"),
            off("platinum.visual.hue"),
            off("platinum.visual.posterize"),
            off("platinum.visual.colorblind_protan"),
            off("platinum.visual.colorblind_deutan"),
            off("platinum.visual.colorblind_tritan"),
            off("platinum.visual.letterbox"),
            off("platinum.visual.hit_flash"),
            on("platinum.hud.panel"),
            on("platinum.hud.fps"),
            off("platinum.hud.frametime"),
            off("platinum.hud.low1"),
            off("platinum.hud.graph"),
            off("platinum.hud.coords"),
            on("platinum.hud.profile"),
            on("platinum.hud.hooks"),
            off("platinum.hud.refresh"),
            off("platinum.hud.pacing"),
            off("platinum.pvp.cps"),
            off("platinum.pvp.input_latency"),
        ],
    },
    Profile {
        id: "Potato",
        name: "Potato",
        description: "Capped at 30 with every effect off. For a device that is thermally pinned.",
        overrides: &[
            off("platinum.fps.uncap"),
            on("platinum.fps.cap"),
            num("platinum.fps.cap/fps", 30),
            on("platinum.fps.cap/strict"),
            off("platinum.fps.adaptive"),
            off("platinum.fps.motion_blur"),
            off("platinum.fps.frame_smoothing"),
            off("platinum.fps.swappy_extend"),
            off("platinum.fps.egl_interval"),
            off("platinum.fps.render_priority"),
            off("platinum.fps.big_cores"),
            off("platinum.visual.crosshair"),
            off("platinum.visual.crosshair_outline"),
            off("platinum.visual.lantern"),
            off("platinum.visual.hit_flash"),
            off("platinum.hud.graph"),
            on("platinum.hud.panel"),
            on("platinum.hud.fps"),
            on("platinum.hud.hooks"),
        ],
    },
    Profile {
        id: "PvP",
        name: "PvP",
        description: "Uncapped pacing, crosshair, CPS and latency readouts, CPS cap at 12 and a \
                      light sensitivity lift.",
        overrides: &[
            on("platinum.fps.uncap"),
            off("platinum.fps.cap"),
            off("platinum.fps.adaptive"),
            off("platinum.fps.motion_blur"),
            off("platinum.fps.frame_smoothing"),
            on("platinum.fps.render_priority"),
            on("platinum.visual.crosshair"),
            on("platinum.visual.crosshair_outline"),
            dec("platinum.visual.crosshair/size", 9.0),
            on("platinum.visual.hit_flash"),
            on("platinum.hud.panel"),
            on("platinum.hud.fps"),
            on("platinum.hud.frametime"),
            on("platinum.hud.low1"),
            off("platinum.hud.graph"),
            off("platinum.hud.coords"),
            on("platinum.hud.profile"),
            on("platinum.hud.hooks"),
            on("platinum.hud.refresh"),
            on("platinum.hud.pacing"),
            on("platinum.pvp.cps"),
            on("platinum.pvp.input_latency"),
            on("platinum.pvp.keystrokes"),
            on("platinum.pvp.tap_marker"),
            on("platinum.pvp.cps_cap"),
            num("platinum.pvp.cps_cap/cap", 12),
            on("platinum.pvp.sensitivity"),
            dec("platinum.pvp.sensitivity/multiplier", 1.15),
            on("platinum.pvp.deadzone"),
            dec("platinum.pvp.deadzone/px", 3.0),
        ],
    },
    Profile {
        id: "Streaming",
        name: "Streaming",
        description: "A strict 60 cap for a stable encoder feed, with a light grade and no input \
                      assistance.",
        overrides: &[
            off("platinum.fps.uncap"),
            on("platinum.fps.cap"),
            num("platinum.fps.cap/fps", 60),
            on("platinum.fps.cap/strict"),
            off("platinum.fps.adaptive"),
            off("platinum.fps.motion_blur"),
            off("platinum.fps.frame_smoothing"),
            on("platinum.visual.saturation"),
            dec("platinum.visual.saturation/amount", 1.12),
            on("platinum.visual.sharpen"),
            dec("platinum.visual.sharpen/amount", 0.4),
            off("platinum.visual.vignette"),
            off("platinum.pvp.cps_cap"),
            off("platinum.pvp.cps_boost"),
            off("platinum.pvp.sensitivity"),
            off("platinum.pvp.deadzone"),
            on("platinum.hud.panel"),
            on("platinum.hud.fps"),
            off("platinum.hud.graph"),
            on("platinum.hud.profile"),
            on("platinum.hud.hooks"),
        ],
    },
    Profile {
        id: "Custom",
        name: "Custom",
        description: "Leaves the current settings alone.",
        overrides: &[],
    },
];

pub fn find(id: &str) -> Option<&'static Profile> {
    PROFILES.iter().find(|p| p.id.eq_ignore_ascii_case(id))
}

/// Applies a profile. Returns false when the id is unknown.
pub fn apply(store: &mut Store, id: &str) -> bool {
    let Some(profile) = find(id) else {
        return false;
    };
    if profile.id == "Custom" {
        return true;
    }
    for (key, value) in profile.overrides {
        store.insert(*key, value.clone());
    }
    true
}

/// Seeds a fresh store from the catalogue defaults.
pub fn seed_defaults(store: &mut Store) {
    for module in crate::catalog::MODULES {
        store.insert(module.id, Value::Bool(module.default_on));
        for config in module.configs {
            let key = crate::catalog::config_key(module.id, config.key);
            let value = match config.kind {
                crate::catalog::Kind::Toggle => Value::Bool(config.default == "true"),
                crate::catalog::Kind::Int => Value::Int(config.default.parse().unwrap_or(0)),
                crate::catalog::Kind::Float => Value::Float(config.default.parse().unwrap_or(0.0)),
                _ => Value::Text(config.default.to_string()),
            };
            store.insert(key, value);
        }
    }
    store.insert(
        "platinum.sys.profile/name",
        Value::Text("Balanced".to_string()),
    );
    store.mark_clean();
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn every_profile_override_names_a_real_key() {
        let mut store = Store::new();
        seed_defaults(&mut store);
        for profile in PROFILES {
            for (key, _) in profile.overrides {
                assert!(
                    store.get(key).is_some(),
                    "profile {} overrides unknown key {}",
                    profile.id,
                    key
                );
            }
        }
    }

    #[test]
    fn applying_a_profile_changes_the_store_and_is_idempotent() {
        let mut store = Store::new();
        seed_defaults(&mut store);
        assert!(apply(&mut store, "Battery Saver"));
        assert_eq!(store.i64("platinum.fps.cap/fps", 0), 60);
        assert!(!store.bool("platinum.fps.uncap", true));
        let before = store.to_json();
        assert!(apply(&mut store, "Battery Saver"));
        assert_eq!(before, store.to_json());
    }

    #[test]
    fn custom_leaves_values_untouched() {
        let mut store = Store::new();
        seed_defaults(&mut store);
        store.set_i64("platinum.fps.cap/fps", 90);
        let before = store.to_json();
        assert!(apply(&mut store, "Custom"));
        assert_eq!(before, store.to_json());
    }

    #[test]
    fn unknown_profile_is_rejected() {
        let mut store = Store::new();
        seed_defaults(&mut store);
        assert!(!apply(&mut store, "Nope"));
    }

    #[test]
    fn profiles_cover_the_documented_set() {
        let ids: Vec<&str> = PROFILES.iter().map(|p| p.id).collect();
        for expected in [
            "Competitive",
            "Balanced",
            "Cinematic",
            "Battery Saver",
            "Potato",
            "PvP",
            "Streaming",
            "Custom",
        ] {
            assert!(ids.contains(&expected), "missing profile {expected}");
        }
    }
}
