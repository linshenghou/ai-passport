#!/usr/bin/env python3
"""Package the actual LVGL host captures as reviewable PNG/GIF previews (Pillow)."""
import argparse
from pathlib import Path
from PIL import Image


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, nargs="?",
                        default=Path(__file__).resolve().parents[2] / "build/taku-preview")
    root = parser.parse_args().directory
    frames = [Image.open(root / f"ui-{i:02d}.ppm").convert("RGB") for i in range(72)]
    frames[0].save(root / "taku-ui.png")
    frames[0].resize((720, 960), Image.Resampling.NEAREST).save(root / "taku-ui-large.png")
    # GIF resolution is 10 ms: this pattern averages exactly 12 FPS over six seconds.
    frames[0].save(root / "taku-ui.gif", save_all=True, append_images=frames[1:],
                   duration=[80, 80, 90] * 24, loop=0, optimize=False, disposal=2)
    sheet = Image.new("RGB", (960, 640), "#202020")
    for j, i in enumerate(range(0, 72, 9)):
        sheet.paste(frames[i], ((j % 4) * 240, (j // 4) * 320))
    sheet.save(root / "taku-ui-contact.png")
    for name in ("ui-paused", "ui-keys-unavailable", "ui-recreated"):
        Image.open(root / (name + ".ppm")).save(root / (name + ".png"))
    print(f"Exported LVGL UI previews to {root}")


if __name__ == "__main__":
    main()
