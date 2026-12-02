#!/usr/bin/env python3
"""Check the desktop-rendered binary against the MCU's compiled asset contract."""
import array
import hashlib
import json
from pathlib import Path
import re
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
REQUIRE_ASSETS = False


class TakuAssetContractTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.directory = ROOT / "assets/images/taku"
        required = [cls.directory / "manifest.json", cls.directory / "turntable.rgb565",
                    *(ROOT / "assets/models/taku" / name for name in
                      ("body.glb", "kinematics.json", "trajectory.json"))]
        missing = [path for path in required if not path.is_file()]
        if missing:
            instructions = "Taku assets are local-only; see README.md for fetch/render steps"
            if len(missing) == len(required) and not REQUIRE_ASSETS:
                raise unittest.SkipTest(instructions)
            raise FileNotFoundError(f"{instructions}. Missing: " +
                                    ", ".join(str(path.relative_to(ROOT)) for path in missing))
        cls.manifest = json.loads((cls.directory / "manifest.json").read_text())
        cls.blob = (cls.directory / cls.manifest["binary_file"]).read_bytes()

    def test_firmware_geometry_matches_rendered_data(self):
        header = (ROOT / "main/taku_state.h").read_text()
        for constant, field in (("TAKU_FRAME_COUNT", "frame_count"),
                                ("TAKU_FRAME_WIDTH", "width"),
                                ("TAKU_FRAME_HEIGHT", "height")):
            value = re.search(rf"\b{constant}\s*=\s*(\d+)", header)
            self.assertIsNotNone(value, constant)
            self.assertEqual(int(value[1]), self.manifest[field], constant)
        m = self.manifest
        self.assertEqual(m["pixel_format"], "RGB565")
        self.assertEqual(m["byte_order"], "little")
        self.assertEqual(m["row_order"], "top-to-bottom")
        self.assertEqual(m["frame_bytes"], m["width"] * m["height"] * 2)
        self.assertEqual(len(self.blob), m["frame_count"] * m["frame_bytes"])
        self.assertEqual(m["frame_count"] * m["rotation_step_degrees"], 360)

    def test_all_frames_are_complete_distinct_and_match_manifest(self):
        m = self.manifest
        self.assertEqual(hashlib.sha256(self.blob).hexdigest(), m["sha256"])
        hashes = [hashlib.sha256(self.blob[i:i + m["frame_bytes"]]).hexdigest()
                  for i in range(0, len(self.blob), m["frame_bytes"])]
        self.assertEqual(hashes, m["frame_sha256"])
        self.assertEqual(len(set(hashes)), m["frame_count"])

    def test_pixels_are_nonempty_and_do_not_clip_at_any_angle(self):
        m = self.manifest
        w, h = m["width"], m["height"]
        background = int(m["background_rgb565"], 16)
        for frame in range(m["frame_count"]):
            offset = frame * m["frame_bytes"]
            pixels = array.array("H", self.blob[offset:offset + m["frame_bytes"]])
            if sys.byteorder != "little":
                pixels.byteswap()
            self.assertGreater(sum(p != background for p in pixels), 500, frame)
            for y in range(h):
                for x in range(w):
                    if x < 4 or x >= w - 4 or y < 4 or y >= h - 4:
                        self.assertEqual(pixels[y * w + x], background, (frame, x, y))

    def test_source_files_match_recorded_geometry_and_pose(self):
        for name, digest in self.manifest["source_sha256"].items():
            content = (ROOT / "assets/models/taku" / name).read_bytes()
            self.assertEqual(hashlib.sha256(content).hexdigest(), digest, name)


if __name__ == "__main__":
    if "--require-assets" in sys.argv:
        sys.argv.remove("--require-assets")
        REQUIRE_ASSETS = True
    unittest.main()
