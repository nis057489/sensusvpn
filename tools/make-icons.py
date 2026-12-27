#!/usr/bin/env python3
"""Makes the app's pictures (needs Pillow). The results are in the repository, so this is only needed to change them.

The unit scales the whole canvas, so what is drawn in assets/ takes up only 68 % of it, as in Homebrew and Weather: SIZES."""
import os

from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SIZES = {"app_pane": (84, 56), "icon": (84, 56), "mini": (80, 54), "tile_icon": (176, 120)}      # canvas, drawing
WHITE = (255, 255, 255, 255)


def shield(n):
    im = Image.new("RGBA", (n * 4, n * 4))
    d, u = ImageDraw.Draw(im), n * 4 / 24
    p = lambda *a: [(x * u, y * u) for x, y in a]
    d.polygon(p((12, 1.5), (21, 5.5), (21, 11.5), (20, 15.2), (17.6, 18.8), (14.8, 21.2), (12, 22.5), (9.2, 21.2), (6.4, 18.8), (4, 15.2), (3, 11.5), (3, 5.5)), fill=WHITE)
    d.ellipse((9 * u, 7 * u, 15 * u, 13 * u), fill=(36, 108, 170, 255)); d.polygon(p((10.9, 11.5), (13.1, 11.5), (14.2, 17.5), (9.8, 17.5)), fill=(36, 108, 170, 255))
    return im.resize((n, n), Image.LANCZOS)


def app_icon(canvas, size):
    s = size * 4
    im = Image.new("RGBA", (s, s))
    for y in range(s):
        ImageDraw.Draw(im).line((0, y, s, y), fill=tuple(int(a + (b - a) * y / s) for a, b in zip((52, 152, 219), (26, 82, 148))) + (255,))
    p = shield(int(s * .72)); im.alpha_composite(p, (int(s * .14), int(s * .13)))
    m = Image.new("L", (s, s)); ImageDraw.Draw(m).rounded_rectangle((0, 0, s - 1, s - 1), s * .22, fill=255); im.putalpha(m)
    out = Image.new("RGBA", (canvas, canvas))
    out.alpha_composite(im.resize((size, size), Image.LANCZOS), ((canvas - size) // 2,) * 2)
    return out


for name, (canvas, size) in SIZES.items():
    app_icon(canvas, size).save(os.path.join(HERE, "assets", name + ".png"), optimize=True)
