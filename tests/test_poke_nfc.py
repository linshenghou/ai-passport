"""Check the on-tag bytes, space boundaries, and the portable contact."""

from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "poke_card"))
from nfc import phone_files, website_files


class ContactTagTests(unittest.TestCase):
    def test_uri(self):
        for prefix, url, suffix in [
            (4, "https://card.example/a?1#b", "card.example/a?1#b"),
            (2, "https://www.card.example/破壳", "card.example/破壳"),
        ]:
            files = website_files(url)
            data = files["website.ndef"]
            encoded = suffix.encode("utf-8")
            self.assertEqual(data, bytes([0xD1, 1, 1 + len(encoded), ord("U"), prefix]) + encoded)
            self.assertEqual(files["website.tlv"], bytes([3, len(data)]) + data + b"\xfe")
        for url in ["http://card.example", "https:///card", "https://a:b@card.example/",
                    "https://card.example/\nname", "https://card.example\\name/"]:
            with self.assertRaises(ValueError):
                website_files(url)

    def test_memory_limit_includes_tlv(self):
        prefix = "https://"
        suffix = "card.example/".ljust(136, "a")
        self.assertEqual(len(website_files(prefix + suffix)["website.tlv"]), 144)
        with self.assertRaises(ValueError):
            website_files(prefix + suffix + "b")

    def test_tel_record_and_separate_vcard_record(self):
        number = "+12025550123"
        files = phone_files(number, "A, B; C", True)
        self.assertEqual(files["phone.ndef"], b"\xd1\x01\x0dU\x05" + number.encode("ascii"))
        vcard = files["contact.vcf"]
        self.assertEqual(vcard.decode("utf-8").split("\r\n"), [
            "BEGIN:VCARD", "VERSION:3.0", "FN:A\\, B\\; C", "N:A\\, B\\; C;;;;",
            "TEL;TYPE=CELL:" + number, "END:VCARD", ""])
        self.assertEqual(files["contact.ndef"], b"\xd2\x0a" + bytes([len(vcard)]) + b"text/vcard" + vcard)
        self.assertLessEqual(len(files["contact.tlv"]), 144)
        self.assertNotIn("contact.ndef", phone_files(number, "Guest"))
        with self.assertRaises(ValueError):
            phone_files(number, None, True)
        with self.assertRaises(ValueError):
            phone_files(number, "Guest\r\nTEL:test")

    def test_large_contact_still_fits_a_vcf_file(self):
        name = "姓名" * 25
        files = phone_files("+12025550123", name)
        lines = files["contact.vcf"].split(b"\r\n")
        self.assertTrue(all(len(line) <= 75 for line in lines))
        self.assertTrue(any(line.startswith(b" ") for line in lines))
        self.assertIn("FN:" + name, files["contact.vcf"].decode().replace("\r\n ", ""))
        with self.assertRaises(ValueError):
            phone_files("+12025550123", name, True)


if __name__ == "__main__":
    unittest.main()
