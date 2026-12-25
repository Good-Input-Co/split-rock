#!/usr/bin/env python3
"""Draws fade-end.png and fade-middle.png, the shade the top bar casts.

It is a blurred shadow with a negative spread: along the bar it is narrower
than the paper and rounds off to nothing before the paper's sides; downwards
only the far half of the blur is kept, and the last of it is taken down to
nothing with no step. Drawn at full strength, so the app's own opacity is what
is rounded to the screen's steps, and only once.
"""
import math
import struct
import sys
import zlib
from pathlib import Path

SCALE = 3
WIDE, TALL = 96, 18  # as the app draws them


def smooth(t):
    t = min(1.0, max(0.0, t))
    return t * t * t * (t * (6 * t - 15) + 10)


def down(t):  # 1 under the bar, 0 at the end, flat where it ends
    tail = math.erfc(t * 1.55) - math.erfc(1.55) * t
    return tail * (1 - smooth((t - 0.45) / 0.55))


def png(path, columns, rows, alpha):
    raw = b"".join(b"\0" + b"".join(bytes((0, 0, 0, round(255 * alpha(x, y)))) for x in range(columns)) for y in range(rows))
    chunk = lambda kind, data: struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", columns, rows, 8, 6, 0, 0, 0))
                     + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


here = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).parent
rows = TALL * SCALE
png(here / "fade-end.png", WIDE * SCALE, rows, lambda x, y: smooth((x + 0.5) / (WIDE * SCALE)) * down(y / (rows - 1)))
png(here / "fade-middle.png", 4, rows, lambda x, y: down(y / (rows - 1)))
