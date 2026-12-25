"""Gloomz's skin: live controls, the eclipse and the keys over the seven Blender pages.

    python tools/make_skin.py build/params.json skins --preview docs/skin-preview
"""
import argparse
import json
import os
import sys
from pathlib import Path
from PIL import Image, ImageDraw

here = Path(__file__).resolve().parent
sdk = Path(os.getenv("MPC_SDK", here.parents[2]))
sys.path.insert(0, str(sdk / "tools"))
from gen_ui import (  # noqa: E402
    Obj, obj, entry, component_definition as comp, action,
    knob_filmstrip_data, overlay_component, knob_overlay_data, menu_overlay_data, dump_json,
)
import art, gc_mark, panel  # noqa: E402  # gc_mark prints the Greasy.wtf mark via panel_paint.py
import panel_geom as G  # noqa: E402
from knob_indent_line import indent_line_strip  # noqa: E402

ap = argparse.ArgumentParser()
ap.add_argument("params", type=Path)
ap.add_argument("out", type=Path)
ap.add_argument("--preview", type=Path, required=True)
args = ap.parse_args()
for path in (args.out, args.preview):
    path.mkdir(parents=True, exist_ok=True)

P = json.loads(args.params.read_text(encoding="utf-8"))["params"]
assert len(P) == len(panel.params) and all(p["name"] == q[1] for p, q in zip(P, panel.params)), \
    "panel.py and build/params.json disagree"

ID = panel.ID
CHASSIS = here / "chassis"
PTR = json.loads((CHASSIS / "pointer.json").read_text(encoding="utf-8"))

WARM = G.GLASS_INK
FOCUS = G.EMBER
KNOB_BOX = 72
POINTER_FRAMES = 101
VALUE_SIZE = 28

# what the previews show in the places the plugin fills in while it plays: real values, written by build/probe show
show_file = here.parent / "build/show.json"
LIVE = {int(k): v for k, v in json.loads(show_file.read_text(encoding="utf-8")).items()} if show_file.exists() else {}
SHOW = {i: v[0] for i, v in LIVE.items() if i >= panel.LIVE0}
TEXT = {i: v[1] for i, v in LIVE.items() if i >= panel.LIVE0}


def handle(i): return "Parameter %d" % i
def rect(*v): return " ".join(str(int(round(x))) for x in v)
def argb(c): return "ff%02x%02x%02x" % tuple(c[:3])
def norm(i): return SHOW.get(i, P[i]["default"])


assets = {}
defs = {"knob overlay": overlay_component("KnobOverlay", knob_overlay_data(False), "ff121113")}
tabs, links, touch = [], [], []
ACTS = [
    action("Mouse Down", "Q-Link", "Data", ""),
    action("Double Click", "Show Overlay", "Data", "knob overlay"),
    action("Enter Pressed", "Show Overlay", "Data", "knob overlay"),
]


MENU_ACTS = [
    action("Mouse Down", "Q-Link", "Data", ""),
    action("Double Click", "Show Overlay", "Data", "menu overlay"),
    action("Enter Pressed", "Show Overlay", "Data", "menu overlay"),
]
defs["menu overlay"] = overlay_component("MenuOverlay", menu_overlay_data(), "ff121113")


def asset(name, make):
    if name not in assets:
        assets[name] = make()
    return name


def frame_of(name, frames, v):
    im = assets[name]
    h = im.height // frames
    f = min(frames - 1, max(0, int(round(v * (frames - 1)))))
    return im.crop((0, f * h, im.width, (f + 1) * h))


def shown(i):
    return TEXT.get(i, P[i]["display"])


def value_label(col, size, just="left"):
    return obj(
        ("version", 1),
        ("textStyle", obj(
            ("version", 1),
            ("font", obj(("version", 1), ("name", "Titillium Web"), ("style", "SemiBold"), ("height", float(size)))),
            ("colour", argb(col)),
            ("justification", just + " verticallyCentred"),
            ("case", "Original"),
        )),
        ("type", "Value"),
        ("handleName", "Data"),
    )


def focus(w, h, col):
    return entry(
        "focus", "Focus",
        obj(("version", 1), ("backgroundColour", "10ffffff"), ("outlineColour", argb(col)),
            ("backgroundInset", 1.0), ("outlineThickness", 2.0)),
        rect(0, 0, w, h), "No", "Show", "WhenFocussed",
    )


def film(file, frames, animated=False):
    pairs = [("version", 2), ("imageType", "FilmStrip"), ("colour", "0"),
             ("image", file), ("numFrames", frames), ("handleName", "Data")]
    if animated:
        pairs.append(("animated", True))
    return Obj(pairs)


def light(name, file, frames, i, x, y, lo, hi):
    """a film strip that is only there while its parameter is between lo and hi"""
    im = assets[file]
    w, h = im.width, im.height // frames
    e = entry(name, "Image", film(file, frames), rect(x, y, w, h), "No", "Hide", "Always",
              remap=[("Data", handle(i))], invalidating=["RangedEnabling/%d/%d/%d/%s" % (lo, hi, frames, handle(i))])
    kids.append(e)
    if round(norm(i) * (frames - 1)) >= lo:
        spot = frame_of(file, frames, norm(i))
        whole = Image.new("RGBA", fg.size)
        whole.paste(spot, (int(x), int(y)))
        fg.alpha_composite(whole)


def picture(name, file, frames, i, x, y):
    im = assets[file]
    w, h = im.width, im.height // frames
    kids.append(entry(name, "Image", film(file, frames), rect(x, y, w, h), "No", "Show", "Always",
                      remap=[("Data", handle(i))]))
    fg.alpha_composite(frame_of(file, frames, norm(i)), (int(x), int(y)))


def pointer_strip():
    c = KNOB_BOX / 2.0
    return indent_line_strip(
        KNOB_BOX, POINTER_FRAMES, (c, c + PTR["dy"]), (PTR["rx"], 0), (0, -PTR["ry"]),
        sweep=G.SWEEP, rho=(0.16, 0.95), width=0.19, depth=1.0, paint=(226, 228, 232),
    )


def live_text(x, y, w, h, s, size, col, just="left"):
    at = {"left": (x, "lm"), "horizontallyCentred": (x + w / 2.0, "mm"), "right": (x + w, "rm")}[just]
    ImageDraw.Draw(fg).text((at[0], y + h / 2.0), s, font=art.font(int(round(size * 0.72)), "bold"), fill=col, anchor=at[1])


def label(i, x, y, w, h, size, col=WARM, just="left"):
    kids.append(entry(P[i]["name"], "Label", value_label(col, size, just), rect(x, y, w, h), "No", "Show", "Always", remap=[("Data", handle(i))]))
    live_text(x, y, w, h, shown(i), size, col, just)


def cell(i, q, col):
    x0, y0, x1, y1 = q
    w, h = x1 - x0, y1 - y0
    p = G.parts(q)
    kx, ky = p["knob"]
    wx0, wy0, wx1, wy1 = p["window"]
    pid = panel.params[i][0]
    size = 24 if len(tabs) == 0 else VALUE_SIZE
    file = asset("pointer.png", pointer_strip)
    text_w = wx1 - wx0 - 8
    menu = panel.params[i][6] == "choice" and len(panel.params[i][7]) > 3
    key = "cell %d %d %d %d %s" % (w, text_w, size, menu, argb(col))
    if key not in defs:
        defs[key] = comp(
            MENU_ACTS if menu else ACTS,
            [
                focus(w, h, FOCUS),
                entry("knob", "Knob", knob_filmstrip_data(file, POINTER_FRAMES),
                      rect(kx - x0 - KNOB_BOX / 2, ky - y0 - KNOB_BOX / 2, KNOB_BOX, KNOB_BOX), "No", "Show", "Always"),
                entry("value", "Label", value_label(col, size), rect(wx0 - x0 + 5, wy0 - y0, text_w, wy1 - wy0), "No", "Show", "Always"),
            ],
            "00000000",
        )
    kids.append(entry(P[i]["name"], key, obj(("version", 1), ("handleName", "Data")),
                      rect(x0, y0, w, h), "Yes", "Hide", "Always", remap=[("Data", handle(i))]))
    touch.append((len(tabs), P[i]["name"], x0, y0, w, h))
    word, sz = shown(i), size
    while art.font(int(round(sz * 0.72)), "bold").getlength(word) > text_w and sz > 14:
        sz -= 1
    live_text(wx0 + 5, wy0, text_w, wy1 - wy0, word, sz, col)
    fg.alpha_composite(frame_of(file, POINTER_FRAMES, norm(i)), (int(kx - KNOB_BOX / 2), int(ky - KNOB_BOX / 2)))


def begin(name):
    global bg, fg, kids
    bg = Image.open(CHASSIS / ("plate_%s.png" % name.lower())).convert("RGBA")
    assert bg.size == (G.W, G.H)
    fg = Image.new("RGBA", bg.size)
    kids = []


def qmap(groups):
    q = {13 + c - 4 * r: v for c, col in enumerate(groups) for r, v in enumerate(col)}
    return Obj(("Q-Link %d" % n, q.get(n, -1)) for n in range(1, 17))


def finish(name, groups, boxes):
    num = len(tabs)
    _, key, sub = panel.TABS[num]
    assert panel.TABS[num][0] == name
    file = "page_%d.png" % num
    assets[file] = bg.convert("RGB")
    tabs.append(obj(
        ("version", 1),
        ("tabName", name),
        ("fnKeyIndex", key),
        ("fnKeySubIndex", sub),
        ("componentDefinition", comp([], kids, "ffc4cccb", bg_image=file)),
        ("qlinkBoundsData", boxes),
    ))
    links.append(obj(("Tab", key + 1), ("SubTab", sub + 1), ("Bank Direction", "Column"), ("Q-Links", qmap(groups))))
    im = bg.copy()
    im.alpha_composite(fg)
    im.convert("RGB").save(args.preview / ("%d-%s.png" % (num + 1, name)))
    if not boxes:
        return
    d = ImageDraw.Draw(im)
    for b in boxes:
        x, y, w, h = map(int, b.split())
        d.rounded_rectangle((x, y, x + w, y + h), 6, outline=(220, 60, 30), width=2)
    im.convert("RGB").save(args.preview / ("%d-%s (Q-Link frames).png" % (num + 1, name)))


def button(i, name, on, off, x, y, w, h):
    """a toggle whose two pictures are `on` and `off`"""
    key = "button " + name
    data = obj(("version", 2), ("onImage", on), ("offImage", off), ("buttonId", 1), ("numButtonsInGroup", 1), ("handleName", "Data"), ("gestureBehaviour", "Instant"))
    defs[key] = comp([], [entry("button", "Button", data, rect(0, 0, w, h), "No", "Show", "Always")], "00000000")
    kids.append(entry(P[i]["name"], key, obj(("version", 1), ("handleName", "Data")), rect(x, y, w, h), "Yes", "Hide", "Always", remap=[("Data", handle(i))]))
    touch.append((len(tabs), P[i]["name"], x, y, w, h))
    fg.alpha_composite(assets[on if norm(i) > 0.5 else off], (int(x), int(y)))


def eclipse():
    x0, y0, x1, y1 = G.SKY
    bg.alpha_composite(art.sky(), (x0, y0))                # painted on the finished plate, inside its bezel
    strips = art.corona_strips()
    cx, cy = G.CENTRE
    c = G.CORONA
    spots = [(cx - c + b[0], cy - c + b[1]) for b in art.quarter_boxes()]
    for q, (name, (px, py)) in enumerate(zip(("NE", "NW", "SW", "SE"), spots)):
        file = asset("corona_%s.png" % name.lower(), lambda q=q: strips[q])
        picture("corona " + name, file, panel.CORONA_F, ID["cor%d" % (q + 1)], px, py)
    puck = asset("disc.png", art.disc)
    kids.append(entry("eclipse", "XYPad", obj(("version", 1), ("xPositionHandle", handle(ID["puckx"])), ("yPositionHandle", handle(ID["pucky"])), ("image", puck)),
                      rect(x0, y0, x1 - x0, y1 - y0), "No", "Show", "Always"))
    touch.append((len(tabs), "eclipse", x0, y0, x1 - x0, y1 - y0))
    px = x0 + norm(ID["puckx"]) * (x1 - x0 - assets[puck].width)
    py = y0 + (1 - norm(ID["pucky"])) * (y1 - y0 - assets[puck].height)
    fg.alpha_composite(assets[puck], (int(px), int(py)))


def key(i, name, q, word, page, lit_word=None, size=26):
    """a key from the baked plate; with lit_word it latches and glows, without it is a plain press"""
    x0, y0, x1, y1 = q
    off = Image.open(CHASSIS / ("plate_%s.png" % page)).convert("RGBA").crop(q)
    art.key_label(off, word, G.GLASS_INK + (255,), size)
    a, b = "key_%s.png" % name, "key_%s.png" % name
    assets[a] = off
    if lit_word:
        on = Image.open(CHASSIS / ("plate_%s_lit.png" % page)).convert("RGBA").crop(q)
        art.key_label(on, lit_word, (18, 8, 6, 255), size)
        b = "key_%s_on.png" % name
        assets[b] = on
    button(i, name, b, a, x0, y0, x1 - x0, y1 - y0)


def build_page(name):
    begin(name)
    if name == "GLOOM":
        eclipse()
        key(ID["scare"], "scare", G.KEYS["scare"], "SCARE", "gloom", size=34)
        key(ID["dice"], "dice", G.KEYS["dice"], "DICE", "gloom", size=34)
        for s in "abcd":
            key(ID["lock_" + s], "lock_" + s, G.KEYS["lock_" + s], "LOCK " + s.upper(), "gloom", "HELD " + s.upper(), size=22)
    if name == "PULSE":
        key(ID["scare"], "scare2", G.PULSE_SCARE, "SCARE", "pulse", size=38)
        file = asset("pattern.png", art.pattern_strip)
        picture("pattern", file, len(panel.PATTERNS), ID["pattern"], G.PATTERN[0], G.PATTERN[1])
        file = asset("steps.png", art.step_strip)
        picture("steps", file, panel.STEPS + 1, ID["step"], G.STEPS_AT[0], G.STEPS_AT[1])
    lamp = asset("lamp.png", art.lamp_strip)
    picture("ember", lamp, 8, ID["lamp"], G.W - 90, G.HEADER_Y - 14)
    groups, boxes = [], []
    for caption, (fx0, fy0, fx1, fy1), col in G.columns(name):
        for i, q in col:
            cell(i, q, WARM)
        groups.append([i for i, _ in col])
        boxes.append(rect(fx0 + 2, G.ROW0 - 3, fx1 - fx0 - 4, G.PITCH * (len(col) - 1) + G.CELL_H + 6))
    finish(name, groups, boxes)


# the 16 knobs in the MPC's Program mode: the first page
PROGRAM_MODE = [[panel.params[i][0] for i in ids] for _, ids in panel.pages["GLOOM"]]
for name in G.PAGES:
    build_page(name)
# Overlap & completeness checks
for a in range(len(touch)):
    for b in range(a + 1, len(touch)):
        ta, na, ax, ay, aw, ah = touch[a]
        tb, nb, bx, by, bw, bh = touch[b]
        if ta == tb and ax < bx + bw and bx < ax + aw and ay < by + bh and by < ay + ah:
            sys.exit("touch areas overlap on page %d: %s / %s" % (ta + 1, na, nb))

placed = {n for _, n, *_ in touch}
placed |= {P[ID["puckx"]]["name"], P[ID["pucky"]]["name"]}
missing = [p[1] for p in panel.params[:panel.LIVE0] if p[1] not in placed]
assert not missing, "not on any page: %s" % missing
assert len(tabs) == len(panel.TABS)

total = 0
for name, im in assets.items():
    im.save(args.out / name, optimize=True)
    if not name.startswith("page_"):
        total += im.width * im.height * 4
print("skin: %d images, strips unpack to %.1f MB (pages %.1f MB)" %
      (len(assets), total / 1e6, len(tabs) * 1280 * 628 * 4 / 1e6))

strings = [obj(("key", handle(p["index"])), ("value", p["choices"]))
           for p in P if p["choices"] and panel.params[p["index"]][6] == "choice"]
info = obj(("version", 1), ("type", "CompleteDescription"))
tui = obj(
    ("version", 1),
    ("componentDefinitions", obj(
        ("version", 2),
        ("importFiles", []),
        ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs.items()]),
    )),
    ("replacementStrings", strings),
    ("info", info),
    ("tabs", tabs),
)
q = obj(
    ("version", 4),
    ("info", info),
    ("Screen Mode Q-Links", obj(("version", 4), ("map", links))),
    ("Program Mode Q-Links", qmap([[ID[k] for k in col] for col in PROGRAM_MODE])),
)
for fn, data in (("TUI", obj(("pageData", tui))), ("Q-Links", q)):
    (args.out / (fn + ".json")).write_text(dump_json(data) + "\n", encoding="utf-8")
