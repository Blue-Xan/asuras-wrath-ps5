#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Usage: check_link.py <linked elf> | --sources"""
import pathlib
import re
import subprocess
import sys

REPO = pathlib.Path(__file__).resolve().parent.parent


def read(path):
    return path.read_text(encoding="utf-8", errors="replace")


def check_table():
    exported = set()
    for path in (REPO / "src/mantra_renderer").glob("*"):
        if path.suffix in (".h", ".cpp"):
            exported |= set(re.findall(
                r'^(?:MANTRA_EXPORT|extern "C" REX_GPU_PLUGIN_EXPORT)\s+[\w:*\s]+?\b(mantra_\w+)\(',
                read(path), re.M))
    table = set(re.findall(r'\{"(mantra_\w+)", Address\(&\1\)\}',
                           read(REPO / "src/platform/platform_ps5.cpp")))
    problems = [f"exported by the renderer, not in the table: {n}" for n in exported - table]
    problems += [f"in the table, not exported: {n}" for n in table - exported]
    if not exported:
        problems.append("found no renderer exports: has render_scale.h changed?")
    print(f"renderer functions: {len(exported)} exported, {len(table)} in the table")
    return problems


def hooks():
    found = {}
    for path in sorted((REPO / "src/game").glob("*.cpp")):
        text = read(path)
        names = re.findall(r'extern "C" REX_FUNC\((sub_[0-9A-F]{8})\)', text)
        for macro in re.findall(r'#define (\w+)\(addr[^)]*\)(?:.*\\\n)*?.*extern "C" REX_FUNC\(addr\)',
                                text):
            names += re.findall(rf"^{macro}\((sub_[0-9A-F]{{8}})", text, re.M)
        for name in names:
            found[name] = path.name
    return found


def check_hooks(elf):
    symbols = {}
    listing = subprocess.run(["nm", elf], check=True, capture_output=True, text=True).stdout
    for line in listing.splitlines():
        parts = line.split()
        if len(parts) == 3:
            symbols[parts[2]] = (parts[0], parts[1])
    problems = []
    for name, source in hooks().items():
        own, original = symbols.get(name), symbols.get("__imp__" + name)
        if not own or not original:
            problems.append(f"{name} ({source}): not in the ELF's symbols")
        elif own[0] == original[0] or own[1] in "wW":
            problems.append(f"{name} ({source}): still the recompiled function, not the hook")
    return problems


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    problems = check_table()
    found = hooks()
    print(f"guest functions replaced: {len(found)}")
    if len(found) < 18:
        problems.append(f"expected at least 18 guest hooks in src/game, found {len(found)}")
    if sys.argv[1] != "--sources":
        problems += check_hooks(sys.argv[1])
    for problem in problems:
        print("PROBLEM", problem, file=sys.stderr)
    raise SystemExit(1 if problems else 0)


main()
