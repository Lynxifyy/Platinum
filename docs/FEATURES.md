# Feature status

Every feature that was asked for, what Platinum does about it, and — where it is not implemented —
the exact thing that is missing. A switch that does nothing would be worse than an honest "no".

Legend: **Done** means a module exists and is driven by a real seam. **Partial** means the part a
client can do is implemented and the rest is explained. **Blocked** means it needs data this mod
cannot obtain.

## Frame rate and performance

| Asked for | Status | What Platinum does |
| --- | --- | --- |
| Uncap FPS | Done | `platinum.fps.uncap` pins Swappy's refresh period to the fastest reported period and sets `eglSwapInterval(0)`. This removes a software cap; it cannot draw frames the GPU cannot finish. |
| FPS cap with a target | Done | `platinum.fps.cap` overrides the period Swappy is told (`1e9 / fps`), with a strict option. |
| Adaptive cap | Done | `platinum.fps.adaptive` lowers the cap per Android thermal step and at low battery, using the thermal, power-save and battery values the game already receives. |
| Advertise a higher refresh | Done | `platinum.fps.swappy_extend` adds the chosen rate to the period list Swappy is given. The panel must support it. |
| Swap interval control | Done | `platinum.fps.egl_interval` forces 0/1/2 on the current EGL display. |
| Render thread priority | Done | `platinum.fps.render_priority` calls `setpriority` on the render thread. The kernel may clamp it. |
| Big-core affinity | Done | `platinum.fps.big_cores` reads the kernel's cpufreq table and pins the render thread to the fastest cluster. |
| Frame smoothing | Done | `platinum.fps.frame_smoothing` blends the previous frame through the present-frame seam. Image smoothing, not frame insertion. |
| Motion blur | Done | `platinum.fps.motion_blur` with strength, budget and view-speed weighting, through the present-frame plan. |
| "Over 200 FPS boosting modules" | Not claimed | Bedrock exposes two independent frame-rate levers (the Swappy period and the swap interval) plus thread placement. Platinum ships the ten modules those levers actually support. Splitting one call into two hundred toggles would be padding, not performance. |

## Visual

All twenty-three visual modules are one fragment shader over the world pass: crosshair, crosshair
outline, lantern, saturation, contrast, brightness, gamma, sharpen, vignette, film grain, scanlines,
chromatic aberration, grayscale, night vision, invert, sepia, hue shift, posterize, three
colour-blind corrections, letterbox and hit flash. One pass, skipped entirely when every grade is
neutral.

## HUD

Thirty-one readouts in one panel: FPS, frame time, 1% and 0.1% lows, min/max, average, P50/P95/P99,
jitter, hitches, session, frame count, viewport, GPU, memory, threads, CPU name, process CPU,
coordinates, rotation, speed, active modules, profile, EGL, VSync, display refresh, pacing target,
thermal, battery, hook health, plus the frame-time graph.

The frame statistics are measured by Platinum on the render callback. They are Platinum's own
numbers, not the engine's.

## PvP and input

| Asked for | Status | What Platinum does |
| --- | --- | --- |
| Better hit registration | Partial | `platinum.pvp.deadzone` stops a resting thumb from drifting the camera, `platinum.pvp.tap_debounce` drops accidental double taps, and `platinum.pvp.cps_cap` keeps the attack rate inside a limit the server will accept. These reduce lost and rejected hits. Confirming a hit needs the server's answer, which a client mod cannot read. |
| Extreme low ping | Blocked | Ping is a server round trip. Nothing in the game process can shorten it. Platinum measures the part it controls: `platinum.pvp.input_latency` reports input-to-next-frame in milliseconds. |
| CPS counter | Done | `platinum.pvp.cps` counts taps in the last second. |
| Custom CPS | Done | `platinum.pvp.cps_boost` repeats a held attack at a target rate with human jitter; `platinum.pvp.cps_cap` limits the rate. Both work on the input seam and are visible to the server's own rate checks, so start low. |
| Hold-to-attack | Done | `platinum.pvp.hold_to_attack` binds one key; while it is held, attack presses are sent at the configured rate instead of one per click. |
| Over 100% sensitivity | Partial | `platinum.pvp.sensitivity` scales single-pointer look deltas by 1.0–3.0×, which is the 100–300% the game's own slider refuses. It rewrites touch moves; multi-touch (movement) is untouched. |
| More controller settings, dead zones, in the game's UI | Blocked | The game's settings screen is built from `Settings::TouchSettingsDetails` option components on the Java/UI side. Platinum cannot add rows there, and a native mod cannot change what the UI enumerates. Dead zone and sensitivity are offered in Platinum's own menu instead. |
| Keyboard-like 1 ms input | Blocked | Touch input arrives through Android's input pipeline. Platinum can remove the work it adds and measure the result; it cannot change how Android delivers the event. |

## Blocked features and the datum each one needs

| Feature | What is missing |
| --- | --- |
| Auto totem | The local player's inventory container layout and a way to move an item the server accepts. |
| Visual hitboxes (Java F3+B) | Bedrock's hitbox draw is a Java debug flag; the native side has no switch for it. Drawing them would need an entity walk plus a world-to-screen projection. |
| Better block placement, bridge faster | A placement entry point (the raycast result and the placement context). The resolved set has none. |
| 3×3 mining | Same: a block-break entry point plus the target block. |
| "EXTREME LOW PING" | A shorter network path, which is not in the game process. |
| In-game settings rows | The ability to add option components to the game's own settings registry, which is not a native seam. |

## Why the module count is what it is

The mod has **77 catalogue entries** (9 FPS, 23 visual, 31 HUD, 10 PvP, 4 system), five of which are
also registered as their own overlay modules so the launcher draws their commands, plus one
"Platinum" page that holds the full settings schema.

The number is the number of distinct things the seams support. Everything in the list is wired: a
toggle is either read on the frame path, read on the input path, or it drives a draw command. There
are no placeholder switches.
