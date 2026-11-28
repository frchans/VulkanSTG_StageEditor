#!/usr/bin/env python3
"""Generate every PNG texture used by the Stage Editor demo content pack.

The generated files are committed to the repository so the editor builds and
runs without Python.  Re-run this script only when you want to change the art:

    python3 tools/generate_textures.py

Requires Pillow (``pip install pillow``).  All randomness is seeded, so the
output is byte-for-byte reproducible for a given Pillow version.
"""

from __future__ import annotations

import math
import random
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

SS = 4  # supersampling factor for anti-aliased vector-ish shapes
OUT = Path(__file__).resolve().parent.parent / "assets" / "content" / "textures"


def canvas(w: int, h: int) -> tuple[Image.Image, ImageDraw.ImageDraw]:
    img = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    return img, ImageDraw.Draw(img)


def finish(img: Image.Image, w: int, h: int) -> Image.Image:
    return img.resize((w, h), Image.LANCZOS)


def box(d: ImageDraw.ImageDraw, xy, fill, outline=None, width=1):
    x0, y0, x1, y1 = [v * SS for v in xy]
    d.rectangle([x0, y0, x1, y1], fill=fill, outline=outline, width=width * SS)


def ellipse(d: ImageDraw.ImageDraw, xy, fill, outline=None, width=1):
    x0, y0, x1, y1 = [v * SS for v in xy]
    d.ellipse([x0, y0, x1, y1], fill=fill, outline=outline, width=width * SS)


def poly(d: ImageDraw.ImageDraw, points, fill, outline=None, width=1):
    pts = [(x * SS, y * SS) for x, y in points]
    d.polygon(pts, fill=fill, outline=outline, width=width * SS)


def line(d: ImageDraw.ImageDraw, points, fill, width=1):
    pts = [(x * SS, y * SS) for x, y in points]
    d.line(pts, fill=fill, width=width * SS, joint="curve")


def radial_glow(w: int, h: int, stops) -> Image.Image:
    """Radial gradient in *final* pixels. stops = [(radius_fraction, (r,g,b,a))]."""
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    px = img.load()
    cx, cy = (w - 1) / 2.0, (h - 1) / 2.0
    maxr = math.hypot(cx, cy)
    for y in range(h):
        for x in range(w):
            r = math.hypot(x - cx, y - cy) / maxr
            col = _sample(stops, r)
            px[x, y] = col
    return img


def _sample(stops, t: float):
    if t <= stops[0][0]:
        return stops[0][1]
    for (r0, c0), (r1, c1) in zip(stops, stops[1:]):
        if t <= r1:
            k = 0.0 if r1 == r0 else (t - r0) / (r1 - r0)
            return tuple(int(round(c0[i] + (c1[i] - c0[i]) * k)) for i in range(4))
    return stops[-1][1]


def save(name: str, img: Image.Image):
    OUT.mkdir(parents=True, exist_ok=True)
    path = OUT / f"{name}.png"
    img.save(path, optimize=True)
    print(f"{path.name:28s} {img.width:4d}x{img.height:<4d} {path.stat().st_size / 1024:6.1f} KiB")


# ---------------------------------------------------------------------------
# Characters
# ---------------------------------------------------------------------------

def make_player(focus: bool) -> Image.Image:
    w, h = 48, 56
    img, d = canvas(w, h)

    if focus:
        # soft aura behind the character while focused
        aura = radial_glow(w, h, [(0.0, (120, 220, 255, 90)), (0.55, (90, 170, 255, 45)),
                                  (1.0, (60, 120, 255, 0))])
        img.alpha_composite(aura)

    outline = (38, 16, 30, 255)
    red_dark = (150, 26, 46, 255)
    red = (210, 40, 62, 255)
    red_light = (240, 96, 110, 255)
    white = (244, 236, 236, 255)
    white_shade = (214, 200, 214, 255)
    skin = (250, 216, 188, 255)
    hair = (54, 32, 40, 255)
    hair_light = (86, 48, 62, 255)

    # hair silhouette behind head
    ellipse(d, (11, 1, 37, 25), outline)
    ellipse(d, (12, 2, 36, 24), hair)
    # side hair tufts
    poly(d, [(11, 12), (7, 30), (14, 28), (15, 16)], outline)
    poly(d, [(11, 13), (8, 29), (13, 27), (14, 16)], hair)
    poly(d, [(37, 12), (41, 30), (34, 28), (33, 16)], outline)
    poly(d, [(37, 13), (40, 29), (35, 27), (34, 16)], hair)
    # face
    ellipse(d, (16, 8, 32, 24), outline)
    ellipse(d, (17, 9, 31, 23), skin)
    ellipse(d, (20, 14, 22, 17), (52, 30, 44, 255))
    ellipse(d, (26, 14, 28, 17), (52, 30, 44, 255))
    ellipse(d, (21, 19, 23, 20), (226, 150, 160, 255))
    ellipse(d, (25, 19, 27, 20), (226, 150, 160, 255))
    # red ribbon bow
    poly(d, [(24, 1), (15, 3), (18, 9), (24, 6)], outline)
    poly(d, [(24, 1), (33, 3), (30, 9), (24, 6)], outline)
    poly(d, [(24, 2), (16, 4), (19, 8), (24, 6)], red)
    poly(d, [(24, 2), (32, 4), (29, 8), (24, 6)], red)
    box(d, (22, 4, 26, 8), red_light)
    # dress: trapezoid body with white apron
    poly(d, [(16, 24), (32, 24), (39, 49), (9, 49)], outline)
    poly(d, [(17, 25), (31, 25), (38, 48), (10, 48)], red)
    poly(d, [(20, 27), (28, 27), (31, 46), (17, 46)], white)
    poly(d, [(22, 30), (26, 30), (25, 44), (23, 44)], white_shade)
    # sleeves / arms
    ellipse(d, (6, 26, 16, 36), outline)
    ellipse(d, (7, 27, 15, 35), white)
    ellipse(d, (32, 26, 42, 36), outline)
    ellipse(d, (33, 27, 41, 35), white)
    ellipse(d, (10, 31, 14, 35), skin)
    ellipse(d, (34, 31, 38, 35), skin)
    # hem shading
    box(d, (10, 43, 38, 48), red_dark)
    # shoes
    ellipse(d, (13, 48, 22, 54), outline)
    ellipse(d, (14, 49, 21, 53), (60, 40, 52, 255))
    ellipse(d, (26, 48, 35, 54), outline)
    ellipse(d, (27, 49, 34, 53), (60, 40, 52, 255))

    if focus:
        d.ellipse([24 * SS - 2 * SS, 36 * SS - 2 * SS, 24 * SS + 2 * SS, 36 * SS + 2 * SS],
                  fill=(255, 40, 70, 255))
        d.ellipse([24 * SS - 1 * SS, 36 * SS - 1 * SS, 24 * SS + 1 * SS, 36 * SS + 1 * SS],
                  fill=(255, 210, 220, 255))
    return finish(img, w, h)


def make_fairy() -> Image.Image:
    w, h = 40, 40
    img, d = canvas(w, h)
    outline = (20, 30, 54, 255)
    wing = (170, 230, 255, 130)
    wing_edge = (210, 245, 255, 190)
    dress = (66, 120, 205, 255)
    dress_light = (110, 170, 235, 255)
    hair = (58, 190, 200, 255)
    hair_dark = (38, 140, 155, 255)
    skin = (252, 226, 208, 255)

    # wings
    for sx in (-1, 1):
        cx = 20 + sx * 11
        poly(d, [(cx, 13), (cx + sx * 8, 4), (cx + sx * 6, 18)], wing, wing_edge, 1)
        poly(d, [(cx, 16), (cx + sx * 9, 15), (cx + sx * 5, 24)], wing, wing_edge, 1)
    # dress
    poly(d, [(20, 14), (28, 22), (32, 34), (8, 34), (12, 22)], outline)
    poly(d, [(20, 15), (27, 22), (30, 33), (10, 33), (13, 22)], dress)
    poly(d, [(18, 24), (22, 24), (22, 32), (18, 32)], dress_light)
    # head
    ellipse(d, (12, 2, 28, 18), outline)
    ellipse(d, (13, 3, 27, 17), hair)
    ellipse(d, (15, 9, 25, 18), skin)
    ellipse(d, (17, 11, 19, 14), (40, 30, 60, 255))
    ellipse(d, (21, 11, 23, 14), (40, 30, 60, 255))
    # hair fringe + side tails
    poly(d, [(13, 4), (20, 9), (27, 4), (27, 9), (20, 12), (13, 9)], hair_dark)
    ellipse(d, (8, 10, 14, 20), hair_dark)
    ellipse(d, (26, 10, 32, 20), hair_dark)
    # arms
    line(d, [(12, 22), (6, 27)], skin, 2)
    line(d, [(28, 22), (34, 27)], skin, 2)
    # little feet
    box(d, (14, 33, 18, 37), outline)
    box(d, (22, 33, 26, 37), outline)
    return finish(img, w, h)


def make_boss() -> Image.Image:
    w, h = 96, 128
    img, d = canvas(w, h)
    outline = (22, 14, 34, 255)
    wing_dark = (58, 26, 72, 255)
    wing = (96, 44, 116, 235)
    wing_bone = (150, 90, 170, 255)
    dress_dark = (120, 16, 40, 255)
    dress = (196, 30, 58, 255)
    dress_light = (236, 88, 104, 255)
    hair = (150, 176, 220, 255)
    hair_dark = (104, 130, 186, 255)
    skin = (250, 224, 208, 255)

    # bat wings
    for sx in (-1, 1):
        base_x = 48 + sx * 16
        poly(d, [(base_x, 34), (base_x + sx * 34, 14), (base_x + sx * 40, 30),
                 (base_x + sx * 30, 38), (base_x + sx * 36, 54),
                 (base_x + sx * 18, 50), (base_x + sx * 8, 62)], wing_dark, outline, 2)
        poly(d, [(48 + sx * 20, 34), (48 + sx * 38, 22), (48 + sx * 34, 32),
                 (48 + sx * 26, 40), (48 + sx * 22, 48)], wing, outline, 1)
        line(d, [(base_x, 36), (base_x + sx * 36, 22)], wing_bone, 2)
        line(d, [(base_x, 40), (base_x + sx * 30, 52)], wing_bone, 2)
    # hair mass behind
    ellipse(d, (26, 10, 70, 62), outline)
    ellipse(d, (28, 12, 68, 60), hair_dark)
    # long hair strands
    poly(d, [(28, 30), (20, 78), (34, 74), (36, 36)], outline)
    poly(d, [(29, 31), (23, 76), (33, 71), (35, 37)], hair)
    poly(d, [(68, 30), (76, 78), (62, 74), (60, 36)], outline)
    poly(d, [(67, 31), (73, 76), (63, 71), (61, 37)], hair)
    # face
    ellipse(d, (34, 22, 62, 52), outline)
    ellipse(d, (35, 23, 61, 51), skin)
    # fringe
    poly(d, [(30, 16), (48, 30), (66, 16), (64, 28), (48, 38), (32, 28)], hair)
    # eyes: red, confident
    ellipse(d, (40, 32, 46, 39), (70, 20, 34, 255))
    ellipse(d, (50, 32, 56, 39), (70, 20, 34, 255))
    ellipse(d, (42, 34, 45, 37), (250, 90, 100, 255))
    ellipse(d, (52, 34, 55, 37), (250, 90, 100, 255))
    box(d, (40, 30, 46, 31), (52, 26, 50, 255))
    box(d, (50, 30, 56, 31), (52, 26, 50, 255))
    # smile
    line(d, [(44, 45), (48, 47), (52, 45)], (180, 90, 100, 255), 1)
    # collar + dress
    poly(d, [(34, 52), (62, 52), (70, 112), (26, 112)], outline)
    poly(d, [(35, 53), (61, 53), (68, 110), (28, 110)], dress)
    poly(d, [(38, 55), (58, 55), (62, 104), (34, 104)], dress_dark)
    # white frill collar
    ellipse(d, (32, 48, 64, 64), (244, 240, 246, 255))
    box(d, (36, 50, 60, 54), (214, 206, 222, 255))
    poly(d, [(44, 56), (52, 56), (54, 66), (48, 62), (42, 66)], (240, 120, 140, 255))
    # chest bow
    ellipse(d, (46, 62, 50, 66), (250, 220, 230, 255))
    # arms
    ellipse(d, (24, 58, 34, 68), outline)
    ellipse(d, (25, 59, 33, 67), (240, 232, 240, 255))
    ellipse(d, (62, 58, 72, 68), outline)
    ellipse(d, (63, 59, 71, 67), (240, 232, 240, 255))
    # dress highlights
    poly(d, [(40, 70), (56, 70), (58, 100), (38, 100)], dress_light)
    line(d, [(34, 108), (62, 108)], dress_light, 2)
    return finish(img, w, h)


# ---------------------------------------------------------------------------
# Bullets, items, effects
# ---------------------------------------------------------------------------

def make_bullet_orb(name: str, core, mid, edge) -> Image.Image:
    w = h = 24
    img = radial_glow(w, h, [(0.0, (255, 255, 255, 255)), (0.18, core + (255,)),
                             (0.48, mid + (240,)), (0.78, edge + (200,)),
                             (1.0, edge + (0,))])
    d = ImageDraw.Draw(img)
    # crisp inner ring for readability against busy backgrounds
    d.ellipse([3, 3, w - 4, h - 4], outline=(255, 255, 255, 200), width=1)
    d.ellipse([6, 6, w - 7, h - 7], outline=mid + (220,), width=1)
    # tiny specular highlight
    d.ellipse([8, 7, 11, 10], fill=(255, 255, 255, 230))
    return img


def make_bullet_arrow() -> Image.Image:
    w, h = 20, 30
    img = radial_glow(w, h, [(0.0, (240, 210, 255, 230)), (0.5, (178, 110, 245, 170)),
                             (1.0, (120, 60, 200, 0))])
    d = ImageDraw.Draw(img)
    poly(d, [(10, 1), (17, 13), (10, 27), (3, 13)], (62, 26, 110, 255))
    poly(d, [(10, 3), (15, 13), (10, 23), (5, 13)], (176, 118, 255, 255))
    poly(d, [(10, 6), (12, 13), (10, 19), (8, 13)], (245, 225, 255, 255))
    d.line([(10, 8), (10, 20)], fill=(255, 255, 255, 230), width=1)
    return img


def make_bullet_star() -> Image.Image:
    w = h = 24
    img = radial_glow(w, h, [(0.0, (255, 250, 210, 190)), (0.55, (245, 200, 80, 110)),
                             (1.0, (220, 150, 40, 0))])
    d = ImageDraw.Draw(img)
    cx = cy = 12
    pts = []
    for i in range(10):
        ang = -math.pi / 2 + i * math.pi / 5
        rad = 9.5 if i % 2 == 0 else 4.2
        pts.append((cx + rad * math.cos(ang), cy + rad * math.sin(ang)))
    poly(d, pts, (255, 214, 60, 255))
    pts2 = [(cx + (x - cx) * 0.62, cy + (y - cy) * 0.62) for x, y in pts]
    poly(d, pts2, (255, 245, 190, 255))
    return img


def make_player_shot() -> Image.Image:
    w, h = 12, 28
    img = radial_glow(w, h, [(0.0, (255, 255, 255, 255)), (0.35, (255, 170, 190, 230)),
                             (0.75, (255, 90, 130, 120)), (1.0, (255, 60, 110, 0))])
    d = ImageDraw.Draw(img)
    d.ellipse([4, 2, 7, 24], fill=(255, 250, 252, 240))
    d.ellipse([5, 0, 6, 8], fill=(255, 255, 255, 255))
    return img


def make_bullet_needle() -> Image.Image:
    w, h = 16, 34
    img = radial_glow(w, h, [(0.0, (200, 240, 255, 255)), (0.5, (90, 160, 255, 150)),
                             (1.0, (40, 80, 200, 0))])
    d = ImageDraw.Draw(img)
    poly(d, [(8, 1), (13, 20), (8, 32), (3, 20)], (40, 80, 200, 255))
    poly(d, [(8, 4), (11, 20), (8, 28), (5, 20)], (170, 220, 255, 255))
    return img


def make_item(kind: str) -> Image.Image:
    w = h = 20
    img, d = canvas(w, h)
    colors = {
        "point": ((40, 90, 200), (100, 170, 255), (200, 230, 255)),
        "power": ((170, 30, 60), (240, 90, 110), (255, 210, 220)),
        "bomb": ((30, 130, 80), (90, 220, 140), (210, 255, 225)),
    }[kind]
    dark, mid, light = [(c[0], c[1], c[2], 255) for c in colors]
    box(d, (2, 2, 18, 18), (20, 20, 34, 255))
    box(d, (3, 3, 17, 17), mid)
    box(d, (4, 4, 16, 8), light)
    box(d, (3, 15, 17, 17), dark)
    if kind == "point":
        poly(d, [(10, 6), (12, 10), (16, 11), (13, 13), (14, 17), (10, 15),
                 (6, 17), (7, 13), (4, 11), (8, 10)], (240, 250, 255, 255))
    elif kind == "power":
        poly(d, [(10, 5), (16, 11), (10, 17), (4, 11)], light)
        poly(d, [(10, 8), (13, 11), (10, 14), (7, 11)], mid)
    else:
        ellipse(d, (6, 6, 14, 14), light)
        box(d, (9, 4, 11, 16), (255, 250, 200, 255))
        box(d, (4, 9, 16, 11), (255, 250, 200, 255))
    return finish(img, w, h)


def make_star() -> Image.Image:
    return radial_glow(16, 16, [(0.0, (255, 255, 255, 255)), (0.25, (255, 250, 230, 210)),
                                (0.6, (220, 210, 255, 90)), (1.0, (180, 170, 255, 0))])


def make_glow() -> Image.Image:
    return radial_glow(64, 64, [(0.0, (255, 255, 255, 220)), (0.4, (255, 255, 255, 90)),
                                (0.75, (255, 255, 255, 25)), (1.0, (255, 255, 255, 0))])


# ---------------------------------------------------------------------------
# Portraits
# ---------------------------------------------------------------------------

def portrait_base(bg_top, bg_bottom) -> tuple:
    w, h = 160, 200
    img = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    px = img.load()
    # vertical gradient background panel (drawn at supersampled resolution)
    for y in range(h * SS):
        t = y / (h * SS - 1)
        r = int(bg_top[0] + (bg_bottom[0] - bg_top[0]) * t)
        g = int(bg_top[1] + (bg_bottom[1] - bg_top[1]) * t)
        b = int(bg_top[2] + (bg_bottom[2] - bg_top[2]) * t)
        for x in range(w * SS):
            fx, fy = x / SS, y / SS
            a = 235
            edge = min(fx, w - 1 - fx, fy, h - 1 - fy)
            if edge < 6:
                a = int(235 * (edge / 6.0))
            px[x, y] = (r, g, b, a)
    d = ImageDraw.Draw(img)
    # subtle diagonal pattern
    for i in range(-h, w, 22):
        line(d, [(i, h), (i + h, 0)], (255, 255, 255, 10), 1)
    return img, d, w, h


def make_portrait_reimu() -> Image.Image:
    img, d, w, h = portrait_base((28, 22, 52), (12, 8, 24))
    # shoulders / white shrine outfit
    poly(d, [(22, 200), (34, 158), (126, 158), (142, 200)], (232, 226, 232, 255))
    poly(d, [(60, 164), (100, 164), (110, 200), (50, 200)], (206, 40, 60, 255))
    # neck
    box(d, (72, 138, 90, 166), (236, 198, 172, 255))
    # hair mass
    ellipse(d, (26, 18, 136, 150), (36, 20, 28, 255))
    ellipse(d, (30, 22, 132, 146), (54, 32, 40, 255))
    # face
    ellipse(d, (46, 46, 116, 142), (36, 20, 28, 255))
    ellipse(d, (48, 48, 114, 140), (250, 218, 192, 255))
    # fringe
    poly(d, [(34, 44), (56, 84), (80, 58), (104, 84), (126, 44), (122, 62),
             (82, 92), (38, 62)], (54, 32, 40, 255))
    # side locks
    poly(d, [(34, 60), (26, 150), (48, 132), (50, 72)], (54, 32, 40, 255))
    poly(d, [(126, 60), (134, 150), (112, 132), (110, 72)], (54, 32, 40, 255))
    # eyes
    for ex in (62, 94):
        ellipse(d, (ex, 90, ex + 16, 106), (40, 22, 34, 255))
        ellipse(d, (ex + 2, 92, ex + 14, 104), (110, 40, 50, 255))
        ellipse(d, (ex + 5, 94, ex + 11, 102), (60, 26, 34, 255))
        ellipse(d, (ex + 4, 92, ex + 7, 96), (255, 255, 255, 230))
        line(d, [(ex - 2, 88), (ex + 18, 86)], (40, 22, 34, 255), 2)
    # brows, blush, mouth
    line(d, [(60, 82), (78, 84)], (70, 40, 50, 255), 1)
    line(d, [(92, 84), (110, 82)], (70, 40, 50, 255), 1)
    ellipse(d, (54, 112, 68, 120), (240, 170, 175, 120))
    ellipse(d, (98, 112, 112, 120), (240, 170, 175, 120))
    line(d, [(76, 126), (82, 129), (88, 126)], (190, 90, 100, 255), 2)
    # red bow
    poly(d, [(66, 6), (30, 14), (40, 40), (66, 28)], (60, 14, 26, 255))
    poly(d, [(94, 6), (130, 14), (120, 40), (94, 28)], (60, 14, 26, 255))
    poly(d, [(68, 8), (34, 16), (42, 36), (66, 26)], (212, 42, 62, 255))
    poly(d, [(92, 8), (126, 16), (118, 36), (94, 26)], (212, 42, 62, 255))
    ellipse(d, (66, 14, 94, 34), (60, 14, 26, 255))
    ellipse(d, (68, 16, 92, 32), (238, 90, 104, 255))
    return finish(img, w, h)


def make_portrait_remilia() -> Image.Image:
    img, d, w, h = portrait_base((30, 12, 40), (12, 6, 20))
    # bat wings behind
    for sx in (-1, 1):
        bx = 80 + sx * 22
        poly(d, [(bx, 150), (bx + sx * 44, 96), (bx + sx * 50, 128),
                 (bx + sx * 34, 136), (bx + sx * 40, 172), (bx, 168)],
             (58, 26, 72, 210))
        line(d, [(bx, 152), (bx + sx * 44, 100)], (120, 70, 140, 200), 2)
    # neck
    box(d, (72, 140, 90, 168), (236, 206, 192, 255))
    # hair mass
    ellipse(d, (28, 14, 134, 152), (22, 14, 34, 255))
    ellipse(d, (32, 18, 130, 148), (150, 176, 220, 255))
    # face
    ellipse(d, (46, 44, 116, 144), (22, 14, 34, 255))
    ellipse(d, (48, 46, 114, 142), (250, 226, 212, 255))
    # fringe
    poly(d, [(32, 42), (52, 86), (80, 54), (108, 86), (128, 42), (124, 66),
             (82, 96), (36, 66)], (150, 176, 220, 255))
    poly(d, [(48, 48), (80, 96), (112, 48), (108, 40), (80, 60), (52, 40)],
         (104, 130, 186, 255))
    # long side hair
    poly(d, [(30, 58), (18, 186), (48, 160), (52, 72)], (150, 176, 220, 255))
    poly(d, [(130, 58), (142, 186), (112, 160), (108, 72)], (150, 176, 220, 255))
    poly(d, [(30, 58), (24, 120), (38, 112), (40, 64)], (104, 130, 186, 255))
    poly(d, [(130, 58), (136, 120), (122, 112), (120, 64)], (104, 130, 186, 255))
    # red eyes
    for ex in (60, 92):
        ellipse(d, (ex, 88, ex + 18, 108), (40, 12, 26, 255))
        ellipse(d, (ex + 2, 90, ex + 16, 106), (190, 30, 50, 255))
        ellipse(d, (ex + 5, 92, ex + 13, 104), (255, 90, 100, 255))
        ellipse(d, (ex + 4, 92, ex + 7, 96), (255, 230, 230, 240))
        line(d, [(ex - 2, 84), (ex + 20, 88)], (60, 30, 50, 255), 2)
    # brows
    line(d, [(58, 80), (78, 84)], (80, 50, 80, 255), 1)
    line(d, [(92, 84), (112, 80)], (80, 50, 80, 255), 1)
    # smile with a fang
    line(d, [(76, 128), (82, 132), (88, 128)], (170, 70, 90, 255), 2)
    poly(d, [(81, 130), (84, 130), (82, 136)], (255, 250, 250, 255))
    ellipse(d, (54, 114, 68, 122), (240, 150, 160, 100))
    ellipse(d, (98, 114, 112, 122), (240, 150, 160, 100))
    # collar / red dress
    poly(d, [(24, 200), (36, 164), (124, 164), (136, 200)], (196, 30, 58, 255))
    poly(d, [(58, 168), (102, 168), (110, 200), (50, 200)], (120, 14, 32, 255))
    ellipse(d, (60, 154, 100, 178), (240, 236, 242, 255))
    poly(d, [(74, 166), (86, 166), (88, 178), (80, 174), (72, 178)],
         (240, 120, 140, 255))
    # small bat-wing hair ornament
    poly(d, [(30, 30), (18, 18), (16, 34), (26, 40)], (80, 40, 100, 255))
    poly(d, [(130, 30), (142, 18), (144, 34), (134, 40)], (80, 40, 100, 255))
    return finish(img, w, h)

# ---------------------------------------------------------------------------
# Background layers
# ---------------------------------------------------------------------------

def make_bg_trees() -> Image.Image:
    """Vertically-tileable dark forest silhouette layer with fireflies."""
    w = h = 256
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    rng = random.Random(20241129)

    # ground band, wrapped vertically
    d.rectangle([0, 205, w, h], fill=(12, 8, 22, 255))
    d.rectangle([0, 205, w, 212], fill=(24, 14, 38, 255))
    # distant tree line (drawn twice for horizontal wrap)
    for _ in range(26):
        x = rng.uniform(0, w)
        th = rng.uniform(40, 110)
        y = 205
        for off in (-w, 0, w):
            d.polygon([(x + off - 1.5, y), (x + off - 6, y - th), (x + off + 6, y - th)],
                      fill=(14, 9, 26, 255))
            d.ellipse([x + off - rng.uniform(8, 18), y - th - 24,
                       x + off + rng.uniform(8, 18), y - th + 8],
                      fill=(14, 9, 26, 255))
    # near trees
    for _ in range(7):
        x = rng.uniform(0, w)
        trunk_w = rng.uniform(6, 13)
        base = 256
        top = rng.uniform(70, 130)
        for off in (-w, 0, w):
            d.polygon([(x + off - trunk_w, base), (x + off - trunk_w * 0.45, top),
                       (x + off + trunk_w * 0.45, top), (x + off + trunk_w, base)],
                      fill=(7, 5, 14, 255))
            for k in range(3):
                bx = x + off + rng.uniform(-10, 10)
                by = top + k * 18 + rng.uniform(0, 8)
                rr = rng.uniform(18, 30)
                d.ellipse([bx - rr, by - rr * 0.7, bx + rr, by + rr * 0.7],
                          fill=(9, 6, 18, 255))
    # canopy mass near top
    for _ in range(10):
        x = rng.uniform(0, w)
        rr = rng.uniform(40, 70)
        for off in (-w, 0, w):
            d.ellipse([x + off - rr, -rr, x + off + rr, rr * 0.9], fill=(7, 5, 16, 255))
    # fireflies: warm dots with glow
    fireflies = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    fd = ImageDraw.Draw(fireflies)
    for _ in range(34):
        x = rng.uniform(4, w - 4)
        y = rng.uniform(80, 240)
        rr = rng.uniform(0.8, 2.2)
        fd.ellipse([x - rr * 3, y - rr * 3, x + rr * 3, y + rr * 3],
                   fill=(255, 210, 120, 30))
        fd.ellipse([x - rr, y - rr, x + rr, y + rr], fill=(255, 235, 170, 220))
    fireflies = fireflies.filter(ImageFilter.GaussianBlur(1.2))
    img.alpha_composite(fireflies)
    # horizontal wrap: blur only edges?  Shapes already drawn at +/-w so seams match.
    return img


def make_bg_fog() -> Image.Image:
    """Soft, tileable mist overlay (horizontal wrap)."""
    w = h = 256
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    rng = random.Random(777)
    for _ in range(26):
        x = rng.uniform(0, w)
        y = rng.uniform(40, 250)
        rx = rng.uniform(40, 90)
        ry = rng.uniform(10, 26)
        col = (120, 140, 210, rng.randint(8, 22))
        for off in (-w, 0, w):
            d.ellipse([x + off - rx, y - ry, x + off + rx, y + ry], fill=col)
    img = img.filter(ImageFilter.GaussianBlur(9))
    return img


def make_bg_moon() -> Image.Image:
    w = h = 160
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    glow = radial_glow(w, h, [(0.0, (255, 240, 210, 120)), (0.45, (200, 160, 210, 40)),
                              (1.0, (120, 90, 180, 0))])
    img.alpha_composite(glow)
    d = ImageDraw.Draw(img)
    d.ellipse([38, 30, 122, 114], fill=(244, 232, 210, 235))
    d.ellipse([38, 30, 122, 114], outline=(255, 248, 230, 255), width=2)
    # craters
    d.ellipse([58, 50, 76, 64], fill=(224, 210, 190, 180))
    d.ellipse([84, 76, 108, 96], fill=(226, 212, 192, 160))
    d.ellipse([66, 88, 80, 98], fill=(230, 216, 194, 140))
    d.ellipse([98, 44, 108, 54], fill=(228, 214, 194, 150))
    img = img.filter(ImageFilter.GaussianBlur(0.6))
    return img


# ---------------------------------------------------------------------------

def main():
    rng = random.Random(1234)
    save("player_reimu", make_player(False))
    save("player_reimu_focus", make_player(True))
    save("enemy_fairy", make_fairy())
    save("boss_remilia", make_boss())
    save("bullet_player", make_player_shot())
    save("bullet_orb_red", make_bullet_orb("red", (255, 90, 90), (210, 30, 50), (120, 10, 30)))
    save("bullet_orb_blue", make_bullet_orb("blue", (110, 190, 255), (40, 100, 220), (16, 40, 120)))
    save("bullet_orb_purple", make_bullet_orb("purple", (220, 140, 255), (150, 60, 220), (70, 20, 120)))
    save("bullet_arrow_purple", make_bullet_arrow())
    save("bullet_star_yellow", make_bullet_star())
    save("bullet_needle_blue", make_bullet_needle())
    save("item_point", make_item("point"))
    save("item_power", make_item("power"))
    save("item_bomb", make_item("bomb"))
    save("star", make_star())
    save("fx_glow", make_glow())
    save("portrait_reimu", make_portrait_reimu())
    save("portrait_remilia", make_portrait_remilia())
    save("bg_trees", make_bg_trees())
    save("bg_fog", make_bg_fog())
    save("bg_moon", make_bg_moon())

    total = sum(p.stat().st_size for p in OUT.glob("*.png"))
    print(f"total texture bytes: {total} ({total / 1024:.1f} KiB)")

    # contact sheet for quick visual review
    names = sorted(OUT.glob("*.png"))
    sheet = Image.new("RGBA", (900, 700), (18, 16, 28, 255))
    x = y = 10
    row_h = 0
    from PIL import ImageFont
    try:
        font = ImageFont.load_default()
    except Exception:
        font = None
    for p in names:
        im = Image.open(p).convert("RGBA")
        if im.width > 180:
            im = im.resize((im.width // 2, im.height // 2), Image.LANCZOS)
        if x + im.width + 10 > 900:
            x = 10
            y += row_h + 10
            row_h = 0
        sheet.alpha_composite(im, (x, y))
        if font:
            ImageDraw.Draw(sheet).text((x, y + im.height + 1), p.stem, fill=(200, 200, 220), font=font)
        x += im.width + 10
        row_h = max(row_h, im.height + 14)
    sheet.save("/tmp/standalone_stg_textures.png")
    print("contact sheet: /tmp/standalone_stg_textures.png")


if __name__ == "__main__":
    main()
