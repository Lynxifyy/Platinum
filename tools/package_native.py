#!/usr/bin/env python3
"""Package the preload-native Platinum mod as a launcher-importable zip.

Layout expected by the native loader:
  manifest.json      type=preload-native, entry=libplatinum.so
  libplatinum.so     the arm64-v8a shared library
  icon.png           the mod icon

Usage:
  python3 tools/package_native.py --build build-arm64 --out dist
"""
from __future__ import annotations

import argparse
import hashlib
import json
import pathlib
import zipfile

ROOT = pathlib.Path(__file__).resolve().parents[1]
GAME_VERSION = "1.26.60.4"

# The launcher gates a mod on `minecraft_versions` with an exact string match or a `prefix*`
# (ModNativeLoader.matchesMinecraftVersionPattern). It compares against the version it resolved for
# the instance, which is not always spelled the way the archive spells it: the APK version name, a
# version code, or a file-name hint can each win, so 1.26.60.4 can arrive as 1.26.60, 1.26.60.04 or
# 26.60. Every one of those has to match, which is why the manifest carries wildcards.
PLAUSIBLE_VERSIONS = (
    "1.26.60",
    "1.26.60.4",
    "1.26.60.04",
    "26.60",
    "26.60.4",
    "1.26.60.4-beta",
)


def matches_minecraft_version(pattern: str, version: str) -> bool:
    pattern = (pattern or "").strip()
    version = (version or "").strip()
    if not pattern or not version:
        return False
    wildcard = pattern.find("*")
    if wildcard < 0:
        return version == pattern
    return version.startswith(pattern[:wildcard])


def check_minecraft_versions(patterns: list[str]) -> None:
    rejected = [
        version
        for version in PLAUSIBLE_VERSIONS
        if not any(matches_minecraft_version(pattern, version) for pattern in patterns)
    ]
    if rejected:
        raise SystemExit(
            "manifest minecraft_versions rejects "
            + ", ".join(rejected)
            + " (the launcher would skip the mod as incompatible)"
        )


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", default="build-arm64")
    parser.add_argument("--out", default="dist")
    args = parser.parse_args()

    build = (ROOT / args.build).resolve()
    out = (ROOT / args.out).resolve()
    library = build / "libplatinum.so"
    manifest = ROOT / "manifest.preload-native.json"
    icon = ROOT / "icon.png"

    missing = [str(p) for p in (library, manifest, icon) if not p.is_file()]
    if missing:
        raise SystemExit("missing required file(s): " + ", ".join(missing))

    data = json.loads(manifest.read_text(encoding="utf-8"))
    data["entry"] = "libplatinum.so"
    data["icon"] = "icon.png"
    data.setdefault("abi", "arm64-v8a")
    data.setdefault("game_version", GAME_VERSION)
    data.setdefault("minecraft_versions", [GAME_VERSION])
    check_minecraft_versions(data["minecraft_versions"])

    out.mkdir(parents=True, exist_ok=True)
    archive = out / f"Platinum-{GAME_VERSION}-native.zip"
    if archive.exists():
        archive.unlink()

    with zipfile.ZipFile(archive, "w", compression=zipfile.ZIP_DEFLATED,
                         compresslevel=9) as zf:
        zf.writestr("manifest.json", json.dumps(data, indent=2) + "\n")
        zf.write(library, "libplatinum.so")
        zf.write(icon, "icon.png")

    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    checksum = archive.with_suffix(archive.suffix + ".sha256")
    checksum.write_text(f"{digest}  {archive.name}\n", encoding="utf-8")

    print(f"{archive}  {archive.stat().st_size} bytes")
    print(f"sha256 {digest}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
