"""Verify the independent QR artwork and scanner using fictional fixtures."""
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import numpy as np
from PIL import Image, ImageFont
import qrcode
import zxingcpp

from contact_art import BACKGROUND, INK, PAPER, SIZE, contact_page
from nfc import phone_files
from pack import lcd_page


class ContactArtworkTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.mascot = Image.new("RGBA", (205, 211), (247, 201, 215, 255))
        # Pillow bundles this typeface. The synthetic English caption has no
        # dependency on a particular platform's installed CJK fonts.
        fonts = TemporaryDirectory()
        cls.addClassCleanup(fonts.cleanup)
        cls.font = Path(fonts.name) / "test.ttf"
        cls.font.write_bytes(ImageFont.load_default(size=15).path.getvalue())

    def test_contact_at_native_size_and_transformed(self):
        data = phone_files("+12025550123", "Badge Test")["contact.vcf"]
        page = contact_page(self.mascot, data, "Contact", self.font)
        raw, native = lcd_page(page)
        self.assertEqual(len(raw), SIZE[0] * SIZE[1] * 2)
        for frame in [native, native.rotate(8, Image.Resampling.BILINEAR),
                      native.resize((180, 183), Image.Resampling.LANCZOS)]:
            codes = zxingcpp.read_barcodes(frame, formats=zxingcpp.BarcodeFormat.QRCode)
            self.assertEqual([code.bytes for code in codes], [data])

    def test_quiet_zone_and_separate_mascot(self):
        data = b"https://example.invalid/"
        page = contact_page(self.mascot, data, "Contact", self.font)
        pixels = np.asarray(page)
        ys, xs = np.where((pixels[:202] == INK).all(axis=2))
        qr = qrcode.QRCode(border=0)
        qr.add_data(data, optimize=8)
        qr.make(fit=True)
        step = (xs.max() - xs.min() + 1) // qr.modules_count
        gap = step * 4
        x, y = xs.min(), ys.min()
        right, bottom = xs.max() + 1, ys.max() + 1
        for band in (pixels[y-gap:y, x-gap:right+gap], pixels[bottom:bottom+gap, x-gap:right+gap],
                     pixels[y:bottom, x-gap:x], pixels[y:bottom, right:right+gap]):
            self.assertTrue(np.all(band == PAPER))
        self.assertTrue(np.all(pixels[200:203] == BACKGROUND))
        self.assertTrue(np.any(pixels[204:240] != BACKGROUND))

    def test_unconfigured_and_oversized_data(self):
        empty = contact_page(self.mascot, None, "No contact", self.font)
        self.assertFalse(zxingcpp.read_barcodes(empty, formats=zxingcpp.BarcodeFormat.QRCode))
        with self.assertRaisesRegex(ValueError, "too dense"):
            contact_page(self.mascot, b"x" * 800, "Contact", self.font)


if __name__ == "__main__":
    unittest.main()
