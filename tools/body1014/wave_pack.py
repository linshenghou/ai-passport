"""Trim the backdrop around two lossless RGB565 bands per waving pose."""
from hashlib import sha256

import numpy as np


def pack_wave(staging, count, width, height):
    """Keep the raw reference for host verification and emit the Flash assets."""
    if width % 2 or height % 2:
        raise ValueError("Wave frames must have even dimensions")
    frames = np.fromfile(staging / "turntable.rgb565", dtype="<u2").reshape(count, height, width)
    packed = bytearray()
    rows = []
    band_height = height // 2
    for frame in frames:
        tiles = []
        for top in (0, band_height):
            band = frame[top:top + band_height]
            ys, xs = np.nonzero(band != 0x0841)
            # Even-aligned pixel pairs keep each Flash address and stride
            # 32-bit aligned, including the two-pixel blank-band sentinel.
            if xs.size:
                x0, x1 = int(xs.min()) & ~1, (int(xs.max()) + 2) & ~1
                y0, y1 = int(ys.min()), int(ys.max()) + 1
            else:
                x0, x1, y0, y1 = 0, 2, 0, 1
            tiles.append(f"WAVE_TILE({x0}, {top + y0}, {x1 - x0}, {y1 - y0}, {len(packed)})")
            packed.extend(band[y0:y1, x0:x1].tobytes())
        rows.append("{ " + ", ".join(tiles) + " },")
    binary_file = "turntable.tiles.rgb565"
    index_file = "turntable.tiles.inc"
    index = ("\n".join(rows) + "\n").encode("ascii")
    (staging / binary_file).write_bytes(packed)
    (staging / index_file).write_bytes(index)
    return {"binary_file": binary_file, "index_file": index_file, "bands": 2,
            "band_height": band_height, "binary_bytes": len(packed), "sha256": sha256(packed).hexdigest(),
            "index_sha256": sha256(index).hexdigest()}
