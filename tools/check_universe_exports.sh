#!/usr/bin/env bash
# Fails unless the given shared library exports the three .universe ABI entry points.
set -euo pipefail

so="${1:?usage: check_universe_exports.sh <path-to-libplatinum.so>}"
[ -f "$so" ] || { echo "not found: $so" >&2; exit 1; }

nm_tool="${NM:-nm}"
if ! command -v "$nm_tool" >/dev/null; then
  nm_tool="llvm-nm"
fi
command -v "$nm_tool" >/dev/null || { echo "no nm/llvm-nm available" >&2; exit 1; }

symbols="$("$nm_tool" -D --defined-only "$so" | awk '{print $NF}')"

missing=0
for sym in universe_init universe_tick universe_shutdown; do
  if ! grep -qx "$sym" <<<"$symbols"; then
    echo "missing export: $sym" >&2
    missing=1
  fi
done

if [ "$missing" -ne 0 ]; then
  echo "ABI export check failed for $so" >&2
  exit 1
fi

echo "ABI exports OK: universe_init, universe_tick, universe_shutdown"
