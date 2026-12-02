"""Lay out the portrait, name and official horizontal logo at LCD resolution."""
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont, ImageOps


LOCKUP = Path(__file__).resolve().parents[2] / "assets/images/poke-card-lockup.png"


def profile_page(photo, name, font_path, background, pink):
    page = Image.new("RGB", (240, 284), background)
    with Image.open(photo) as source:
        portrait = ImageOps.fit(ImageOps.exif_transpose(source).convert("RGB"), (180, 180),
                                method=Image.Resampling.LANCZOS)
    mask = Image.new("L", (720, 720))
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, 719, 719), radius=56, fill=255)
    page.paste(portrait, (30, 10), mask.resize(portrait.size, Image.Resampling.LANCZOS))

    draw = ImageDraw.Draw(page)
    for size in range(38, 10, -1):
        font = ImageFont.truetype(font_path, size)
        left, top, right, bottom = draw.textbbox((0, 0), name, font=font)
        if right - left <= 200 and bottom - top <= 39:
            x = (page.width - (right - left)) // 2 - left
            y = 200 + (39 - (bottom - top)) // 2 - top
            draw.text((x, y), name, fill=pink, font=font)
            break
    else:
        raise ValueError("Display name is too long for the badge")
    with Image.open(LOCKUP) as logo:
        page.paste(logo, ((page.width - logo.width) // 2, 249), logo)
    return page
