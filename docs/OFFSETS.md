# Where the engine addresses come from

Platinum does not hand-type addresses. Every engine entry point it hooks comes from a generated
table emitted from the **1.26.60.4 offsets archive**
([`Lynxifyy/Minecraft-bedrock-offsets-`](https://github.com/Lynxifyy/Minecraft-bedrock-offsets-),
release `1.26.60.4`).

| Field | Value |
| --- | --- |
| APK | `minecraft-26-60.apk` (1.26.60.4) |
| `libminecraftpe.so` size | 342,231,392 bytes |
| `libminecraftpe.so` SHA-256 | `59695618737df19dee3334157803dff5049865076e68125b0c20e5893836d12f` |
| Build ID | `eb291b883dfdfaff70c4999c2eabd61885ae3e15` |
| Architecture | AArch64 |

## The two kinds of target

The generated table (`native/src/generated/PlatinumTargets.hpp`, mirrored in `core/src/targets.rs`)
records twelve entry points. They fall into two groups, and the difference decides how safe they are.

**Exported symbols.** `SwappyDisplayManager.nOnRefreshPeriodChanged`, `nSetSupportedRefreshPeriods`,
`ChoreographerCallback.nOnChoreographer`, `MainActivity.nativeKeyHandler`, `nativeResize`,
`JellyBeanDeviceManager.setControllerDetailsNative`, `BatteryMonitor.nativeUpdateBatteryThermalStatus`,
`ThermalMonitor.nativeUpdateLowPowerModeStatus`, `BatteryMonitor.nativeUpdateBatteryStatus`. These
are resolved by name with `dlsym` at runtime, so a game update that keeps the name keeps working.
The archived RVA is used only to fingerprint the build.

**Registered natives.** `onTouchEventNative`, `onKeyDownNative`, `onKeyUpNative` are installed
through `RegisterNatives`; the library exports no symbol for them. They can only be reached at
`base + rva`, so Platinum installs them **only** when the loaded library fingerprints exactly: three
exported symbols must sit at their archived RVAs. On any other build they are skipped and the Hook
Health readout says why.

## Regenerating

```bash
python3 tools/offsets/generate_targets.py --archive /path/to/extracted/offsets
python3 tools/offsets/generate_targets.py --archive /path/to/extracted/offsets --check
```

`--check` exits non-zero when the committed tables no longer match the archive, which is the right
gate to run before a release. The generator fails loudly if a target disappears from the archive; it
never invents an address.

## Verifying a build before trusting it

The fingerprint check is three symbol addresses minus the module base. To reproduce it by hand:

```bash
# On device, with the game running: read the base of libminecraftpe.so from /proc/<pid>/maps,
# then subtract it from the runtime address of any exported symbol above and compare with the
# archived RVA.
```

A mismatch means the archive and the installed game differ. Do not mix offsets across builds.
