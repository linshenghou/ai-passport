#!/usr/bin/env python3
"""Prepare a contact link for an AI Passport's passive NTAG213.

Phone writers can use the URI directly or import a supported .ndef file. The
.tlv file contains the NDEF TLV and terminator for the Type 2 user data area.
It contains no UID, capability container, lock bytes or configuration pages.
"""

import argparse
from pathlib import Path
import re
from urllib.parse import urlsplit


OUTPUT = Path(__file__).resolve().parents[2] / "build" / "poke-card" / "nfc"
USER_BYTES = 144


def short_record(tnf, record_type, payload):
    # One unchunked short record, with both message-boundary flags set.
    size = 3 + len(record_type) + len(payload)
    if size + 3 > USER_BYTES:  # one-byte type, one-byte length, terminator
        raise ValueError(f"The record needs {size + 3} bytes of the tag's {USER_BYTES}-byte data area.")
    return bytes([0xD0 | tnf, len(record_type), len(payload)]) + record_type + payload


def tag_files(stem, record):
    return {stem + ".ndef": record, stem + ".tlv": bytes([0x03, len(record)]) + record + b"\xfe"}


def website_files(url):
    parsed = urlsplit(url)
    if (parsed.scheme != "https" or not parsed.hostname or parsed.username is not None
            or any(ch.isspace() or ord(ch) < 32 or ch == "\\" for ch in url)):
        raise ValueError("Supply an absolute HTTPS card URL without credentials or whitespace.")
    # NFC Forum URI RTD codes preserve the path, query and fragment.
    suffix = url[len("https://"):]
    prefix = 0x04
    if suffix.startswith("www."):
        prefix, suffix = 0x02, suffix[4:]
    return tag_files("website", short_record(1, b"U", bytes([prefix]) + suffix.encode("utf-8")))


def fold_vcard_line(line):
    # vCard content lines wrap after 75 octets; keep UTF-8 code points whole.
    parts = [bytearray()]
    for char in line:
        encoded = char.encode("utf-8")
        if len(parts[-1]) + len(encoded) > 75:
            parts.append(bytearray(b" "))
        parts[-1].extend(encoded)
    return b"\r\n".join(parts)


def phone_files(phone, name=None, vcard_tag=False):
    if not re.fullmatch(r"\+[1-9][0-9]{1,14}", phone):
        raise ValueError("Use an international phone number starting with + and its country code.")
    files = tag_files("phone", short_record(1, b"U", b"\x05" + phone.encode("ascii")))
    if name is None:
        if vcard_tag:
            raise ValueError("Supply a display name for the contact record.")
        return files
    if not name.strip() or any(ord(ch) < 32 for ch in name):
        raise ValueError("Supply a nonempty single-line contact name.")
    escaped = name.replace("\\", "\\\\").replace(";", "\\;").replace(",", "\\,")
    lines = ["BEGIN:VCARD", "VERSION:3.0", "FN:" + escaped, "N:" + escaped + ";;;;",
             "TEL;TYPE=CELL:" + phone, "END:VCARD"]
    card = b"".join(fold_vcard_line(line) + b"\r\n" for line in lines)
    files["contact.vcf"] = card
    if vcard_tag:
        files.update(tag_files("contact", short_record(2, b"text/vcard", card)))
    return files


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    target = parser.add_mutually_exclusive_group(required=True)
    target.add_argument("--url", help="Public HTTPS address of the mobile contact page")
    target.add_argument("--phone", help="International phone number for the tel URI")
    parser.add_argument("--name", help="Display name for a portable .vcf with --phone")
    parser.add_argument("--vcard-tag", action="store_true", help="Also package the vCard as a separate NDEF choice")
    args = parser.parse_args()
    try:
        if args.url is not None:
            if args.name is not None or args.vcard_tag:
                parser.error("--name and --vcard-tag apply to --phone")
            files = website_files(args.url)
        else:
            files = phone_files(args.phone, args.name, args.vcard_tag)
    except ValueError as error:
        parser.error(str(error))
    OUTPUT.mkdir(parents=True, exist_ok=True)
    for filename, data in files.items():
        (OUTPUT / filename).write_bytes(data)
        print(f"{OUTPUT / filename} ({len(data)} bytes)")


if __name__ == "__main__":
    main()
