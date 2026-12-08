#!/usr/bin/env python3
"""Fail when the catalogue and the native shim disagree.

Platinum's claim is that every switch is wired. That claim is only true while each module id in
`core/src/catalog.rs` is referenced by the C++ shim, and while the shim does not read an id the
catalogue does not declare. This check enforces both directions with a text scan, which is enough
because ids are string literals on both sides.
"""
from __future__ import annotations

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
ID = r"platinum\.[a-z0-9_.]+"


def main() -> int:
    catalog = (ROOT / "core" / "src" / "catalog.rs").read_text(encoding="utf-8")
    modules = set(re.findall(r'^\s{4}m\(\n\s+"(' + ID + r')"', catalog, re.M))
    if not modules:
        print("no modules found in the catalogue", file=sys.stderr)
        return 1

    shim = ""
    for pattern in ("native/src/**/*.cpp", "native/src/**/*.hpp"):
        for path in ROOT.glob(pattern):
            shim += path.read_text(encoding="utf-8")
    used = {value for value in re.findall(r'"(' + ID + r')"', shim) if not value.endswith(".")}

    unwired = sorted(module for module in modules if module not in used)
    # Registered by the shim but deliberately outside the catalogue.
    known_extra = {"platinum.menu"}
    undeclared = sorted(used - modules - known_extra)

    for module in unwired:
        print(f"catalogue module with no implementation reference: {module}", file=sys.stderr)
    for module in undeclared:
        print(f"shim reads an id the catalogue does not declare: {module}", file=sys.stderr)

    if unwired or undeclared:
        return 1
    print(f"catalogue coverage OK: {len(modules)} modules, all referenced by the shim")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
