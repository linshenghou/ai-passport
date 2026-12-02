"""Render the badge's separate, native-resolution contact page."""
from math import sqrt

from PIL import Image, ImageDraw, ImageFont, ImageOps
import qrcode
from qrcode.constants import ERROR_CORRECT_M


SIZE = (240, 244)
BACKGROUND = (8, 10, 13)
PINK = (247, 201, 215)
PAPER = (252, 234, 240)
INK = (35, 21, 31)
FIELD = 194


def _contact_code(page, data):
    qr = qrcode.QRCode(error_correction=ERROR_CORRECT_M, border=4)
    qr.add_data(data, optimize=8)
    qr.make(fit=True)
    grid = qr.get_matrix()
    count = len(grid)

    # The entire square, including its four-module quiet zone, must fit in
    # the field. For a denser contact, use a soft square to retain larger cells.
    step = int((FIELD - 2) / sqrt(2)) // count
    circular = step >= 3
    if not circular:
        step = (FIELD - 6) // count
    if step < 3:
        raise ValueError("Contact data is too dense for this badge; shorten the card or link")

    side = FIELD if circular else count * step + 6
    x, y = (SIZE[0] - side) // 2, (202 - side) // 2
    scale = 3
    mask = Image.new("L", (side * scale, side * scale))
    brush = ImageDraw.Draw(mask)
    box = (0, 0, mask.width - 1, mask.height - 1)
    if circular:
        brush.ellipse(box, fill=255)
    else:
        brush.rounded_rectangle(box, radius=8 * scale, fill=255)
    page.paste(PAPER, (x, y, x + side, y + side),
               mask.resize((side, side), Image.Resampling.LANCZOS))

    # Every source module lands on an integer square of LCD pixels.
    x += (side - count * step) // 2
    y += (side - count * step) // 2
    draw = ImageDraw.Draw(page)
    for row, modules in enumerate(grid):
        for col, dark in enumerate(modules):
            if dark:
                left, top = x + col * step, y + row * step
                draw.rectangle((left, top, left + step - 1, top + step - 1), fill=INK)


def contact_page(mascot, data, caption, font):
    page = Image.new("RGB", SIZE, BACKGROUND)
    if data:
        _contact_code(page, data)

    avatar = ImageOps.contain(mascot, (36, 36), Image.Resampling.LANCZOS)
    label = ImageFont.truetype(font, 16)
    draw = ImageDraw.Draw(page)
    left, top, right, bottom = draw.textbbox((0, 0), caption, font=label)
    gap = 6
    x = (page.width - avatar.width - gap - (right - left)) // 2
    center = 222 if data else page.height // 2
    page.paste(avatar, (x, center - avatar.height // 2), avatar)
    draw.text((x + avatar.width + gap - left, center - (bottom - top) // 2 - top),
              caption, fill=PINK, font=label)
    return page
