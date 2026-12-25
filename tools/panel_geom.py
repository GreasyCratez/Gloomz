"""panel_geom.py - where everything sits on Gloomz's pages, in final screen pixels (1280 x 628).

The print painter (panel_paint.py), the Blender bake (render_plates.py) and the skin (make_skin.py) all read this one
file, so the art, the hardware and the touch areas cannot drift apart.

Camera is orthographic, tilted TILT degrees: panel rectangles stay rectangles, raised knob caps shift up.
"""
import math

import panel

W, H = 1280, 628
PPU = 100.0
TILT = 15.0
CT = math.cos(math.radians(TILT))
PANEL_Z = 0.42
CHEEK = 30
KNOB = (0.31, 0.36)
CAP = 0.56
SWEEP = 270.0

HEADER_Y = 32
COL_TOP, COL_BOT = 64, 620
TAB_H = 26
ROW0, PITCH, CELL_H = 98, 129, 124
WIN_H = 42

# black basalt, fine silver print, one ember-red lamp colour, warm grey in the glass
PANEL = (27, 27, 29)
INK = (236, 238, 240)
SOFT = (196, 198, 203)
RULE = (96, 98, 104)
EMBER = (224, 78, 46)
GLASS_INK = (222, 214, 204)
GLASS = (10, 9, 10)

# ---- GLOOM: the eclipse and four columns ------------------------------------------------------------------------------
ECLIPSE_FRAME = (44, 64, 470, 620)
SKY = (52, 94, 462, 450)                                  # the window: also the XY pad's area
CENTRE = (257, 272)
SUN_R, DISC_R = 86, 92
CORONA = 178                                              # one quarter of the sky round the centre
LAP = 38                                                  # and how far each quarter reaches past it, to melt into the next
KEYS = {"scare": (58, 462, 256, 530), "dice": (262, 462, 456, 530),
        "lock_a": (58, 542, 154, 608), "lock_b": (160, 542, 256, 608), "lock_c": (262, 542, 358, 608), "lock_d": (364, 542, 456, 608)}
LETTERS = {"A": (68, 108), "B": (446, 108), "C": (68, 434), "D": (446, 434)}
# PULSE: the SCARE key under its column, and the pattern picture
PULSE_SCARE = (650, 494, 926, 604)
PATTERN = (966, 232, 1214, 432)                            # the picture (16 steps)
STEPS_AT = (966, 444, 1214, 464)                           # the running lamp under it


def columns_x(page):
    """(x of the first column, column width, gap)."""
    if page == "GLOOM":
        return (476, 186, 6)
    return (44, 292, 8)


def cell_rect(page, c, r):
    x0, w, gap = columns_x(page)
    x = x0 + (w + gap) * c
    pad = 2 if page == "GLOOM" else 5
    return (x + pad, ROW0 + PITCH * r, x + w - pad, ROW0 + PITCH * r + CELL_H)


def parts(cell):
    x0, y0, x1, y1 = cell
    if x1 - x0 < 220:                                      # the narrow cells of GLOOM
        return dict(knob=(x0 + 44, y0 + 66), name=(x0 + 88, y0 + 36), window=(x0 + 89, y0 + 56, x1 - 3, y0 + 56 + WIN_H))
    return dict(knob=(x0 + 50, y0 + 66), name=(x0 + 104, y0 + 36), window=(x0 + 100, y0 + 56, x1 - 9, y0 + 56 + WIN_H))


PAGES = [t[0] for t in panel.TABS]
SUBTITLE = {"GLOOM": "drag the dark across the light", "LAYERS": "four layers: what they are and how old",
            "SHAPE": "two filters and two envelopes", "KEYS": "how you play it, and the floor under it",
            "PULSE": "a heartbeat, a gate, a pump, and the scare", "MACRO": "the four macros opened up",
            "SPACE": "the hall, the puck, the way out"}
# (x0, x1, title, lines) - a printed note in the column a page leaves free
NOTES = {
    "KEYS": [(944, 1236, "NOTES", ["HANDS picks what the", "mod wheel and the", "pads' pressure move.", "", "The SCARE key: a rise,",
                                    "silence, then a hit,", "timed to the beat.", "", "SUB stays in mono and", "passes every effect."])],
    "SPACE": [(944, 1236, "NOTES", ["The puck is the dark", "disc on the first page:", "A top left, B top right,",
                                    "C below left, D below", "right.", "", "ORBIT lets it drift", "by itself."])],
}
NAMES = {"envamt": "ENV AMT", "ftype": "TYPE", "ftype2": "TYPE", "cut2": "CUTOFF", "res2": "RESONANCE", "route": "ROUTING",
         "fatt": "ATTACK", "fdec": "DECAY", "fsus": "SUSTAIN", "frel": "RELEASE", "bend": "BEND", "velo": "VELOCITY",
         "mode": "VOICES", "wheel": "MOD WHEEL", "press": "PRESSURE", "scarekey": "SCARE KEY", "subshape": "SHAPE",
         "suboct": "OCTAVE", "subdrop": "DROP", "rate": "RATE", "pshape": "SHAPE", "ptarget": "ACTS ON", "scarelvl": "LEVEL",
         "scaretone": "TONE", "riser": "RISE", "shgrain": "PACKET", "shcrush": "CRUSH", "shwave": "WAVE", "shspeed": "WAVE RATE",
         "rotmode": "KIND", "rotnoise": "NOISE", "crate": "RATE", "cdepth": "DEPTH", "cfeed": "FEEDBACK", "atime": "ECHO TIME",
         "afeed": "REPEATS", "asize": "SIZE", "adark": "DARKNESS", "size": "SIZE", "damp": "DAMPING", "pre": "PRE-DELAY",
         "puckx": "ACROSS", "pucky": "UP", "tonebal": "TONE", "reso": "RESONANCE"}


def short(i):
    pid, name = panel.params[i][:2]
    if pid in NAMES:
        return NAMES[pid]
    head = pid.split("_")[0]
    if head in ("src", "pit", "tone", "age"):
        return {"src": "SOURCE", "pit": "PITCH", "tone": "TONE", "age": "AGE"}[head]
    if head == "lvl":
        return "LAYER " + pid[-1].upper()
    return name.upper()


def columns(page):
    """[(caption, frame, [(parameter, cell)])]"""
    x0, w, gap = columns_x(page)
    return [(caption, (x0 + (w + gap) * c, COL_TOP, x0 + (w + gap) * c + w, COL_BOT), [(i, cell_rect(page, c, r)) for r, i in enumerate(ids)])
            for c, (caption, ids) in enumerate(panel.pages[page])]


def cells(page):
    return [q for _, _, col in columns(page) for q in col]
