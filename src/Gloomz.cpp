// GreasyCratez Gloomz: the heavy, dark one. A four-layer soundscape and bass instrument. SPDX-License-Identifier: MIT
// Copyright (c) 2026 GreasyCratez
//
// Signal flow:
//   a key -> up to four voices (Poly, Mono or Legato) -> four layers A B C D (src/gl_sources.h, forty calculated sources)
//   -> layer level x the puck's blend -> drive -> two filters (series or parallel) x the loudness envelope
//   -> src/gl_fx.h: split at 120 Hz; the low band stays mono and clean, the rest goes through Shatter, Rot, Circle, Abyss
//      and the hall; then the sub (its own mono oscillator, no effects) is added
//   -> Pulse (tempo gate / pump) -> Volume -> SCARE (riser, silence, hit) -> limiter -> out, never over 0.9
//
// The parameters (list, order and ids live in tools/panel.py, which writes src/gl_params.h):
//   Volume (0, harmless); Dread, Abyss, Shatter, Rot; Layer A..D levels; Sub, Cutoff, Resonance, Drive; Circle, Pulse,
//   Attack, Release; per layer Source, Pitch, Tone, Age; filters and envelopes; keys and hands; pulse and scare; the four
//   macros in detail; hall, puck and output. Scare, Dice and the layer locks are touch keys. The corona, the lamp and the
//   pulse step are written by the plugin for the skin.
//
// Silent until a key is played. All-notes-off releases, all-sound-off cuts.
// Realtime: no allocation, locks, files or logging in process(); everything is built in the constructor.
#include "gl_params.h"
#include "gl_sources.h"
#include "gl_fx.h"
#include "gl_bank.h"
#include "gc_preset_report.h"

#include <atomic>
#include <memory>

using namespace gl;

namespace gl {

constexpr int VOICES = 4;

struct Voice {
    Layer lay[4];
    Svf f[2][2];                              // [filter][channel]
    bool gate = false, owed = false;          // owed: released while the sustain pedal was down
    int note = -1, stage = 0;                 // stage 0 idle, 1 attack, 2 decay / sustain, 3 release
    int fstage = 0;
    float vel = 1, env = 0, fenv = 0, pitch = 48, target = 48, drop = 0;
    float gain[4] = {}, gainT[4] = {}, subPh = 0, eerie = 0, cutLog = 11.0f, cut2Log = 14.0f, subGain = 0, subInc = 0, eerieInc = 0, eerieAmp = 0;
    int kind[4] = { 0, 8, 16, 32 };
    uint32_t order = 0;
    bool fresh = true;                        // first tick: set everything at once
    bool sounding() const { return stage != 0; }
};

struct Pulse {
    double beats = 0;
    float gain = 1, now = 1, open = 1, thumpPh = 0, thump = 0;
    int step = 0;
};

struct Scare {
    int state = 0;                            // 0 idle, 1 riser, 2 silence, 3 hit
    long pos = 0, riseLen = 1, gapLen = 1, hitLen = 1;
    float ref = 0.2f, riserPh = 0, tremPh = 0, hitPh = 0, m1 = 0, m2 = 0, m3 = 0, peakProg = 0.0f, pg = 1.0f;
    Svf band, thud;
    Rng rng;
};

static const char* const kPatternText[] = {
    "X.x.....X.x.....",   // Heartbeat
    "X...X...X...X...",   // Four Floor
    "X.......X.....x.",   // Half Time
    "X.....x...X.....",   // Two Step
    "X.xx.xX.xx.xX.xx",   // Triplets (use with 1/8T)
    "XxxxXxxxXxxxXxxx",   // Sixteens
    "..X...X...X...X.",   // Offbeat
    "X..x..X..x..X.x.",   // Broken
};

struct Engine {
    Voice v[VOICES];
    Fx fx;
    Pulse pulse;
    Scare scare;
    Lorenz lz, lz2;
    Rng rng;
    bool held[128] = {};
    int stack[16] = {}, stackN = 0;
    bool pedal = false;
    float bend = 0, wheel = 0, press = 0, wheelNow = 0, pressNow = 0, dread = 0.15f, volNow = 0, volT = 0;
    float limGain = 1, limHold = 0, kill = 1, killStep = 0;
    int limCount = 0, tickAt = 0, sleepFor = 0;
    bool sleeping = true, snap = true;
    float follow[4] = {}, total = 0;
    float puckX = 0.5f, puckY = 0.5f;
    uint32_t clock = 0, diceCount = 0, ticks = 0;
    float lastNote = 48;

    bool anyGate() const { for (const auto& x : v) if (x.gate) return true; return false; }
    bool anySound() const { for (const auto& x : v) if (x.sounding()) return true; return false; }

    void clear(float sr) {
        for (int i = 0; i < VOICES; i++) {
            Voice& x = v[i];
            x.gate = x.owed = false; x.note = -1; x.stage = x.fstage = 0; x.env = x.fenv = 0; x.fresh = true;
            for (int k = 0; k < 4; k++) { x.lay[k].clear(uint32_t(101 * i + 17 * k + 3), sr); x.gain[k] = x.gainT[k] = 0; x.lay[k].kind = x.kind[k]; }
            for (auto& a : x.f) for (auto& b : a) b.clear();
            x.subPh = 0; x.eerie = 0;
        }
        for (auto& h : held) h = false;
        stackN = 0; pedal = false; bend = wheel = press = wheelNow = pressNow = 0;
        fx.prepare(sr); pulse = Pulse{}; scare.state = 0; scare.pos = 0; scare.pg = 1; scare.peakProg = 0; scare.band.clear(); scare.thud.clear(); scare.rng.seed(77);
        lz.seed(rng); lz2.seed(rng);
        limGain = 1; limHold = 0; limCount = 0; kill = 1; killStep = 0; tickAt = 0; sleeping = true; sleepFor = 0; snap = true;
        for (float& x : follow) x = 0;
        total = 0; lastNote = 48; clock = 0;
    }
};
}  // namespace gl

class Gloomz : public mpc::Plugin {
    std::unique_ptr<Engine> eng;
    std::atomic<bool> hardLoad{true}, softLoad{false};
    std::atomic<uint32_t> loads{0};                        // odd while a program or a project is being written
    float sr = 44100;
    float p[kLive0] = {};
    FxSet fxs;
    double bpm = 120.0;
    int lastScare = -1, lastDice = -1;
    int liveClock = 0, quiet = 88200, nextShow = 0;
    int want[Count - kLive0] = {}, shown[Count - kLive0] = {};
    bool report[kLive0] = {};
    int reportAt = 0;

    static mpc::PluginInfo infoForHost() {
        mpc::PluginInfo i;
        i.name = "Gloomz";
        i.vendor = "GreasyCratez";
        i.isInstrument = true;
        i.uniqueId = MPC_FOURCC('G', 'l', 'm', 'z');       // == "uid" in plugin.json
        i.version = 1010;                                  // 0.1.1 = X*10000 + Y*1000 + Z*10
        i.numInputs = 0;
        i.numOutputs = 2;
        i.tailSamples = 1764000;
        return i;
    }
    static int pick(float x, int n) { return std::min(n - 1, std::max(0, int(x + 0.5f))); }
    static int whole(float x) { return int(std::floor(x + 0.5f)); }
    float pc(int k) const { return p[k] * 0.01f; }

    // ---- keys -----------------------------------------------------------------------------------------------------------
    int scareNote() const { static const int n[4] = { -1, 96, 24, 35 }; return n[pick(p[kscarekey], 4)]; }

    void trigger(Voice& x, int note, float vel, bool retrigger) {
        Engine& g = *eng;
        const bool was = x.sounding();
        x.note = note; x.target = float(note); x.gate = true; x.owed = false; x.order = ++g.clock;
        if (p[kglide] <= 0.0015f || (!was && g.clock == 1)) x.pitch = float(note);
        else if (!was) x.pitch = g.lastNote;
        g.lastNote = float(note);
        if (!retrigger && was && x.stage != 3) return;
        x.vel = vel;
        if (!was) {
            x.env = x.fenv = 0; x.fresh = true;
            for (auto& a : x.f) for (auto& b : a) b.clear();
            for (int k = 0; k < 4; k++) { x.kind[k] = pick(p[ksrc_a + 4 * k], kSources); x.lay[k].clear(uint32_t(g.clock * 31 + uint32_t(k) * 977 + uint32_t(note)), sr); x.lay[k].kind = x.kind[k]; }
            x.subPh = 0; x.eerie = 0;
        }
        x.stage = 1; x.fstage = 1; x.drop = 1.0f;
        for (int k = 0; k < 4; k++) x.lay[k].strike(0.45f + 0.55f * vel);
    }
    Voice& steal(int note) {
        Engine& g = *eng;
        for (auto& x : g.v) if (x.sounding() && x.note == note) return x;
        for (auto& x : g.v) if (!x.sounding()) return x;
        Voice* best = &g.v[0];
        for (auto& x : g.v) if ((x.gate ? 1 : 0) < (best->gate ? 1 : 0) || (x.gate == best->gate && x.order < best->order)) best = &x;
        return *best;
    }
    void noteOn(int n, float vel) {
        Engine& g = *eng;
        if (n == scareNote()) { startScare(); return; }
        const bool idle = !g.anySound() && g.scare.state == 0;
        if (idle) { g.pulse.beats = 0; g.snap = true; g.tickAt = 0; g.clock = 0; }
        g.sleeping = false; g.sleepFor = 0; g.kill = 1; g.killStep = 0;
        g.held[n] = true;
        const int mode = pick(p[kmode], 3);
        if (mode == 0) { trigger(steal(n), n, vel, true); return; }
        // mono and legato: the last key wins
        const bool overlap = g.stackN > 0 && g.v[0].gate;
        removeFromStack(n);
        if (g.stackN == 16) { for (int i = 1; i < 16; i++) g.stack[i - 1] = g.stack[i]; g.stackN--; }
        g.stack[g.stackN++] = n;
        for (int i = 1; i < VOICES; i++) release(g.v[i]);
        trigger(g.v[0], n, vel, mode == 1 || !overlap);
    }
    void removeFromStack(int n) {
        Engine& g = *eng;
        int w = 0;
        for (int i = 0; i < g.stackN; i++) if (g.stack[i] != n) g.stack[w++] = g.stack[i];
        g.stackN = w;
    }
    void release(Voice& x) {
        if (!x.gate) return;
        if (eng->pedal) { x.owed = true; return; }
        x.gate = false; if (x.sounding()) x.stage = x.fstage = 3;
    }
    void noteOff(int n) {
        Engine& g = *eng;
        g.held[n] = false;
        if (pick(p[kmode], 3) == 0) { for (auto& x : g.v) if (x.note == n) release(x); return; }
        const bool top = g.stackN > 0 && g.stack[g.stackN - 1] == n;
        removeFromStack(n);
        Voice& x = g.v[0];
        if (top && x.gate && g.stackN > 0) { const int back = g.stack[g.stackN - 1]; x.note = back; x.target = float(back); g.lastNote = float(back); }
        else if (g.stackN == 0) release(x);
    }
    void allOff(bool hard) {
        Engine& g = *eng;
        g.pedal = false; g.stackN = 0;
        for (auto& h : g.held) h = false;
        for (auto& x : g.v) { x.owed = false; x.gate = false; if (x.sounding()) x.stage = x.fstage = 3; }
        if (hard) { g.killStep = 1.0f / (0.01f * sr); g.scare.state = 0; g.scare.pg = 1; }
    }
    void midi(const mpc::MidiEvent& e) {
        Engine& g = *eng;
        if (e.isNoteOn()) { noteOn(e.note() & 127, float(e.velocity()) / 127.0f); return; }
        if (e.isNoteOff()) { noteOff(e.note() & 127); return; }
        if (e.isPitchBend()) { g.bend = float(e.pitchBend()) / 8192.0f; return; }
        if (e.isAftertouch()) { g.press = float(e.data[1] & 127) / 127.0f; return; }
        if (e.status() == 0xA0) { g.press = float(e.data[2] & 127) / 127.0f; return; }
        if (!e.isController()) return;
        const int cc = e.controller(), v = e.controllerValue();
        if (cc == 1) g.wheel = float(v) / 127.0f;
        else if (cc == 64) { g.pedal = v >= 64; if (!g.pedal) for (auto& x : g.v) if (x.owed) { x.owed = false; release(x); } }
        else if (cc == 121) { g.bend = g.wheel = g.press = 0; g.pedal = false; for (auto& x : g.v) if (x.owed) { x.owed = false; release(x); } }
        else if (cc == 123) allOff(false);
        else if (cc == 120) allOff(true);
    }

    // ---- scare and dice ----------------------------------------------------------------------------------------------------
    void startScare() {
        Engine& g = *eng;
        Scare& s = g.scare;
        if (s.state != 0) return;
        g.sleeping = false; g.sleepFor = 0; g.kill = 1; g.killStep = 0;
        static const float beatsFor[4] = { 2, 4, 8, 16 };
        const double beatSamples = sr * 60.0 / bpm;
        double rise = beatsFor[pick(p[kriser], 4)];
        const double gap = 0.5;
        if (playing) {                                             // the hit lands on a beat of the song
            const double now = g.pulse.beats;
            double hitAt = std::ceil(now + rise + gap - 0.02);
            rise = hitAt - now - gap;
        }
        s.riseLen = std::max(1L, long(rise * beatSamples)); s.gapLen = long(gap * beatSamples); s.hitLen = long(std::max(2.5, 3.0 * 60.0 / bpm) * sr);
        s.pos = 0; s.state = 1; s.riserPh = s.tremPh = s.hitPh = s.m1 = s.m2 = s.m3 = 0;
        s.ref = std::max(0.12f, std::min(0.6f, s.peakProg)); s.band.clear(); s.thud.clear();
    }
    void rollDice() {
        Engine& g = *eng;
        Rng r; r.seed(0x51u + (++g.diceCount) * 7919u + uint32_t(p[kpuckx] * 97.0f));
        static const int low[] = { DEEP_SINE, REESE, SUB_DROP, TECTONIC, GROWL_SUB, IRON_SQUARE, HEART_FLOOR, UNDERTOW, CLUSTER_OO, LOW_MONKS, BRIDGE_CABLE, MAINS_HUM };
        static const int semis[] = { -12, 0, 0, 0, 7, 12, 12, -5 };
        for (int k = 0; k < 4; k++) {
            if (p[klock_a + k] > 0.5f) continue;
            const int src = k == 0 ? low[r.next() % 12] : 8 + int(r.next() % 32);
            put(ksrc_a + 4 * k, float(src));
            put(kpit_a + 4 * k, float(k == 0 ? 0 : semis[r.next() % 8]));
            put(ktone_a + 4 * k, std::floor(20.0f + 60.0f * r.uni()));
            put(kage_a + 4 * k, std::floor(45.0f * r.uni() * r.uni()));
        }
    }
    void put(int id, float v) { set(id, v); p[id] = v; report[id] = true; }

    // ---- once a tick ------------------------------------------------------------------------------------------------------
    float handsFor(int which) const {
        const Engine& g = *eng;
        float a = 0;
        if (pick(p[kwheel], 6) == which) a = g.wheelNow;
        if (pick(p[kpress], 6) == which) a = std::max(a, g.pressNow);
        return a;
    }
    static float lift(float v, float a) { return v + a * (1.0f - v); }

    void tick(bool first) {
        Engine& g = *eng;
        const float dt = float(TICK) / sr;
        const float k = first ? 1.0f : 1.0f - std::exp(-dt / 0.04f);
        g.wheelNow += k * (g.wheel - g.wheelNow);
        g.pressNow += k * (g.press - g.pressNow);
        const float dreadT = lift(pc(kdread), handsFor(0));
        g.dread += (first ? 1.0f : 1.0f - std::exp(-dt / 0.15f)) * (dreadT - g.dread);
        g.ticks++;
        const float d = g.dread;
        g.lz.run(dt * (0.12f + 0.3f * d)); g.lz2.run(dt * 0.07f);
        const float orbit = pc(korbit);
        const float px = clampf(pc(kpuckx) + orbit * 0.4f * g.lz.nx(), 0.0f, 1.0f), py = clampf(pc(kpucky) + orbit * 0.4f * g.lz2.ny(), 0.0f, 1.0f);
        g.puckX += k * (px - g.puckX); g.puckY += k * (py - g.puckY);
        const float wx[4] = { 1.0f - g.puckX, g.puckX, 1.0f - g.puckX, g.puckX };
        const float wy[4] = { g.puckY, g.puckY, 1.0f - g.puckY, 1.0f - g.puckY };
        const float spread[4] = { 0.0f, d * d * 1.0f, -d * d * 0.9f, d * d * 1.6f };

        // ---- the pulse ------------------------------------------------------------------------------------------------
        Pulse& pu = g.pulse;
        const float depth = pc(kpulse);
        {
            static const float spb[5] = { 1, 2, 3, 4, 8 };
            const float perBeat = spb[pick(p[krate], 5)];
            const double pos = pu.beats * perBeat;
            const float swing = pc(kswing) * 0.33f;
            const char* pat = kPatternText[pick(p[kpattern], kPatterns)];
            const long cur = long(std::floor(pos));
            float since = 100.0f, accent = 0;
            for (long i = cur; i > cur - 17 && i >= 0; i--) {
                const char c = pat[i & 15];
                const float start = float(i & 1 ? swing : 0.0f);
                if (c != '.' && pos >= double(i) + start) { since = float(pos - double(i) - start); accent = c == 'X' ? 1.0f : 0.6f; break; }
            }
            pu.step = int(cur & 15);
            const float edge = pc(kedge), sinceBeats = since / perBeat;
            float gn = 1, open = 1;
            const int shape = pick(p[kpshape], 3);
            if (shape == 0) {                                      // pump: duck on the hit and swell back
                const float rel = 0.12f + 0.7f * edge, u = std::min(1.0f, sinceBeats / rel);
                open = 1.0f - accent * (1.0f - u) * (1.0f - u);
                gn = 1.0f - depth * (1.0f - open);
            } else if (shape == 1) {                               // gate
                const float hold = 0.18f + 0.7f * edge;
                open = since < hold ? accent : accent * std::exp(-(since - hold) * 8.0f);
                gn = 1.0f - depth * (1.0f - open);
            } else {                                               // thud: a heartbeat you can hear
                open = accent * std::exp(-sinceBeats / (0.08f + 0.35f * edge));
                gn = 1.0f - depth * (1.0f - std::min(1.15f, open * 1.2f));
                if (accent > 0 && sinceBeats < 0.03f) pu.thump = std::max(pu.thump, accent * depth);
            }
            const int target = pick(p[kptarget], 3);
            pu.open = target == 0 ? 1.0f : open;
            pu.gain = target == 1 ? 1.0f : gn;
        }

        // ---- the voices ---------------------------------------------------------------------------------------------------
        const float cutHand = handsFor(1);
        const float glideK = p[kglide] <= 0.0015f ? 1.0f : 1.0f - std::exp(-dt * 4.0f / p[kglide]);
        const float bendSemi = g.bend * float(whole(p[kbend]));
        const float cutBase = std::log2(clampf(p[kcutoff], 40.0f, 18000.0f)), cut2Base = std::log2(clampf(p[kcut2], 40.0f, 18000.0f));
        const float envAmt = p[kenvamt] * 0.01f;
        const float q = 0.707f + pc(kreso) * pc(kreso) * 11.0f, q2 = 0.707f + pc(kres2) * pc(kres2) * 11.0f;
        for (auto& x : g.v) {
            if (!x.sounding()) continue;
            const bool fr = x.fresh; x.fresh = false;
            x.pitch += (fr ? (p[kglide] <= 0.0015f ? 1.0f : glideK) : glideK) * (x.target - x.pitch);
            const float base = x.pitch + bendSemi;
            for (int l = 0; l < 4; l++) {
                const int want_ = pick(p[ksrc_a + 4 * l], kSources);
                const float lv = pc(klvl_a + l);
                float gain = lv * lv * std::sqrt(clampf(4.0f * wx[l] * wy[l], 0.0f, 4.0f));
                if (x.kind[l] != want_) { if (x.gain[l] < 0.003f || fr) { x.kind[l] = want_; x.lay[l].kind = -1; } else gain = 0; }
                SrcIn in;
                const float wild = pc(kchaos) * pc(kchaos) * (0.6f * g.lz.ny() + 0.3f * g.lz2.nz());            // semitones
                const float semis = base + float(whole(p[kpit_a + 4 * l])) + spread[l] * (0.6f + 0.4f * g.lz.nx()) + (l & 1 ? wild : -wild);
                in.hz = clampf(440.0f * std::exp2((semis - 69.0f) / 12.0f), 14.0f, sr * 0.2f);
                in.tone = pc(ktone_a + 4 * l); in.age = pc(kage_a + 4 * l); in.dread = d; in.vel = x.vel;
                const bool wasKind = x.lay[l].kind == -1;
                // each layer is re-tuned every fourth tick (2.9 ms), the four taking turns: most of the CPU of a metal source is here
                if (fr || wasKind || ((g.ticks + uint32_t(l)) & 3u) == 0) x.lay[l].set(x.kind[l], in, fr || wasKind ? dt : 4.0f * dt);
                if (wasKind) x.lay[l].strike(0.7f);
                x.gainT[l] = fr ? gain : x.gain[l] + 0.2f * (gain - x.gain[l]);     // a few milliseconds, never a step
                if (fr) x.gain[l] = gain;
            }
            // filters
            const float key = 0.3f * (x.pitch - 48.0f) / 12.0f;
            const float hand = cutHand * 4.0f - (1.0f - pu.open) * depth * 3.0f;
            const float c1 = clampf(cutBase + envAmt * 5.0f * x.fenv + key + hand, 5.0f, 14.2f), c2 = clampf(cut2Base + envAmt * 2.0f * x.fenv + key + hand * 0.5f, 5.0f, 14.2f);
            const float ks = fr ? 1.0f : 0.5f;
            x.cutLog += ks * (c1 - x.cutLog); x.cut2Log += ks * (c2 - x.cut2Log);
            x.f[0][0].set(std::exp2(x.cutLog), q, sr); x.f[0][1].copy(x.f[0][0]);
            x.f[1][0].set(std::exp2(x.cut2Log), q2, sr); x.f[1][1].copy(x.f[1][0]);
            // the sub: an octave or two under the key, never below 27 Hz
            float subSemi = x.pitch + bendSemi - 12.0f * float(whole(p[ksuboct])) - d * 0.35f * (0.5f + 0.5f * g.lz2.nx());
            while (subSemi < 21.0f) subSemi += 12.0f;
            const float dropK = pc(ksubdrop);
            x.drop *= std::exp(-dt / 0.07f);
            const float subHz = 440.0f * std::exp2((subSemi - 69.0f + 24.0f * dropK * x.drop) / 12.0f);
            x.subInc = clampf(subHz, 20.0f, sr * 0.2f) / sr;
            x.subGain = pc(ksub) * (1.0f + 0.35f * d) * 0.36f;
            x.eerieInc = clampf(440.0f * std::exp2((base - 69.0f) / 12.0f) * 8.0f * (1.0f + 0.06f * g.lz.ny()), 200.0f, sr * 0.3f) / sr;
            x.eerieAmp = d * d * d * 0.03f;
        }
        // ---- master ------------------------------------------------------------------------------------------------------
        FxSet& f = fxs;
        f.shatter = lift(pc(kshatter), handsFor(4)); f.grain = p[kshgrain] * 0.001f; f.crush = pc(kshcrush); f.wave = pc(kshwave); f.waveHz = p[kshspeed];
        f.rot = lift(pc(krot), handsFor(3)); f.noise = pc(krotnoise); f.chaos = pc(kchaos); f.bits = pc(kbits); f.rotMode = pick(p[krotmode], 3);
        f.circle = lift(pc(kcircle), handsFor(5)); f.cRate = p[kcrate]; f.cDepth = pc(kcdepth); f.flutter = pc(kflutter); f.cFeed = pc(kcfeed);
        static const float beatsFor[8] = { 0.25f, 0.5f, 0.75f, 1, 1.5f, 2, 3, 4 };
        f.abyss = lift(pc(kabyss), handsFor(2)); f.echoSec = beatsFor[pick(p[katime], 8)] * float(60.0 / bpm);
        f.repeats = pc(kafeed); f.aSize = pc(kasize); f.aDark = pc(kadark);
        f.hall = pc(kroom); f.hSize = pc(ksize); f.damp = pc(kdamp); f.pre = p[kpre] * 0.001f;
        f.width = pc(kwidth); f.tone = pc(ktonebal); f.weight = pc(kweight); f.dread = d;
        g.fx.set(f, dt);
        g.volT = p[kvolume] <= -39.9f ? 0.0f : std::pow(10.0f, p[kvolume] * 0.05f) * 2.4f;
        if (first) g.volNow = g.volT;
    }

    // ---- samples ---------------------------------------------------------------------------------------------------------
    void render(float* outL, float* outR, int n) {
        Engine& g = *eng;
        if (g.tickAt == 0) { tick(g.snap); g.snap = false; }
        const float dtS = float(n) / sr;
        float busL[TICK] = {}, busR[TICK] = {}, sub[TICK] = {};
        // envelope rates
        const float aA = 1.0f - std::exp(-1.0f / (std::max(0.002f, p[kattack]) * sr * 0.45f));
        const float aD = 1.0f - std::exp(-1.0f / (std::max(0.005f, p[kdecay]) * sr * 0.35f));
        const float aR = 1.0f - std::exp(-1.0f / (std::max(0.01f, p[krelease]) * sr * 0.22f));
        const float fA = 1.0f - std::exp(-float(n) / (std::max(0.002f, p[kfatt]) * sr * 0.45f));
        const float fD = 1.0f - std::exp(-float(n) / (std::max(0.005f, p[kfdec]) * sr * 0.35f));
        const float fR = 1.0f - std::exp(-float(n) / (std::max(0.01f, p[kfrel]) * sr * 0.22f));
        const float sus = pc(ksustain), fsus = pc(kfsus);
        const float drive = pc(kdrive), dg = 1.0f + drive * drive * 7.0f, dc = std::pow(dg, -0.62f);
        const int ftype = pick(p[kftype], 3), ftype2 = pick(p[kftype2], 3);
        const bool par = p[kroute] > 0.5f;
        const bool open2 = !par && ftype2 == 0 && p[kres2] < 1.0f && p[kcut2] >= 15000.0f && std::fabs(p[kenvamt]) < 1.0f;   // filter two wide open: skip it
        const float rcomp = 1.0f / (1.0f + pc(kreso) * 0.9f), rcomp2 = 1.0f / (1.0f + pc(kres2) * 0.9f);
        const int shape = pick(p[ksubshape], 3);
        const float velo = pc(kvelo);
        float layerE[4] = { 0, 0, 0, 0 };
        for (auto& x : g.v) {
            if (!x.sounding()) continue;
            if (x.fstage == 1) { x.fenv += fA * (1.25f - x.fenv); if (x.fenv >= 1.0f) { x.fenv = 1.0f; x.fstage = 2; } }
            else if (x.fstage == 2) x.fenv += fD * (fsus - x.fenv);
            else x.fenv += fR * (0.0f - x.fenv);
            float mid[TICK] = {}, side[TICK] = {};
            for (int l = 0; l < 4; l++) {
                if (x.gain[l] < 1e-4f && x.gainT[l] < 1e-4f) continue;
                float m[TICK] = {}, s[TICK] = {};
                x.lay[l].render(m, s, n);
                const float step = (x.gainT[l] - x.gain[l]) / float(n);
                float e = 0;
                for (int i = 0; i < n; i++) { x.gain[l] += step; mid[i] += m[i] * x.gain[l]; side[i] += s[i] * x.gain[l]; e += std::fabs(m[i]) * x.gain[l]; }
                layerE[l] += e / float(n) * x.env;
            }
            const float vg = 1.0f - velo * (1.0f - x.vel) * 0.85f;
            for (int i = 0; i < n; i++) {
                if (x.stage == 1) { x.env += aA * (1.25f - x.env); if (x.env >= 1.0f) { x.env = 1.0f; x.stage = 2; } }
                else if (x.stage == 2) x.env += aD * (sus - x.env);
                else if (x.stage == 3) { x.env += aR * (-0.001f - x.env); if (x.env <= 0.0f) { x.env = 0; x.stage = 0; x.note = -1; } }
                float ee = 0;
                if (x.eerieAmp > 1e-5f) { x.eerie += x.eerieInc; if (x.eerie >= 1) x.eerie -= 1; ee = sine()(x.eerie) * x.eerieAmp; }
                float l = mid[i] + side[i] + ee, r = mid[i] - side[i] - ee * 0.5f;
                l = soft(l * dg) * dc; r = soft(r * dg) * dc;
                float a = x.f[0][0].pick(l, ftype) * rcomp, b = x.f[0][1].pick(r, ftype) * rcomp;
                if (par) { a = 0.6f * (a + x.f[1][0].pick(l, ftype2) * rcomp2); b = 0.6f * (b + x.f[1][1].pick(r, ftype2) * rcomp2); }
                else if (!open2) { a = x.f[1][0].pick(a, ftype2) * rcomp2; b = x.f[1][1].pick(b, ftype2) * rcomp2; }
                const float amp = x.env * vg;
                busL[i] += a * amp; busR[i] += b * amp;
                // the sub
                x.subPh += x.subInc; if (x.subPh >= 1) x.subPh -= 1;
                float w = sine()(x.subPh);
                if (shape == 1) w = 0.9f * w + 0.16f * sine()(x.subPh * 2.0f) + 0.09f * sine()(x.subPh * 3.0f);
                else if (shape == 2) w = 0.8f * w + 0.24f * sine()(x.subPh * 3.0f) + 0.13f * sine()(x.subPh * 5.0f) + 0.07f * sine()(x.subPh * 7.0f);
                sub[i] += w * x.subGain * amp;
            }
            for (auto& a : x.f) for (auto& b : a) b.flush();
        }
        // follow each layer for the corona
        for (int l = 0; l < 4; l++) g.follow[l] += (1.0f - std::exp(-dtS / 0.12f)) * (layerE[l] - g.follow[l]);

        Pulse& pu = g.pulse;
        Scare& s = g.scare;
        const float pk = 1.0f - std::exp(-1.0f / (0.002f * sr + p[kedge] * 0.00006f * sr));
        const float peakRel = std::exp(-1.0f / (4.0f * sr));
        const float volK = 0.0015f;
        const float thInc = 52.0f / sr, thDec = std::exp(-1.0f / (0.07f * sr));
        const float limRel = 1.0f / (0.25f * sr);
        float total = 0;
        for (int i = 0; i < n; i++) {
            float L = busL[i] * 0.9f, R = busR[i] * 0.9f;
            g.fx.run(L, R, sub[i]);
            pu.now += pk * (pu.gain - pu.now);
            L *= pu.now; R *= pu.now;
            if (pu.thump > 1e-4f) { pu.thumpPh += thInc; if (pu.thumpPh >= 1) pu.thumpPh -= 1; const float t = sine()(pu.thumpPh) * pu.thump * 0.22f; L += t; R += t; pu.thump *= thDec; }
            g.volNow += volK * (g.volT - g.volNow);
            L *= g.volNow; R *= g.volNow;
            if (!std::isfinite(L) || !std::isfinite(R)) { g.fx.clear(); for (auto& x : g.v) for (auto& a : x.f) for (auto& b : a) b.clear(); L = R = 0; }
            const float peak = std::max(std::fabs(L), std::fabs(R));
            if (s.state == 0) s.peakProg = std::max(peak, s.peakProg * peakRel);
            float sc = 0;
            if (s.state != 0) sc = scareSample(s);
            else s.pg += 0.0004f * (1.0f - s.pg);
            L = L * s.pg + sc; R = R * s.pg + sc;
            if (s.state != 0 || s.pg < 0.99f) {                  // never more than twice the programme's own peak
                const float lim = 1.95f * s.ref, a = std::max(std::fabs(L), std::fabs(R));
                if (a > lim) { L *= lim / a; R *= lim / a; }
            }
            // limiter: instant down, slow up, never over 0.89
            const float pkOut = std::max(std::fabs(L), std::fabs(R));
            const float want_ = pkOut > 0.84f ? 0.84f / pkOut : 1.0f;
            if (want_ < g.limGain) { g.limGain = want_; g.limCount = int(0.04f * sr); }
            else if (g.limCount > 0) g.limCount--;
            else g.limGain = std::min(1.0f, g.limGain + limRel);
            L *= g.limGain; R *= g.limGain;
            if (g.killStep > 0) { g.kill = std::max(0.0f, g.kill - g.killStep); L *= g.kill; R *= g.kill; }
            L = clampf(L, -0.89f, 0.89f); R = clampf(R, -0.89f, 0.89f);
            outL[i] = L; outR[i] = R;
            total = std::max(total, std::max(std::fabs(L), std::fabs(R)));
        }
        g.total += 0.2f * (total - g.total);
        g.tickAt = (g.tickAt + n) % TICK;
        if (g.killStep > 0 && g.kill <= 0) {                    // all sound off: wipe everything
            const float wheel = g.wheel, bend = g.bend;
            const double beats = g.pulse.beats;
            g.clear(sr); g.wheel = wheel; g.bend = bend; g.pulse.beats = beats;
            return;
        }
        if (!g.anySound() && g.scare.state == 0 && total < 3e-5f) { g.sleepFor += n; if (g.sleepFor > int(3 * sr)) { g.sleeping = true; g.total = 0; } }
        else g.sleepFor = 0;
    }

    float scareSample(Scare& s) {
        const SineTable& S = sine();
        float out = 0;
        const float lvl = 0.35f + 0.65f * pc(kscarelvl), tone = pc(kscaretone);
        if (s.state == 1) {                                       // the riser: noise and a tone climbing, a tremolo speeding up
            const float t = float(s.pos) / float(s.riseLen);
            if ((s.pos & 31) == 0) s.band.set(150.0f * std::exp2(t * (4.0f + 2.0f * tone)), 3.0f, sr);
            s.riserPh += (48.0f + 380.0f * t * t) / sr; if (s.riserPh >= 1) s.riserPh -= 1;
            s.tremPh += (3.0f + 20.0f * t * t) / sr; if (s.tremPh >= 1) s.tremPh -= 1;
            const float w = s.band.band(s.rng.bi()) * 1.4f + 0.45f * S(s.riserPh) + 0.25f * S(s.riserPh * 2.01f);
            const float trem = 1.0f - 0.45f * t * (0.5f + 0.5f * S(s.tremPh));
            out = soft(w) * trem * s.ref * 0.85f * lvl * (0.1f + 0.9f * t * t) * std::min(1.0f, float(s.pos) / (0.02f * sr));
            s.pg += 0.001f * ((1.0f - 0.6f * t) - s.pg);
            if (++s.pos >= s.riseLen) { s.state = 2; s.pos = 0; }
        } else if (s.state == 2) {                                // silence
            s.pg += 0.01f * (0.0f - s.pg);
            if (++s.pos >= s.gapLen) { s.state = 3; s.pos = 0; s.thud.set(320.0f + 900.0f * tone, 0.8f, sr); s.hitPh = s.m1 = s.m2 = s.m3 = 0; }
        } else {                                                  // the hit
            const float t = float(s.pos) / sr;
            const float env = std::exp(-t / 0.55f), attack = std::min(1.0f, float(s.pos) / (0.002f * sr));
            const float hz = 34.0f + 90.0f * std::exp(-t / 0.09f);
            s.hitPh += hz / sr; if (s.hitPh >= 1) s.hitPh -= 1;
            s.m1 += 147.0f / sr; if (s.m1 >= 1) s.m1 -= 1;
            s.m2 += 213.7f / sr; if (s.m2 >= 1) s.m2 -= 1;
            s.m3 += 389.3f / sr; if (s.m3 >= 1) s.m3 -= 1;
            const float noise = s.thud.low(s.rng.bi()) * std::exp(-t / 0.12f);
            const float metal = (S(s.m1) + 0.7f * S(s.m2) + 0.45f * S(s.m3)) * std::exp(-t / 0.9f) * (0.1f + 0.25f * tone);
            const float w = S(s.hitPh) * env * 1.15f + noise * 1.2f + metal;
            out = soft(w) * attack * std::min(0.85f, s.ref * 1.8f * lvl);
            const float back = clampf((t - 0.3f) / 2.0f, 0.0f, 1.0f);
            s.pg += 0.01f * (back - s.pg);
            if (++s.pos >= s.hitLen) { s.state = 0; s.pos = 0; }
        }
        return out;
    }

    // ---- the screen ------------------------------------------------------------------------------------------------------
    void show(int frames) {
        // knobs the dice moved
        int sentK = 0;
        for (int i = 0; i < kLive0 && sentK < 8; i++) {
            const int j = (reportAt + i) % kLive0;
            if (!report[j]) continue;
            report[j] = false; notifyHostParameterChanged(j);
            if (++sentK == 8) reportAt = (j + 1) % kLive0;
        }
        if ((liveClock -= frames) > 0) { if (quiet > 0) quiet -= frames; return; }
        liveClock = std::max(1, int(sr / 30));
        if (quiet > 0) { quiet -= frames; return; }
        Engine& g = *eng;
        const float d = g.dread;
        const int dreadStep = std::min(kCoronaDreads - 1, int(d * float(kCoronaDreads - 1) + 0.5f));
        static const int layerOf[4] = { 1, 0, 2, 3 };              // NE = B, NW = A, SW = C, SE = D
        for (int q = 0; q < 4; q++) {
            float lv = 0;
            if (!g.sleeping) {
                const float flick = 0.16f * (q & 1 ? g.lz.nx() : g.lz2.ny()) + 0.09f * (q & 2 ? g.lz.ny() : g.lz2.nz());
                lv = clampf(std::sqrt(g.follow[layerOf[q]] * 7.0f) * (0.55f + 0.45f * std::min(1.0f, g.total * 3.0f)) + flick * std::min(1.0f, g.total * 4.0f), 0.0f, 1.0f);
            }
            want[q] = dreadStep * kCoronaLevels + std::min(kCoronaLevels - 1, int(lv * float(kCoronaLevels - 1) + 0.5f));
        }
        want[klamp - kLive0] = g.sleeping ? 0 : std::min(7, int(std::sqrt(std::max(0.0f, g.total)) * 8.0f));
        want[kstep - kLive0] = (!g.sleeping && p[kpulse] > 0.5f) ? g.pulse.step + 1 : 0;
        int sent = 0;
        for (int i = 0; i < Count - kLive0 && sent < 6; i++) {
            const int j = (nextShow + i) % (Count - kLive0);
            if (want[j] == shown[j]) continue;
            shown[j] = want[j];
            set(kLive0 + j, float(want[j]));
            notifyHostParameterChanged(kLive0 + j);
            if (++sent == 6) nextShow = (j + 1) % (Count - kLive0);
        }
    }

    bool playing = false;

  public:
    Gloomz() : mpc::Plugin(infoForHost()), eng(std::make_unique<Engine>()) {
        std::vector<float> seed(Count);
        for (int j = 0; j < Count; j++) {
            auto d = descriptor(j);
            if (j >= kSound) d.automatable = false;
            addParam(d);
            seed[size_t(j)] = d.def;
        }
        for (const auto& program : factoryBank) {
            std::vector<float> v = seed;
            for (int j = 0; j < program.count; j++) v[size_t(program.values[j].id)] = program.values[j].value;
            addProgram(program.name, v);
        }
        sine();
        eng->rng.seed(41);
        eng->clear(sr);
    }

    bool formatValue(int index, float value, std::string& out) override {
        char b[48];
        const int n = whole(value);
        if (index >= kLive0) { out.clear(); return true; }
        switch (index) {
            case kdread: std::snprintf(b, sizeof b, "%s %d", n < 34 ? "Uneasy" : n < 67 ? "Creepy" : "Terror", n); out = b; return true;
            case kpit_a: case kpit_b: case kpit_c: case kpit_d: std::snprintf(b, sizeof b, n ? "%+d st" : "0 st", n); out = b; return true;
            case ksuboct: std::snprintf(b, sizeof b, n ? "-%d oct" : "At key", n); out = b; return true;
            case kbend: if (n == 0) { out = "Off"; return true; } break;
            case kpuckx: if (n == 50) out = "Centre"; else { std::snprintf(b, sizeof b, "%s %d", n < 50 ? "Left" : "Right", std::abs(n - 50) * 2); out = b; } return true;
            case kpucky: if (n == 50) out = "Centre"; else { std::snprintf(b, sizeof b, "%s %d", n < 50 ? "Down" : "Up", std::abs(n - 50) * 2); out = b; } return true;
            case ktonebal: case kweight: {
                if (n == 0) out = "Even";
                else { std::snprintf(b, sizeof b, "%s %d", index == ktonebal ? (n < 0 ? "Dark" : "Bright") : (n < 0 ? "Light" : "Heavy"), std::abs(n)); out = b; }
                return true;
            }
            case kenvamt: std::snprintf(b, sizeof b, n ? "%+d" : "0", n); out = b; return true;
            case kattack: case kdecay: case krelease: case kfatt: case kfdec: case kfrel: case kglide:
                if (value < 0.9995f) { std::snprintf(b, sizeof b, "%d ms", int(value * 1000 + 0.5f)); out = b; return true; }
                std::snprintf(b, sizeof b, "%.1f s", value); out = b; return true;
            case kcutoff: case kcut2:
                if (value >= 1000) { std::snprintf(b, sizeof b, "%.1f kHz", value / 1000.0f); out = b; return true; } break;
            default: break;
        }
        const char* u = kUnit[index];
        if (!*u) return false;
        out = param(index).display(value) + " " + u;                             // the MPC shows only this text, so the unit goes in it
        return true;
    }

    // The MPC may call these while process() runs: they only leave a note.
    void prepare(double, int) override { hardLoad.store(true, std::memory_order_release); }
    void reset() override { (loads.load(std::memory_order_acquire) & 1u ? softLoad : hardLoad).store(true, std::memory_order_release); }

    void process(mpc::ProcessContext& ctx) override {
        if (ctx.numOutputs < 1) return;
        mpc::ScopedDenormalsOff noDenormals;
        const float rate = ctx.sampleRate >= 16000 && ctx.sampleRate <= 100000 ? float(ctx.sampleRate) : 44100.0f;
        const bool writing = (loads.load(std::memory_order_acquire) & 1u) != 0;
        if (!writing) for (int j = 0; j < kLive0; j++) { const float x = get(j); p[j] = std::isfinite(x) ? x : param(j).def; }
        Engine& g = *eng;
        g.fx.tend(ctx.numFrames);
        const bool h = hardLoad.exchange(false, std::memory_order_acq_rel) || sr != rate;
        const bool s = softLoad.exchange(false, std::memory_order_acq_rel);
        if (h) { sr = rate; g.clear(sr); }
        if (h || s) {                                                          // the screen starts from what was loaded
            quiet = int(2 * sr); for (int& x : shown) x = -1;
            lastScare = pick(p[kscare], 2); lastDice = pick(p[kdice], 2);
            for (bool& r : report) r = false;
        }
        const auto& t = ctx.transport;
        bpm = t.tempoValid && t.bpm >= 20 && t.bpm <= 400 ? t.bpm : 120.0;
        playing = t.playing && t.ppqValid && std::isfinite(t.ppqPos) && t.ppqPos >= 0;
        if (playing) g.pulse.beats = t.ppqPos;
        if (pick(p[kscare], 2) != lastScare) { lastScare = pick(p[kscare], 2); startScare(); }
        if (pick(p[kdice], 2) != lastDice) { lastDice = pick(p[kdice], 2); rollDice(); }

        int event = 0, done = 0;
        while (done < ctx.numFrames) {
            while (event < ctx.numMidiEvents && ctx.midi[event].sampleOffset <= done) midi(ctx.midi[event++]);
            int n = std::min(TICK - g.tickAt, ctx.numFrames - done);
            if (event < ctx.numMidiEvents) n = std::min(n, std::max(1, ctx.midi[event].sampleOffset - done));
            float l[TICK], r[TICK];
            if (g.sleeping) { std::memset(l, 0, sizeof(float) * size_t(n)); std::memset(r, 0, sizeof(float) * size_t(n)); }
            else render(l, r, n);
            for (int i = 0; i < n; i++) { ctx.outputs[0][done + i] = l[i]; if (ctx.numOutputs > 1) ctx.outputs[1][done + i] = r[i]; }
            g.pulse.beats += double(n) * bpm / (60.0 * sr);
            done += n;
        }
        while (event < ctx.numMidiEvents) midi(ctx.midi[event++]);
        show(ctx.numFrames);
    }

    // host threads: called by the entry point below
    void loading() { loads.fetch_add(1, std::memory_order_acq_rel); }
    void projectLoaded() { hardLoad.store(true, std::memory_order_release); }

    Engine& engine() { return *eng; }                                            // for the probe
};

// The entry point: GC_PLUGIN_ENTRY's (gc_preset_report.h), with one small addition in front of it: it notes a load.
namespace {
Gloomz* self(AEffect* e) { return e != nullptr && e->object != nullptr ? static_cast<Gloomz*>(static_cast<mpc::Plugin*>(e->object)) : nullptr; }
VstIntPtr gloomzDispatcher(AEffect* e, VstInt32 opcode, VstInt32 index, VstIntPtr value, void* ptr, float opt) {
    Gloomz* p = self(e);
    const bool load = p != nullptr && (opcode == effSetProgram || opcode == effSetChunk);
    if (load) p->loading();
    const VstIntPtr r = gc::PresetReporting<Gloomz>::dispatcher(e, opcode, index, value, ptr, opt);
    if (load) { if (opcode == effSetChunk) p->projectLoaded(); p->loading(); }
    return r;
}
}  // namespace
namespace gc {
template <> AEffect* PresetReporting<Gloomz>::create(audioMasterCallback host) {
    if (host != nullptr && host(nullptr, audioMasterVersion, 0, 0, nullptr, 0.0f) == 0) return nullptr;
    AEffect* e = mpc::detail::createEffect(new PresetReporting(), host);
    if (e != nullptr) e->dispatcher = &gloomzDispatcher;
    return e;
}
}  // namespace gc
GC_PLUGIN_ENTRY(Gloomz)
