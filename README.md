<p align="center">
  <img src="icon.png" width="220" alt="Platinum mod icon">
</p>

<h1 align="center">Platinum</h1>

<p align="center">
  An all-in-one enhancement suite for <strong>Minecraft Bedrock 1.26.60.4</strong>,
  shipped as a CaramelClient <code>.universe</code> native mod.
</p>

<p align="center">
  <img alt="Minecraft Bedrock 1.26.60.4" src="https://img.shields.io/badge/Minecraft%20Bedrock-1.26.60.4-3C8527">
  <img alt="ABI arm64-v8a" src="https://img.shields.io/badge/ABI-arm64--v8a-4A78FF">
  <img alt="Status scaffold" src="https://img.shields.io/badge/status-scaffold%20%E2%80%94%20not%20functional-C9302E">
</p>

---

## Read this first: current status

**Platinum is a scaffold, not a finished mod.** The package builds and loads, but
**none of the twelve gameplay features are implemented yet.** There are no hook
registrations, no game-function calls, and no render/input backend in the
`.universe` build. If you install it today it will initialise, detect the
launcher, and then do nothing in-game.

This README is deliberately explicit about that. Do not ship or advertise this
build as a working feature suite until the "Not implemented" rows below are
closed and the mod has been tested on a real Bedrock client.

| Area | State |
| --- | --- |
| `arm64-v8a` build of `libplatinum.so` | ✅ Cross-compiled with NDK r26d; AArch64 + ABI exports verified |
| `.universe` packaging (manifest, icon, assets) | ✅ Works |
| Loader ABI handshake (`size`, `abi_version`) | ✅ Implemented and tested |
| Launcher detection (CaramelClient vs LeviLauncher) | ✅ Implemented and tested |
| Feature config model + `/Open` menu drawing code | ✅ Implemented and tested headlessly |
| Gameplay features (the 12 advertised features) | ❌ Not implemented |
| Hook installation via `host->register_hook` | ❌ Never called |
| Render / input backend for the menu | ❌ Not present in the `.universe` build |
| Chat `/Open` hookup | ❌ Not wired to a game hook |

---

## What it does today

1. **Validates the loader contract.** `universe_init` refuses to run unless the
   host table is at least `sizeof(universe_host_t)` and reports
   `UNIVERSE_HOST_ABI_VERSION` (currently `1`).
2. **Detects the launcher.** Reads `/proc/self/cmdline` and `/proc/self/maps` and
   classifies the process as CaramelClient, LeviLauncher, or Unknown. On
   LeviLauncher it logs a compatibility warning; the menu also renders a red
   banner.
3. **Keeps feature state.** `FeatureManager` holds the twelve toggles and their
   parameters (mining multiplier, RGB speed, LOD distance, and so on). The
   glassmorphic Dear ImGui menu edits that state.
4. **Computes presentation values.** It derives the RGB cycle colour and the
   current frame of the 66-frame splash from elapsed time.
5. **Draws the menu when a host provides an ImGui frame.** The drawing code is
   real; it is exercised by the host smoke test with a headless ImGui context.

What it does **not** do: mine 3×3, chop trees, outline tools, show the loading
screen, animate the player or turtle helmet, render a HUD, cull chunks, extend
LOD, float inventories in 3D, animate block placement, or light the world from a
belt lantern.

---

## Java Edition mods and packs this is meant to recreate for Bedrock

Platinum's feature list is a port list: each feature is a Bedrock reimplementation
of a Java Edition mod or resource pack. The mapping below is the intent of the
project, not a claim that the port is finished.

| # | Platinum feature | Java Edition source | Bedrock status |
| --- | --- | --- | --- |
| 1 | 3×3 Pickaxe Mining | **Enchanted Veinminer / VeinMiner** (3×3 mode) | ❌ Not implemented |
| 2 | RGB tool outline + thin RGB block selection | No single Java mod; closest are Java block-outline mods, while the rainbow style comes from the Bedrock **Actions & Stuff** add-on | 🟡 Colour-cycle math only |
| 3 | Mojang Studios animated loading screen | **Vanilla Java Edition** Mojang Studios splash | ❌ Not implemented |
| 4 | Joyful Motions | **Joyful Motions** player-animation resource pack | ❌ Not implemented |
| 5 | Lively Turtle Helmet | **Lively Turtle Helmet** resource pack | ❌ Not implemented |
| 6 | Jade HUD | **Jade** (WAILA / HWYLA lineage) | ❌ Not implemented |
| 7 | Sodium Optimizer | **Sodium** | ❌ Not implemented |
| 8 | Distant Horizons LOD | **Distant Horizons** | ❌ Not implemented |
| 9 | Spatial GUI | **Spatial GUI** | ❌ Not implemented |
| 10 | Snappy Blocks | **Snappy Blocks** | ❌ Not implemented |
| 11 | Timber | **Profet's Timber** (and earlier TreeCapitator-style mods) | ❌ Not implemented |
| 12 | Traveler's Lantern | **Traveler's Lantern** | ❌ Not implemented |

Platinum is not affiliated with any of the projects above. Names are used only to
describe what each feature is modelled on.

---

## Compatibility

| Item | Value |
| --- | --- |
| Minecraft Bedrock | `1.26.60.4` only |
| Loader | CaramelClient `.universe` native mods |
| ABI | `arm64-v8a` |
| Host ABI version | `1` |
| Unsupported | LeviLauncher (detected; warning only), other Bedrock versions |
| Native library | `lib/libplatinum.so` |

The offsets in `include/offsets_1.26.60.4.hpp` are tied to one specific
`libminecraftpe.so`:

- APK version: `1.26.60.4`
- Engine version: `0.1.0+2`
- Library SHA-256: `59695618737df19dee3334157803dff5049865076e68125b0c20e5893836d12f`
- Build ID: `eb291b883dfdfaff70c4999c2eabd61885ae3e15`

Any other build will not match. Re-extract the offsets for the target build
before using them.

---

## Build

### Host smoke test (no Android tools needed)

```bash
cmake -S . -B build-host -DPLATINUM_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build-host -j"$(nproc)"
ctest --test-dir build-host --output-on-failure
```

The test covers the ABI handshake, launcher detection, feature-state math, the
`/Open` command, and a headless ImGui draw. It does **not** test in-game
behaviour.

### Android `.universe`

Requires CMake 3.22+, `zip`, and an Android NDK r26 or newer.

```bash
export ANDROID_NDK_HOME=/path/to/android-ndk
./build_universe.sh
# -> Platinum-1.26.60.4.universe
```

Or run the GitHub Actions workflow in `.github/workflows/build.yml`. It builds the
host tests, cross-compiles `libplatinum.so` for `arm64-v8a`, checks that
`universe_init`, `universe_tick`, and `universe_shutdown` are exported, and
uploads the packaged `.universe` as an artifact.

---

## Install

1. Build or download `Platinum-1.26.60.4.universe`.
2. Import it through CaramelClient's mod manager.
3. Launch Bedrock `1.26.60.4` through CaramelClient.
4. Type `/Open` in chat once the chat hook is implemented. **Today this does
   nothing**, because the command is not connected to a game hook.

---

## Project layout

```
.
├── .github/workflows/build.yml      CI: host tests + Android build + package
├── CMakeLists.txt                   Shared library, optional tests
├── build_universe.sh                Local arm64-v8a build and packaging
├── manifest.json                    .universe manifest
├── manifest.preload-native.json     Preload-native manifest
├── icon.png                         Mod icon
├── assets/loading_screen/           66-frame Mojang splash (320×180)
├── include/
│   ├── mod_offsets.hpp              Hand-picked RVAs for 1.26.60.4
│   ├── offsets_1.26.60.4.hpp        Generated vtable/slot offsets
│   └── pl/universe/universe_api.h   The .universe C ABI
├── src/
│   ├── UniverseEntry.cpp            ABI entry points (+ optional SweetLoader mod)
│   ├── ModFeatures.{hpp,cpp}        Feature state and presentation math
│   ├── ModMenuUI.{hpp,cpp}          Dear ImGui menu
│   └── RuntimeGuard.{hpp,cpp}       Launcher detection
├── third_party/imgui/               Dear ImGui (see LICENSE.txt)
├── tests/host_smoke_test.cpp        Host-side smoke test
└── tools/check_universe_exports.sh  Verifies the three ABI exports
```

---

## Offsets

`include/offsets_1.26.60.4.hpp` is generated by `BedrockOffsetExtractor` and
contains vtable addresses, slot indices, and a small number of named slots. It
does **not** contain function signatures or calling conventions, and offsets
alone do not implement a feature.

`include/mod_offsets.hpp` adds four hand-picked RVAs. They have not been
validated against a running game in this repository.

If you have a newer offsets dump, put it in its own repository or replace the
header and update `mod_offsets.hpp` to match. Do not mix headers from different
game builds.

---

## Verification and known gaps

The repository can verify that the library compiles, links, exports the correct
ABI, and that the non-gameplay code paths behave. It cannot verify in-game
behaviour, because that needs a licensed Bedrock client, the matching
`libminecraftpe.so`, and a device or emulator running CaramelClient.

Before this can be called functional, the following must happen:

1. Implement each feature against the matching offsets, registering hooks through
   `universe_host_t::register_hook`.
2. Add a render/input path for the menu. The documented ABI has no render or
   chat callback, so either the loader must call the extra
   `caramel_aio_render_imgui` / `caramel_aio_on_chat_command` exports, or the mod
   must move to the SweetLoader `NativeMod` path.
3. Test every feature on Bedrock `1.26.60.4` on `arm64-v8a`.
4. Re-test with the manifest permissions actually used. The manifest currently
   requests `read_memory`, `write_memory`, `render_hook`, `entities`, `world`,
   `audio`, and more, but the library uses none of them yet.

---

## Credits

- Dear ImGui by Omar Cornut and contributors (`third_party/imgui/LICENSE.txt`).
- Feature concepts belong to the Java Edition mod and pack authors listed above.
- Platinum is built for CaramelClient by the CaramelCommunity.

## License

No license file is included in this repository. All rights are reserved by the
author unless a license is added.
