#!/usr/bin/env bash
# Build Platinum as an arm64-v8a .universe package.
# Requires cmake and an Android NDK r26+ (set ANDROID_NDK_HOME).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
: "${ANDROID_NDK_HOME:?Set ANDROID_NDK_HOME to your Android NDK r26+ path}"

BUILD_DIR="${BUILD_DIR:-$ROOT/build-arm64}"
PKG_DIR="${PKG_DIR:-$ROOT/pkg}"
OUT="${OUT:-$ROOT/Platinum-1.26.60.4.universe}"

command -v cmake >/dev/null || { echo "cmake not found" >&2; exit 1; }

cmake -S "$ROOT" -B "$BUILD_DIR" \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a \
  -DANDROID_PLATFORM=android-28 \
  -DCMAKE_BUILD_TYPE=Release \
  -DPLATINUM_BUILD_NATIVE_MOD=OFF \
  -DPLATINUM_BUILD_UNIVERSE=ON

cmake --build "$BUILD_DIR" -j"$(nproc)"

STRIP="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip"
if [ -x "$STRIP" ]; then
  "$STRIP" --strip-unneeded "$BUILD_DIR/libplatinum_universe.so"
fi

"$ROOT/tools/check_universe_exports.sh" "$BUILD_DIR/libplatinum_universe.so"

rm -rf "$PKG_DIR"
mkdir -p "$PKG_DIR/lib"
cp "$BUILD_DIR/libplatinum_universe.so" "$PKG_DIR/lib/libplatinum.so"
cp "$ROOT/manifest.json" "$ROOT/icon.png" "$PKG_DIR/"
cp -r "$ROOT/assets" "$PKG_DIR/"

rm -f "$OUT"
if command -v zip >/dev/null; then
  (cd "$PKG_DIR" && zip -r -X "$OUT" . >/dev/null)
else
  python3 - "$PKG_DIR" "$OUT" <<'PY'
import os, sys, zipfile
src, out = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as archive:
    for root, _, files in os.walk(src):
        for name in files:
            path = os.path.join(root, name)
            archive.write(path, os.path.relpath(path, src))
PY
fi
echo "Built $OUT"
