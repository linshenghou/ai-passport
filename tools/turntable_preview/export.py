#!/usr/bin/env python3
"""Package the actual LVGL host captures as reviewable PNG/GIF previews (Pillow)."""
import argparse
from pathlib import Path
from PIL import Image


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, nargs="?",
                        default=Path(__file__).resolve().parents[2] / "build/turntable-preview")
    root = parser.parse_args().directory
    count, fps, trigger, *opening_durations = map(int, (root / "wave-timing.txt").read_text().split())
    frames = [Image.open(root / f"ui-{i:02d}.ppm").convert("RGB") for i in range(count)]
    frames[0].save(root / "turntable-ui.png")
    frames[0].resize((720, 960), Image.Resampling.NEAREST).save(root / "turntable-ui-large.png")
    # GIF timestamps have 10 ms resolution. Round the cumulative time so the
    # entire loop has the same duration as the firmware clock.
    ticks = [round(i * 100 / fps) for i in range(count + 1)]
    wave_durations = [(b - a) * 10 for a, b in zip(ticks, ticks[1:])]
    frames[0].save(root / "turntable-ui.gif", save_all=True, append_images=frames[1:],
                   duration=wave_durations, loop=0, optimize=False, disposal=2)
    action = []
    action_durations = []
    for row in (root / "heart-timing.txt").read_text().splitlines():
        name, duration = row.split()
        with Image.open(root / f"{name}.ppm") as image:
            action.append(image.convert("RGB"))
        action_durations.append(int(duration))
    # Older captures can start at the robot or show just the splash first.
    pages = ("ui-splash", "ui-profile", "ui-contact", "ui-profile")
    if len(opening_durations) not in (0, 1, len(pages)):
        raise ValueError("Invalid number of opening scenes in wave-timing.txt")
    pages = pages[:len(opening_durations)]
    opening = {}
    for name in dict.fromkeys(pages):
        with Image.open(root / f"{name}.ppm") as image:
            image.save(root / f"{name}.png")
            opening[name] = image.convert("RGB")
    combined = [opening[name] for name in pages] + frames[:trigger] + action
    durations = opening_durations + wave_durations[:trigger] + action_durations
    combined[0].save(root / "poke-robotics.gif", save_all=True, append_images=combined[1:],
                     duration=durations, loop=0, optimize=False, disposal=2)
    sheet = Image.new("RGB", (960, 640), "#202020")
    for j in range(8):
        i = j * count // 8
        sheet.paste(frames[i], ((j % 4) * 240, (j // 4) * 320))
    sheet.save(root / "turntable-ui-contact.png")
    for name in ("ui-heart", "ui-keys-unavailable", "ui-recreated"):
        Image.open(root / (name + ".ppm")).save(root / (name + ".png"))
    print(f"Exported LVGL UI previews to {root}")


if __name__ == "__main__":
    main()
