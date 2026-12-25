"""Gloomz's moving parts, drawn from code (Pillow + NumPy): the four quarters of the corona, the black disc that is the
puck, the light behind it, the ember lamp, the step pictures and the Sounds tile."""
import math
from functools import lru_cache
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

import panel
import panel_geom as G

HERE = Path(__file__).resolve().parent
PATTERN_TEXT = ["X.x.....X.x.....", "X...X...X...X...", "X.......X.....x.", "X.....x...X.....",
                "X.xx.xX.xx.xX.xx", "XxxxXxxxXxxxXxxx", "..X...X...X...X.", "X..x..X..x..X.x."]      # as in the engine


@lru_cache(None)
def font(size, kind="semi"):
    name = {"semi": "BarlowSemiCondensed-SemiBold.ttf", "medium": "BarlowSemiCondensed-Medium.ttf",
            "black": "TitilliumWeb-Black.ttf", "bold": "TitilliumWeb-Bold.ttf"}[kind]
    return ImageFont.truetype(str(HERE / "fonts" / name), size)


def rgba(rgb, a):
    out = np.zeros(a.shape + (4,), np.float32)
    out[..., :3] = rgb
    out[..., 3] = np.clip(a, 0, 1) * 255
    return Image.fromarray(out.astype(np.uint8), "RGBA")


def angular(a, seed, waves):
    """smooth noise round the circle, 0..1, no seam"""
    rng = np.random.default_rng(seed)
    v = np.zeros_like(a)
    total = 0.0
    for k in waves:
        w = rng.uniform(0.5, 1.0)
        v += w * np.cos(k * a + rng.uniform(0, 6.283))
        total += w
    return 0.5 + 0.5 * v / total


def corona(dread, level, size=2 * G.CORONA, s=2):
    """the whole sky round the disc at one of 5 Dread steps (0..1) and one of 6 levels (0..1)"""
    n = size * s
    y, x = (np.mgrid[0:n, 0:n].astype(np.float32) + 0.5) / s - size / 2.0
    r = np.hypot(x, y)
    a = np.arctan2(y, x)
    # torn and lopsided as Dread rises
    jag = (angular(a, 5, (7, 11, 17, 29, 43)) - 0.5) * 2.0
    lop = 1.0 + dread * 0.55 * np.cos(a - 2.3) + dread * 0.2 * np.cos(2 * a + 0.7)
    rr = r - dread * dread * 5.0 * jag
    edge = G.DISC_R + 1.5
    d = rr - edge
    ring = np.exp(-((d - 1.5) / (1.5 + 1.2 * level)) ** 2)
    tear = np.clip((angular(a, 9, (3, 5, 8, 13, 21)) - 0.62 * dread * 0.8) * 4.0, 0, 1) if dread > 0.01 else 1.0
    ring = ring * (1.0 - dread * 0.9 * (1.0 - tear))
    halo = np.exp(-np.clip(d, 0, None) / (8.0 + 30.0 * level * lop)) * np.clip(d + 3, 0, 3) / 3.0
    fine = angular(a, 21, (23, 37, 53, 71, 97)) ** 3
    broad = angular(a, 33, (2, 3, 5, 9)) ** 2
    reach = (6.0 + level * (30.0 + 46.0 * broad + 30.0 * fine)) * lop
    rays = np.clip(1.0 - np.clip(d, 0, None) / reach, 0, 1) ** 1.7 * (0.25 + 1.5 * fine + 0.6 * broad) * np.clip(d, 0, 2) / 2.0
    al = ring * (0.75 + 0.25 * level) + halo * (0.14 + 0.34 * level) + rays * level * 0.75
    al *= np.clip((size / 2.0 - 2 - r) / 24.0, 0, 1)                       # never a hard edge at the frame
    silver = np.array((216, 220, 228), np.float32)
    red = np.array((232, 70, 40), np.float32)
    deep = np.array((150, 26, 20), np.float32)
    t = np.clip(dread * 1.15, 0, 1)
    col = silver + (red - silver) * t
    heat = np.clip(d / 60.0, 0, 1)[..., None]
    rgb = col + (deep - col) * heat * t + (np.array((255, 244, 232), np.float32) - col) * (ring * (1 - t * 0.6))[..., None] * 0.6
    im = rgba(np.clip(rgb, 0, 255), al)
    return im.resize((size, size), Image.LANCZOS)


def quarter_boxes():
    """(left, top, right, bottom) of NE, NW, SW, SE inside the whole sky"""
    c, p = G.CORONA, G.LAP
    return [(c - p, 0, 2 * c, c + p), (0, 0, c + p, c + p), (0, c - p, c + p, 2 * c), (c - p, c - p, 2 * c, 2 * c)]


def corona_strips():
    """four strips (NE, NW, SW, SE): frame = Dread step * levels + level. Each quarter has its own layer's level, so
    they overlap and cross-fade by angle: with alpha 1-(1-A)^w, two quarters at the same level add back to exactly A"""
    n, side = panel.CORONA_F, G.CORONA + G.LAP
    strips = [Image.new("RGBA", (side, side * n)) for _ in range(4)]
    size = 2 * G.CORONA
    y, x = np.mgrid[0:size, 0:size].astype(np.float32) + 0.5 - G.CORONA
    ang = np.degrees(np.arctan2(-y, x))
    weights = []
    for mid in (45, 135, 225, 315):
        d = np.abs((ang - mid + 180) % 360 - 180)
        t = np.clip((56.0 - d) / 22.0, 0, 1)
        weights.append(t * t * (3 - 2 * t))
    for dr in range(panel.CORONA_DREADS):
        for lv in range(panel.CORONA_LEVELS):
            whole = np.asarray(corona(dr / (panel.CORONA_DREADS - 1), lv / (panel.CORONA_LEVELS - 1)), np.float32)
            for q, box in enumerate(quarter_boxes()):
                part = whole.copy()
                part[..., 3] = 255.0 * (1.0 - (1.0 - np.minimum(part[..., 3] / 255.0, 0.997)) ** weights[q])
                im = Image.fromarray((part + 0.5).clip(0, 255).astype(np.uint8), "RGBA").crop(box)
                strips[q].paste(im, (0, (dr * panel.CORONA_LEVELS + lv) * side))
    return strips


def disc(s=4):
    """the dark body: the finger's picture on the XY pad, a matte black disc with the faintest lit rim"""
    size = 2 * G.DISC_R
    n = size * s
    y, x = (np.mgrid[0:n, 0:n].astype(np.float32) + 0.5) / s - G.DISC_R
    r = np.hypot(x, y)
    a = np.clip((G.DISC_R - r) * 1.2, 0, 1)
    rim = np.clip(1 - (G.DISC_R - r) / 9.0, 0, 1) ** 3 * np.clip(0.55 - 0.45 * (x + y) / (G.DISC_R * 1.4), 0, 1)
    rgb = np.zeros((n, n, 3), np.float32) + np.array((4, 4, 5), np.float32)
    rgb += rim[..., None] * np.array((44, 42, 46), np.float32)
    grip = np.exp(-((r - 9) / 1.1) ** 2) * 0.55 + np.exp(-(r / 3.0) ** 2) * 0.7       # where the finger goes
    rgb += grip[..., None] * np.array((100, 96, 100), np.float32)
    return rgba(np.clip(rgb, 0, 255), a).resize((size, size), Image.LANCZOS)


def sky():
    """the window behind the disc: black, and the light that is hidden"""
    x0, y0, x1, y1 = G.SKY
    w, h = x1 - x0, y1 - y0
    cx, cy = G.CENTRE[0] - x0, G.CENTRE[1] - y0
    y, x = np.mgrid[0:h, 0:w].astype(np.float32) + 0.5
    r = np.hypot(x - cx, y - cy)
    base = np.array((6, 5, 7), np.float32)
    rgb = np.zeros((h, w, 3), np.float32) + base
    body = np.clip(G.SUN_R - r + 0.5, 0, 1)
    k = np.clip(r / G.SUN_R, 0, 1)[..., None]
    core, limb = np.array((255, 236, 214), np.float32), np.array((236, 112, 62), np.float32)
    rgb = rgb * (1 - body[..., None]) + (core + (limb - core) * k ** 2.2) * body[..., None]
    glow = np.exp(-np.clip(r - G.SUN_R, 0, None) / 16.0) * (1 - body) * 0.30
    rgb += glow[..., None] * np.array((190, 70, 40), np.float32)
    im = Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), "RGB").convert("RGBA")
    d = ImageDraw.Draw(im)
    rng = np.random.default_rng(4)
    for _ in range(90):
        px, py = rng.uniform(4, w - 4), rng.uniform(4, h - 4)
        if math.hypot(px - cx, py - cy) > 170:
            v = int(rng.uniform(40, 110))
            d.point((px, py), fill=(v, v, v + 6, 255))
    for word, (lx, ly) in G.LETTERS.items():
        d.text((lx - x0, ly - y0), word, font=font(24, "black"), fill=(160, 162, 168, 255), anchor="mm")
    return im


def lamp_strip(size=28, s=4):
    strip = Image.new("RGBA", (size, size * 8))
    n = size * s
    y, x = (np.mgrid[0:n, 0:n].astype(np.float32) + 0.5) / s - size / 2.0
    r = np.hypot(x, y)
    for k in range(8):
        v = k / 7.0
        glass = np.clip((6.5 - r) * 2, 0, 1)
        glow = np.exp(-((r - 5) / 5.0) ** 2) * v * 0.7 * np.clip((size / 2.0 - r) / 3.0, 0, 1)
        col = np.array((62, 24, 20), np.float32) + (np.array((255, 108, 62), np.float32) - np.array((62, 24, 20), np.float32)) * v
        strip.paste(rgba(col, np.maximum(glass, glow)).resize((size, size), Image.LANCZOS), (0, k * size))
    return strip


def pattern_strip():
    x0, y0, x1, y1 = G.PATTERN
    w, h = x1 - x0, y1 - y0
    strip = Image.new("RGBA", (w, h * len(panel.PATTERNS)))
    step = w / 16.0
    for k, pat in enumerate(PATTERN_TEXT):
        d = ImageDraw.Draw(strip)
        for i, c in enumerate(pat):
            if i % 4 == 0:
                d.line([(i * step + 1, k * h + 12), (i * step + 1, k * h + h - 10)], fill=(70, 70, 76, 255), width=1)
            tall = (h - 40) * {"X": 1.0, "x": 0.55, ".": 0.04}[c]
            col = (232, 92, 56, 255) if c == "X" else (190, 190, 196, 255) if c == "x" else (90, 90, 96, 255)
            d.rounded_rectangle([i * step + 4, k * h + h - 16 - tall - 4, (i + 1) * step - 3, k * h + h - 16], radius=3, fill=col)
    return strip


def step_strip():
    x0, y0, x1, y1 = G.STEPS_AT
    w, h = x1 - x0, y1 - y0
    strip = Image.new("RGBA", (w, h * (panel.STEPS + 1)))
    d = ImageDraw.Draw(strip)
    step = w / 16.0
    for k in range(panel.STEPS + 1):
        for i in range(16):
            cx, cy = (i + 0.5) * step, k * h + h / 2.0
            on = i == k - 1
            r = 5.5 if on else 3.0
            d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(255, 120, 70, 255) if on else (82, 80, 86, 255))
    return strip


def key_label(im, word, ink, size=26):
    ImageDraw.Draw(im).text((im.width / 2, im.height / 2), word, font=font(size, "black"), fill=ink, anchor="mm")


def tile_art(w=1080, h=440):
    """Background for the Sounds mode tile: the eclipse at half Dread on black."""
    size = 2 * G.CORONA
    im = Image.new("RGBA", (size * 2, int(size * 2 * h / w)), (8, 7, 9, 255))
    cor = corona(0.45, 0.85).resize((size, size))
    ox, oy = im.width // 2 - size // 2, im.height // 2 - size // 2
    im.alpha_composite(cor.crop((0, max(0, -oy), size, min(size, im.height - oy))), (ox, max(0, oy)))
    d = disc()
    im.alpha_composite(d, (im.width // 2 - G.DISC_R + 14, im.height // 2 - G.DISC_R - 6))
    return im.resize((w, h), Image.LANCZOS).convert("RGB")
