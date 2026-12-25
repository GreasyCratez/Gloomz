"""The 48 programs of Gloomz. Writes src/gl_bank.h.

    python tools/bank.py            writes the bank with the levels in tools/bank_levels.json
    python tools/bank.py --level    first reads build/levels*.txt (from build/probe bank) and evens the loudness out

Each line: name, four layers as "Source level tone age [pitch]", then what differs from the starting point.
The order is permanent once released: append, never insert.
"""
import json
import math
import sys
from pathlib import Path

import panel

root = Path(__file__).resolve().parents[1]
TARGET_DB, PEAK_MAX = -17.0, 0.82
PROGRAMS = []


def prog(name, a, b, c, d, **kw):
    v = {}
    for s, text in zip("abcd", (a, b, c, d)):
        t = [x.strip() for x in text.split(",")]
        v["src_" + s], v["lvl_" + s] = t[0], float(t[1])
        v["tone_" + s], v["age_" + s] = float(t[2]), float(t[3])
        v["pit_" + s] = int(t[4]) if len(t) > 4 else 0
    v.update(kw)
    out = {}
    for k, x in v.items():
        p = panel.params[panel.ID[k]]
        out[k] = p[7].index(x) if isinstance(x, str) else x
    PROGRAMS.append((name, out))


BASS = dict(mode="Mono", attack=0.004, release=0.18, decay=0.5, sustain=75, glide=0.04, abyss=6, room=6, dread=8, orbit=0, sub=72, width=100)

# ---- soundscapes -----------------------------------------------------------------------------------------------------
prog("Totality", "Deep Sine,78,50,10", "Bowed Plate,62,55,15", "Cluster Oo,55,45,15", "Whisper,35,55,25,12",
     attack=0.03, release=4.0, dread=22, abyss=34, sub=62, cutoff=5200.0, circle=20, rot=8, orbit=20, room=24)
prog("Umbra", "Tectonic,75,40,20", "Giant Bell,55,45,20,-12", "Howl,40,50,25", "Low Monks,55,45,20",
     attack=2.0, release=9.0, dread=45, abyss=55, sub=65, cutoff=3200.0, orbit=30, asize=90)
prog("Black Sun", "Reese,70,45,25", "Gong Wash,55,55,20", "Wire Wind,40,60,20,12", "Into Cluster,50,50,20",
     attack=1.0, release=7.0, dread=55, abyss=45, rot=25, cutoff=4200.0, sub=55)
prog("Hollow Moon", "Undertow,70,45,15", "Steel Tank,55,45,25", "Tunnel,55,45,20", "Ghost Pad,50,45,15",
     attack=0.8, release=8.0, dread=30, abyss=60, orbit=25, cutoff=3800.0)
prog("Cold Cathedral", "Deep Sine,60,30,10", "Giant Bell,70,65,10", "Cluster Ah,55,55,15,12", "Cold Draught,35,40,10",
     attack=1.5, release=12.0, abyss=72, asize=95, adark=35, room=40, cutoff=9000.0, dread=20, sub=45)
prog("Nine Fathoms", "Sub Drop,70,35,15", "Bridge Cable,45,35,25", "Cavern Hiss,50,45,25", "Moan,55,45,20",
     attack=0.3, release=8.0, dread=40, abyss=65, cutoff=2400.0, sub=70, circle=40, crate=0.06)
prog("Red Corona", "Iron Square,55,35,25", "Scraped Spring,65,55,30", "Howl,55,60,20,7", "Lament,55,45,20",
     attack=0.6, release=6.0, dread=75, abyss=40, rot=30, cutoff=5000.0, orbit=35)
prog("Endless Well", "Deep Sine,80,40,10", "Tunnel,60,45,20,-12", "Cavern Hiss,45,50,30", "Out of Cluster,40,45,20",
     attack=2.5, release=15.0, abyss=85, afeed=75, asize=100, cutoff=2600.0, dread=30, sub=55, atime="1/2")
prog("Salt Flats", "Tectonic,55,50,25", "Bowed Plate,45,70,30,12", "Cold Draught,70,55,25", "Glass Strings,45,40,20",
     attack=1.8, release=8.0, abyss=50, cutoff=7000.0, dread=18, circle=35, orbit=40)
prog("Burial Choir", "Deep Sine,55,40,10", "Low Monks,75,40,15", "Cluster Oo,60,50,20,7", "Low Monks,45,60,30,-12",
     attack=1.2, release=7.0, abyss=42, room=38, cutoff=4200.0, dread=26, sub=48)
prog("Ash Rain", "Tectonic,60,40,40", "Chains,45,45,40", "Cold Draught,55,45,35", "Cluster Ah,40,35,45,-5",
     attack=0.9, release=6.0, rot=30, rotnoise=65, abyss=38, dread=48, cutoff=5200.0, shatter=14)
prog("The Long Dark", "Reese,62,25,20,-12", "Gong Wash,50,30,35,-12", "Howl,35,35,40,-5", "Ghost Pad,45,35,40",
     attack=4.0, release=20.0, dread=60, abyss=62, cutoff=1500.0, sub=75, orbit=30, asize=90, adark=80)
# ---- basses: played short -----------------------------------------------------------------------------------------------
prog("Reese Teeth", "Reese,85,55,10", "Iron Square,30,40,10", "Whisper,0,50,0", "Cluster Oo,0,50,0",
     **{**BASS, "rot": 22, "cutoff": 900.0, "reso": 28, "envamt": 45, "fdec": 0.35, "fsus": 20, "drive": 45, "circle": 30, "crate": 0.3})
prog("Sub Saint", "Deep Sine,70,30,5", "Undertow,30,30,5", "Whisper,0,50,0", "Cluster Oo,0,50,0",
     **{**BASS, "sub": 88, "cutoff": 2500.0, "release": 0.3, "rot": 6, "drive": 25})
prog("Glide Oracle", "Growl Sub,80,45,10", "Reese,40,35,15", "Whisper,0,50,0", "Cluster Oo,0,50,0",
     **{**BASS, "mode": "Legato", "glide": 0.16, "cutoff": 1300.0, "reso": 45, "envamt": 55, "fdec": 0.6, "fsus": 25, "drive": 35, "wheel": "Cutoff"})
prog("Iron Lung", "Iron Square,80,30,15", "Engine,35,40,20", "Gasping,0,50,0", "Cluster Oo,0,50,0",
     **{**BASS, "cutoff": 700.0, "reso": 35, "envamt": 60, "fdec": 0.25, "fsus": 10, "rot": 28, "drive": 55})
prog("Night Stalker", "Reese,75,65,25", "Sub Drop,45,30,10", "Howl,20,50,20", "Cluster Oo,0,50,0",
     **{**BASS, "cutoff": 1700.0, "release": 0.5, "rot": 30, "rotmode": "Fold", "envamt": 30, "fdec": 0.8, "fsus": 45, "dread": 25, "abyss": 12})
prog("Vault Door", "Heart Floor,75,45,10", "Growl Sub,60,35,10", "Whisper,0,50,0", "Cluster Oo,0,50,0",
     **{**BASS, "subdrop": 45, "release": 0.35, "decay": 0.35, "sustain": 40, "cutoff": 2000.0, "drive": 40})
prog("Dirty Engine", "Engine,80,45,30", "Reese,45,40,20", "Mains Hum,30,40,30", "Cluster Oo,0,50,0",
     **{**BASS, "rot": 45, "bits": 20, "cutoff": 1100.0, "reso": 30, "envamt": 25, "fdec": 0.5, "drive": 60, "mode": "Legato"})
prog("Stab Wound", "Reese,70,70,15,12", "Iron Square,50,70,15", "Cluster Ah,30,55,10", "Whisper,0,50,0",
     **{**BASS, "mode": "Poly", "decay": 0.25, "sustain": 0, "release": 0.15, "cutoff": 2600.0, "reso": 25, "envamt": 50, "fdec": 0.2, "fsus": 0, "abyss": 30, "atime": "1/8D"})
prog("Deep Pluck", "Deep Sine,70,70,5", "Bridge Cable,60,45,10", "Relays,0,50,0", "Cluster Oo,0,50,0",
     **{**BASS, "mode": "Poly", "decay": 0.6, "sustain": 0, "release": 0.4, "cutoff": 3200.0, "envamt": 25, "fdec": 0.3, "abyss": 24, "room": 18})
prog("Undertaker", "Undertow,80,45,15", "Deep Sine,50,50,10,-12", "Low Monks,28,40,20", "Cluster Oo,0,50,0",
     **{**BASS, "release": 0.7, "cutoff": 800.0, "drive": 50, "rot": 20, "sub": 80, "attack": 0.02, "dread": 20})
prog("Rust Hammer", "Tectonic,70,60,35", "Anvil Drone,45,55,35", "Growl Sub,65,40,20", "Cluster Oo,0,50,0",
     **{**BASS, "decay": 0.3, "sustain": 45, "cutoff": 2200.0, "rot": 38, "rotmode": "Crush", "bits": 25, "drive": 50})
prog("Fathom Wobble", "Reese,80,60,15", "Growl Sub,45,40,10", "Whisper,0,50,0", "Cluster Oo,0,50,0",
     **{**BASS, "mode": "Legato", "cutoff": 500.0, "reso": 55, "pulse": 80, "ptarget": "Filter", "pshape": "Pump", "rate": "1/8", "pattern": "Four Floor", "edge": 75, "drive": 55, "envamt": 0})
prog("Pressure Drop", "Sub Drop,75,35,10", "Iron Square,35,25,10", "Dead Pump,30,40,20", "Cluster Oo,0,50,0",
     **{**BASS, "subdrop": 75, "release": 0.6, "cutoff": 1400.0, "drive": 45, "abyss": 14})
prog("Wolf Fifth", "Reese,70,50,15", "Reese,55,45,15,7", "Howl,25,45,20", "Cluster Oo,0,50,0",
     **{**BASS, "cutoff": 1900.0, "rot": 25, "envamt": 35, "fdec": 0.9, "fsus": 40, "dread": 20, "circle": 40, "crate": 0.2})
# ---- the pulse: drum and bass, techno ---------------------------------------------------------------------------------------
prog("Night Machine", "Engine,70,50,20", "Relays,45,50,20,12", "Mains Hum,40,45,25", "Dead Pump,55,45,20",
     pulse=65, pattern="Four Floor", pshape="Pump", rate="1/8", attack=0.02, release=1.2, cutoff=3000.0, rot=25, abyss=20, sub=55, orbit=20)
prog("Heartbeat Vault", "Heart Floor,75,40,10", "Steel Tank,45,45,25", "Moan,35,40,25", "Cluster Oo,45,40,20",
     pulse=60, pattern="Heartbeat", pshape="Thud", rate="1/8", attack=0.5, release=4.0, abyss=42, dread=42, cutoff=2600.0)
prog("Warehouse 3AM", "Reese,70,40,15", "Broken Data,30,45,20,-12", "Gasping,40,50,25", "Glass Strings,40,40,20",
     pulse=75, pattern="Offbeat", pshape="Pump", rate="1/8", attack=0.05, release=1.5, cutoff=2200.0, reso=30, abyss=26, atime="1/8D", edge=55)
prog("Two Step Tomb", "Growl Sub,75,45,10", "Bridge Cable,50,50,20", "Cavern Hiss,35,55,30", "Cluster Ah,40,45,20",
     pulse=80, pattern="Two Step", pshape="Gate", rate="1/16", edge=55, attack=0.01, release=0.8, cutoff=4200.0, rot=25, abyss=25, sub=68, atime="1/8")
prog("Broken Circuit", "Iron Square,65,55,25", "Broken Data,55,55,25", "Relays,45,55,25", "Counter,40,55,25",
     pulse=65, pattern="Broken", pshape="Gate", rate="1/16", swing=30, shatter=45, shcrush=65, shgrain=55.0, attack=0.01, release=0.5, cutoff=5200.0, rot=30, abyss=18)
prog("Tunnel Techno", "Tectonic,60,45,15", "Dead Pump,70,50,20", "Tunnel,55,50,20", "Engine,35,35,15",
     pulse=60, pattern="Four Floor", pshape="Thud", rate="1/8", edge=30, attack=0.02, release=1.0, abyss=36, atime="1/8D", circle=35, sub=72)
prog("Gate of Ash", "Reese,72,55,20", "Scraped Spring,45,55,30", "Cluster Ah,60,50,20", "Cold Draught,40,45,30",
     pulse=85, pattern="Sixteens", pshape="Gate", rate="1/16", edge=35, swing=22, cutoff=3600.0, attack=0.05, release=2.0, abyss=30, rot=20, atime="3/4")
prog("Half Time Dread", "Undertow,75,40,20", "Giant Bell,40,40,25,-12", "Lament,50,40,25", "Wire Wind,30,45,20",
     pulse=55, pattern="Half Time", pshape="Pump", rate="1/8", edge=80, dread=55, attack=0.2, release=5.0, abyss=48, cutoff=2800.0, sub=70)
prog("Triplet Siege", "Iron Square,65,40,15", "Anvil Drone,40,50,25", "Engine,45,45,20", "Low Monks,45,45,20",
     pulse=70, pattern="Triplets", pshape="Pump", rate="1/8T", edge=40, attack=0.02, release=1.2, cutoff=2400.0, drive=40, abyss=16)
prog("Sidechain Abyss", "Deep Sine,60,50,10", "Ghost Pad,70,55,15", "Cluster Oo,60,50,15,12", "Cold Draught,40,55,20",
     pulse=75, pattern="Four Floor", pshape="Pump", rate="1/8", edge=65, attack=0.3, release=4.0, abyss=55, cutoff=6000.0, sub=60)
# ---- metal, breath and machines -----------------------------------------------------------------------------------------------
prog("Iron Orchard", "Bowed Plate,72,60,20", "Giant Bell,60,55,20", "Chains,45,50,25", "Deep Sine,45,40,10",
     attack=0.05, release=7.0, abyss=45, room=30, cutoff=9000.0, sub=40, orbit=30, dread=25)
prog("Sleeping Foundry", "Steel Tank,65,40,35", "Anvil Drone,55,45,35", "Turbine,40,35,30", "Mains Hum,30,35,35",
     attack=0.6, release=6.0, abyss=40, rot=20, cutoff=5200.0, sub=50, dread=35)
prog("Bridge of Wires", "Bridge Cable,70,55,25", "Wire Wind,55,60,25", "Scraped Spring,45,50,30", "Cold Draught,35,45,25",
     attack=0.3, release=6.0, abyss=48, circle=45, crate=0.08, cutoff=10000.0, sub=35, dread=30, orbit=40)
prog("Breathing Walls", "Gasping,70,45,20", "Whisper,55,45,20", "Moan,55,45,20", "Tunnel,55,45,25",
     attack=0.4, release=5.0, abyss=45, dread=50, room=32, cutoff=6000.0, sub=45)
prog("Wind in Chains", "Cold Draught,70,55,20", "Chains,55,55,25", "Howl,55,55,20,7", "Cavern Hiss,45,55,20",
     attack=0.8, release=7.0, abyss=55, cutoff=11000.0, sub=30, orbit=45)
prog("Dead Frequencies", "Dead Radio,70,55,35", "Broken Data,30,45,35,-12", "Counter,45,50,40", "Mains Hum,55,40,30",
     attack=0.1, release=3.0, abyss=35, rot=22, cutoff=7000.0, sub=45, dread=40, atime="1/4")
prog("Hollow Engine", "Engine,75,35,30", "Turbine,55,45,25", "Dead Pump,45,35,30", "Into Cluster,40,35,30",
     attack=1.0, release=4.0, rot=35, circle=30, cutoff=2400.0, sub=65, abyss=30, dread=45)
prog("Swarm of Bells", "Giant Bell,70,75,15,12", "Giant Bell,55,45,20,7", "Glass Strings,45,55,15,12", "Deep Sine,50,45,10",
     attack=0.02, release=10.0, abyss=65, asize=90, adark=30, cutoff=14000.0, sub=30, orbit=20, atime="1/4D")
# ---- the frightening ones -------------------------------------------------------------------------------------------------------
prog("Something Below", "Tectonic,75,30,40", "Moan,55,30,45,-12", "Out of Cluster,45,35,40", "Cavern Hiss,40,40,45",
     attack=1.5, release=10.0, dread=85, abyss=55, rot=20, cutoff=1900.0, sub=75, scaretone=30, riser="8 Beats")
prog("Panic Room", "Sub Drop,65,45,25", "Scraped Spring,60,65,35,12", "Cluster Ah,55,55,30,1", "Howl,50,65,30,6",
     attack=0.02, release=3.0, dread=92, abyss=35, rot=35, cutoff=7000.0, shatter=20, orbit=40, scarelvl=90, riser="2 Beats")
prog("Last Transmission", "Deep Sine,55,40,20", "Dead Radio,55,35,50", "Lament,60,40,45", "Ghost Pad,45,35,45,-12",
     attack=0.6, release=8.0, dread=70, abyss=68, bits=15, cutoff=3400.0, sub=55, atime="1/2")
prog("Event Horizon", "Reese,65,45,30,-12", "Gong Wash,60,55,30", "Into Cluster,55,55,25", "Wire Wind,45,55,25,12",
     attack=3.0, release=16.0, dread=100, abyss=75, rot=30, shatter=12, cutoff=4500.0, sub=75, asize=100, orbit=45, scaretone=70)


def main():
    levels_file = root / "tools/bank_levels.json"
    levels = json.loads(levels_file.read_text()) if levels_file.exists() else {}
    if "--level" in sys.argv:
        for line in "\n".join(f.read_text() for f in sorted((root / "build").glob("levels?.txt"))).splitlines():
            parts = line.split("\t")
            if len(parts) < 4 or parts[0] != "LEVEL":
                continue
            name, rms, peak = parts[1], float(parts[2]), float(parts[3])
            now = levels.get(name, panel.params[0][2])
            step = TARGET_DB - rms
            if len(parts) > 4:          # and the loudest 400 ms of a four-key chord stays between -19 and -14 dB
                loud = float(parts[4])
                step = max(-18.3 - loud, min(-14.7 - loud, step))
            if peak * 10 ** (step / 20) > PEAK_MAX:
                step = 20 * math.log10(PEAK_MAX / max(peak, 1e-6))
            levels[name] = round(max(-30.0, min(6.0, now + step)), 1)
        levels_file.write_text(json.dumps(levels, indent=1) + "\n")
    names = [n for n, _ in PROGRAMS]
    assert len(set(names)) == len(names) == 48, len(names)
    out = ["// Written by tools/bank.py: do not edit.", "#pragma once", '#include "gl_params.h"', "namespace gl {",
           "struct BankValue { int id; float value; };", "struct BankProgram { const char* name; int count; BankValue values[100]; };",
           "static const BankProgram factoryBank[] = {"]
    for name, v in PROGRAMS:
        v = dict(v)
        if name in levels:
            v["volume"] = levels[name]
        for k, x in v.items():
            lo, hi = panel.params[panel.ID[k]][3:5]
            assert lo <= x <= hi, (name, k, x)
        assert len(v) <= 100 and len(name) <= 24, name
        items = ", ".join("{k%s, %rf}" % (k, float(x)) if isinstance(x, float) and x != int(x) else "{k%s, %d}" % (k, x) for k, x in v.items())
        out.append('    {"%s", %d, {%s}},' % (name, len(v), items))
    out += ["};", "}"]
    (root / "src/gl_bank.h").write_text("\n".join(out) + "\n")
    print("bank: %d programs%s" % (len(PROGRAMS), "" if levels else " (not levelled yet)"))


if __name__ == "__main__":
    main()
