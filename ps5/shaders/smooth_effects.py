#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Writes a copy of the shader cache with smoother motion blur, glow and colours.

The motion blur takes 24 samples instead of 5 and is shorter: it was made for 30 frames a second. Its
reach is limited, most of all on characters. The blur of glows and distant
backgrounds fills the gaps that a higher resolution leaves between its samples.
The finished picture is dithered, so soft skies have no visible steps.

smooth_effects.py --shadergen TOOL --game FOLDER --scan-cache FILE --original FILE --out FILE
"""
import argparse
import concurrent.futures
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).parent
FETCH = "= tfetch2D(s0_Texture2DDescriptorIndex, s0_SamplerDescriptorIndex, "


def replace_between(source, first, after, replacement):
    if source.count(first) != 1 or source.count(after) != 1 or source.index(first) > source.index(after):
        sys.exit("a shader is not the expected one")
    return source[:source.index(first)] + replacement + source[source.index(after):]


def smooth_motion_blur(source):
    return replace_between(source, "\tr7.xyzw = r9.yxxy * r5.zzww + r1.wzzw;",
                           "\tr1.xyz = r0.xyz * r1.xxx + -r3.xyz;",
                           (HERE / "motion_blur.hlsl").read_text())


def smooth_glow(source):
    source = replace_between(source, f"\tr6.xyzw {FETCH}r1.xy, float2(0, 0)).xyzw;",
                             "\tr9.xyzw = C(3).zwwz > r1.wzyx;",
                             (HERE / "glow_blur.hlsl").read_text())
    anchor = "float2 getWeights2D("
    if source.count(anchor) != 1:
        sys.exit("a shader is not the expected one")
    return source.replace(anchor, (HERE / "wide_tap.hlsl").read_text() + anchor)


def dither(source):
    anchor = "\toC0.xyz = r1.xyz * C(0).xxx;\n"
    if source.count(anchor) != 1:
        sys.exit("a shader is not the expected one")
    return source.replace(anchor, anchor + (HERE / "dither.hlsl").read_text())


SHADERS = {
    "5895E5B094FCD371": smooth_motion_blur,
    "B4E8A24704C01848": smooth_glow,
    "2E571939E5C4F114": dither,
}
SPIRV_MAGIC = b"\x03\x02\x23\x07"
FORMAT_VERSION = 12
HEADER = struct.Struct("<4sIII")
ENTRY = struct.Struct("<QQ12I")
EXACT_HASH, NORMALIZED_HASH, FLAGS, SPEC_CONSTANTS, OFFSET, SIZE = range(6)
TEXTURE_SLOTS, BOOLS, OUTPUTS = 7, 8, 9


def read_cache(path):
    data = path.read_bytes()
    magic, version, count, _ = HEADER.unpack_from(data)
    if magic != b"MSHC" or version != FORMAT_VERSION:
        sys.exit(f"{path} is not a version {FORMAT_VERSION} shader cache")
    first_blob = HEADER.size + ENTRY.size * count
    entries = [list(entry) for entry in ENTRY.iter_unpack(data[HEADER.size:first_blob])]
    return entries, bytearray(data[first_blob:])


def write_cache(path, entries, blobs):
    partial = path.with_name(path.name + ".part")
    with partial.open("wb") as file:
        file.write(HEADER.pack(b"MSHC", FORMAT_VERSION, len(entries), 0))
        for entry in entries:
            file.write(ENTRY.pack(*entry))
        file.write(blobs)
    partial.replace(path)


def translate(options, shader, smooth):
    with tempfile.TemporaryDirectory() as folder:
        return translate_in(options, shader, smooth, Path(folder))


def translate_in(options, shader, smooth, folder):
    command = [options.shadergen, "--game", options.game, "--scan-cache", options.scan_cache,
               "--only", shader, "--jobs", "1", "--out", folder / "shader.mshc"]
    subprocess.run(command + ["--hlsl", folder], check=True, stdout=subprocess.DEVNULL)
    source = folder / f"ps_{shader}.hlsl"
    edited = folder / "smooth.hlsl"
    edited.write_text(smooth(source.read_text()))
    environment = dict(os.environ, MANTRA_HLSL_PATCH_FILE=str(edited))
    subprocess.run(command, check=True, stdout=subprocess.DEVNULL, env=environment)
    entries, blobs = read_cache(folder / "shader.mshc")
    entry = next((e for e in entries if e[EXACT_HASH] == int(shader, 16) and e[SIZE]), None)
    if entry is None:
        sys.exit(f"the new shader {shader} did not compile")
    return entry, blobs[entry[OFFSET]:entry[OFFSET] + entry[SIZE]]


def replace_shader(entries, blobs, new, code):
    if code[:4] != SPIRV_MAGIC:
        sys.exit("a new shader is not SPIR-V")
    old = next((e for e in entries if e[EXACT_HASH] == new[EXACT_HASH]), None)
    if old is None:
        sys.exit("the shader cache lacks a shader to replace")
    if any(old[field] != new[field] for field in (NORMALIZED_HASH, FLAGS, TEXTURE_SLOTS)):
        sys.exit("a new shader does not take the old one's place")
    blobs += bytes(-len(blobs) % 16)
    old[OFFSET], old[SIZE] = len(blobs), len(code)
    for field in (SPEC_CONSTANTS, BOOLS, OUTPUTS):
        old[field] = new[field]
    blobs += code


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    for name in ("shadergen", "game", "scan-cache", "original", "out"):
        parser.add_argument("--" + name, type=Path, required=True)
    options = parser.parse_args()
    entries, blobs = read_cache(options.original)
    with concurrent.futures.ThreadPoolExecutor() as pool:
        results = pool.map(lambda item: translate(options, *item), SHADERS.items())
    for new, code in results:
        replace_shader(entries, blobs, new, code)
    write_cache(options.out, entries, blobs)


if __name__ == "__main__":
    main()
