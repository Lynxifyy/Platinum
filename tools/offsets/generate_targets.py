#!/usr/bin/env python3
"""Emit the mod's engine target table from a Bedrock offsets archive.

The archive is the only place the exact build's RVAs and symbol names are recorded, so the table
is generated rather than typed: a typo in an address is a crash on the game thread, and a
regenerated table makes the archive the single source of truth.

Two kinds of entry are emitted:

* ``symbol`` targets are exported from ``libminecraftpe.so``. They are resolved by name at
  runtime, so a game update that keeps the name keeps working, and the archived RVA is used only
  to fingerprint the build.
* ``registered`` targets are natives installed through ``RegisterNatives``. They have no exported
  symbol, so they can only be reached at ``base + rva`` and are therefore only installed when the
  build fingerprint matches the archive.

Usage:
    python3 tools/offsets/generate_targets.py --archive /path/to/extracted/offsets
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import sys

# The entry points this mod actually installs. Each one has to be a seam the mod uses; adding a
# target that nothing installs would only widen the surface.
TARGETS = [
    {
        "id": "swappy.refresh_period",
        "java_name": "Java_com_google_androidgamesdk_SwappyDisplayManager_nOnRefreshPeriodChanged",
        "symbol": "Java_com_google_androidgamesdk_SwappyDisplayManager_nOnRefreshPeriodChanged",
        "registered": False,
        "note": "Swappy is told the display's refresh period here; overriding it is the frame cap.",
    },
    {
        "id": "swappy.supported_periods",
        "java_name": "Java_com_google_androidgamesdk_SwappyDisplayManager_nSetSupportedRefreshPeriods",
        "symbol": "Java_com_google_androidgamesdk_SwappyDisplayManager_nSetSupportedRefreshPeriods",
        "registered": False,
        "note": "The set of refresh periods Swappy will consider; extending it advertises a rate.",
    },
    {
        "id": "frame.choreographer",
        "java_name": "Java_com_google_androidgamesdk_ChoreographerCallback_nOnChoreographer",
        "symbol": "Java_com_google_androidgamesdk_ChoreographerCallback_nOnChoreographer",
        "registered": False,
        "note": "Swappy's Choreographer callback: one call per frame callback on the UI thread.",
    },
    {
        "id": "input.key_handler",
        "java_name": "Java_com_mojang_minecraftpe_MainActivity_nativeKeyHandler",
        "symbol": "Java_com_mojang_minecraftpe_MainActivity_nativeKeyHandler",
        "registered": False,
        "note": "MainActivity -> engine key events: (jint keycode, jint action) -> jboolean.",
    },
    {
        "id": "input.controller_details",
        "java_name": "Java_com_mojang_minecraftpe_input_JellyBeanDeviceManager_setControllerDetailsNative",
        "symbol": "Java_com_mojang_minecraftpe_input_JellyBeanDeviceManager_setControllerDetailsNative",
        "registered": False,
        "note": "Controller descriptor the Java input layer reports to the engine.",
    },
    {
        "id": "window.resize",
        "java_name": "Java_com_mojang_minecraftpe_MainActivity_nativeResize",
        "symbol": "Java_com_mojang_minecraftpe_MainActivity_nativeResize",
        "registered": False,
        "note": "Surface size change; the hook refreshes the cached viewport.",
    },
    {
        "id": "telemetry.thermal",
        "java_name": "Java_com_mojang_minecraftpe_BatteryMonitor_nativeUpdateBatteryThermalStatus",
        "symbol": "Java_com_mojang_minecraftpe_BatteryMonitor_nativeUpdateBatteryThermalStatus",
        "registered": False,
        "note": "Android thermal status as the game receives it; the adaptive cap reads it.",
    },
    {
        "id": "telemetry.power_save",
        "java_name": "Java_com_mojang_minecraftpe_ThermalMonitor_nativeUpdateLowPowerModeStatus",
        "symbol": "Java_com_mojang_minecraftpe_ThermalMonitor_nativeUpdateLowPowerModeStatus",
        "registered": False,
        "note": "Android power-save flag as the game receives it.",
    },
    {
        "id": "telemetry.battery",
        "java_name": "Java_com_mojang_minecraftpe_BatteryMonitor_nativeUpdateBatteryStatus",
        "symbol": "Java_com_mojang_minecraftpe_BatteryMonitor_nativeUpdateBatteryStatus",
        "registered": False,
        "note": "Battery status update (percentage and charging state).",
    },
    {
        "id": "input.touch_event",
        "java_name": "onTouchEventNative",
        "symbol": "",
        "registered": True,
        "note": "GameActivity -> engine touch: (MotionEvent) -> jboolean. Registered, not exported.",
    },
    {
        "id": "input.key_down",
        "java_name": "onKeyDownNative",
        "symbol": "",
        "registered": True,
        "note": "GameActivity -> engine key down. Registered, not exported.",
    },
    {
        "id": "input.key_up",
        "java_name": "onKeyUpNative",
        "symbol": "",
        "registered": True,
        "note": "GameActivity -> engine key up. Registered, not exported.",
    },
]

# Symbols checked at startup to decide whether the loaded library is the archived build. They are
# exported, so they survive a rebase; the check is symbol address minus module base == archived RVA.
FINGERPRINTS = [
    "Java_com_google_androidgamesdk_GameActivity_initializeNativeCode",
    "Java_com_mojang_minecraftpe_MainActivity_nativeKeyHandler",
    "Java_com_google_androidgamesdk_SwappyDisplayManager_nOnRefreshPeriodChanged",
]


def load_archive(path: str) -> dict:
    jni = os.path.join(path, "JNI", "JNI_OFFSETS_1.26.60.4.json")
    with open(jni, "r", encoding="utf-8") as fh:
        return json.load(fh)


def build_rows(archive: dict) -> tuple[list[dict], list[dict], dict]:
    offsets = archive["offsets"]
    by_java_name = {
        entry.get("javaName"): entry
        for entry in archive.get("jniOffsets", [])
        if entry.get("javaName")
    }
    rows = []
    for spec in TARGETS:
        raw = None
        for key in (f"symbol:{spec['java_name']}", f"pattern:{spec['java_name']}"):
            candidate = offsets.get(key)
            if candidate and candidate != "-":
                raw = candidate
                break
        if raw is None:
            entry = by_java_name.get(spec["java_name"])
            if entry:
                raw = entry.get("address")
        if raw is None or raw == "-":
            raise SystemExit(f"target {spec['id']}: {spec['java_name']} missing from the archive")
        rows.append(
            {
                "id": spec["id"],
                "symbol": spec["symbol"],
                "rva": int(raw, 16),
                "registered": spec["registered"],
                "note": spec["note"],
            }
        )
    prints = []
    for name in FINGERPRINTS:
        raw = offsets.get(f"symbol:{name}")
        if raw is None or raw == "-":
            raise SystemExit(f"fingerprint {name} missing from the archive")
        prints.append({"symbol": name, "rva": int(raw, 16)})
    meta = {
        "version": archive["source"].get("apkVersion") or "1.26.60.4",
        "library_sha256": archive["source"]["librarySha256"],
        "build_id": archive["source"]["buildId"],
        "apk": archive["source"]["apk"],
    }
    return rows, prints, meta


def emit_rust(rows: list[dict], prints: list[dict], meta: dict) -> str:
    out = [
        "// @generated by tools/offsets/generate_targets.py -- do not edit.",
        f"// Bedrock {meta['version']}  apk {meta['apk']}",
        f"// libminecraftpe.so sha256 {meta['library_sha256']}",
        f"// build id {meta['build_id']}",
        "",
        "pub struct Target {",
        "    pub id: &'static str,",
        "    pub symbol: &'static str,",
        "    pub rva: u64,",
        "    /// True when the entry point is only reachable at base + rva (a registered native).",
        "    pub registered: bool,",
        "    pub note: &'static str,",
        "}",
        "",
        "pub struct Fingerprint {",
        "    pub symbol: &'static str,",
        "    pub rva: u64,",
        "}",
        "",
        "pub const ARCHIVED_VERSION: &str = \"" + meta["version"] + "\";",
        "pub const ARCHIVED_LIBRARY_SHA256: &str = \"" + meta["library_sha256"] + "\";",
        "pub const ARCHIVED_BUILD_ID: &str = \"" + meta["build_id"] + "\";",
        "",
        "pub const TARGETS: &[Target] = &[",
    ]
    for row in rows:
        out.append("    Target {")
        out.append(f"        id: \"{row['id']}\",")
        out.append(f"        symbol: \"{row['symbol']}\",")
        out.append(f"        rva: 0x{row['rva']:x},")
        out.append(f"        registered: {'true' if row['registered'] else 'false'},")
        out.append(f"        note: \"{row['note']}\",")
        out.append("    },")
    out.append("];")
    out.append("")
    out.append("pub const FINGERPRINTS: &[Fingerprint] = &[")
    for row in prints:
        out.append("    Fingerprint {")
        out.append(f"        symbol: \"{row['symbol']}\",")
        out.append(f"        rva: 0x{row['rva']:x},")
        out.append("    },")
    out.append("];")
    out.append("")
    return "\n".join(out)


def emit_cpp(rows: list[dict], prints: list[dict], meta: dict) -> str:
    out = [
        "// @generated by tools/offsets/generate_targets.py -- do not edit.",
        f"// Bedrock {meta['version']}  apk {meta['apk']}",
        f"// libminecraftpe.so sha256 {meta['library_sha256']}",
        f"// build id {meta['build_id']}",
        "#pragma once",
        "",
        "#include <cstdint>",
        "",
        "namespace platinum::generated {",
        "",
        "struct Target {",
        "  const char* id;",
        "  const char* symbol;  // empty when the entry point is only reachable by RVA",
        "  std::uintptr_t rva;",
        "  bool registered;",
        "  const char* note;",
        "};",
        "",
        "struct Fingerprint {",
        "  const char* symbol;",
        "  std::uintptr_t rva;",
        "};",
        "",
        "inline constexpr const char* kArchivedVersion = \"" + meta["version"] + "\";",
        "inline constexpr const char* kArchivedLibrarySha256 = \"" + meta["library_sha256"] + "\";",
        "inline constexpr const char* kArchivedBuildId = \"" + meta["build_id"] + "\";",
        "",
        "inline constexpr Target kTargets[] = {",
    ]
    for row in rows:
        out.append(
            f"    {{\"{row['id']}\", \"{row['symbol']}\", 0x{row['rva']:x}, "
            f"{'true' if row['registered'] else 'false'}, \"{row['note']}\"}},"
        )
    out.append("};")
    out.append("")
    out.append("inline constexpr Fingerprint kFingerprints[] = {")
    for row in prints:
        out.append(f"    {{\"{row['symbol']}\", 0x{row['rva']:x}}},")
    out.append("};")
    out.append("")
    out.append("inline constexpr std::size_t kTargetCount = sizeof(kTargets) / sizeof(kTargets[0]);")
    out.append(
        "inline constexpr std::size_t kFingerprintCount = "
        "sizeof(kFingerprints) / sizeof(kFingerprints[0]);"
    )
    out.append("")
    out.append("}  // namespace platinum::generated")
    out.append("")
    return "\n".join(out)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--archive", default="offsets", help="extracted offsets archive root")
    parser.add_argument("--repo", default=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
    parser.add_argument("--check", action="store_true", help="fail when the files are out of date")
    args = parser.parse_args()

    archive = load_archive(args.archive)
    rows, prints, meta = build_rows(archive)

    rust_path = os.path.join(args.repo, "core", "src", "targets.rs")
    cpp_path = os.path.join(args.repo, "native", "src", "generated", "PlatinumTargets.hpp")
    rust_text = emit_rust(rows, prints, meta)
    cpp_text = emit_cpp(rows, prints, meta)

    if args.check:
        stale = []
        for path, text in ((rust_path, rust_text), (cpp_path, cpp_text)):
            try:
                with open(path, "r", encoding="utf-8") as fh:
                    if fh.read() != text:
                        stale.append(path)
            except FileNotFoundError:
                stale.append(path)
        if stale:
            print("out of date: " + ", ".join(stale), file=sys.stderr)
            return 1
        print("target tables are current")
        return 0

    for path, text in ((rust_path, rust_text), (cpp_path, cpp_text)):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8") as fh:
            fh.write(text)
        print(f"wrote {path} ({len(text)} bytes)")
    print(f"{len(rows)} targets, {len(prints)} fingerprints")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
