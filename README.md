# Gloomz: a dark four-layer instrument

![Gloomz](docs/screenshots/gloomz.png)

Heavy soundscapes and basses for Akai MPC standalone, by GreasyCratez. Four layers of calculated sound under an eclipse you drag with a
finger, a clean sub that survives every effect, one Dread knob from uneasy to terrifying, and a SCARE key. No samples.

**Status:** version 0.1.1, tested on an MPC Key 61 (MPC OS 3.11.0.12).

## What it does
- 40 sources, all calculated: 8 sub, 8 metal, 8 breath, 8 machine, 8 choir and strings.
- A puck (the black disc) blends layers A to D. Orbit lets it drift.
- Sub: its own mono path under everything; no effect and no filter takes it away. Everything below 120 Hz is mono.
- Macros: Shatter (sample packets and wave motion), Rot (distortion, noise, chaos), Circle (phaser and flutter), Abyss (long echo into a huge dark room).
- Two filters (series or parallel), loudness and filter envelopes, Poly / Mono / Legato with glide.
- Pulse: a tempo heartbeat, gate or pump with eight patterns, following the MPC's tempo.
- SCARE: a rise, silence, then a hit, timed to the beat. It is held to at most 6 dB over what you were playing.
- DICE rolls the layers; LOCK keeps the ones you like. 48 programs, including playable basses.
- Mod wheel is Dread and aftertouch is Cutoff unless you change it (KEYS). Sustain and pitch bend work. The top key (C7) is the scare.

## Pages
| Page | What is on it |
|---|---|
| GLOOM | The eclipse, SCARE, DICE, locks, and 16 Q-Links: Dark, Layers, Body, Move. Enough to play it all. |
| LAYERS | Source, pitch, tone and age of each layer |
| SHAPE | Two filters, loudness envelope, filter envelope |
| KEYS (second press of SHAPE) | Voices, glide, what the wheel and pressure do, the sub |
| PULSE | Pattern, rate, swing, feel, and the scare's settings |
| MACRO | Each macro opened up |
| SPACE | Hall, puck, volume, width, tone, weight |

## Measured on a PC
Worst program 5-6 % of one core. See `tests/probe.cpp` for how they were taken.
**Not measured:** CPU on an MPC.

## Install
Copy the folder `GreasyCratez - VST - Gloomz` to a `VST2 Plugins` folder on a drive. Needs MPC OS 3.10.1 or later, with
Preferences > Enhancements (Beta) > Enable Enhancements and External Plugin Support. Instruments do not run on the MPC Sample.

## Build
`python tools/build_all.py`. The page plates are made first with `python tools/panel_paint.py` and
`blender -b -P tools/render_plates.py -- --all`. Demo sounds land in `build/demos/`.

## Contact

Found a bug? Open an issue here with the plugin version, your MPC model and MPC OS version.
Anything else: [support@greasy.wtf](mailto:support@greasy.wtf). New releases and announcements:
[Discord](https://greasy.wtf/discord). Made something with it? We love being tagged:
[X @GreasyCratez](https://x.com/GreasyCratez) · [Instagram @greasy.wtf](https://instagram.com/greasy.wtf) ·
[Reddit u/GreasyCratez](https://www.reddit.com/user/GreasyCratez/),
or post it in #show-and-tell on [Discord](https://greasy.wtf/discord).
All GreasyCratez plugins: [greasy.wtf/cratez](https://greasy.wtf/cratez) and [mpcplug.com](https://mpcplug.com).
The plugins are free. [Leave a tip](https://ko-fi.com/greazy).

## Changes

- 0.1.1: switching presets quickly is much lighter on the MPC. A pick no longer clears the long sound memories in one go, and only the knobs that changed are sent to the screen, once you stop on a preset. The sound, the parameters and the presets are the same.
- 0.1.0: first public release.

## Licence

MIT, Copyright (c) 2026 GreasyCratez. See [LICENSE](LICENSE).
