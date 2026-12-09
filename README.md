# Platinum

A native performance, input and overlay mod for **Minecraft Bedrock 1.26.60.4** on **CaramelClient**.

Platinum is a `preload-native` mod: it is a `libplatinum.so` that the launcher loads into the game
process before the engine starts. It talks to the launcher through the public **SweetLoader** SDK
(`pl::modmenu`, `pl::render`, `pl::input`) and to the engine through entry points resolved from the
**1.26.60.4 offsets archive**.

| | |
| --- | --- |
| Game | Bedrock 1.26.60.4 |
| ABI | `arm64-v8a` |
| Loader | CaramelClient (SweetLoader `preload-native`) |
| Language | Rust core + C++ platform shim |
| Modules | 76, in five categories |

## What it actually does

Platinum is built on four real seams, and every module is driven by one of them.

**Frame pacing.** The engine paces frames with Swappy, and Swappy is told the display's refresh
period through `SwappyDisplayManager.nOnRefreshPeriodChanged`. That value is a frame-rate lever:
overriding it is the cap, and pinning it to the fastest period plus a zero EGL swap interval is the
uncap. Platinum also extends the period list Swappy is told about, which advertises a higher rate.

**Device telemetry.** The game already receives the Android thermal status, power-save flag and
battery status. Platinum reads them from the same entry points, so the adaptive cap reacts to the
same numbers the engine sees.

**Input.** `onTouchEventNative` receives every `MotionEvent` before the engine does, so an event can
be forwarded, consumed or rewritten. `nativeKeyHandler` receives `(keycode, action)` from the main
activity. On those two, the CPS cap, the CPS boost, hold-to-attack, the look deadzone and the
sensitivity multiplier are real.

**The world pass.** The render callback fires with the GL context current, after the game has drawn
the player pass. Platinum copies the frame and draws one full-screen triangle over it with a shader
that applies every enabled colour grade in a single pass.

Everything else is honest arithmetic and drawing: the frame statistics are measured by Platinum on
the present callback, and the HUD, crosshair, tap marker and lantern are draw commands submitted to
the launcher's overlay renderer.

## What it does not do

These are not implemented, and they are not toggles with nothing behind them:

- **No UI injection.** Platinum cannot add rows to the game's own settings screen. The Mod Menu is
  the launcher's, and that is where every switch lives.
- **No "auto totem".** That needs the local player's inventory container and a server-accepted
  item move. Platinum has neither a container layout nor a server round trip.
- **No block-placement assist.** There is no placement entry point in the resolved set, and the
  feature needs the raycast result plus the placement context.
- **No visual hitboxes.** Bedrock's hitbox draw is a Java-side debug option; there is no native
  seam that turns it on, and drawing every entity box needs an entity walk plus a projection.
- **No "extreme low ping".** Ping is a server round trip. A client mod can lower its own input and
  frame latency; it cannot lower the network's.
- **No 1 ms keyboard-like input.** Touch input arrives through Android's input pipeline. Platinum
  can remove the work it adds and measure the result; it cannot change how Android delivers events.

`docs/FEATURES.md` maps every requested feature to its status and, where blocked, the exact datum
it would need.

## Modules

**FPS** — Uncap FPS, FPS Cap (target + strict), Adaptive Cap (thermal and battery), Display Refresh
Mode, Advertise Max Refresh, Swap Interval, Render Thread Priority, Big Core Affinity, Motion Blur,
Frame Smoothing.

**Visual** — Crosshair (style, size, gap, thickness, RGB), Crosshair Outline, Traveler's Lantern,
Saturation, Contrast, Brightness, Gamma, Sharpen, Vignette, Film Grain, Scanlines, Chromatic
Aberration, Grayscale, Night Vision, Invert, Sepia, Hue Shift, Posterize, three colour-blind
corrections, Letterbox, Hit Flash.

**HUD** — one panel with 25 readouts: FPS, frame time, 1% and 0.1% lows, min/max, average,
P50/P95/P99, jitter, hitches, session, frames, viewport, GPU, memory, threads, CPU, coordinates,
rotation, speed, active modules, profile, EGL status, VSync, display refresh, pacing target, thermal,
battery, process CPU, hook health. Plus the frame-time graph.

**PvP** — CPS counter, input-to-frame latency, tap marker, keystrokes, CPS cap, CPS boost,
hold-to-attack, sensitivity multiplier, look deadzone, tap debounce.

**System** — eight profiles (Competitive, Balanced, Cinematic, Battery Saver, Potato, PvP, Streaming,
Custom), performance log, safe mode, reset.

## Layout

```
core/                 Rust core: catalogue, settings store, profiles, pacing math,
                      input scheduling, frame statistics, generated target table
native/src/           C++ platform shim: hook runtime, pacing, input, effects, HUD, menu
native/include/pl/    Vendored SweetLoader SDK headers
tools/offsets/        Emits the target table from the offsets archive
tools/hostcheck/      Host syntax check for the native sources
docs/                 Feature status, offsets provenance
```

The split is deliberate: the Rust core is pure logic and is tested with `cargo test`; the C++ shim
is the only part that needs Android, the game and a device.

## Building

CI (`.github/workflows/build.yml`) runs the core tests, the host syntax check and the Android build,
then uploads `Platinum-1.26.60.4-native.zip`.

Locally:

```bash
rustup target add aarch64-linux-android
export ANDROID_NDK_HOME=/path/to/ndk        # r27 or newer
./build_native.sh                           # -> dist/Platinum-1.26.60.4-native.zip
```

`build_native.sh` configures CMake, which cross-compiles the Rust core and links it into
`libplatinum.so`. To reuse a prebuilt archive instead:

```bash
cmake -S . -B build-arm64 ... -DPLATINUM_CORE_LIB=/path/libplatinum_core.a
```

Fast feedback without a device or an NDK:

```bash
cargo test --manifest-path core/Cargo.toml      # 54 tests
./tools/hostcheck/check.sh                      # compiles every native translation unit
./tools/hostcheck/check.sh --lifecycle          # ...and runs load/enable/disable/unload
```

The lifecycle harness links the mod against the host build of the Rust core and stand-ins for the
SweetLoader SDK, then runs the real registration entry point. It proves the whole C ABI resolves,
that the catalogue becomes a schema the launcher accepts, and that teardown is clean — none of which
needs a phone.

## Installing

Import `dist/Platinum-1.26.60.4-native.zip` through CaramelClient's mod manager. The archive holds
`manifest.json`, `libplatinum.so` and `icon.png`.

The manifest declares `"minecraft_versions": ["1.26.60*", "26.60*"]`. That is deliberate:
CaramelClient gates a mod on that list with an exact string match or a `prefix*`
(`ModNativeLoader.matchesMinecraftVersionPattern`), and the version it compares against is whatever
it resolved for the instance — the APK version name (`1.26.60.4`), a version code (`1.26.60.04`), or
a file-name hint (`26.60`). Pinning one exact spelling makes the launcher skip the mod as
incompatible on an instance that spells it differently. `tools/package_native.py` fails the package
step if the patterns stop covering those spellings. Settings are stored at
`/data/data/com.mojang.minecraftpe/files/platinum/config.json`, or under
`/sdcard/Android/data/com.mojang.minecraftpe/files/platinum/config.json` when the internal path is
not writable.

## Regenerating the target table

```bash
python3 tools/offsets/generate_targets.py --archive /path/to/extracted/offsets
```

This rewrites `core/src/targets.rs` and `native/src/generated/PlatinumTargets.hpp` from the offsets
archive. See `docs/OFFSETS.md`.

## Licence

The SweetLoader SDK headers under `native/include/pl/` are vendored from
[preloader-android](https://github.com/ChimeraAnt-DEV/preloader-android) under the Apache License 2.0.
