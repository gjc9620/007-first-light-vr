# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise all three replay shaders with synthetic surfaces on WARP."""

import json
from pathlib import Path
import struct
import sys
import tempfile

from shared_reference import run
from test_validate_agreement import fixture
from validate_agreement import dimensions


def check(predicate, reason):
    if not predicate:
        raise RuntimeError(reason)


def qualified_patch(executable, root, scale):
    source = root / "input"
    source.mkdir(parents=True)
    fixture(source, stored=1)
    width, height, _, _ = dimensions(source)
    color = bytearray((source / "main.raw").read_bytes())
    eyes = [bytearray((source / f"{eye}.rgba16f").read_bytes()) for eye in ("left", "right")]
    for y in range(30, 79):
        for x in range(45, 100):
            i = y * width + x
            color[i * 4:i * 4 + 3] = bytes([60]) * 3
            for eye, alpha in zip(eyes, (0x3900, 0x37FF)):
                struct.pack_into("<4H", eye, i * 8, 0, 0, 0, alpha)
    (source / "main.raw").write_bytes(color)
    for name, eye in zip(("left", "right"), eyes):
        (source / f"{name}.rgba16f").write_bytes(eye)
    ew, eh = width * scale, height * scale
    if scale != 1:
        (source / "size.txt").write_text(f"{width} {height} {ew} {eh}\n", encoding="ascii")
        constants = bytearray((source / "constants.bin").read_bytes())
        struct.pack_into("<2I", constants, 8, ew, eh)
        (source / "constants.bin").write_bytes(constants)
        for i, name in enumerate(("left", "right")):
            pixels = eyes[i]
            expanded = bytearray()
            for y in range(height):
                row = b"".join(pixels[n * 8:n * 8 + 8] * scale
                               for n in range(y * width, (y + 1) * width))
                expanded.extend(row * scale)
            eyes[i] = expanded
            (source / f"{name}.rgba16f").write_bytes(expanded)
            (source / f"{name}.f32").write_bytes(struct.pack("<f", .04) * (ew * eh))
    out = root / "result"
    run(executable, source, out)
    flags = struct.unpack(f"<{ew * eh}I", (out / "flags.u32").read_bytes())
    check(flags.count(3) > 1000, "too few binocular samples")
    check(set(flags) == {0, 3}, "asymmetric weighting with identical geometry")
    check(flags[54 * scale * ew + 70 * scale] == 3, "opaque patch center must be estimated")
    check(flags[54 * scale * ew + 45 * scale] == 0, "weight should taper to zero at boundary")
    left, right = [(out / f"{name}.rgba16f").read_bytes() for name in ("left", "right")]
    for i, flag in enumerate(flags):
        start = i * 8
        check(left[start:start + 6] == right[start:start + 6], "binocular colors disagree")
        for src, final in zip(eyes, (left, right)):
            check(src[start + 6:start + 8] == final[start + 6:start + 8], "alpha changed")
            check(flag != 0 or src[start:start + 6] == final[start:start + 6], "unmarked RGB changed")
            check(flag == 0 or src[start:start + 6] == bytes(6), "native nonzero source changed")
    report = json.loads((out / "scene_check.json").read_text(encoding="utf-8"))
    check(report["allow"] and report["shared_reference_sites"] * scale ** 2 >= flags.count(3), "missing verified support")
    for name, eye in zip(("left", "right"), eyes):
        check((source / f"{name}.rgba16f").read_bytes() == eye, "input was modified")


def rejected_scene(executable, root):
    source = root / "stale"
    source.mkdir()
    fixture(source, stored=1, stamps=(8, 7, 8, 8))
    dest = root / "rejected"
    try:
        run(executable, source, dest)
    except ValueError as error:
        check("independent scene agreement" in str(error), "unexpected rejection")
    else:
        raise RuntimeError("stale primary did not fail closed")
    check(not dest.exists(), "rejected scene published results")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as scratch:
        qualified_patch(Path(sys.argv[1]), Path(scratch) / "same-size", 1)
        qualified_patch(Path(sys.argv[1]), Path(scratch) / "high-res-eyes", 2)
        rejected_scene(Path(sys.argv[1]), Path(scratch))
