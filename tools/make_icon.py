#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Draw release/icon.png, Grip Map's NBT Manager menu icon.

The same family as MEthanol's and GarageBook's icons (the BMW orange tile, bold
white shapes, a row of dots filled part of the way), with a motif of its own:
the g-force circle with its dot in a right turn. Drawn
from shapes only (no fonts or other images) at 4x and reduced, so the file can
be remade exactly. Manager wants a non-interlaced 256 x 256 8-bit RGBA PNG of
at most 128 KiB.
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw

SIZE, SCALE = 256, 4
TOP, BOTTOM = (0xFF, 0x7A, 0x26), (0xC2, 0x3A, 0x00)  # light top-left, dark bottom-right
WHITE = (255, 255, 255, 255)
DIM = (255, 255, 255, 90)
CLEAR = (0, 0, 0, 0)


def draw():
    n = SIZE * SCALE
    tile = Image.new("RGBA", (n, n))
    px = tile.load()
    for y in range(n):
        for x in range(n):
            t = (x + y) / (2 * (n - 1))
            px[x, y] = tuple(round(a + (b - a) * t) for a, b in zip(TOP, BOTTOM)) + (255,)
    mask = Image.new("L", (n, n), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, n - 1, n - 1), radius=int(n * 0.2), fill=255)
    icon = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    icon.paste(tile, (0, 0), mask)

    glyph = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    g = ImageDraw.Draw(glyph)
    cx, cy, radius, stroke = n / 2, n * 0.44, n * 0.29, n * 0.05

    def disc(x, y, r, fill):
        g.ellipse((x - r, y - r, x + r, y + r), fill=fill)

    thin, reach = n * 0.014, radius + n * 0.05
    g.rectangle((cx - thin, cy - reach, cx + thin, cy + reach), fill=WHITE)
    g.rectangle((cx - reach, cy - thin, cx + reach, cy + thin), fill=WHITE)
    g.ellipse((cx - radius, cy - radius, cx + radius, cy + radius), outline=WHITE, width=int(stroke))
    dot_x, dot_y = cx + radius * 0.42, cy - radius * 0.42
    disc(dot_x, dot_y, n * 0.095, CLEAR)  # the tile shows around the dot
    disc(dot_x, dot_y, n * 0.066, WHITE)
    dots, lit, dot = 9, 6, n * 0.028
    for i in range(dots):
        disc(n / 2 + (i - (dots - 1) / 2) * n * 0.0735, n * 0.89, dot, WHITE if i < lit else DIM)
    icon.alpha_composite(glyph)
    return icon.resize((SIZE, SIZE), Image.LANCZOS)


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else "release/icon.png")
    draw().save(out, "PNG", optimize=True)
    print(f"{out}: {out.stat().st_size} bytes")


if __name__ == "__main__":
    main()
