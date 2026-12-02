#!/usr/bin/env python3
"""Render the registered Body 1014 STEP and POKE AIPOM URDF for AI Passport."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
from tempfile import TemporaryDirectory

import numpy as np
from PIL import Image

from articulated_scene import MESH_SHA256, MODEL_NAME, MODEL_REVISION, Scene, URDF_SHA256
from heart_effect import PULSE_BOX, PULSE_FRAMES, PULSE_FRAME_MS, beat_strength
from motion import CAD_FROM_BASE, coordinates, ease, HEART_FRAMES, WAVE_FRAMES
from rig import SOURCE_HASH, tessellate
from wave_pack import pack_wave

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "assets/models/body1014/body1014.stp"
DEST = ROOT / "assets/images/body1014"
WIDTH, HEIGHT = 160, 216
SUPERSAMPLE = 3
HEART_FIRST_CLOSEUP_FRAME = 15


def camera(clip, index):
    """Azimuth, elevation, target and orthographic half-height in CAD metres."""
    if clip == "heart":
        push = ease(index / (HEART_FRAMES - 1))
        detail = ease((index - 13) / (HEART_FRAMES - 1 - 13))
        return (0, 5 * (1 - push), (0., -.21 - .18 * detail, .77 + .27 * push + .18 * detail),
                .975 - .295 * push - .335 * detail)

    # Both sustained leads face the viewer. Travel around the body between
    # them so that the camera sees the outgoing right forearm from its side.
    yaw = (-11 * ease(index / 20) + 23 * ease((index - 25) / 30) +
           336 * orbit_progress((index - 48) / 48) + 12 * ease((index - 112) / 32))
    close = ease(index / 20) * (1 - ease((index - 121) / 23))
    half = .975 - .025 * close + .015 * (1 - np.cos(np.deg2rad(yaw)))
    return (yaw, 5, (0., -.21, .77 + .08 * close), half)


def orbit_progress(t):
    """Ease camera speed over the first and last sixth of its traveling shot."""
    t = min(1., max(0., t))
    ramp = 1 / 6
    if ramp <= t <= 1 - ramp:
        return (t - ramp / 2) / (1 - ramp)
    u = min(t, 1 - t) / ramp
    # Integral of cubic smoothstep velocity, joining the constant-speed middle.
    distance = ramp * u**3 * (1 - .5 * u) / (1 - ramp)
    return distance if t < ramp else 1 - distance


def pack_frame(image, clip, index):
    r, g, b = np.asarray(image, dtype=np.uint16).transpose(2, 0, 1)
    words = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
    model = words != 0x0841
    # The chest close-up can crop the chassis below the frame. The full
    # upper-body gesture must remain clear of the top and both side edges.
    wide = clip != "heart" or index < HEART_FIRST_CLOSEUP_FRAME
    if model.sum() < 500 or (wide and (model[:4].any() or model[:, :4].any() or model[:, -4:].any())):
        raise ValueError(f"{clip} frame {index} is empty or cropped along the top or sides")
    red, green, blue = words >> 11, (words >> 5) & 63, words & 31
    channels = ((red << 3) | (red >> 2), (green << 2) | (green >> 4), (blue << 3) | (blue >> 2))
    preview = Image.fromarray(np.stack(channels, axis=-1).astype(np.uint8))
    return words.astype("<u2").tobytes(), preview


def write_pulse(scene, staging, resting):
    """During the hold, only a small rectangle over the chest changes."""
    x0, y0, x1, y1 = PULSE_BOX
    index = HEART_FRAMES - 1
    packed, previews, hashes = bytearray(), [], []
    baseline = np.asarray(resting)
    for n in range(PULSE_FRAMES):
        image = scene.render(coordinates("heart", index), *camera("heart", index),
                             check_hands=True, heart_strength=1., heart_beat=beat_strength(n))
        frame, preview = pack_frame(image, "heart", index)
        changed = np.any(np.asarray(preview) != baseline, axis=-1)
        changed[y0:y1, x0:x1] = False
        if changed.any():
            raise ValueError("Pulse leaves the fixed chest rectangle")
        patch = np.frombuffer(frame, dtype="<u2").reshape(HEIGHT, WIDTH)[y0:y1, x0:x1].tobytes()
        packed.extend(patch)
        hashes.append(sha256(patch).hexdigest())
        previews.append(preview)
    if hashes[0] != hashes[-1] or not np.array_equal(baseline, np.asarray(previews[0])):
        raise ValueError("Pulse endpoints must match the held pose")
    name = "pulse.rgb565"
    (staging / name).write_bytes(packed)
    return {
        "binary_file": name, "binary_bytes": len(packed), "frame_count": PULSE_FRAMES,
        "frame_bytes": (x1 - x0) * (y1 - y0) * 2, "frame_ms": PULSE_FRAME_MS,
        "x": x0, "y": y0, "width": x1 - x0, "height": y1 - y0,
        "sha256": sha256(packed).hexdigest(), "frame_sha256": hashes,
    }, previews


def write_sequence(scene, staging, name, count):
    packed, previews, hashes = bytearray(), [], []
    for index in range(count):
        closeup = name == "heart" and index >= HEART_FIRST_CLOSEUP_FRAME
        strength = ease((index - 21) / 7) if name == "heart" else 0.
        image = scene.render(coordinates(name, index), *camera(name, index),
                             check_hands=name == "turntable" or closeup, heart_strength=strength)
        frame, preview = pack_frame(image, name, index)
        packed.extend(frame)
        previews.append(preview)
        hashes.append(sha256(frame).hexdigest())

    binary_file = name + ".rgb565"
    (staging / binary_file).write_bytes(packed)
    metadata = {"binary_file": binary_file, "binary_bytes": len(packed), "frame_count": count,
                "frame_bytes": WIDTH * HEIGHT * 2, "sha256": sha256(packed).hexdigest(),
                "frame_sha256": hashes}
    return metadata, previews


def render_clips(staging, chassis, model_directory):
    scene = Scene(chassis, model_directory, CAD_FROM_BASE, WIDTH, HEIGHT, SUPERSAMPLE)
    try:
        wave, orbit = write_sequence(scene, staging, "turntable", WAVE_FRAMES)
        tiles = pack_wave(staging, WAVE_FRAMES, WIDTH, HEIGHT)
        heart, hands = write_sequence(scene, staging, "heart", HEART_FRAMES)
        pulse, beats = write_pulse(scene, staging, hands[-1])
    finally:
        scene.close()
    if wave["frame_sha256"][0] != heart["frame_sha256"][0]:
        raise ValueError("Wave and heart must share the identical neutral front frame")
    orbit[0].save(staging / "front.png")
    orbit[0].save(staging / "turntable.gif", save_all=True, append_images=orbit[1:],
                  duration=[80, 80, 90] * (WAVE_FRAMES // 3), loop=0)
    beats[max(range(PULSE_FRAMES), key=beat_strength)].save(staging / "heart.png")
    sequence = hands[:-1] + beats + hands[-1:] + list(reversed(hands[1:-1]))
    durations = ([50] * (HEART_FRAMES - 1) + [PULSE_FRAME_MS] * PULSE_FRAMES +
                 [50] * (HEART_FRAMES - 1))
    sequence[0].save(staging / "heart.gif", save_all=True, append_images=sequence[1:],
                     duration=durations, loop=0)
    angles = [round(camera("turntable", i)[0]) % 360 for i in range(WAVE_FRAMES)]
    angle_data = np.array(angles, dtype="<u2").tobytes()
    (staging / "azimuth.u16le").write_bytes(angle_data)
    manifest = {
        **wave, "wave_tiles": tiles, "heart": heart, "pulse": pulse,
        "width": WIDTH, "height": HEIGHT, "pixel_format": "RGB565",
        "byte_order": "little", "row_order": "top-to-bottom", "background_rgb565": "0x0841",
        "source_sha256": {SOURCE.name: SOURCE_HASH, f"{MODEL_NAME}.urdf": URDF_SHA256},
        "urdf_revision": MODEL_REVISION, "visual_mesh_inventory_sha256": MESH_SHA256,
        "camera": {"up": "+Z", "initial_view_from": "-Y", "wave_azimuth_degrees": angles,
                   "heart_first_closeup_frame": HEART_FIRST_CLOSEUP_FRAME,
                   "azimuth_file": "azimuth.u16le", "azimuth_sha256": sha256(angle_data).hexdigest()},
    }
    (staging / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    return manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--model-dir", type=Path, default=SOURCE.parent / MODEL_NAME,
                        help="local POKE model directory containing the pinned URDF and visual STLs")
    args = parser.parse_args()
    if not SOURCE.is_file() or not (args.model_dir / f"{MODEL_NAME}.urdf").is_file():
        parser.error(f"Supply {SOURCE} and the pinned {MODEL_NAME} model directory; see README.md")
    DEST.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=DEST) as temporary:
        staging = Path(temporary)
        tessellate(SOURCE, staging)
        render_clips(staging, staging / "body.glb", args.model_dir)
        # Each file becomes visible only when fully written. Publish the
        # manifest last so validation can reject any interrupted mixed pack.
        for name in ("front.png", "turntable.gif", "turntable.rgb565",
                     "turntable.tiles.rgb565", "turntable.tiles.inc", "heart.png",
                     "heart.gif", "heart.rgb565", "pulse.rgb565", "azimuth.u16le", "manifest.json"):
            (staging / name).replace(DEST / name)
    print(f"Rendered {WAVE_FRAMES} waving orbit views and {HEART_FRAMES} heart frames")


if __name__ == "__main__":
    main()
