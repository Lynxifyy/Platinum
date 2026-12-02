<p align="center">
  <img src="icon.png" width="220" alt="Platinum mod icon">
</p>

<h1 align="center">Platinum</h1>

<p align="center">
  A real, native FPS / performance / input-feedback utility for
  <strong>Minecraft Bedrock 1.26.60.4</strong> on CaramelClient.
</p>

<p align="center">
  <img alt="Minecraft Bedrock 1.26.60.4" src="https://img.shields.io/badge/Minecraft%20Bedrock-1.26.60.4-3C8527">
  <img alt="ABI arm64-v8a" src="https://img.shields.io/badge/ABI-arm64--v8a-4A78FF">
  <img alt="Modules 36" src="https://img.shields.io/badge/modules-36%20real-F5A742">
  <img alt="Status beta" src="https://img.shields.io/badge/status-beta%20%E2%80%94%20device%20testing%20pending-FFB020">
</p>

---

## Read this first

Platinum is a **preload-native** mod: a real `libplatinum.so` loaded by
CaramelClient's SweetLoader, with a working in-game Mod Menu, a real HUD, real
frame statistics, a real EGL swap-interval control, and the present-frame
motion-blur / frame-smoothing seam.

It has **36 modules**, not 200 FPS modules and not 100 PvP modules. That number
is not a rounding-down of the request; it is the set of features the public
SweetLoader SDK can actually back with a real implementation. The rest of the
request needs seams the SDK does not expose, and inventing toggles that do
nothing would be the same dishonesty this project is trying to leave behind.

The mod is built and packaged by CI, and the binary is verified for AArch64 and
for the native-mod entry point. It has **not** been tested on a physical Bedrock
client in this repository, so the in-game result is not claimed as 100% until
that test happens.

---

## What actually works

| Module | What it does | Honest limit |
| --- | --- | --- |
| **Uncap FPS** | Calls `eglSwapInterval(display, 0)` every frame | Removes the vsync cap when the driver honours it. It cannot draw frames the GPU cannot finish. |
| **Motion Blur** | Blends the previous presented frame through the present-frame seam | Needs the seam. If the seam cannot install, the module is inert and the log says so. |
| **Frame Smoothing** | Blends the previous frame into the current one | This is image smoothing, **not** extra FPS and **not** frame insertion. |
| **HUD Panel** | Master switch and layout (scale, opacity, X/Y, text size) | It draws only Platinum's own HUD; it does not restyle the game's HUD. |
| **FPS Counter** | Average FPS measured on the render callback | Measured by this mod, not the game's counter. |
| **Frame Time** | Average frame time in ms | Same source. |
| **1% Low** | 99th-percentile frame time converted to FPS | Ring of the last 240 frames. |
| **0.1% Low** | Worst frame in the window converted to FPS | Same ring. |
| **Min / Max FPS** | Worst and best interval in the window | Same ring. |
| **Average FPS** | Average over the window | Same ring. |
| **Frame Graph** | Rolling graph of the last 120 intervals | Green ≤16.7 ms, yellow ≤33.3 ms, red above. |
| **P50 / P95 / P99** | Frame-time percentiles | Recomputed every 30 frames. |
| **Jitter** | Standard deviation of the frame interval | A stability reading, not a promise. |
| **Hitch Counter** | Frames above twice the median, per minute | Based on the current window. |
| **Session Time** | Time since the first measured frame | Not the world's play time. |
| **Frame Count** | Frames measured this session | Not the engine's frame counter. |
| **Viewport** | Render viewport reported by the render seam | Read-only. |
| **GPU Name** | `glGetString(GL_RENDERER)` | Read once with a current GL context; shows `unavailable` on Vulkan-only paths. |
| **Memory** | Process RSS from `/proc/self/status` | Android may restrict some reads; shows 0 if unavailable. |
| **Thread Count** | Process threads from `/proc/self/status` | Read-only. |
| **CPU Info** | CPU name and core count from `/proc/cpuinfo` | Read-only. |
| **Coordinates** | Local-player position and yaw/pitch | Only the local player; the SDK exposes no other entity feed. |
| **Active Modules** | The effects currently on | Text summary. |
| **Profile Name** | The selected profile | Text summary. |
| **EGL Status** | Last `eglSwapInterval` value applied | Shows `unavailable` when EGL cannot be resolved. |
| **VSync Status** | Whether uncap has asked for interval 0 | Text summary. |
| **Tap Rate** | Touch-downs per second | Counts **all** taps, not only attacks. |
| **Input to Frame** | Time from the last touch-down to this frame | Measures the mod's input callback → next rendered frame, not the engine's full input latency. |
| **Hitch Flash** | Red border when a frame is 2.5× the average | Visual warning only. |
| **Safe Mode** | Turns every effect off, leaves a minimal FPS readout | A one-switch panic button. |
| **RGB Crosshair** | Screen-space crosshair with an RGB cycle | It is **not** the game's block-selection outline. |
| **Crosshair Outline** | Dark outline behind the RGB crosshair | Contrast aid. |
| **Traveler's Lantern (HUD)** | Screen-space belt lantern that sways with movement | A HUD cosmetic, **not** a dynamic world light. |
| **Tap Marker** | Fading marker at each touch-down | Shows where the input landed. |
| **Performance Log** | Writes FPS / low / frame-time lines to Logcat | Logcat only. |
| **Performance Profile** | Competitive / Balanced / Cinematic / Battery Saver / Custom | Sets the real modules above; it cannot set features that do not exist. |

### Profiles

- **Competitive** — uncap on, present effects off, compact HUD, RGB crosshair,
  tap marker, tap rate and input→frame readouts on.
- **Balanced** — uncap on, compact HUD, FPS / frame time / 1% low / graph,
  coordinates on.
- **Cinematic** — uncap on, motion blur and frame smoothing on, HUD and
  crosshair off, lantern on.
- **Battery Saver** — uncap off, effects off, minimal HUD.
- **Custom** — leaves the current settings alone.

---

## What is not implemented, and why

The request was for 200+ FPS modules and 100 PvP modules. The SDK does not
expose the seams those would need.

### FPS modules that are not possible here

Chunk culling, entity culling, particle limits, lighting-update throttling,
render-distance control, LOD terrain, horizon fog, shader-quality tiers, texture
filtering, MSAA control, and a true frame limiter all need hooks into the
engine's renderer with per-build signatures and field layouts. The SweetLoader
SDK does not expose them. Its own `FramePacing` header says it **measures and
reports** only, because "actively pacing against the display's vsync needs the
engine's own swap/present call, which the stripped binary does not expose".

The one real FPS lever the SDK does expose is the EGL swap interval, and that is
the Uncap FPS module. The present-frame seam gives motion blur and image
smoothing, not extra frames.

### PvP modules that are not possible here

- **Better hit registration / low ping / EXTREME LOW PING** — no network hook.
- **Auto totem** — no inventory access.
- **Visual hitboxes (Java F3+B)** — no entity list; the SDK only exposes the
  local player.
- **Controller settings in Minecraft's UI (dead zones, etc.)** — no UI injection.
- **Sensitivity above 100%** — input callbacks can observe and consume, but they
  cannot rewrite coordinates; there is no look-delta transform.
- **Keyboard-like input (1 ms registration)** — no input injection.
- **Better block placement / bridge faster / place under bridges** — no block or
  placement hook.
- **Hold-to-attack hit bind** — no way to synthesize taps.
- **Custom CPS / CPS cap** — no way to synthesize taps.
- **Auto totem, reach, hitbox, aim, etc.** — the same missing data.

CaramelClient's own documentation is explicit about the world feed:

> "It cannot enumerate other entities, read a block, or read level time: the game
> strips its symbols, so there is no anchor."

### What about the offsets release?

The `1.26.60.4` offsets archive is real and detailed (805k functions, 58k
classes, 853k vtable slots), but it contains **addresses, class names, slot
indices and `abiHint` argument counts** — not field layouts, not parameter
types, and not the `libminecraftpe.so` code bytes. A function entry gives
`address`, `name`, `mangled` (third-party symbols only), `size` and
`abiHint {intArgs, floatArgs, usesX8Return}`. I checked the category JSONs and
the JNI JSON for `fields` / `members` / `layout` data; there is none. Without
field layouts and ABIs, calling a gameplay function is a guess, and a guess is
how a mod crashes a session.

---

## Java Edition inspirations

This is a Bedrock-native utility, not a port of any single Java mod. The
inspirations are named so the intent is clear:

| Platinum module | Java Edition reference | How close it is |
| --- | --- | --- |
| FPS counter, frame time, 1% low, frame graph | Java F3 overlay and Sodium's frame-time overlay | Same kind of measurement; **not** Sodium and no chunk culling |
| Motion Blur | Java motion-blur shader packs / motion-blur mods | Real present-frame blend |
| RGB Crosshair / Crosshair Outline | Java crosshair-customisation mods | Screen-space crosshair, not the block outline |
| Traveler's Lantern (HUD) | Traveler's Lantern | Cosmetic HUD nod only; no dynamic light |
| Tap Marker / Tap Rate / Input to Frame | No direct Java equivalent | Input visualiser |
| Performance Profile | Java "performance" modpacks' preset idea | Sets the modules that actually exist |

Explicitly **not** included: Sodium, Distant Horizons, Jade, Fabulously
Optimized, VulkanMod, or any Java mod's gameplay code. Platinum is not
affiliated with any of the projects named above.

---

## Compatibility

| Item | Value |
| --- | --- |
| Minecraft Bedrock | `1.26.60.4` |
| Loader | CaramelClient with SweetLoader (`preload-native`) |
| ABI | `arm64-v8a` |
| Entry point | `PLGetModRegistration` |
| Package | `Platinum-1.26.60.4-native.zip` |
| Not supported | LeviLauncher, other Bedrock versions, 32-bit ABIs |

The mod resolves `pl::` symbols from the client's resident
`libsweetloader.so`. It does not link a SweetLoader `.so` at build time.

---

## Build

### Host smoke test (no Android tools)

```bash
cmake -S . -B build-host \
  -DPLATINUM_BUILD_TESTS=ON \
  -DPLATINUM_BUILD_NATIVE_MOD=OFF \
  -DPLATINUM_BUILD_UNIVERSE=OFF \
  -DCMAKE_BUILD_TYPE=Debug
cmake --build build-host -j"$(nproc)"
ctest --test-dir build-host --output-on-failure
```

The host test covers the legacy scaffold: ABI handshake, launcher detection,
feature-state math, `/Open`, and a headless ImGui draw. It does not test the
native mod, which is Android-only.

### Android native mod

Requires CMake 3.22+ and an Android NDK r26+.

```bash
export ANDROID_NDK_HOME=/path/to/android-ndk
./build_native.sh
# -> dist/Platinum-1.26.60.4-native.zip
# -> dist/Platinum-1.26.60.4-native.zip.sha256
```

The script configures with `PLATINUM_BUILD_NATIVE_MOD=ON`,
`PLATINUM_BUILD_UNIVERSE=OFF`, builds `libplatinum.so`, strips it, and runs
`tools/package_native.py`.

### CI

`.github/workflows/build.yml` runs the host tests, cross-compiles the native mod
for `arm64-v8a` with NDK r26d, verifies AArch64 plus the `PLGetModRegistration`
export and the expected unresolved `pl::` symbols, packages the zip, verifies its
manifest, and uploads the artifact.

---

## Install

1. Build or download `Platinum-1.26.60.4-native.zip`.
2. Import it through CaramelClient's mod manager.
3. Launch Bedrock `1.26.60.4` through CaramelClient.
4. Open the in-game Mod Menu. Platinum's modules are grouped under the mod.
5. Start with **Balanced**; try **Competitive** for the uncap + crosshair bundle,
   or **Cinematic** for the present effects.

There is no `/Open` chat command in the native build. That belonged to the
legacy `.universe` scaffold; the native mod uses the launcher's Mod Menu.

---

## Project layout

```
.
├── .github/workflows/build.yml       Host tests + arm64 native build + package
├── CMakeLists.txt                    Native target + optional legacy targets
├── build_native.sh                   Local arm64 native build + package
├── build_universe.sh                 Legacy .universe build (optional)
├── manifest.preload-native.json      Native manifest (type=preload-native)
├── manifest.json                     Legacy .universe manifest
├── icon.png                          Mod icon
├── native/
│   ├── include/pl/                   Vendored SweetLoader public headers (Apache-2.0)
│   └── src/
│       ├── PlatinumNative.cpp        Modules, HUD, EGL, present effects, input
│       ├── PlatinumSettings.hpp      Settings + profiles
│       └── FrameStats.hpp            Frame-time ring + percentiles
├── src/                              Legacy .universe scaffold
├── include/                          Legacy offsets and .universe ABI
├── assets/loading_screen/            Legacy 66-frame splash (not used by native)
├── third_party/sweetloader/          Apache-2.0 LICENSE + NOTICE for vendored headers
├── third_party/imgui/                Dear ImGui (legacy menu; see LICENSE.txt)
├── tests/host_smoke_test.cpp         Host smoke test
├── tools/package_native.py           Builds the native zip + sha256
└── tools/check_universe_exports.sh   Legacy .universe export check
```

---

## Verification and known gaps

Verified in this repository:

- Host smoke test passes (`ctest` 1/1).
- Native `libplatinum.so` cross-compiles for `arm64-v8a`.
- The binary is AArch64 and exports `PLGetModRegistration`.
- The expected `pl::` symbols remain undefined at link time and are resolved by
  the resident SweetLoader at runtime.
- The packaged zip contains `manifest.json`, `libplatinum.so`, and `icon.png`,
  with `type=preload-native`, `entry=libplatinum.so`, and `abi=arm64-v8a`.

Not verified here:

- In-game behaviour on a physical Bedrock client. That needs a licensed
  `1.26.60.4` client, the matching `libminecraftpe.so`, and CaramelClient on a
  device or emulator.
- The EGL uncap on every GPU/driver. It is driver-dependent by nature; the EGL
  status readout tells you whether the call succeeded.
- The present-frame seam on every build. If it cannot install, the module is
  inert and the log says so.

Before calling this "100% functional", run it on a device and check: the Mod Menu
lists the modules, the HUD draws, Uncap FPS changes the EGL status, motion blur
and smoothing visibly act, and the crosshair/tap marker follow input. If any of
those fail, the log tag is `Platinum`.

---

## Licenses

- Platinum source: see the repository's license.
- Vendored SweetLoader headers under `native/include/pl`: Apache License 2.0;
  see `third_party/sweetloader/LICENSE` and `NOTICE`.
- Dear ImGui: see `third_party/imgui/LICENSE.txt`.
