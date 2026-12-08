#!/usr/bin/env bash
# Build Platinum as an arm64-v8a preload-native mod and package the zip.
# Requires cmake, cargo (rustup) and an Android NDK r27+ (set ANDROID_NDK_HOME).
# The Rust core is cross-compiled by CMake; run `rustup target add aarch64-linux-android` once.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
: "${ANDROID_NDK_HOME:?Set ANDROID_NDK_HOME to your Android NDK r27+ path}"

BUILD_DIR="${BUILD_DIR:-$ROOT/build-arm64}"

command -v cmake >/dev/null || { echo "cmake not found" >&2; exit 1; }
command -v cargo >/dev/null || { echo "cargo not found (install rustup)" >&2; exit 1; }

cmake -S "$ROOT" -B "$BUILD_DIR" \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a \
  -DANDROID_PLATFORM=android-28 \
  -DCMAKE_BUILD_TYPE=Release \
  -DPLATINUM_BUILD_NATIVE_MOD=ON \
  -DPLATINUM_BUILD_LEGACY=OFF

cmake --build "$BUILD_DIR" -j"$(nproc)"

STRIP="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip"
if [ -x "$STRIP" ]; then
  "$STRIP" --strip-unneeded "$BUILD_DIR/libplatinum.so"
fi

python3 "$ROOT/tools/package_native.py" --build "$BUILD_DIR" --out "$ROOT/dist"
