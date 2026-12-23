#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Draws the app icon (needs Pillow): resources/couchsync.png and .ico.

A couch whose backrest is the play button. Flat colours, no background tile. Coordinates are on a
256 grid; every size is drawn on its own, with wider gaps when small so the parts stay readable.
"""
import pathlib
import sys

from PIL import Image, ImageChops, ImageDraw

BODY, SEAT, INK, LEGS = "#F2B233", "#D98E1B", "#22242A", "#8C5A14"
SS = 8  # supersampling


def draw(size):
    n = size * SS
    small = size <= 32
    gap = max(8.0, 256 / size)  # at least one pixel

    def px(v):  # to pixels; small sizes snap to whole ones so edges stay sharp
        return round(v * size / 256) * SS if small else v * n / 256

    def box(x0, y0, x1, y1, r, grow=0.0):
        m = Image.new("L", (n, n))
        g = grow * n / 256
        ImageDraw.Draw(m).rounded_rectangle(
            (px(x0) - g, px(y0) - g, px(x1) + g - 1, px(y1) + g - 1), r * n / 256 + g, fill=255)
        return m

    def mirrored(m):
        return ImageChops.lighter(m, m.transpose(Image.Transpose.FLIP_LEFT_RIGHT))

    arm = (0, 112, 48, 208, 22)
    seat = (48 + gap, 160, 128 - gap / 2, 208, 9)  # one of two: it is for watching together
    back = box(24, 40, 232, 200, 32)
    back = ImageChops.subtract(back, mirrored(box(*arm, grow=gap)))
    back = ImageChops.subtract(back, box(0, 160 - gap, 256, 256, 0))
    leg = box(24, 200, 48, 228, 5)

    # Play triangle with softly rounded corners, centred on the backrest by weight.
    tri = Image.new("L", (n, n))
    k = 5 * n / 256
    cx, cy, h = 127, 96, 33
    pts = [(v[0] * n / 256, v[1] * n / 256) for v in ((cx - 20, cy - h), (cx + 40, cy), (cx - 20, cy + h))]
    d = ImageDraw.Draw(tri)
    d.polygon(pts, fill=255)
    d.line(pts + pts[:2], fill=255, width=round(2 * k), joint="curve")
    for x, y in pts:
        d.ellipse((x - k, y - k, x + k, y + k), fill=255)

    out = Image.new("RGBA", (n, n), BODY + "00")
    for mask, colour in ((mirrored(leg), LEGS), (back, BODY), (mirrored(box(*seat)), SEAT),
                         (mirrored(box(*arm)), BODY), (tri, INK)):
        layer = Image.new("RGBA", (n, n), colour)
        layer.putalpha(mask)
        out = Image.alpha_composite(out, layer)
    return out.resize((size, size), Image.Resampling.BOX)


if __name__ == "__main__":
    res = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else pathlib.Path(__file__).parent.parent / "resources"
    sizes = [16, 20, 24, 32, 40, 48, 64, 128, 256]
    images = [draw(s) for s in sizes]
    images[-1].save(res / "couchsync.png", optimize=True)
    images[-1].save(res / "couchsync.ico", sizes=[(s, s) for s in sizes], append_images=images[:-1])
