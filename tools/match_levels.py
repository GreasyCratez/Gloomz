"""Matches the forty sources in loudness: reads `probe choicesraw` and rewrites kSrcGain in src/gl_sources.h (run until it settles).
    build/probe.exe choicesraw | python tools/match_levels.py
"""
import re
import sys
from pathlib import Path

TARGET = -21.0          # the middle of one key and four keys, loudest 400 ms
p = Path(__file__).resolve().parents[1] / "src/gl_sources.h"
s = p.read_text()
m = re.search(r"static const float kSrcGain\[kSources\] = \{(.*?)\};", s, re.S)
g = [float(x.strip().rstrip("f")) for x in m.group(1).replace("\n", " ").split(",") if x.strip()]
means = {}
for line in sys.stdin:
    q = re.match(r"src\s+(\d+).*mean (-?[\d.]+)", line)
    if q:
        means[int(q.group(1))] = float(q.group(2))
assert len(means) == len(g) == 40
for i in range(40):
    g[i] = max(0.02, min(20.0, g[i] * 10 ** ((TARGET - means[i]) / 20.0)))
body = "\n".join("    " + ", ".join("%.3ff" % x for x in g[k:k + 8]) + "," for k in range(0, 40, 8))
p.write_text(s[:m.start(1)] + "\n" + body + "\n" + s[m.end(1):])
print("matched: spread was %.1f .. %.1f dB" % (min(means.values()), max(means.values())))
