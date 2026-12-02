"""Joint-space animation for the POKE v0.3.1 arms and AIPOM hands.

Coordinates use the joint names and local-axis signs of POKE's simplified
URDF at 6c5338e3ad53. Arm and hand coordinates are radians, lift is metres.
"""
import math

WAVE_FPS = 12
WAVE_FRAMES = 144
HEART_FRAMES = 30

# Register the POKE base frame with the STEP housing using the shoulder, elbow,
# and wrist axis intersections at the CAD lift height.
CAD_FROM_BASE = (
    (0., 1., 0., .0012115),
    (-1., 0., 0., -.0008835),
    (0., 0., 1., .0167724),
    (0., 0., 0., 1.),
)
LIFT = .1938
DIGITS = ("thumb_cmc_aa", "thumb_mcp_fe", "index_mcp_fe", "index_pip",
          "finger_mcp_fe", "finger_pip")

# Seven arm joints, in shoulder-to-wrist order. The three FK-checked wave
# postures show the open face of the palm to the front camera. The lower
# greeting holds the elbow bent and the hand in front of the torso.
WAVE_OUT = (.024539, -.747755, -.854463, 1.988998, -.642533, -.122490, -.795939)
WAVE_CENTER = (.059092, -.749608, -.874015, 2.011680, -.796400, .046585, -.787722)
WAVE_IN = (.049610, -.737989, -.881151, 2.030773, -.984108, .223814, -.794155)
LOW_WAVE_ARM = tuple(map(math.radians, (-15, -18, -14, 90, -16, 0, -12)))
LOW_WAVE_HAND = tuple(map(math.radians, (-38, -7, 16, 14, 19, 17)))

# In this pose the index fingertips form the notch and the thumbs form the
# point. The wider finger segments fold back from the central opening.
HEART_ARM = (-.6747081651252512, -.4690301279978188, .5933474444927568,
             1.5800782468794201, -1.2297841182086025, .7237062000955033,
             -1.0894363188289562)
HEART_HAND = (-.4295743431581493, -.6108999999999999, .3387954171760207,
              1.4140604625051731, 1.2217304763960304, 1.134464013796314)


def ease(t):
    """Minimum-jerk interpolation with zero speed and acceleration at rest."""
    t = min(max(t, 0.0), 1.0)
    return t * t * t * (10.0 + t * (-15.0 + 6.0 * t))


def _wave(frame, side):
    phase = math.tau * frame / WAVE_FRAMES
    # The incoming palm is already waving before the outgoing elbow eases
    # down. The 20-frame descent is slower than the 13-frame return. Each
    # lead then lasts 26 frames with the other forearm resting at chest level.
    handoff = frame - (6 if side == "L" else 72)
    raised = 1 - ease(handoff / 20) + ease((handoff - 46) / 13)
    # At the shared front frame both palms reach a turnaround, then drift
    # out of phase. Keep the wrist beat independent of the slower handoffs.
    delay = .5 * (1 - math.cos(phase))
    beat = 10 * phase - (1.05 * delay if side == "L" else 0.)
    swing = math.cos(beat)
    arm = []
    for low, center, inside, outside in zip(LOW_WAVE_ARM, WAVE_CENTER, WAVE_IN, WAVE_OUT):
        # Interpolate smoothly through the three FK-checked wrist postures.
        linear = .5 * (inside - outside) * swing
        curved = (.5 * (inside + outside) - center) * swing * swing
        arm.append((1 - raised) * low + raised * center
                   + (.2 + .8 * raised) * (linear + curved))

    index = .5 + .5 * math.cos(beat - .36 * delay)
    wide = .5 + .5 * math.cos(beat - 1.10 * delay)
    finger_angles = (-61 + 5 * wide, -14 + 6 * wide, 5 + 17 * index,
                     3 + 16 * index, 7 + 14 * wide, 4 + 15 * wide)
    hand = [(1 - raised) * low + raised * math.radians(high)
            for low, high in zip(LOW_WAVE_HAND, finger_angles)]
    return arm, hand


def _heart(t):
    # The arm and finger velocities are zero at the wave's paired turnaround.
    # This is also the final frame when the firmware reverses the heart clip.
    initial_arm, initial_hand = _wave(0., "R")
    raised = ease(t)
    shaped = ease(t / .85)
    return ([(1 - raised) * start + raised * end for start, end in zip(initial_arm, HEART_ARM)],
            [(1 - shaped) * start + shaped * end for start, end in zip(initial_hand, HEART_HAND)])


def coordinates(clip, index):
    """Return all 26 driven rotation joints plus lift for one firmware frame."""
    if clip not in ("turntable", "heart"):
        raise ValueError(f"Unknown clip {clip!r}")
    count = WAVE_FRAMES if clip == "turntable" else HEART_FRAMES
    if not isinstance(index, int) or not 0 <= index < count:
        raise ValueError(f"Frame index must be an integer in 0..{count - 1}")
    result = {"lift": LIFT}
    for side in ("R", "L"):
        if clip == "heart":
            arm, hand = _heart(index / (count - 1))
        else:
            arm, hand = _wave(index, side)
        # The left arm's local joint signs are reversed by the POKE model.
        # Left hand joint axes already mirror the right, so flexion and thumb
        # opposition use the same numerical coordinates on both hands.
        sign = 1 if side == "R" else -1
        for joint, value in enumerate(arm, 1):
            result[f"{side}{joint}_joint"] = sign * value
        for name, value in zip(DIGITS, hand):
            result[f"{side}_{name}"] = value
    return result
