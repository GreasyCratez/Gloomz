"""One ordered contract for Gloomz: the parameter list (order and ids are permanent once released), which page and Q-Link
column each parameter is on, and src/gl_params.h for the engine. tools/make_skin.py imports it to draw the skin.

    python tools/panel.py        writes src/gl_params.h and refreshes plugin.json
"""
import json
import pathlib

VERSION = "0.1.1"
UID = "Glmz"
DESCRIPTION = (
    "A heavy, dark four-layer instrument. Forty sources worked out as you play, from tectonic sub to bowed plates, "
    "breath, machines and clusters of voices, blended on an eclipse you drag with a finger. A clean sub that survives "
    "every effect, one Dread knob from uneasy to terrifying, four macros, a tempo pulse for drum and bass and techno, "
    "and a SCARE key. 48 programs."
)
root = pathlib.Path(__file__).resolve().parents[1]

SOURCES = [
    # SUB
    "Deep Sine", "Reese", "Sub Drop", "Tectonic", "Growl Sub", "Iron Square", "Heart Floor", "Undertow",
    # METAL
    "Bowed Plate", "Scraped Spring", "Giant Bell", "Chains", "Steel Tank", "Anvil Drone", "Bridge Cable", "Gong Wash",
    # BREATH
    "Whisper", "Howl", "Tunnel", "Wire Wind", "Cold Draught", "Gasping", "Cavern Hiss", "Moan",
    # MACHINE
    "Mains Hum", "Relays", "Engine", "Dead Radio", "Broken Data", "Turbine", "Counter", "Dead Pump",
    # CHOIR
    "Cluster Oo", "Cluster Ah", "Low Monks", "Glass Strings", "Into Cluster", "Out of Cluster", "Lament", "Ghost Pad",
]
FTYPES = ["Low", "Band", "High"]
ROUTES = ["Series", "Parallel"]
MODES = ["Poly", "Mono", "Legato"]
HANDS = ["Dread", "Cutoff", "Abyss", "Rot", "Shatter", "Circle"]
SCAREKEYS = ["Off", "Top Key", "C1", "B1"]
SUBSHAPES = ["Sine", "Warm", "Square"]
RATES = ["1/4", "1/8", "1/8T", "1/16", "1/32"]
PATTERNS = ["Heartbeat", "Four Floor", "Half Time", "Two Step", "Triplets", "Sixteens", "Offbeat", "Broken"]
PSHAPES = ["Pump", "Gate", "Thud"]
PTARGETS = ["Level", "Filter", "Both"]
RISERS = ["2 Beats", "4 Beats", "8 Beats", "16 Beats"]
ROTMODES = ["Warm", "Fold", "Crush"]
ATIMES = ["1/16", "1/8", "1/8D", "1/4", "1/4D", "1/2", "3/4", "1 Bar"]

pages = {}      # page -> list of columns, each (caption, [parameter indices])
params = []     # (id, name, default, lo, hi, unit, kind, choices, decimals)
refs = []
cols = slots = None


def page(label):
    global cols
    cols = pages.setdefault(label, [])


def col(caption):
    global slots
    slots = []
    cols.append((caption, slots))


def ref(id):
    refs.append((slots, len(slots), id))
    slots.append(None)


def add(id, name, val, lo=0, hi=100, unit="%", kind="float", choices=None, dec=0):
    slots.append(len(params))
    params.append((id, name, val, lo, hi, unit, kind, choices, dec))


def choice(id, name, opts, index=0):
    add(id, name, opts.index(index) if isinstance(index, str) else index, 0, len(opts) - 1, "", "choice", opts, 0)


page("FIRST")
col("")
add("volume", "Volume", -8.0, -40.0, 6.0, "dB", dec=1)     # parameter 0: the MPC nudges it on every load

page("GLOOM")
col("DARK")
add("dread", "Dread", 15)
add("abyss", "Abyss", 25)
add("shatter", "Shatter", 0)
add("rot", "Rot", 10)
col("LAYERS")
for s, v in zip("ABCD", (80, 60, 45, 35)):
    add("lvl_" + s.lower(), "Layer " + s, v)
col("BODY")
add("sub", "Sub", 60)
add("cutoff", "Cutoff", 2400.0, 40.0, 18000.0, "Hz", "log")
add("reso", "Resonance", 20)
add("drive", "Drive", 20)
col("MOVE")
add("circle", "Circle", 15)
add("pulse", "Pulse", 0)
add("attack", "Attack", 0.3, 0.002, 20.0, "s", "log", dec=2)
add("release", "Release", 3.0, 0.01, 30.0, "s", "log", dec=2)

page("LAYERS")
for s, src, tone, age, pit in zip("ABCD", ("Deep Sine", "Bowed Plate", "Whisper", "Cluster Oo"), (45, 50, 55, 45), (15, 20, 25, 15), (0, 0, 12, 0)):
    l = s.lower()
    col("LAYER " + s)
    choice("src_" + l, "Source " + s, SOURCES, src)
    add("pit_" + l, "Pitch " + s, pit, -36, 36, "st", "int")
    add("tone_" + l, "Tone " + s, tone)
    add("age_" + l, "Age " + s, age)

page("SHAPE")
col("FILTER ONE")
ref("cutoff")
ref("reso")
add("envamt", "Env Amount", 0, -100, 100, "")
choice("ftype", "Filter Type", FTYPES)
col("FILTER TWO")
add("cut2", "Cutoff 2", 16000.0, 40.0, 18000.0, "Hz", "log")
add("res2", "Reso 2", 0)
choice("ftype2", "Type 2", FTYPES)
choice("route", "Routing", ROUTES)
col("LOUDNESS")
ref("attack")
add("decay", "Decay", 1.5, 0.005, 20.0, "s", "log", dec=2)
add("sustain", "Sustain", 85)
ref("release")
col("FILTER MOVE")
add("fatt", "F Attack", 0.05, 0.002, 20.0, "s", "log", dec=2)
add("fdec", "F Decay", 0.6, 0.005, 20.0, "s", "log", dec=2)
add("fsus", "F Sustain", 40)
add("frel", "F Release", 1.0, 0.01, 30.0, "s", "log", dec=2)

page("KEYS")
col("PLAY")
add("glide", "Glide", 0.04, 0.001, 8.0, "s", "log", dec=2)
add("bend", "Bend Range", 2, 0, 24, "st", "int")
add("velo", "Velocity", 60)
choice("mode", "Voices", MODES)
col("HANDS")
choice("wheel", "Mod Wheel", HANDS, "Dread")
choice("press", "Aftertouch", HANDS, "Cutoff")
choice("scarekey", "Scare Key", SCAREKEYS, "Top Key")
col("SUB")
ref("sub")
choice("subshape", "Sub Shape", SUBSHAPES)
add("suboct", "Sub Octave", 1, 0, 2, "", "int")
add("subdrop", "Sub Drop", 0)

page("PULSE")
col("PULSE")
ref("pulse")
choice("rate", "Pulse Rate", RATES, "1/8")
add("swing", "Swing", 0)
choice("pattern", "Pattern", PATTERNS)
col("FEEL")
add("edge", "Edge", 40)
choice("pshape", "Pulse Shape", PSHAPES)
choice("ptarget", "Pulse On", PTARGETS)
col("SCARE")
add("scarelvl", "Scare Level", 75)
add("scaretone", "Scare Tone", 50)
choice("riser", "Riser", RISERS, "4 Beats")

page("MACRO")
col("SHATTER")
add("shgrain", "Packet", 90.0, 10.0, 500.0, "ms", "log")
add("shcrush", "Crush", 55)
add("shwave", "Wave", 40)
add("shspeed", "Wave Rate", 1.2, 0.05, 12.0, "Hz", "log", dec=2)
col("ROT")
choice("rotmode", "Rot Kind", ROTMODES)
add("rotnoise", "Noise", 30)
add("chaos", "Chaos", 35)
add("bits", "Bits", 0)
col("CIRCLE")
add("crate", "Circle Rate", 0.12, 0.01, 4.0, "Hz", "log", dec=2)
add("cdepth", "Circle Depth", 70)
add("flutter", "Flutter", 30)
add("cfeed", "Circle Feed", 45)
col("ABYSS")
choice("atime", "Echo Time", ATIMES, "1/4D")
add("afeed", "Echo Repeat", 55)
add("asize", "Abyss Size", 80)
add("adark", "Abyss Dark", 55)

page("SPACE")
col("HALL")
add("room", "Hall", 18)
add("size", "Hall Size", 55)
add("damp", "Hall Damp", 45)
add("pre", "Pre-Delay", 20, 0, 200, "ms", "int")
col("PUCK")
add("puckx", "Puck Across", 50)
add("pucky", "Puck Up", 50)
add("orbit", "Orbit", 15)
col("OUT")
ref("volume")
add("width", "Width", 110, 0, 160)
add("tonebal", "Tone", 0, -100, 100, "")
add("weight", "Weight", 0, -100, 100, "")

# ---- touch only, never automated ------------------------------------------------------------------------------------
page("TOUCH")
col("ACTS")
add("scare", "Scare", 0, 0, 1, "", "bool")
add("dice", "Dice", 0, 0, 1, "", "bool")
for s in "ABCD":
    add("lock_" + s.lower(), "Lock " + s, 0, 0, 1, "", "bool")

# ---- written by the plugin, shown by the skin -------------------------------------------------------------------------
CORONA_LEVELS, CORONA_DREADS = 5, 4
CORONA_F = CORONA_LEVELS * CORONA_DREADS
STEPS = 16
for n, q in enumerate(("Corona NE", "Corona NW", "Corona SW", "Corona SE")):
    add("cor%d" % (n + 1), q, 0, 0, CORONA_F - 1, "", "int")
add("lamp", "Ember", 0, 0, 7, "", "int")
add("step", "Pulse Step", 0, 0, STEPS, "", "int")

ID = {p[0]: i for i, p in enumerate(params)}
assert len(ID) == len(params), "duplicate id"
assert len({p[1] for p in params}) == len(params), "duplicate name"
for lst, pos, pid in refs:
    lst[pos] = ID[pid]
SOUND = ID["scare"]          # below this: sound parameters, all on the knob pages
LIVE0 = ID["cor1"]           # from here: displays the plugin writes
assert params[0][0] == "volume"
# (page, function key, sub page)
TABS = [("GLOOM", 0, 0), ("LAYERS", 1, 0), ("SHAPE", 2, 0), ("KEYS", 2, 1), ("PULSE", 3, 0), ("MACRO", 4, 0), ("SPACE", 5, 0)]


def generate():
    p = dict(name="Gloomz", manufacturer="GreasyCratez", author="GreasyCratez", version=VERSION)  # vendor, never a logo
    p.update({"sdk-version": "1.2", "format": "vst2", "kind": "instrument", "uid": UID, "numInputs": 0, "numOutputs": 2,
              "category": "Synth", "license": "MIT", "file32": "VST/gloomz-arm32.so",
              "file64": "VST/gloomz-arm64.so", "url": "https://greasy.wtf", "description": DESCRIPTION})
    (root / "plugin.json").write_text(json.dumps(p, indent=2) + "\n", encoding="utf-8")
    consts = dict(kSound="k" + params[SOUND][0], kLive0="k" + params[LIVE0][0], kCoronaLevels=CORONA_LEVELS,
                  kCoronaDreads=CORONA_DREADS, kSteps=STEPS, kSources=len(SOURCES), kPatterns=len(PATTERNS))
    src = ["// Written by tools/panel.py: do not edit. The order and the ids are permanent.", "#pragma once",
           '#include "mpc_plugin.h"', "namespace gl {",
           "enum Param { " + ", ".join("k" + a[0] for a in params) + ", Count };",
           "constexpr int " + ", ".join("%s = %s" % kv for kv in consts.items()) + ";",
           "static const char* const kUnit[] = { " + ", ".join(json.dumps(a[5]) for a in params) + " };",
           "inline mpc::Param descriptor(int i) {", "    switch (i) {"]
    for i, (pid, name, v, lo, hi, u, k, c, dec) in enumerate(params):
        if k == "choice":
            src.append('    case %d: return mpc::choiceParam("%s","%s",{%s},%d);' % (i, pid, name, ",".join(json.dumps(t) for t in c), v))
        elif k == "bool":
            src.append('    case %d: return mpc::boolParam("%s","%s",%s);' % (i, pid, name, "true" if v else "false"))
        elif k == "int":
            src.append('    case %d: return mpc::intParam("%s","%s",%d,%d,%d,"");' % (i, pid, name, lo, hi, v))
        else:       # the unit is written by formatValue, or desktop hosts show it twice
            src.append('    case %d: return mpc::%sParam("%s","%s",%.6ff,%.6ff,%.6ff,"",%d);' % (i, k, pid, name, lo, hi, v, dec))
    src += ["    default: return {};", "    }", "}", "}"]
    (root / "src/gl_params.h").write_text("\n".join(src) + "\n", encoding="utf-8")
    print("panel: %d parameters (%d sound, %d touch, %d display), %d tabs"
          % (len(params), SOUND, LIVE0 - SOUND, len(params) - LIVE0, len(TABS)))


if __name__ == "__main__":
    generate()
