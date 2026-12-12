# SPDX-License-Identifier: GPL-3.0-or-later
"""Run the isolated stereo replay with a shared edge weight for both eyes."""

import argparse
from array import array
import json
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile

from validate_agreement import dimensions, evaluate

HERE = Path(__file__).resolve().parent


def mask(path, count, maximum):
    with path.open("rb") as file:
        flags = array("I")
        flags.fromfile(file, count)
        if file.read(1) or any(value > maximum for value in flags):
            raise ValueError(f"Invalid flags in {path.name}")
    return flags


def run(executable, source, output, *, hardware=False):
    source, output = source.resolve(), output.absolute()
    if output.exists():
        raise FileExistsError(output)
    scene = evaluate(source)
    if not scene["allow"] or not scene["stored_acceptance"]:
        raise ValueError("Stored permission and independent scene agreement are required")
    mw, mh, ew, eh = dimensions(source)
    if mw > ew or mh > eh:
        raise ValueError("The primary raster must fit inside the eye raster")
    output.parent.mkdir(parents=True, exist_ok=True)

    def dispatch(name, inputs, results):
        args = [str(executable.resolve()), str(HERE / (name + ".hlsl")), str(inputs), str(results)]
        if hardware:
            args.append("--hardware")
        subprocess.run(args, check=True)

    with tempfile.TemporaryDirectory(prefix=".shared-replay-", dir=output.parent) as tmp:
        scratch = Path(tmp)
        provisional = scratch / "provisional"
        dispatch("restore", source, provisional)
        flags = mask(provisional / "flags.u32", ew * eh, 3)
        packed = scratch / "packed"
        packed.mkdir()
        (packed / "size.txt").write_text(f"{ew} {eh} {ew} {eh}\n", encoding="ascii")
        constants = bytearray((source / "constants.bin").read_bytes())
        # The driver uses the texture extent; the work shaders still need the
        # viewport extent for projection and depth. They use the reserved word.
        struct.pack_into("<2I", constants, 0, ew, eh)
        struct.pack_into("<I", constants, 476, mw | (mh << 16))
        (packed / "constants.bin").write_bytes(constants)
        for eye in ("left", "right"):
            shutil.copyfile(source / f"{eye}.f32", packed / f"{eye}.f32")
            shutil.copyfile(provisional / f"{eye}.rgba16f", packed / f"{eye}.rgba16f")
        pad = bytes(4 * (ew - mw))
        with (source / "main.f32").open("rb") as depth, (packed / "main.f32").open("wb") as full:
            for _ in range(mh):
                full.write(depth.read(4 * mw))
                full.write(pad)
            full.truncate(4 * ew * eh)
        rgba = bytearray(ew * eh * 4)
        rgba[0::4] = bytes(255 if value & 1 else 0 for value in flags)
        rgba[1::4] = bytes(255 if value & 2 else 0 for value in flags)
        (packed / "main.raw").write_bytes(rgba)
        support = scratch / "support"
        dispatch("shared_support", packed, support)
        coverage = mask(support / "flags.u32", ew * eh, 1)
        rgba[2::4] = bytes(255 if value else 0 for value in coverage)
        (packed / "main.raw").write_bytes(rgba)
        final = scratch / "result"
        dispatch("shared_blend", packed, final)
        scene["shared_reference_sites"] = sum(coverage)
        (final / "scene_check.json").write_text(json.dumps(scene, indent=2) + "\n", encoding="utf-8")
        final.rename(output)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--hardware", action="store_true")
    args = parser.parse_args()
    try:
        run(args.executable, args.source, args.output, hardware=args.hardware)
    except (EOFError, OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(2, f"Shared replay failed. {error}\n")


if __name__ == "__main__":
    main()
