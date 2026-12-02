"""Draw a translucent heart anchored between the two hands, and time its beat."""
import math

import numpy as np
from PIL import Image

PULSE_FRAMES = 22
PULSE_FRAME_MS = 50
PULSE_BOX = (40, 84, 120, 164)  # x0, y0, x1, y1 in the 160 × 216 frame.


def beat_strength(index):
    """Primary contraction, smaller echo and recovery over a 1.1-second hold."""
    t = index * PULSE_FRAME_MS / 1000

    def lobe(start, peak, end):
        if not start < t < end:
            return 0.
        u = (t - start) / (peak - start) if t <= peak else (end - t) / (end - peak)
        return .5 - .5 * math.cos(math.pi * u)

    return lobe(.05, .20, .43) + .70 * lobe(.43, .60, 1.02)


# The front face is a single translucent color. Two progressively darker
# tones of the same pink along the lower right describe its thickness.
BRAND_PINK = (247, 201, 215)  # #F7C9D7, shared with the POKE lettering.
MATERIALS = {
    ".": (0, 0, 0, 0.),
    "p": (*BRAND_PINK, .54),
    "s": (200, 163, 174, .54),
    "b": (151, 123, 131, .58),
}
PIXEL_HEART = np.array([[MATERIALS[cell] for cell in row] for row in (
    "...ppp.....ppp...",
    "..ppppp...pppps..",
    ".ppppppp.pppppss.",
    "pppppppppppppppsb",
    "pppppppppppppppsb",
    "ppppppppppppppssb",
    "pppppppppppppssbb",
    ".pppppppppppssbb.",
    "..pppppppppssbb..",
    "...pppppppssbb...",
    "....pppppssbb....",
    ".....pppssbb.....",
    "......ppssb......",
    ".......psb.......",
    "........b........",
)], dtype=float)


def heart_light(image, index_tips, thumb_tips, strength, supersample, beat=0.):
    """Blend the pixel heart directly over the robot at the native LCD grid."""
    top = np.mean(index_tips, axis=0) / supersample
    bottom = np.mean(thumb_tips, axis=0) / supersample
    center = .43 * top + .57 * bottom
    full_width = min(68., 2.92 * (bottom[1] - top[1]))
    width = round(full_width * (.68 + .32 * strength) * (.67 + .33 * beat))
    if strength <= 0 or width < 2:
        return image

    rows, columns = PIXEL_HEART.shape[:2]
    height = round(width * rows / columns)
    x0, y0 = np.rint(center - np.array([width, height]) / 2).astype(int)
    # Index by LCD pixel center before supersampling. Each color boundary
    # lands on an exact display pixel even as the heart changes size.
    x = (2 * np.arange(width) + 1) * columns // (2 * width)
    y = (2 * np.arange(height) + 1) * rows // (2 * height)
    cells = PIXEL_HEART[y[:, None], x]
    cells = cells.repeat(supersample, axis=0).repeat(supersample, axis=1)
    box = (x0 * supersample, y0 * supersample,
           (x0 + width) * supersample, (y0 + height) * supersample)
    base = np.asarray(image.crop(box), dtype=float)
    alpha = cells[..., 3:] * strength * (.86 + .14 * beat)
    composite = base + alpha * (cells[..., :3] - base)
    result = image.copy()
    result.paste(Image.fromarray(np.rint(composite).astype('uint8')), box[:2])
    return result
