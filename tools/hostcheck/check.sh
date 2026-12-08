#!/usr/bin/env bash
# Host syntax check for the native mod.
#
# The mod only builds for Android: it needs the NDK, JNI and libEGL/libGLESv2. That makes a typo
# cheap to miss and expensive to find on a phone. This check compiles every translation unit with
# the host compiler against two minimal stubs (android/log.h and jni.h) and the SDK headers, so a
# broken include, a missing member or a signature drift fails in seconds.
#
# It is a syntax and semantic check, not a link: the pl:: and libEGL symbols stay unresolved.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
STUBS="$ROOT/tools/hostcheck/stubs"
CXX="${CXX:-g++}"

status=0
for source in "$ROOT"/native/src/*.cpp; do
  printf '== %s\n' "${source#"$ROOT"/}"
  if ! "$CXX" -std=c++20 -fsyntax-only -Wall -Wextra -Wpedantic \
      -I "$ROOT/native/include" -I "$ROOT/native/src" -I "$STUBS" "$source"; then
    status=1
  fi
done
exit "$status"
