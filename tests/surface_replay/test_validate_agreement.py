# SPDX-License-Identifier: GPL-3.0-or-later
"""Run with python -B -m unittest discover -s . -p test_validate_agreement.py."""

import json
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from validate_agreement import LINEAR, evaluate


IDENTITY = (1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1)


def fixture(folder, *, reverse=False, black=False, stored=0, stamps=(1, 1, 1, 1)):
    width, height = 144, 112
    count = width * height
    (folder / "size.txt").write_text(f"{width} {height} {width} {height}\n", encoding="ascii")
    frame, primary, left, right = stamps
    header = struct.pack("<8I", width, height, width, height, stored, frame, left, right)
    depth_terms = struct.pack("<4f", .1, 0, 0, 0) * 3
    matrices = struct.pack("<16f", *IDENTITY) * 6
    parameters = struct.pack("<ffII", 1., .72, primary, 0)
    (folder / "constants.bin").write_bytes(header + depth_terms + matrices + parameters)
    for eye in ("main", "left", "right"):
        (folder / (eye + ".f32")).write_bytes(struct.pack("<f", .04) * count)

    # Deterministic two-dimensional texture. Each neighboring grid pair sees
    # independent contrast. Reversing only the primary inverts every gradient.
    primary_rgb, hdr = bytearray(), bytearray()
    for y in range(height):
        for x in range(width):
            code = (17*x + 29*y + (x*y) % 37) % 177 + 32
            primary_code = 255-code if reverse else code
            primary_rgb.extend((primary_code, primary_code, primary_code, 255))
            value = 0 if black else LINEAR[code]
            hdr.extend(struct.pack("<4e", value, value, value, 1))
    (folder / "main.raw").write_bytes(primary_rgb)
    for eye in ("left", "right"):
        (folder / (eye + ".rgba16f")).write_bytes(hdr)


class AgreementTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder = Path(temp.name)

    def test_approve_without_trusting_stored_flag(self):
        fixture(self.folder)
        report = evaluate(self.folder)
        self.assertTrue(report["allow"])
        self.assertFalse(report["stored_acceptance"])
        self.assertEqual(report["comparable_sites"], 24*14)
        self.assertEqual(report["matching_edges"], report["strong_edges"])
        self.assertGreaterEqual(min(report["directions"]), 6)

    def test_deny_inverted_primary_despite_stored_approval(self):
        fixture(self.folder, reverse=True, stored=1)
        report = evaluate(self.folder)
        self.assertFalse(report["allow"])
        self.assertTrue(report["stored_acceptance"])
        self.assertGreaterEqual(report["strong_edges"], 24)
        self.assertEqual(report["matching_edges"], 0)

    def test_deny_unobservable_eye_images(self):
        fixture(self.folder, black=True)
        report = evaluate(self.folder)
        self.assertFalse(report["allow"])
        self.assertEqual(report["rejections"]["black_or_unusable"], 24*14)
        self.assertIsNone(report["agreement"])

    def test_stale_primary_is_vetoed_independently_of_scores(self):
        fixture(self.folder, stamps=(15, 14, 15, 15))
        report = evaluate(self.folder)
        self.assertTrue(report["scene_agreement"])
        self.assertFalse(report["synchronized"])
        self.assertFalse(report["allow"])

    def test_projection_out_of_bounds_rejects_all_sites(self):
        fixture(self.folder)
        path = self.folder / "constants.bin"
        constants = bytearray(path.read_bytes())
        # A row-vector translation of +3 NDC in the last matrix (main to right).
        struct.pack_into("<f", constants, 80 + 5*64 + 12*4, 3)
        path.write_bytes(constants)
        report = evaluate(self.folder)
        self.assertEqual(report["rejections"]["eye_depth_or_boundary"], 24*14)
        self.assertFalse(report["allow"])

    def test_short_eye_file_reports_invalid_input(self):
        fixture(self.folder)
        (self.folder / "left.rgba16f").write_bytes(b"")
        with self.assertRaisesRegex(ValueError, r"left\.rgba16f"):
            evaluate(self.folder)

    def test_cli_prints_json_and_leaves_inputs_alone(self):
        fixture(self.folder)
        before = {p.name: (p.stat().st_size, p.stat().st_mtime_ns) for p in self.folder.iterdir()}
        script = Path(__file__).with_name("validate_agreement.py")
        process = subprocess.run([sys.executable, "-B", str(script), str(self.folder)],
                                 check=True, capture_output=True, text=True)
        self.assertTrue(json.loads(process.stdout)["allow"])
        self.assertEqual(process.stderr, "")
        after = {p.name: (p.stat().st_size, p.stat().st_mtime_ns) for p in self.folder.iterdir()}
        self.assertEqual(before, after)


if __name__ == "__main__":
    unittest.main()
