#!/usr/bin/env python3
"""Pack rendered RGB565 rectangles as independently decodable eight-row LZ4 blocks."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
from tempfile import TemporaryDirectory


STRIP_ROWS = 8
TILE = re.compile(r"WAVE_TILE\(\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*\)")


def extend_length(out, length):
    """An LZ4 nibble of 15 is followed by zero or more 255s and a final byte."""
    if length >= 15:
        full, tail = divmod(length - 15, 255)
        out.extend(b"\xff" * full)
        out.append(tail)


def compress_block(src):
    """Greedy LZ4 block encoder for short strips, using only the Python standard library."""
    out = bytearray()
    anchor = pos = 0
    # The LZ4 block format reserves five final literals and requires a match
    # to start at least twelve bytes before the end for interoperable decoders.
    while pos <= len(src) - 12:
        # Overlapping matches are legal. Bound the search by the start of the
        # match, allowing its end to cross pos (a solid-color run does this).
        length = 4
        match = src.rfind(src[pos:pos + length], 0, pos + length - 1)
        if match < 0:
            pos += 1
            continue

        limit = len(src) - 5 - pos
        # Find the longest match using native bytes searches. Searches stay
        # within one strip, so the two-byte distance always fits.
        probe = 8
        while probe <= limit:
            candidate = src.rfind(src[pos:pos + probe], 0, pos + probe - 1)
            if candidate < 0:
                break
            length, match = probe, candidate
            probe *= 2
        upper = min(limit, probe - 1)
        while length < upper:
            probe = (length + upper + 1) // 2
            candidate = src.rfind(src[pos:pos + probe], 0, pos + probe - 1)
            if candidate < 0:
                upper = probe - 1
            else:
                length, match = probe, candidate

        literals = pos - anchor
        out.append((min(15, literals) << 4) | min(15, length - 4))
        extend_length(out, literals)
        out.extend(src[anchor:pos])
        out.extend(struct.pack("<H", pos - match))
        extend_length(out, length - 4)
        pos += length
        anchor = pos

    literals = len(src) - anchor
    out.append(min(15, literals) << 4)
    extend_length(out, literals)
    out.extend(src[anchor:])
    return bytes(out) if len(out) < len(src) else src


def pack_image(packed, pixels, width, height):
    stride = width * 2
    if width <= 0 or height <= 0 or len(pixels) != stride * height:
        raise ValueError(f"Incomplete {width} x {height} RGB565 rectangle")
    start = len(packed)
    count = (height + STRIP_ROWS - 1) // STRIP_ROWS
    packed.extend(bytes(4 * (count + 1)))
    for strip in range(count):
        struct.pack_into("<I", packed, start + 4 * strip, len(packed) - start)
        begin = strip * STRIP_ROWS * stride
        packed.extend(compress_block(pixels[begin:begin + STRIP_ROWS * stride]))
    size = len(packed) - start
    struct.pack_into("<I", packed, start + 4 * count, size)
    return start, size


def checked_bytes(path, digest):
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != digest:
        raise ValueError(f"{path.name} does not match manifest.json")
    return data


def build_pack(assets):
    manifest = json.loads((assets / "manifest.json").read_text())
    width, height = manifest["width"], manifest["height"]
    tiles = manifest["wave_tiles"]
    index = checked_bytes(assets / "turntable.tiles.inc", tiles["index_sha256"]).decode("ascii")
    pixels = checked_bytes(assets / "turntable.tiles.rgb565", tiles["sha256"])
    rows = index.splitlines()
    if len(rows) != manifest["frame_count"] or tiles["bands"] != 2:
        raise ValueError("Unexpected number of wave frames or bands")
    packed = bytearray()
    descriptors = ["static const turntable_tile_t s_wave_tiles[][TURNTABLE_WAVE_BANDS] = {"]
    end = 0
    for row in rows:
        parts = TILE.findall(row)
        if len(parts) != tiles["bands"]:
            raise ValueError("Incomplete wave tile index")
        entries = []
        for part in parts:
            x, y, w, h, offset = map(int, part)
            if x + w > width or y + h > height or offset != end:
                raise ValueError("Invalid wave tile bounds or offset")
            end = offset + 2 * w * h
            start, size = pack_image(packed, pixels[offset:end], w, h)
            entries.append(f"WAVE_TILE({x}, {y}, {w}, {h}, {start}, {size})")
        descriptors.append("    { " + ", ".join(entries) + " },")
    if end != len(pixels):
        raise ValueError("Trailing wave pixels")
    descriptors.append("};")

    for name in ("heart", "pulse"):
        clip = manifest[name]
        w, h = clip.get("width", width), clip.get("height", height)
        pixels = checked_bytes(assets / (name + ".rgb565"), clip["sha256"])
        frame_size = w * h * 2
        if len(pixels) != frame_size * clip["frame_count"] or clip["frame_bytes"] != frame_size:
            raise ValueError(f"Invalid {name} clip size")
        descriptors.append(f"static const lv_image_dsc_t s_{name}s[] = {{")
        for offset in range(0, len(pixels), frame_size):
            start, size = pack_image(packed, pixels[offset:offset + frame_size], w, h)
            descriptors.append(f"    STRIP_IMAGE({w}, {h}, {start}, {size}),")
        descriptors.append("};")
    return packed, "\n".join(descriptors) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--assets", type=Path, required=True)
    parser.add_argument("--output-dir", type=Path, required=True)
    args = parser.parse_args()
    packed, index = build_pack(args.assets)
    args.output_dir.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=args.output_dir) as tmp:
        binary = Path(tmp) / "turntable.strips.bin"
        descriptors = Path(tmp) / "turntable.strips.inc"
        binary.write_bytes(packed)
        descriptors.write_bytes(index.encode("ascii"))
        binary.replace(args.output_dir / binary.name)
        descriptors.replace(args.output_dir / descriptors.name)
    print(f"Packed wave, heart and pulse into {len(packed):,} bytes")


if __name__ == "__main__":
    main()
