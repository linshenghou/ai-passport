#!/usr/bin/env python3
"""Check the rendered wave and heart clips against the MCU's asset contract."""
import array
import hashlib
import json
from pathlib import Path
import re
import struct
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
REQUIRE_ASSETS = False


def rgb565_midpoint(pixel):
    """Return the midpoint of each channel's 8-bit quantization interval."""
    return ((pixel >> 11) * 8 + 4, ((pixel >> 5) & 63) * 4 + 2, (pixel & 31) * 8 + 4)


class TurntableAssetContractTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        directory = ROOT / "assets/images/body1014"
        cls.source = ROOT / "assets/models/body1014/body1014.stp"
        cls.urdf = cls.source.parent / "poke_v0_3_1_simplified/poke_v0_3_1_simplified.urdf"
        cls.angles = directory / "azimuth.u16le"
        manifest_path = directory / "manifest.json"
        names = ("turntable.rgb565", "heart.rgb565", "pulse.rgb565", "turntable.tiles.rgb565")
        cls.tile_index = directory / "turntable.tiles.inc"
        required = [manifest_path, cls.source, cls.angles, cls.tile_index, *(directory / name for name in names)]
        missing = [path for path in required if not path.is_file()]
        if missing:
            instructions = "POKE ROBOTICS assets are local-only; see README.md for rendering instructions"
            if len(missing) == len(required) and not REQUIRE_ASSETS:
                raise unittest.SkipTest(instructions)
            raise FileNotFoundError(f"{instructions}. Missing: " +
                                    ", ".join(str(path.relative_to(ROOT)) for path in missing))
        cls.manifest = json.loads(manifest_path.read_text())
        cls.blobs = {name: (directory / name).read_bytes() for name in names}

    def test_firmware_geometry_matches_rendered_data(self):
        m = self.manifest
        header = (ROOT / "main/turntable_state.h").read_text()
        for constant, expected in (
            ("TURNTABLE_FRAME_COUNT", m["frame_count"]),
            ("TURNTABLE_HEART_FRAME_COUNT", m["heart"]["frame_count"]),
            ("TURNTABLE_FRAME_WIDTH", m["width"]),
            ("TURNTABLE_FRAME_HEIGHT", m["height"]),
            ("TURNTABLE_PULSE_FRAME_COUNT", m["pulse"]["frame_count"]),
            ("TURNTABLE_PULSE_STEP_MS", m["pulse"]["frame_ms"]),
            ("TURNTABLE_PULSE_X", m["pulse"]["x"]),
            ("TURNTABLE_PULSE_Y", m["pulse"]["y"]),
            ("TURNTABLE_PULSE_WIDTH", m["pulse"]["width"]),
            ("TURNTABLE_PULSE_HEIGHT", m["pulse"]["height"]),
        ):
            with self.subTest(constant=constant):
                value = re.search(rf"\b{constant}\s*=\s*(\d+)", header)
                self.assertIsNotNone(value, constant)
                self.assertEqual(int(value[1]), expected)
        self.assertEqual(int(m["background_rgb565"], 16), 0x0841)
        self.assertEqual(m["pixel_format"], "RGB565")
        self.assertEqual(m["byte_order"], "little")
        self.assertEqual(m["row_order"], "top-to-bottom")

    def test_display_angles_follow_the_camera_through_a_full_turn(self):
        count = self.manifest["frame_count"]
        angles = struct.unpack(f"<{count}H", self.angles.read_bytes())
        camera = self.manifest["camera"]
        self.assertEqual(list(angles), camera["wave_azimuth_degrees"])
        self.assertEqual(hashlib.sha256(self.angles.read_bytes()).hexdigest(), camera["azimuth_sha256"])
        self.assertEqual(angles[0], 0)
        self.assertTrue(all(0 <= angle < 360 for angle in angles))
        steps = [(b - a + 180) % 360 - 180 for a, b in zip(angles, (*angles[1:], angles[0]))]
        self.assertEqual(abs(sum(steps)), 360)
        # The camera slows for the greeting, then completes the wider turn.
        self.assertGreater(max(map(abs, steps)), min(map(abs, steps)))

    def test_both_frame_packs_match_manifest_and_fit_the_stage(self):
        m = self.manifest
        width, height = m["width"], m["height"]
        stride = width * height * 2
        background = int(m["background_rgb565"], 16)
        clear_row = array.array("H", [background]) * width
        heart_closeup = m["camera"]["heart_first_closeup_frame"]
        self.assertGreater(heart_closeup, 0)
        self.assertLess(heart_closeup, m["heart"]["frame_count"])
        for name, clip in (("turntable.rgb565", m), ("heart.rgb565", m["heart"])):
            with self.subTest(clip=name):
                self.assertEqual(clip["binary_file"], name)
                self.assertEqual(clip["frame_bytes"], stride)
                blob = self.blobs[name]
                self.assertEqual(len(blob), clip["frame_count"] * stride)
                self.assertEqual(clip["binary_bytes"], len(blob))
                self.assertEqual(hashlib.sha256(blob).hexdigest(), clip["sha256"])
                hashes = []
                for i in range(clip["frame_count"]):
                    frame = blob[i * stride:(i + 1) * stride]
                    hashes.append(hashlib.sha256(frame).hexdigest())
                    pixels = array.array("H", frame)
                    if sys.byteorder != "little":
                        pixels.byteswap()
                    self.assertGreater(len(pixels) - pixels.count(background), 500, i)
                    # In the heart close-up the outer shoulders and torso can
                    # extend past the viewport as the camera follows the hands.
                    if name == "heart.rgb565" and i >= heart_closeup:
                        continue
                    for y in range(height):
                        row = pixels[y * width:(y + 1) * width]
                        if y < 4:
                            self.assertEqual(row, clear_row, (name, i, y))
                        else:
                            self.assertEqual(row[:4], clear_row[:4], (name, i, y))
                            self.assertEqual(row[-4:], clear_row[-4:], (name, i, y))
                self.assertEqual(hashes, clip["frame_sha256"])
                self.assertGreater(len(set(hashes)), clip["frame_count"] // 2)

    def test_firmware_wave_tiles_reconstruct_every_source_frame(self):
        m = self.manifest
        tiles = m["wave_tiles"]
        packed = self.blobs["turntable.tiles.rgb565"]
        self.assertEqual(tiles["binary_file"], "turntable.tiles.rgb565")
        self.assertEqual(tiles["index_file"], self.tile_index.name)
        self.assertEqual(len(packed), tiles["binary_bytes"])
        self.assertEqual(hashlib.sha256(packed).hexdigest(), tiles["sha256"])
        self.assertEqual(hashlib.sha256(self.tile_index.read_bytes()).hexdigest(), tiles["index_sha256"])
        bands = tiles["bands"]
        band_height = tiles["band_height"]
        w, h, n = m["width"], m["height"], m["frame_count"]
        self.assertEqual((bands, band_height * bands), (2, h))
        coordinates = re.findall(
            r"WAVE_TILE\(\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*\)",
            self.tile_index.read_text())
        self.assertEqual(len(coordinates), n * bands)
        background = struct.pack("<H", int(m["background_rgb565"], 16)) * (w * h)
        original = self.blobs["turntable.rgb565"]
        stride = m["frame_bytes"]
        offset = 0
        for i in range(n):
            image = bytearray(background)
            for band in range(bands):
                x, y, width, height, position = map(int, coordinates[i * bands + band])
                self.assertEqual(position, offset)
                self.assertTrue(0 <= x < x + width <= w)
                self.assertTrue(band * band_height <= y < y + height <= (band + 1) * band_height)
                self.assertEqual((x % 2, width % 2, position % 4), (0, 0, 0))
                for row in range(y, y + height):
                    begin = (row * w + x) * 2
                    span = 2 * width
                    image[begin:begin + span] = packed[offset:offset + span]
                    offset += span
            self.assertEqual(bytes(image), original[i * stride:(i + 1) * stride], f"frame {i}")
        self.assertEqual(offset, len(packed))

    def test_heart_shares_the_front_pose_and_fills_the_closeup(self):
        m = self.manifest
        stride = m["frame_bytes"]
        heart = self.blobs["heart.rgb565"]
        neutral = self.blobs["turntable.rgb565"][:stride]
        self.assertEqual(heart[:stride], neutral)
        # The heart camera moves closer. Both halves must contain a substantial
        # part of the final gesture in addition to the change in the background.
        peak = array.array("H", heart[-stride:])
        at_rest = array.array("H", neutral)
        w, h = m["width"], m["height"]
        if sys.byteorder != "little":
            peak.byteswap()
            at_rest.byteswap()
        background = int(m["background_rgb565"], 16)
        for side in (range(0, w // 2), range(w // 2, w)):
            changed = sum(peak[y * w + x] != at_rest[y * w + x]
                          and peak[y * w + x] != background
                          for y in range(h // 8, h * 7 // 8) for x in side)
            self.assertGreater(changed, 150)

    def test_camera_push_preserves_chassis_brightness(self):
        m = self.manifest
        w, h = m["width"], m["height"]
        blob = self.blobs["heart.rgb565"]
        highlights = []
        for i in range(m["heart"]["frame_count"]):
            frame = struct.unpack_from(f"<{w * h}H", blob, i * m["frame_bytes"])
            # Front views keep the head centered. Follow its top edge through
            # the zoom and sample the same pale forehead above the face.
            x = w // 2
            background = int(m["background_rgb565"], 16)
            top = next(y for y in range(h) if frame[y * w + x] != background)
            levels = [(frame[y * w + col] >> 5) & 63
                      for y in range(top + 3, top + 12) for col in range(x - 4, x + 5)]
            highlights.append(sum(levels) / len(levels))
        self.assertGreater(highlights[0], 48)
        self.assertGreaterEqual(min(highlights), highlights[0] - 7)

    def test_brand_pink_appears_only_as_the_heart_forms(self):
        m = self.manifest
        w, h = m["width"], m["height"]

        def pink_pixels(name, i):
            frame = struct.unpack_from(f"<{w * h}H", self.blobs[name], i * m["frame_bytes"])
            # Distinguish the pink icon from the yellow and red hardware details.
            pixels = set()
            for y in range(h // 4, 4 * h // 5):
                for x in range(w // 3, 2 * w // 3):
                    color = frame[y * w + x]
                    r, g, b = rgb565_midpoint(color)
                    if r - g > 16 and b - g > 2 and r > b:
                        pixels.add((x, y))
            return pixels

        for i in range(m["frame_count"]):
            self.assertFalse(pink_pixels("turntable.rgb565", i), i)
        count = m["heart"]["frame_count"]
        for i in range(count // 2):
            self.assertFalse(pink_pixels("heart.rgb565", i), i)
        self.assertGreater(len(pink_pixels("heart.rgb565", count - 1)), 100)

    def test_pulse_crop_matches_the_held_pose_and_has_two_beats(self):
        m = self.manifest
        pulse = m["pulse"]
        x, y = pulse["x"], pulse["y"]
        width, height = pulse["width"], pulse["height"]
        self.assertTrue(0 <= x < x + width <= m["width"])
        self.assertTrue(0 <= y < y + height <= m["height"])
        stride = width * height * 2
        blob = self.blobs["pulse.rgb565"]
        self.assertEqual(pulse["binary_file"], "pulse.rgb565")
        self.assertEqual(len(blob), pulse["frame_count"] * stride)
        self.assertEqual(len(blob), pulse["binary_bytes"])
        self.assertEqual(stride, pulse["frame_bytes"])
        self.assertEqual(hashlib.sha256(blob).hexdigest(), pulse["sha256"])
        patches = [blob[start:start + stride] for start in range(0, len(blob), stride)]
        self.assertEqual([hashlib.sha256(p).hexdigest() for p in patches], pulse["frame_sha256"])
        held_pose = self.blobs["heart.rgb565"][-m["frame_bytes"]:]
        crop = bytearray()
        for row in range(y, y + height):
            start = (row * m["width"] + x) * 2
            crop.extend(held_pose[start:start + 2 * width])
        self.assertEqual(patches[0], crop)
        self.assertEqual(patches[-1], crop)
        self.assertGreater(len(set(patches)), len(patches) // 2)

        # Measure rose coloration in the actual screen bytes. Two separated
        # maxima catch a static icon, a single zoom or a permanently lit fill.
        color_energy = []
        for patch in patches:
            energy = 0
            for (pixel,) in struct.iter_unpack("<H", patch):
                r, g, b = pixel >> 11, (pixel >> 5) & 63, pixel & 31
                if 2 * b > g:
                    energy += max(0, 2 * r - g)
            color_energy.append(energy)
        excursion = max(color_energy) - color_energy[0]
        self.assertGreater(excursion, 100)
        # Check the visible beat in LCD pixels. A larger patch containing
        # the old, small heart would also pass the pack dimension checks.
        primary = color_energy.index(max(color_energy))
        frame_ms = pulse["frame_ms"]
        self.assertTrue(150 <= primary * frame_ms <= 250)
        peak = patches[primary]
        rest_rgb = [rgb565_midpoint(p) for (p,) in struct.iter_unpack("<H", patches[0])]
        peak_rgb = [rgb565_midpoint(p) for (p,) in struct.iter_unpack("<H", peak)]
        rest_green = [g // 4 for _, g, _ in rest_rgb]
        green_change = [(g // 4) - rest_green[i] for i, (_, g, _) in enumerate(peak_rgb)]
        changed = [i for i, (a, b) in enumerate(zip(rest_rgb, peak_rgb))
                   if max(abs(x - y) for x, y in zip(a, b)) >= 16]
        self.assertTrue(changed)
        xs = [i % width for i in changed]
        ys = [i // width for i in changed]
        # Measure the visible heart itself, including its stepped edges.
        left, right, top, bottom = min(xs), max(xs), min(ys), max(ys)
        self.assertIn(right - left + 1, range(60, 73), "main beat width in LCD pixels")
        self.assertIn(bottom - top + 1, range(48, 71), "main beat height in LCD pixels")

        # The resting heart is 67% of peak width. Beyond it, frame zero
        # gives us the actual underlying fingers and chest. Predict the
        # peak composite over those same pixels, including RGB565 rounding.
        # This catches bright glints, an opaque sticker and the old deep pink.
        materials = (((247, 201, 215), .54), ((200, 163, 174), .54), ((151, 123, 131), .58))
        matched = [0] * len(materials)
        center_x, center_y = (left + right) / 2, (top + bottom) / 2
        for i in changed:
            if (abs(i % width - center_x) <= .36 * (right - left)
                    and abs(i // width - center_y) <= .36 * (bottom - top)):
                continue
            base, actual = rest_rgb[i], peak_rgb[i]
            errors = [max(abs(bg + opacity * (ink - bg) - observed)
                          for bg, ink, observed in zip(base, color, actual))
                      for color, opacity in materials]
            self.assertLessEqual(min(errors), 8, (i % width, i // width))
            matched[errors.index(min(errors))] += 1
        self.assertGreater(matched[0], 150, "translucent brand pink")
        self.assertGreater(min(matched[1:]), 20, "both shaded side faces")

        # A 17 × 15 pixel drawing has relatively few rows and columns of
        # strong color transitions. Count steps over locally even base colors
        # to avoid measuring the edges of the fingers showing through it.
        for step, span, cell_count in ((1, width, 17), (width, height, 15)):
            edges = [0] * span
            for i in range(len(green_change) - step):
                if step == 1 and (i + 1) % width == 0:
                    continue
                if abs(rest_green[i] - rest_green[i + step]) > 3:
                    continue
                if abs(green_change[i] - green_change[i + step]) >= 4:
                    edge = i % width if step == 1 else i // width
                    edges[edge] += 1
            self.assertGreater(sum(edges), 30)
            self.assertGreater(sum(sorted(edges, reverse=True)[:cell_count]), .8 * sum(edges))

        # The whole perimeter must match the base pose at every beat. Even
        # a single clipped highlight makes the rectangular patch edge flash.
        perimeter = [2 * i for i in range(width * height)
                     if i % width in (0, width - 1) or i // width in (0, height - 1)]
        for index, patch in enumerate(patches):
            self.assertTrue(all(patch[p:p + 2] == crop[p:p + 2] for p in perimeter), index)

        # After the 200 ms peak, a smaller echo arrives at 600 ms into
        # the hold. The colors return toward baseline between the two.
        recovery = min((i for i in range(len(patches)) if 350 <= i * frame_ms <= 500),
                       key=color_energy.__getitem__)
        echo = max(range(recovery + 1, len(patches)), key=color_energy.__getitem__)
        self.assertTrue(550 <= echo * frame_ms <= 650)
        self.assertLess(color_energy[echo], color_energy[primary])
        self.assertGreater(color_energy[echo] - color_energy[recovery], excursion * .2)

    def test_manifest_matches_supplied_step(self):
        digest = hashlib.sha256()
        with self.source.open("rb") as stream:
            for chunk in iter(lambda: stream.read(1024 * 1024), b""):
                digest.update(chunk)
        self.assertEqual(self.manifest["source_sha256"][self.source.name], digest.hexdigest())
        # Building the firmware uses the packed frames. Regenerating them also
        # requires the matching v0.3.1 robot description and its visual meshes.
        urdf_digest = self.manifest["source_sha256"][self.urdf.name]
        self.assertEqual(urdf_digest, "3c1b3e265e1d5a392040094f2f79f23dfc1178aa598f86352c239a45505c69a0")
        if self.urdf.is_file():
            self.assertEqual(urdf_digest, hashlib.sha256(self.urdf.read_bytes()).hexdigest())


if __name__ == "__main__":
    if "--require-assets" in sys.argv:
        sys.argv.remove("--require-assets")
        REQUIRE_ASSETS = True
    unittest.main()
