# SPDX-License-Identifier: GPL-3.0-or-later
"""Measure scene agreement in a surface_replay directory. JSON to stdout only.

A positive result describes scene-scale luminance structure on supported opaque
surfaces. Local UI, transparency and missing eye colors can remain undetected.
The caller supplies synchronized, correctly identified views and color formats.
"""

import argparse
import json
import math
import mmap
import struct
import sys
from collections import Counter
from contextlib import ExitStack
from pathlib import Path


COLUMNS, ROWS = 24, 14
LUMA = (0.2126, 0.7152, 0.0722)
FLOAT = struct.Struct("<f")
RGB_HALF = struct.Struct("<3e")


def decode_srgb(code):
    value = code / 255.0
    return value / 12.92 if value <= 0.04045 else ((value + 0.055) / 1.055) ** 2.4


LINEAR = tuple(decode_srgb(i) for i in range(256))


def dimensions(directory):
    with (directory / "size.txt").open("rb") as source:
        text = source.read(129)
    fields = text.split()
    if len(text) > 128 or len(fields) != 4 or not all(field.isdigit() for field in fields):
        raise ValueError("size.txt must contain four decimal dimensions")
    values = tuple(map(int, fields))
    if not all(1 <= n <= 16384 for n in values):
        raise ValueError("texture extents must be 1..16384")
    return values


def read_constants(directory, sizes):
    with (directory / "constants.bin").open("rb") as source:
        data = source.read(481)
    if len(data) != 480:
        raise ValueError("expected 480 bytes in constants.bin")
    width, height, ew, eh, stored, frame, left, right = struct.unpack_from("<8I", data)
    if (width, height, ew, eh) != sizes:
        raise ValueError("size.txt disagrees with constants.bin")
    if stored not in (0, 1):
        raise ValueError("stored acceptance must be 0 or 1")
    terms = [struct.unpack_from("<2f", data, 32 + 16*i) for i in range(3)]
    if not all(math.isfinite(a) and a > 0 and math.isfinite(b) for a, b in terms):
        raise ValueError("invalid reverse-depth coefficients")
    # Six row-major clip-to-clip matrices begin at byte 80. The two forward
    # matrices from the primary to the eyes are entries 4 and 5.
    matrices = [struct.unpack_from("<16f", data, 80 + 64*i) for i in (4, 5)]
    if not all(math.isfinite(value) for matrix in matrices for value in matrix):
        raise ValueError("invalid primary-to-eye matrix")
    primary = struct.unpack_from("<I", data, 472)[0]
    return stored, (frame, primary, left, right), terms, matrices


def map_plane(stack, path, expected):
    file = stack.enter_context(path.open("rb"))
    if file.seek(0, 2) != expected:
        raise ValueError(f"{path.name}: expected {expected} bytes")
    return stack.enter_context(mmap.mmap(file.fileno(), 0, access=mmap.ACCESS_READ))


def axial(depth, terms):
    if not (0 < depth <= 1):
        return None
    a, b = terms
    if depth + b <= 0:
        return None
    value = a / (depth + b)
    return value if 0.1 < value < 3000 else None


class View:
    def __init__(self, stack, directory, name, size, terms):
        self.width, self.height = size
        self.terms = terms
        pixels = self.width * self.height
        self.depth = map_plane(stack, directory / (name + ".f32"), 4 * pixels)
        primary = name == "main"
        suffix, stride = (".raw", 4) if primary else (".rgba16f", 8)
        self.color = map_plane(stack, directory / (name + suffix), stride * pixels)

    def sample_depth(self, x, y):
        return FLOAT.unpack_from(self.depth, 4 * (y * self.width + x))[0]

    def continuous(self, x, y, center_z, step):
        if not (step <= x < self.width-step and step <= y < self.height-step):
            return False
        tolerance = max(0.05, 0.02 * center_z)
        for dx, dy in ((-step, 0), (step, 0), (0, -step), (0, step)):
            neighbor = axial(self.sample_depth(x+dx, y+dy), self.terms)
            if neighbor is None or abs(neighbor-center_z) > tolerance:
                return False
        return True

    def primary_luma(self, x, y):
        index = 4 * (y*self.width + x)
        rgb = self.color[index:index+3]
        if max(rgb) < 9 or min(rgb) > 245:
            return None
        return sum(weight * LINEAR[c] for weight, c in zip(LUMA, rgb))

    def eye_luma(self, primary_clip, matrix):
        c = [sum(primary_clip[i] * matrix[4*i+j] for i in range(4)) for j in range(4)]
        if c[3] <= 0:
            return None
        target_z = axial(c[2] / c[3], self.terms)
        if target_z is None:
            return None
        x = math.floor((1 + c[0]/c[3]) * self.width / 2)
        y = math.floor((1 - c[1]/c[3]) * self.height / 2)
        if not (2 <= x < self.width-2 and 2 <= y < self.height-2):
            return None
        z = axial(self.sample_depth(x, y), self.terms)
        if z is None or abs(z-target_z) > max(.05, .02*target_z) or not self.continuous(x, y, z, 2):
            return None
        rgb = RGB_HALF.unpack_from(self.color, 8*(y*self.width+x))
        if not all(math.isfinite(v) and v >= 0 for v in rgb):
            return None
        return sum(weight*v for weight, v in zip(LUMA, rgb))


def sample_sites(main, eyes, matrices):
    sites, rejected = {}, Counter()
    for j in range(ROWS):
        for i in range(COLUMNS):
            # Mask the outer frame, status strip and usual subtitle strip.
            x = math.floor((.08 + .84*(i+.5)/COLUMNS) * main.width)
            y = math.floor((.17 + .60*(j+.5)/ROWS) * main.height)
            depth = main.sample_depth(x, y)
            z = axial(depth, main.terms)
            if z is None or not main.continuous(x, y, z, 3):
                rejected["main_depth_or_boundary"] += 1
                continue
            clip = (2*(x+.5)/main.width - 1, 1 - 2*(y+.5)/main.height, depth, 1)
            left, right = (eye.eye_luma(clip, m) for eye, m in zip(eyes, matrices))
            if left is None or right is None:
                rejected["eye_depth_or_boundary"] += 1
                continue
            primary = main.primary_luma(x, y)
            if primary is None or min(left, right) <= 2**-16:
                rejected["black_or_unusable"] += 1
                continue
            sample = tuple(map(math.log2, (primary, left, right)))
            if abs(sample[1]-sample[2]) > 1:
                rejected["eye_luminance_disagreement"] += 1
                continue
            sites[i, j] = sample
    return sites, dict(rejected)


def ranks(values):
    order = sorted(range(len(values)), key=values.__getitem__)
    result = [0.0] * len(order)
    i = 0
    while i < len(order):
        j = i+1
        while j < len(order) and values[order[j]] == values[order[i]]:
            j += 1
        for index in order[i:j]:
            result[index] = (i+j-1) / 2
        i = j
    return result


def rank_correlation(a, b):
    if len(a) < 4:
        return None
    center = (len(a)-1) / 2
    ar = [v-center for v in ranks(a)]
    br = [v-center for v in ranks(b)]
    denom = math.sqrt(sum(v*v for v in ar) * sum(v*v for v in br))
    return sum(x*y for x, y in zip(ar, br)) / denom if denom else None


def score(sites):
    quadrants = [[0, 0] for _ in range(4)]
    directions = [0, 0]
    for (i, j), sample in sites.items():
        quadrant = int(i >= COLUMNS//2) + 2*int(j >= ROWS//2)
        for axis, neighbor in enumerate(((i+1, j), (i, j+1))):
            other = sites.get(neighbor)
            if other is None:
                continue
            m, l, r = (b-a for a, b in zip(sample, other))
            if min(abs(m), abs(l), abs(r)) < .25 or l*r <= 0:
                continue
            quadrants[quadrant][0] += int(m*l > 0)
            quadrants[quadrant][1] += 1
            directions[axis] += 1
    good = sum(q[0] for q in quadrants)
    total = sum(directions)
    primary = [s[0] for s in sites.values()]
    rho = {label: rank_correlation(primary, [s[index] for s in sites.values()])
           for index, label in ((1, "l"), (2, "r"))}
    allow = (len(sites) >= 64 and total >= 24 and min(directions) >= 6
             and good*100 >= 80*total
             and all(count >= 3 and matches*100 >= 60*count for matches, count in quadrants))
    return {"allow": allow, "comparable_sites": len(sites), "strong_edges": total,
            "matching_edges": good, "agreement": good/total if total else None,
            "directions": directions, "quadrants": quadrants, "rho": rho}


def evaluate(directory):
    sizes = dimensions(directory)
    stored, stamps, terms, matrices = read_constants(directory, sizes)
    with ExitStack() as stack:
        main = View(stack, directory, "main", sizes[:2], terms[0])
        eyes = [View(stack, directory, name, sizes[2:], terms[i])
                for i, name in enumerate(("left", "right"), 1)]
        sites, rejected = sample_sites(main, eyes, matrices)
    result = score(sites)
    result["rejections"] = rejected
    result["stamps"] = dict(zip(("frame", "primary", "left", "right"), stamps))
    result["synchronized"] = stamps[0] != 0 and len(set(stamps)) == 1
    result["scene_agreement"] = result["allow"]
    result["allow"] = result["synchronized"] and result["scene_agreement"]
    result["stored_acceptance"] = bool(stored)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input_directory", type=Path, help="directory containing size.txt and six replay surfaces")
    args = parser.parse_args()
    try:
        report = evaluate(args.input_directory)
    except (OSError, ValueError) as error:
        parser.exit(2, f"Invalid replay: {error}\n")
    print(json.dumps(report, indent=2, allow_nan=False))
    return 0


if __name__ == "__main__":
    sys.exit(main())
