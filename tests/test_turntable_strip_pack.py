#!/usr/bin/env python3
"""Exercise the animation packer's LZ4 payloads and random-access strip table."""
from pathlib import Path
import random
import struct
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools/body1014"))
from pack_strips import pack_image


def restore_block(block, raw_size):
    """Read ordinary LZ4 tokens, including extended lengths and overlapping copies."""
    if len(block) == raw_size:
        return block
    output = bytearray()
    encoded = iter(block)

    def read_length(nibble):
        length = nibble
        if length == 15:
            for extra in encoded:
                length += extra
                if extra != 255:
                    break
        return length

    for token in encoded:
        literals = read_length(token >> 4)
        output.extend(next(encoded) for _ in range(literals))
        low = next(encoded, None)
        if low is None:
            break
        distance = low | (next(encoded) << 8)
        for _ in range(4 + read_length(token & 15)):
            output.append(output[-distance])
    return output


class AnimationStripPackTest(unittest.TestCase):
    def test_mixed_blocks_can_be_read_independently_in_reverse(self):
        noise = random.Random(84)
        raw = bytes(noise.getrandbits(8) for _ in range(2560))
        repeated = b"\x41\x08" * 1280
        # Long literal prefix, overlapping match and a partial final strip.
        partial = raw[:270] + b"\x42" * 365 + raw[:5]
        source = raw + repeated + partial
        output = bytearray(b"unrelated bytes")
        start, size = pack_image(output, source, 160, 18)
        offsets = struct.unpack_from("<4I", output, start)
        self.assertEqual((start, offsets[0], offsets[-1]), (15, 16, size))
        self.assertEqual(offsets[1] - offsets[0], len(raw))
        self.assertLess(offsets[2] - offsets[1], len(repeated))
        self.assertLess(offsets[3] - offsets[2], len(partial))
        for i, expected in reversed(tuple(enumerate((raw, repeated, partial)))):
            block = output[start + offsets[i]:start + offsets[i + 1]]
            self.assertEqual(restore_block(block, len(expected)), expected)

    def test_single_pixel_and_truncated_rectangle(self):
        packed = bytearray()
        self.assertEqual(pack_image(packed, b"ab", 1, 1), (0, 10))
        self.assertEqual(packed, struct.pack("<II", 8, 10) + b"ab")
        with self.assertRaises(ValueError):
            pack_image(packed, b"abc", 2, 1)
        self.assertEqual(len(packed), 10)


if __name__ == "__main__":
    unittest.main()
