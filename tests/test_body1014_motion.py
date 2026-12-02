"""Regression tests for the joint-space motion consumed by the host renderer."""
from pathlib import Path
import math
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "body1014"))
from motion import coordinates, DIGITS, HEART_FRAMES, WAVE_FPS, WAVE_FRAMES


class BodyMotionTest(unittest.TestCase):
    def test_heart_starts_at_the_paired_wave_turnaround(self):
        wave = [coordinates("turntable", i) for i in range(WAVE_FRAMES)]
        self.assertEqual(coordinates("heart", 0), wave[0])
        self.assertEqual(wave[0]["lift"], .1938)
        for name in wave[0]:
            # The last and first intervals on either side of the turnaround
            # are small, with no discontinuous position or abrupt recoil.
            into = wave[0][name] - wave[-1][name]
            out = wave[1][name] - wave[0][name]
            self.assertLess(abs(into), math.radians(1.3), name)
            self.assertLess(abs(out - into), math.radians(2.5), name)

    def test_each_sample_respects_the_poke_joint_and_speed_limits(self):
        # Bounds are from the POKE simplified URDF at 6c5338e3ad53. The seven
        # left-arm ranges reverse, while the AIPOM digit ranges are symmetric
        # between sides because the joint-axis directions reverse in the URDF.
        arm = [(-3.14159, 1.5708), (-3.14159, .174533), (-1.5708, 1.5708),
               (-.0698132, 2.18166), (-1.5708, 1.5708), (-1.0472, 1.0472),
               (-1.5708, 1.5708)]
        digits = [(-math.radians(70), math.radians(15)), (-.6109, .6109)] + [(0, math.pi/2)] * 4
        limits = {}
        for side in ("R", "L"):
            for j, (lo, hi) in enumerate(arm, 1):
                limits[f"{side}{j}_joint"] = (lo, hi) if side == "R" else (-hi, -lo)
            limits.update({f"{side}_{n}": limit for n, limit in zip(DIGITS, digits)})
        for clip, n, fps in (("turntable", WAVE_FRAMES, WAVE_FPS), ("heart", HEART_FRAMES, 20)):
            previous = coordinates(clip, 0)
            for i in range(n):
                q = coordinates(clip, i)
                self.assertEqual(set(q), set(limits) | {"lift"})
                for name, (lo, hi) in limits.items():
                    with self.subTest(clip=clip, frame=i, joint=name):
                        self.assertGreaterEqual(q[name], lo)
                        self.assertLessEqual(q[name], hi)
                        self.assertLessEqual(abs(q[name] - previous[name]) * fps, 10)
                previous = q

    def test_continuous_wave_alternates_the_lead_and_keeps_both_elbows_bent(self):
        wave = [coordinates("turntable", i) for i in range(WAVE_FRAMES)]
        for i, pose in enumerate(wave):
            elbows = [abs(pose[f"{side}4_joint"]) for side in ("R", "L")]
            self.assertGreater(min(elbows), math.radians(85))
            self.assertGreater(max(elbows), math.radians(110))
            # There must be movement throughout the orbit, including its seam.
            self.assertGreater(max(abs(v - wave[i - 1][k]) for k, v in pose.items()), .003)
        self.assertEqual(WAVE_FRAMES / WAVE_FPS, 12.)
        for start, high, low in ((26, "R", "L"), (92, "L", "R")):
            # Each leader has over two complete seconds at face level, with
            # several wrist turnarounds, while the other hand stays at chest height.
            lead = wave[start:start + 27]
            for pose in lead:
                self.assertGreater(abs(pose[f"{high}4_joint"]), math.radians(110))
                self.assertLess(abs(pose[f"{low}4_joint"]), math.radians(95))
            wrist = [pose[f"{high}6_joint"] for pose in lead]
            turns = sum((b - a) * (c - b) < 0 for a, b, c in zip(wrist, wrist[1:], wrist[2:]))
            self.assertGreaterEqual(turns, 3)
        for i in (0, 65, 68, 72, 131):
            for s in ("R", "L"):
                self.assertGreater(abs(wave[i][f"{s}4_joint"]), math.radians(110))
        for s in ("R", "L"):
            for digit in DIGITS:
                track = [pose[f"{s}_{digit}"] for pose in wave]
                self.assertGreater(max(track) - min(track), math.radians(5))

    def test_outgoing_arm_descends_more_slowly_than_it_rises(self):
        for side, start in (("L", 6), ("R", 72)):
            elbow = [abs(math.degrees(coordinates("turntable", i)[f"{side}4_joint"]))
                     for i in range(start, start + 60)]
            descent = [a - b for a, b in zip(elbow[:20], elbow[1:21])]
            ascent = [b - a for a, b in zip(elbow[46:59], elbow[47:60])]
            self.assertGreater(elbow[0] - elbow[20], 23.)
            self.assertTrue(99. < elbow[10] < 108.)
            self.assertLess(max(descent) * WAVE_FPS, 33.)
            self.assertLess(max(descent), .75 * max(ascent))

    def test_final_heart_uses_mirrored_arms_and_independent_fingers(self):
        pose = coordinates("heart", HEART_FRAMES - 1)
        for j in range(1, 8):
            self.assertEqual(pose[f"R{j}_joint"], -pose[f"L{j}_joint"])
        for digit in DIGITS:
            self.assertEqual(pose[f"R_{digit}"], pose[f"L_{digit}"])
        self.assertAlmostEqual(pose["R_index_pip"], 1.4140604625051731)
        self.assertAlmostEqual(pose["R_thumb_cmc_aa"], -.4295743431581493)
        self.assertGreater(pose["R_finger_mcp_fe"], pose["R_index_mcp_fe"])


if __name__ == "__main__":
    unittest.main()
