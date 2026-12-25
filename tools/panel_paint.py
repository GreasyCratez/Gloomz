"""panel_paint.py - the fine silver print on Gloomz's black basalt (3x screen pixels).

    python tools/panel_paint.py     writes tools/chassis/print_<page>.png

Uses gc_mark.stamp for the Greasy.wtf mark (never text).
"""
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gc_mark  # noqa: E402
import panel  # noqa: E402
import panel_geom as G  # noqa: E402

S = 3
OUT = os.path.join(HERE, "chassis")


def font(size, kind="semi"):
    name = {"semi": "BarlowSemiCondensed-SemiBold.ttf", "medium": "BarlowSemiCondensed-Medium.ttf",
            "black": "TitilliumWeb-Black.ttf", "bold": "TitilliumWeb-Bold.ttf"}[kind]
    return ImageFont.truetype(os.path.join(HERE, "fonts", name), int(round(size * S)))


def text(d, x, y, s, size, fill=G.INK, anchor="lm", track=0.0, kind="semi"):
    f = font(size, kind)
    if not track:
        d.text((x * S, y * S), s, font=f, fill=fill, anchor=anchor)
        return f.getlength(s) / S
    w = sum(f.getlength(c) for c in s) / S + track * (len(s) - 1)
    cx = x - w / 2.0 if anchor[0] == "m" else x - w if anchor[0] == "r" else x
    for c in s:
        d.text((cx * S, y * S), c, font=f, fill=fill, anchor="l" + anchor[1])
        cx += f.getlength(c) / S + track
    return w


def frame(d, box, title):
    x0, y0, x1, y1 = box
    d.rounded_rectangle([x0 * S, y0 * S, x1 * S, y1 * S], radius=9 * S, outline=G.RULE, width=int(1.4 * S))
    f = font(19)
    w = sum(f.getlength(c) for c in title) / S + 1.8 * (len(title) - 1)
    tab = (188, 190, 194)
    d.rounded_rectangle([x0 * S, y0 * S, (x0 + w + 30) * S, (y0 + G.TAB_H) * S], radius=9 * S, fill=tab)
    d.rectangle([x0 * S, (y0 + 12) * S, (x0 + 12) * S, (y0 + G.TAB_H) * S], fill=tab)
    d.rectangle([(x0 + w + 18) * S, y0 * S, (x0 + w + 30) * S, (y0 + 12) * S], fill=tab)
    text(d, x0 + 15, y0 + G.TAB_H / 2.0 - 0.5, title, 19, (20, 20, 22), "lm", 1.8)


def scale(d, x, y, bipolar, steps=0):
    r = G.KNOB[0] * G.PPU
    n = steps if 2 <= steps <= 12 else 11
    for i in range(n):
        a = math.radians(-G.SWEEP / 2.0 + G.SWEEP * i / (n - 1))
        major = i in (0, n - 1) or (n % 2 == 1 and i == n // 2) or 2 <= steps <= 12
        centre = bipolar and n % 2 == 1 and i == n // 2
        p = [(x + q * math.sin(a), y - q * math.cos(a)) for q in (r + 5, r + (13 if centre else 12 if major else 9.5))]
        d.line([(p[0][0] * S, p[0][1] * S), (p[1][0] * S, p[1][1] * S)], fill=G.INK if major else G.SOFT,
               width=int((3.2 if centre else 2.2 if major else 1.5) * S))


def header(im, d, page):
    gc_mark.stamp(im, 58 * S, int((G.HEADER_Y - 100 / gc_mark.ASPECT / 2) * S), 100 * S, G.INK)
    x = 176 + text(d, 176, G.HEADER_Y - 1, "GLOOMZ", 31, G.INK, "lm", 7.0, "black") + 20
    d.line([x * S, (G.HEADER_Y - 14) * S, x * S, (G.HEADER_Y + 14) * S], fill=G.SOFT, width=int(1.4 * S))
    text(d, x + 20, G.HEADER_Y, G.SUBTITLE[page], 22, G.SOFT, "lm", 0.4, "medium")
    w = text(d, G.W - 112, G.HEADER_Y, page, 22, G.INK, "rm", 3.2)
    # a small eclipse beside the ember lamp's seat
    cx, cy = G.W - 112 - w - 34, G.HEADER_Y
    d.ellipse([(cx - 12) * S, (cy - 12) * S, (cx + 12) * S, (cy + 12) * S], fill=G.INK)
    d.ellipse([(cx - 9) * S, (cy - 13) * S, (cx + 14) * S, (cy + 10) * S], fill=G.PANEL)
    d.line([44 * S, 57 * S, (G.W - 44) * S, 57 * S], fill=G.RULE, width=int(1.2 * S))


def paint(page):
    im = Image.new("RGB", (G.W * S, G.H * S), G.PANEL)
    d = ImageDraw.Draw(im)
    header(im, d, page)
    for caption, box, _ in G.columns(page):
        frame(d, box, caption)
    for i, cell in G.cells(page):
        p = G.parts(cell)
        par = panel.params[i]
        choices = len(par[7]) if par[6] == "choice" else 2 if par[6] == "bool" else 0
        scale(d, p["knob"][0], p["knob"][1], par[3] < 0 and par[0] != "volume", choices)
        room = cell[2] - p["name"][0] + 1
        word, size, track = G.short(i), 22.0, 1.2
        if page == "GLOOM" and word == "RESONANCE":
            word = "RESO"
        while font(size).getlength(word) / S + track * (len(word) - 1) > room and track > 0:
            track -= 0.3
        while font(size).getlength(word) / S + max(track, 0) * (len(word) - 1) > room:
            size -= 0.5
        assert size >= 20, (page, word, size)
        text(d, p["name"][0], p["name"][1], word, size, G.INK, "lm", max(track, 0))
    for x0, x1, title, lines in G.NOTES.get(page, []):
        frame(d, (x0, G.COL_TOP, x1, G.COL_BOT), title)
        for k, s in enumerate(lines):
            text(d, x0 + 22, 118 + 38 * k, s, 22, G.SOFT, "lm", 0.2, "medium")
    if page == "GLOOM":
        frame(d, G.ECLIPSE_FRAME, "ECLIPSE")
    if page == "PULSE":
        frame(d, (944, G.COL_TOP, 1236, G.COL_BOT), "PATTERN")
        for k, s in enumerate(["PATTERN picks the", "beats; RATE is the", "length of one step."]):
            text(d, 966, 118 + 34 * k, s, 22, G.SOFT, "lm", 0.2, "medium")
        for k, s in enumerate(["PULSE at zero:", "no pulse at all.", "EDGE: soft swell", "or hard chop."]):
            text(d, 966, 490 + 32 * k, s, 22, G.SOFT, "lm", 0.2, "medium")
    im.save(os.path.join(OUT, "print_%s.png" % page.lower()))


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    for page in G.PAGES:
        paint(page)
    print("print: %d pages" % len(G.PAGES))
