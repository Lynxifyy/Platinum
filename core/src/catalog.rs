//! The module catalogue.
//!
//! Every entry here is a real switch the C++ shim implements. A module is either driven by a seam
//! the SweetLoader SDK publishes, by a game entry point this mod resolves and verifies (see
//! `targets.rs`), or by Platinum's own code (HUD, pacing math, shaders). Nothing is listed as a
//! module when it would be a switch with no implementation behind it; `docs/FEATURES.md` records
//! the requested features that are still blocked and the exact datum each one needs.

/// The kind of a configuration entry. Mirrors `pl::modmenu::ConfigType`.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Kind {
    Toggle,
    Int,
    Float,
    Choice,
    Keybind,
    Text,
}

impl Kind {
    /// The `pl::modmenu::ConfigType` ordinal the C++ shim expects.
    pub const fn code(self) -> i32 {
        match self {
            Kind::Toggle => 0,
            Kind::Int => 1,
            Kind::Float => 2,
            Kind::Choice => 3,
            Kind::Keybind => 5,
            Kind::Text => 6,
        }
    }
}

#[derive(Clone, Copy, Debug)]
pub struct Config {
    pub key: &'static str,
    pub name: &'static str,
    pub kind: Kind,
    pub default: &'static str,
    pub min: &'static str,
    pub max: &'static str,
    /// Allowed values for [`Kind::Choice`]; empty otherwise.
    pub options: &'static [&'static str],
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Category {
    Pacing,
    Visual,
    Hud,
    Pvp,
    System,
}

impl Category {
    pub const fn label(self) -> &'static str {
        match self {
            Category::Pacing => "FPS",
            Category::Visual => "Visual",
            Category::Hud => "HUD",
            Category::Pvp => "PvP",
            Category::System => "System",
        }
    }

    pub const fn code(self) -> i32 {
        match self {
            Category::Pacing => 0,
            Category::Visual => 1,
            Category::Hud => 2,
            Category::Pvp => 3,
            Category::System => 4,
        }
    }
}

#[derive(Clone, Copy, Debug)]
pub struct Module {
    pub id: &'static str,
    pub name: &'static str,
    pub category: Category,
    pub description: &'static str,
    pub default_on: bool,
    pub configs: &'static [Config],
}

const fn t(key: &'static str, name: &'static str, default: &'static str) -> Config {
    Config {
        key,
        name,
        kind: Kind::Toggle,
        default,
        min: "",
        max: "",
        options: &[],
    }
}

const fn i(key: &'static str, name: &'static str, default: &'static str, min: &'static str, max: &'static str) -> Config {
    Config {
        key,
        name,
        kind: Kind::Int,
        default,
        min,
        max,
        options: &[],
    }
}

const fn f(key: &'static str, name: &'static str, default: &'static str, min: &'static str, max: &'static str) -> Config {
    Config {
        key,
        name,
        kind: Kind::Float,
        default,
        min,
        max,
        options: &[],
    }
}

const fn c(key: &'static str, name: &'static str, default: &'static str, options: &'static [&'static str]) -> Config {
    Config {
        key,
        name,
        kind: Kind::Choice,
        default,
        min: "",
        max: "",
        options,
    }
}

const fn kb(key: &'static str, name: &'static str, default: &'static str) -> Config {
    Config {
        key,
        name,
        kind: Kind::Keybind,
        default,
        min: "",
        max: "",
        options: &[],
    }
}

const fn m(
    id: &'static str,
    name: &'static str,
    category: Category,
    description: &'static str,
    default_on: bool,
    configs: &'static [Config],
) -> Module {
    Module {
        id,
        name,
        category,
        description,
        default_on,
        configs,
    }
}

pub const MODULES: &[Module] = &[
    // ---------------------------------------------------------------- pacing
    m(
        "platinum.fps.uncap",
        "Uncap FPS",
        Category::Pacing,
        "Asks EGL for swap interval 0 on every present and tells Swappy to stop pacing to the \
         display period. Removes a software cap; it cannot draw frames the GPU cannot finish.",
        true,
        &[],
    ),
    m(
        "platinum.fps.cap",
        "FPS Cap",
        Category::Pacing,
        "Sets the frame period Swappy paces to. A cap below the display rate leaves the GPU \
         headroom, which lowers heat and raises the 1% low. 0 means no cap.",
        false,
        &[
            i("fps", "Target FPS", "120", "0", "480"),
            t("strict", "Strict (no catch-up)", "false"),
        ],
    ),
    m(
        "platinum.fps.adaptive",
        "Adaptive Cap",
        Category::Pacing,
        "Lowers the cap as the device heats up or the battery drains. Uses the thermal status the \
         game already reports to Java; it does not read a sensor itself.",
        true,
        &[
            i("thermal_reduce", "Reduce per thermal step (%)", "20", "0", "60"),
            i("battery_floor", "Battery floor (%)", "25", "5", "60"),
            i("min_fps", "Lowest FPS", "60", "30", "240"),
        ],
    ),
    m(
        "platinum.fps.swappy_extend",
        "Advertise Max Refresh",
        Category::Pacing,
        "Extends the refresh periods the engine reports to Swappy with the display's fastest mode, \
         so the pacer can consider a rate it was not told about.",
        false,
        &[],
    ),
    m(
        "platinum.fps.egl_interval",
        "Swap Interval",
        Category::Pacing,
        "Forces the EGL swap interval. 0 is uncapped, 1 is one present per vblank, 2 is half rate. \
         Ignored on drivers that do not expose eglSwapInterval.",
        false,
        &[c("interval", "Interval", "0", &["0", "1", "2"])],
    ),
    m(
        "platinum.fps.render_priority",
        "Render Thread Priority",
        Category::Pacing,
        "Raises the scheduling priority of the thread that presents frames, so a busy background \
         thread is less likely to preempt it. Needs no root; the kernel may clamp the value.",
        false,
        &[i("nice", "Nice value", "-10", "-20", "19")],
    ),
    m(
        "platinum.fps.big_cores",
        "Big Core Affinity",
        Category::Pacing,
        "Pins the present thread to the fastest CPU cluster reported by the kernel. Helps on \
         big.LITTLE parts; on a homogeneous SoC it is a no-op.",
        false,
        &[],
    ),
    m(
        "platinum.fps.motion_blur",
        "Motion Blur",
        Category::Pacing,
        "Blends the previous presented frame through the present-frame seam. It softens the image \
         by design and does not raise FPS.",
        false,
        &[
            f("strength", "Strength", "0.35", "0", "1"),
            f("budget", "Frame budget", "0.30", "0", "1"),
            t("weightBySpeed", "Weight by view speed", "true"),
        ],
    ),
    m(
        "platinum.fps.frame_smoothing",
        "Frame Smoothing",
        Category::Pacing,
        "Blends the previous frame into the current one. This is image smoothing, not frame \
         insertion and not extra FPS.",
        false,
        &[f("strength", "Strength", "0.50", "0", "1")],
    ),

    // ---------------------------------------------------------------- visual
    m(
        "platinum.visual.crosshair",
        "Crosshair",
        Category::Visual,
        "Screen-space crosshair drawn by Platinum. It is not the game's block-selection outline.",
        true,
        &[
            c("style", "Style", "Cross", &["Cross", "Dot", "Circle", "Cross + dot"]),
            f("size", "Size", "10", "2", "48"),
            f("gap", "Gap", "4", "0", "24"),
            f("thickness", "Thickness", "2", "1", "8"),
            f("rgbSpeed", "RGB speed", "1.0", "0", "4"),
            t("rgb", "RGB cycle", "true"),
            i("color", "Static colour (ARGB)", "-1", "-1", "16777215"),
        ],
    ),
    m(
        "platinum.visual.crosshair_outline",
        "Crosshair Outline",
        Category::Visual,
        "Dark outline behind the crosshair for contrast on bright terrain.",
        false,
        &[],
    ),
    m(
        "platinum.visual.lantern",
        "Traveler's Lantern",
        Category::Visual,
        "Screen-space belt lantern that sways with movement. A HUD cosmetic, not a dynamic light.",
        false,
        &[f("size", "Size", "26", "8", "64")],
    ),
    m(
        "platinum.visual.saturation",
        "Saturation",
        Category::Visual,
        "Colour grading applied to the world pass. 1.0 is unchanged. The HUD is drawn after the \
         pass, so it keeps its own colours.",
        false,
        &[f("amount", "Amount", "1.25", "0", "2.5")],
    ),
    m(
        "platinum.visual.contrast",
        "Contrast",
        Category::Visual,
        "World-pass contrast around mid grey.",
        false,
        &[f("amount", "Amount", "1.1", "0.4", "2.2")],
    ),
    m(
        "platinum.visual.brightness",
        "Brightness",
        Category::Visual,
        "World-pass brightness offset. Useful on dim panels; it cannot brighten a dark scene \
         beyond clipping.",
        false,
        &[f("amount", "Amount", "0.08", "-0.5", "0.5")],
    ),
    m(
        "platinum.visual.gamma",
        "Gamma",
        Category::Visual,
        "World-pass gamma curve. Below 1 lifts shadows, above 1 deepens them.",
        false,
        &[f("amount", "Amount", "0.9", "0.4", "2.5")],
    ),
    m(
        "platinum.visual.sharpen",
        "Sharpen",
        Category::Visual,
        "Unsharp mask on the world pass. Costs one extra texture fetch per pixel.",
        false,
        &[f("amount", "Amount", "0.6", "0", "2")],
    ),
    m(
        "platinum.visual.vignette",
        "Vignette",
        Category::Visual,
        "Darkens the screen edges of the world pass.",
        false,
        &[f("amount", "Amount", "0.35", "0", "1")],
    ),
    m(
        "platinum.visual.grain",
        "Film Grain",
        Category::Visual,
        "Animated noise over the world pass.",
        false,
        &[f("amount", "Amount", "0.08", "0", "0.5")],
    ),
    m(
        "platinum.visual.scanlines",
        "Scanlines",
        Category::Visual,
        "Horizontal scanline overlay on the world pass.",
        false,
        &[f("amount", "Amount", "0.15", "0", "0.8")],
    ),
    m(
        "platinum.visual.chroma",
        "Chromatic Aberration",
        Category::Visual,
        "Splits the colour channels slightly toward the screen edges.",
        false,
        &[f("amount", "Amount", "0.4", "0", "2")],
    ),
    m(
        "platinum.visual.grayscale",
        "Grayscale",
        Category::Visual,
        "Removes colour from the world pass.",
        false,
        &[f("amount", "Amount", "1.0", "0", "1")],
    ),
    m(
        "platinum.visual.night_vision",
        "Night Vision",
        Category::Visual,
        "Lifts shadows and tints the world green. A screen effect; it does not change light levels.",
        false,
        &[f("amount", "Amount", "0.7", "0", "1")],
    ),
    m(
        "platinum.visual.invert",
        "Invert Colours",
        Category::Visual,
        "Inverts the world pass.",
        false,
        &[],
    ),
    m(
        "platinum.visual.sepia",
        "Sepia",
        Category::Visual,
        "Warm sepia tone on the world pass.",
        false,
        &[f("amount", "Amount", "0.8", "0", "1")],
    ),
    m(
        "platinum.visual.hue",
        "Hue Shift",
        Category::Visual,
        "Rotates world hue by the given angle in degrees.",
        false,
        &[i("degrees", "Degrees", "0", "-180", "180")],
    ),
    m(
        "platinum.visual.posterize",
        "Posterize",
        Category::Visual,
        "Quantises the world pass to N colour levels.",
        false,
        &[i("levels", "Levels", "8", "2", "32")],
    ),
    m(
        "platinum.visual.colorblind_protan",
        "Colour Blind: Protan",
        Category::Visual,
        "Red-weak correction matrix on the world pass.",
        false,
        &[f("amount", "Amount", "0.6", "0", "1")],
    ),
    m(
        "platinum.visual.colorblind_deutan",
        "Colour Blind: Deutan",
        Category::Visual,
        "Green-weak correction matrix on the world pass.",
        false,
        &[f("amount", "Amount", "0.6", "0", "1")],
    ),
    m(
        "platinum.visual.colorblind_tritan",
        "Colour Blind: Tritan",
        Category::Visual,
        "Blue-weak correction matrix on the world pass.",
        false,
        &[f("amount", "Amount", "0.6", "0", "1")],
    ),
    m(
        "platinum.visual.letterbox",
        "Letterbox",
        Category::Visual,
        "Bars at the top and bottom of the screen. A style option, not a performance one.",
        false,
        &[f("amount", "Bar height", "0.06", "0", "0.2")],
    ),
    m(
        "platinum.visual.hit_flash",
        "Hit Flash",
        Category::Visual,
        "Red screen border when Platinum measures a frame above 2.5x the recent average. It reports \
         a hitch; it does not cause one.",
        true,
        &[f("threshold", "Threshold (x average)", "2.5", "1.5", "6")],
    ),

    // ------------------------------------------------------------------- HUD
    m(
        "platinum.hud.panel",
        "HUD Panel",
        Category::Hud,
        "Master switch for the Platinum HUD. Individual readouts below only draw while this is on.",
        true,
        &[
            f("scale", "HUD scale", "1.0", "0.6", "2.0"),
            f("opacity", "HUD opacity", "0.72", "0.2", "1.0"),
            i("x", "HUD X", "14", "0", "2000"),
            i("y", "HUD Y", "14", "0", "2000"),
            f("textSize", "Text size", "14", "10", "32"),
            t("background", "Background", "true"),
        ],
    ),
    m(
        "platinum.hud.fps",
        "FPS Counter",
        Category::Hud,
        "Average FPS measured on the present callback by this mod.",
        true,
        &[],
    ),
    m(
        "platinum.hud.frametime",
        "Frame Time",
        Category::Hud,
        "Average frame interval in milliseconds.",
        true,
        &[],
    ),
    m(
        "platinum.hud.low1",
        "1% Low",
        Category::Hud,
        "99th-percentile frame interval converted to FPS over the recent window.",
        true,
        &[],
    ),
    m(
        "platinum.hud.low01",
        "0.1% Low",
        Category::Hud,
        "Worst frame in the window converted to FPS.",
        false,
        &[],
    ),
    m(
        "platinum.hud.minmax",
        "Min / Max FPS",
        Category::Hud,
        "Worst and best interval in the window.",
        false,
        &[],
    ),
    m(
        "platinum.hud.avg",
        "Average FPS",
        Category::Hud,
        "Average over the window.",
        false,
        &[],
    ),
    m(
        "platinum.hud.graph",
        "Frame Graph",
        Category::Hud,
        "Rolling graph of the last 120 intervals: green at or below 16.7 ms, yellow at or below \
         33.3 ms, red above.",
        true,
        &[i("width", "Width", "150", "60", "480")],
    ),
    m(
        "platinum.hud.percentiles",
        "P50 / P95 / P99",
        Category::Hud,
        "Frame-time percentiles, recomputed every 30 frames.",
        false,
        &[],
    ),
    m(
        "platinum.hud.jitter",
        "Jitter",
        Category::Hud,
        "Standard deviation of the frame interval.",
        false,
        &[],
    ),
    m(
        "platinum.hud.hitches",
        "Hitch Counter",
        Category::Hud,
        "Frames above twice the median, per minute.",
        false,
        &[],
    ),
    m(
        "platinum.hud.session",
        "Session Time",
        Category::Hud,
        "Time since the first measured frame.",
        false,
        &[],
    ),
    m(
        "platinum.hud.frames",
        "Frame Count",
        Category::Hud,
        "Frames measured this session by Platinum.",
        false,
        &[],
    ),
    m(
        "platinum.hud.resolution",
        "Viewport",
        Category::Hud,
        "Render viewport reported by the render seam.",
        false,
        &[],
    ),
    m(
        "platinum.hud.gpu",
        "GPU Name",
        Category::Hud,
        "GL_RENDERER, read once with a current context. Reports unavailable on Vulkan-only paths.",
        false,
        &[],
    ),
    m(
        "platinum.hud.memory",
        "Memory",
        Category::Hud,
        "Process resident set from /proc/self/status.",
        false,
        &[],
    ),
    m(
        "platinum.hud.threads",
        "Thread Count",
        Category::Hud,
        "Process thread count from /proc/self/status.",
        false,
        &[],
    ),
    m(
        "platinum.hud.cpu",
        "CPU Info",
        Category::Hud,
        "CPU name and core count from /proc/cpuinfo.",
        false,
        &[],
    ),
    m(
        "platinum.hud.coords",
        "Coordinates",
        Category::Hud,
        "Local-player position from the launcher's player feed.",
        true,
        &[],
    ),
    m(
        "platinum.hud.rotation",
        "Rotation",
        Category::Hud,
        "Local-player yaw and pitch.",
        false,
        &[],
    ),
    m(
        "platinum.hud.speed",
        "Player Speed",
        Category::Hud,
        "Blocks per second derived from successive player positions.",
        false,
        &[],
    ),
    m(
        "platinum.hud.active",
        "Active Modules",
        Category::Hud,
        "Text summary of the effects currently on.",
        false,
        &[],
    ),
    m(
        "platinum.hud.profile",
        "Profile Name",
        Category::Hud,
        "The selected profile.",
        true,
        &[],
    ),
    m(
        "platinum.hud.egl",
        "EGL Status",
        Category::Hud,
        "The last eglSwapInterval value Platinum applied.",
        false,
        &[],
    ),
    m(
        "platinum.hud.vsync",
        "VSync Status",
        Category::Hud,
        "Whether uncapping has asked for interval 0.",
        false,
        &[],
    ),
    m(
        "platinum.hud.refresh",
        "Display Refresh",
        Category::Hud,
        "Refresh rate the window reports.",
        true,
        &[],
    ),
    m(
        "platinum.hud.pacing",
        "Pacing Target",
        Category::Hud,
        "The frame period Platinum currently asks Swappy for, in FPS.",
        true,
        &[],
    ),
    m(
        "platinum.hud.thermal",
        "Thermal Status",
        Category::Hud,
        "Thermal level the game reports to Java. Unavailable until the game reports one.",
        false,
        &[],
    ),
    m(
        "platinum.hud.battery",
        "Battery",
        Category::Hud,
        "Battery percentage and temperature as reported by Android.",
        false,
        &[],
    ),
    m(
        "platinum.hud.cpu_usage",
        "Process CPU",
        Category::Hud,
        "Process CPU time as a share of one core, sampled once a second.",
        false,
        &[],
    ),
    m(
        "platinum.hud.hooks",
        "Hook Health",
        Category::Hud,
        "How many engine entry points this build resolved and verified, and why any did not.",
        true,
        &[],
    ),

    // ------------------------------------------------------------------- PvP
    m(
        "platinum.pvp.cps",
        "CPS Counter",
        Category::Pvp,
        "Attack taps per second, counted from the input seam.",
        false,
        &[],
    ),
    m(
        "platinum.pvp.input_latency",
        "Input to Frame",
        Category::Pvp,
        "Time from the last input event to the next presented frame. Measured by this mod, not the \
         engine's full input latency.",
        false,
        &[],
    ),
    m(
        "platinum.pvp.tap_marker",
        "Tap Marker",
        Category::Pvp,
        "Fading marker at each touch-down.",
        false,
        &[
            f("size", "Size", "28", "8", "64"),
            f("duration", "Duration (s)", "0.35", "0.05", "1.5"),
        ],
    ),
    m(
        "platinum.pvp.keystrokes",
        "Keystrokes",
        Category::Pvp,
        "On-screen WASD / attack / jump state from the keyboard seam.",
        false,
        &[c("style", "Style", "Compact", &["Compact", "Wide"])],
    ),
    m(
        "platinum.pvp.cps_cap",
        "CPS Cap",
        Category::Pvp,
        "Drops attack inputs above the configured rate. Real rate limiting on the input seam; it \
         cannot make the server accept a hit it already rejected.",
        false,
        &[f("cap", "Max CPS", "12", "1", "30")],
    ),
    m(
        "platinum.pvp.cps_boost",
        "CPS Boost",
        Category::Pvp,
        "Repeats a held attack input at the configured rate. Experimental: it synthesises input \
         events, so start low and watch the server's own rate checks.",
        false,
        &[
            f("target", "Target CPS", "16", "1", "30"),
            f("jitter", "Human jitter", "0.25", "0", "1"),
        ],
    ),
    m(
        "platinum.pvp.hold_to_attack",
        "Hold to Attack",
        Category::Pvp,
        "While the bound attack key is held, sends attack presses at the configured rate instead of \
         one press per click. Works on the keyboard seam.",
        false,
        &[
            kb("key", "Attack key", "MOUSE_LEFT"),
            f("cps", "CPS", "10", "1", "30"),
        ],
    ),
    m(
        "platinum.pvp.sensitivity",
        "Sensitivity Multiplier",
        Category::Pvp,
        "Scales look deltas on the touch seam past the game's 100% ceiling. Rewrites single-pointer \
         move events; multi-touch is passed through untouched.",
        false,
        &[f("multiplier", "Multiplier", "1.25", "1", "3")],
    ),
    m(
        "platinum.pvp.deadzone",
        "Look Deadzone",
        Category::Pvp,
        "Ignores look movement smaller than the given pixel distance, so a resting thumb does not \
         drift the camera.",
        false,
        &[f("px", "Deadzone (px)", "4", "0", "40")],
    ),
    m(
        "platinum.pvp.tap_debounce",
        "Tap Debounce",
        Category::Pvp,
        "Drops a second touch-down that arrives within the given window of the first. Reduces \
         accidental double taps.",
        false,
        &[i("ms", "Window (ms)", "60", "0", "250")],
    ),

    // ---------------------------------------------------------------- system
    m(
        "platinum.sys.profile",
        "Profile",
        Category::System,
        "Applies a whole set of modules at once. Custom means the current values are left alone.",
        true,
        &[c(
            "name",
            "Profile",
            "Balanced",
            &[
                "Competitive",
                "Balanced",
                "Cinematic",
                "Battery Saver",
                "Potato",
                "PvP",
                "Streaming",
                "Custom",
            ],
        )],
    ),
    m(
        "platinum.sys.log",
        "Performance Log",
        Category::System,
        "Writes FPS, low and frame-time lines to Logcat under the Platinum tag.",
        false,
        &[i("interval", "Interval (s)", "5", "1", "60")],
    ),
    m(
        "platinum.sys.safe_mode",
        "Safe Mode",
        Category::System,
        "Turns every effect off and leaves a minimal FPS readout. A one-switch panic button.",
        false,
        &[],
    ),
    m(
        "platinum.sys.reset",
        "Reset to Defaults",
        Category::System,
        "Restores every module and setting to its default and rewrites the config file.",
        false,
        &[],
    ),
];

pub fn find(id: &str) -> Option<&'static Module> {
    MODULES.iter().find(|m| m.id == id)
}

/// The key a module's own on/off switch is stored under.
pub fn toggle_key(id: &str) -> String {
    id.to_string()
}

/// The key one of a module's config entries is stored under.
pub fn config_key(id: &str, key: &str) -> String {
    format!("{id}/{key}")
}

/// A module's default-on value, used to seed the store.
pub fn default_toggle(id: &str) -> Option<bool> {
    find(id).map(|m| m.default_on)
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::collections::BTreeSet;

    #[test]
    fn ids_are_unique_and_prefixed() {
        let mut seen = BTreeSet::new();
        for module in MODULES {
            assert!(
                seen.insert(module.id),
                "duplicate module id {}",
                module.id
            );
            assert!(
                module.id.starts_with("platinum."),
                "module {} is outside the platinum namespace",
                module.id
            );
            assert!(!module.name.is_empty());
            assert!(!module.description.is_empty());
        }
    }

    #[test]
    fn config_keys_are_unique_within_a_module() {
        for module in MODULES {
            let mut seen = BTreeSet::new();
            for config in module.configs {
                assert!(
                    seen.insert(config.key),
                    "module {} repeats config key {}",
                    module.id,
                    config.key
                );
                assert!(!config.key.contains('/'));
            }
        }
    }

    #[test]
    fn choices_contain_their_default() {
        for module in MODULES {
            for config in module.configs {
                if config.kind == Kind::Choice {
                    assert!(
                        config.options.contains(&config.default),
                        "{} / {} default {} is not an option",
                        module.id,
                        config.key,
                        config.default
                    );
                }
            }
        }
    }

    #[test]
    fn numeric_defaults_are_inside_their_range() {
        for module in MODULES {
            for config in module.configs {
                match config.kind {
                    Kind::Int => {
                        let value: i64 = config.default.parse().expect("integer default");
                        let min: i64 = config.min.parse().expect("integer min");
                        let max: i64 = config.max.parse().expect("integer max");
                        assert!(min <= value && value <= max, "{} / {}", module.id, config.key);
                    }
                    Kind::Float => {
                        let value: f64 = config.default.parse().expect("float default");
                        let min: f64 = config.min.parse().expect("float min");
                        let max: f64 = config.max.parse().expect("float max");
                        assert!(min <= value && value <= max, "{} / {}", module.id, config.key);
                    }
                    _ => {}
                }
            }
        }
    }

    #[test]
    fn config_type_codes_match_the_sdk_enum() {
        // pl::modmenu::ConfigType: Toggle, SliderInt, SliderFloat, Radio, Color, Keybind, Text, Button
        assert_eq!(Kind::Toggle.code(), 0);
        assert_eq!(Kind::Int.code(), 1);
        assert_eq!(Kind::Float.code(), 2);
        assert_eq!(Kind::Choice.code(), 3);
        assert_eq!(Kind::Keybind.code(), 5);
        assert_eq!(Kind::Text.code(), 6);
    }

    #[test]
    fn the_catalogue_is_large_enough_to_be_worth_the_menu() {
        assert!(MODULES.len() >= 70, "only {} modules", MODULES.len());
    }
}
