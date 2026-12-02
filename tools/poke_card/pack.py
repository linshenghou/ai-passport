#!/usr/bin/env python3
"""Pack two native LCD pages. All portrait, contact and output files stay local."""
import argparse
from pathlib import Path
from tempfile import TemporaryDirectory

from fontTools.ttLib import TTFont
import numpy as np
from PIL import Image, ImageOps
import zxingcpp

from badge_profile import profile_page
from contact_art import contact_page
from nfc import phone_files

BACKGROUND = (8, 10, 13)
PINK = (247, 201, 215)
ROOT = Path(__file__).resolve().parents[2]
DEFAULT_DIR = ROOT / "assets/private/poke_card"


def read_contact_qr(image):
    codes = zxingcpp.read_barcodes(image, formats=zxingcpp.BarcodeFormat.QRCode)
    if len(codes) != 1:
        raise ValueError("Expected one readable QR code")
    return codes[0].bytes


def choose_font(path, texts):
    if not path:
        candidates = [Path("/System/Library/Fonts/Hiragino Sans GB.ttc"),
                      Path("/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc")]
        path = next((p for p in candidates if p.is_file()), None)
    if not path:
        raise ValueError("Provide --font with a TTF, OTF or TTC covering the badge text")
    with TTFont(path, fontNumber=0, lazy=True) as font:
        cmap = font.getBestCmap()
        if not all(ord(c) in cmap for text in texts for c in text):
            raise ValueError("Selected font is missing one or more badge glyphs")
    return str(path)


def lcd_page(image):
    value = np.asarray(image, dtype=np.uint16)
    r, g, b = value.transpose(2, 0, 1)
    words = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
    r, g, b = words >> 11, (words >> 5) & 63, words & 31
    colors = np.stack((r * 255 // 31, g * 255 // 63, b * 255 // 31), axis=-1)
    return words.astype("<u2").tobytes(), Image.fromarray(colors.astype("uint8"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mascot", required=True, type=Path)
    parser.add_argument("--font", type=Path, help="font file supporting the name and Chinese labels")
    parser.add_argument("--name", required=True)
    parser.add_argument("--photo", type=Path, required=True)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--phone", help="international contact number including +country code")
    source.add_argument("--qr-image", type=Path, help="original contact QR image instead of a phone number")
    parser.add_argument("--output", type=Path, default=DEFAULT_DIR)
    args = parser.parse_args()
    if not args.name.strip() or any(ord(c) < 32 for c in args.name):
        parser.error("Provide a nonempty, single-line display name")
    if args.phone:
        data = phone_files(args.phone, args.name)["contact.vcf"]
        caption = "保存联系人"
    else:
        with Image.open(args.qr_image) as qr:
            data = read_contact_qr(qr.convert("RGB"))
        caption = "扫码联系"
    font = choose_font(args.font, [args.name, caption])
    with Image.open(args.mascot) as original:
        mascot = ImageOps.exif_transpose(original).convert("RGBA")
    mascot = mascot.crop(mascot.getchannel("A").getbbox())
    pages = {"home": profile_page(args.photo, args.name, font, BACKGROUND, PINK),
             "contact": contact_page(mascot, data, caption, font)}
    args.output.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=args.output) as temp:
        staged = Path(temp)
        for name, page in pages.items():
            raw, preview = lcd_page(page)
            if name == "contact" and read_contact_qr(preview) != data:
                raise ValueError("The rendered contact code did not preserve the original data")
            (staged / f"{name}.rgb565").write_bytes(raw)
            preview.save(staged / f"{name}.png")
        for path in staged.iterdir():
            path.replace(args.output / path.name)
    print("Packed the profile and contact pages.")


if __name__ == "__main__":
    main()
