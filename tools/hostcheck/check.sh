#!/usr/bin/env bash
# Host checks for the native mod.
#
# The mod only builds for Android: it needs the NDK, JNI and libEGL/libGLESv2. That makes a typo
# cheap to miss and expensive to find on a phone. This script has two stages.
#
#   1. Syntax. Every translation unit is compiled with the host compiler against two minimal stubs
#      (android/log.h and jni.h) and the SDK headers, so a broken include, a missing member or a
#      signature drift fails in seconds.
#   2. Lifecycle (--lifecycle). The Rust core is built for the host, the mod is linked against it
#      plus stand-ins for the SDK, and load/enable/disable/unload are run for real. That exercises
#      the whole C ABI, the catalogue-to-schema translation and the teardown path with no device.
#
# Usage:
#   ./tools/hostcheck/check.sh
#   ./tools/hostcheck/check.sh --lifecycle
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
STUBS="$ROOT/tools/hostcheck/stubs"
CXX="${CXX:-g++}"
CXXFLAGS=(-std=c++20 -Wall -Wextra -Wpedantic -I "$ROOT/native/include" -I "$ROOT/native/src" -I "$STUBS")

echo "== catalogue coverage"
python3 "$ROOT/tools/hostcheck/catalog_coverage.py"

status=0
for source in "$ROOT"/native/src/*.cpp; do
  printf '== syntax %s\n' "${source#"$ROOT"/}"
  if ! "$CXX" "${CXXFLAGS[@]}" -fsyntax-only "$source"; then
    status=1
  fi
done
if [ "$status" -ne 0 ]; then
  exit "$status"
fi

if [ "${1:-}" != "--lifecycle" ]; then
  exit 0
fi

echo "== lifecycle harness"
BUILD="$(mktemp -d)"
trap 'rm -rf "$BUILD"' EXIT

cargo build --release --manifest-path "$ROOT/core/Cargo.toml"
CORE_LIB="$ROOT/core/target/release/libplatinum_core.a"
[ -f "$CORE_LIB" ] || { echo "missing $CORE_LIB" >&2; exit 1; }

objects=()
for source in "$ROOT"/native/src/*.cpp; do
  object="$BUILD/$(basename "${source%.cpp}").o"
  "$CXX" "${CXXFLAGS[@]}" -O1 -c "$source" -o "$object"
  objects+=("$object")
done
for extra in stubs main; do
  "$CXX" "${CXXFLAGS[@]}" -O1 -c "$ROOT/tools/hostcheck/lifecycle/$extra.cpp" -o "$BUILD/$extra.o"
  objects+=("$BUILD/$extra.o")
done

"$CXX" -o "$BUILD/platinum_lifecycle" "${objects[@]}" "$CORE_LIB" -ldl -lpthread -lm

export PLATINUM_CONFIG="$BUILD/config.json"
output="$("$BUILD/platinum_lifecycle")"
echo "$output"
if ! grep -q 'load=1 enable=1 disable=1 unload=1' <<<"$output"; then
  echo "lifecycle failed" >&2
  exit 1
fi
if ! grep -q 'schema accepted' <<<"$output"; then
  echo "the Mod Menu schema was not accepted" >&2
  exit 1
fi
echo "lifecycle OK"
