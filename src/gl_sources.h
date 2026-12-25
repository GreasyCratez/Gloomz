// The forty sources of Gloomz. Every one is worked out as it plays; there are no samples.
//
// One Layer is one source in one voice. set() runs every 32 samples (chaos, pitch, filters, strikes); render() fills a
// mono "mid" and a small "side" buffer. Only mid carries the low end: the side is thrown away below 120 Hz by the
// master's mono low band, so nothing cancels in the bass.
//
// Groups of eight: SUB, METAL (banks of resonant modes), BREATH (noise through moving filters), MACHINE, CHOIR.
//
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 GreasyCratez
#pragma once
#include "gl_dsp.h"
#include "gl_params.h"

namespace gl {

enum Src {
    DEEP_SINE, REESE, SUB_DROP, TECTONIC, GROWL_SUB, IRON_SQUARE, HEART_FLOOR, UNDERTOW,
    BOWED_PLATE, SCRAPED_SPRING, GIANT_BELL, CHAINS, STEEL_TANK, ANVIL_DRONE, BRIDGE_CABLE, GONG_WASH,
    WHISPER, HOWL, TUNNEL, WIRE_WIND, COLD_DRAUGHT, GASPING, CAVERN_HISS, MOAN,
    MAINS_HUM, RELAYS, ENGINE, DEAD_RADIO, BROKEN_DATA, TURBINE, COUNTER, DEAD_PUMP,
    CLUSTER_OO, CLUSTER_AH, LOW_MONKS, GLASS_STRINGS, INTO_CLUSTER, OUT_CLUSTER, LAMENT, GHOST_PAD
};

// loudness of each source, matched by probe "choicesraw" (tools/match_levels.py): one key and four, loudest 400 ms
static const float kSrcGain[kSources] = {
    0.747f, 1.083f, 0.782f, 0.982f, 0.769f, 0.738f, 1.256f, 0.970f,
    0.239f, 0.320f, 0.111f, 1.759f, 0.184f, 0.150f, 0.291f, 0.175f,
    6.745f, 9.749f, 8.271f, 8.551f, 1.108f, 3.033f, 5.662f, 2.580f,
    1.093f, 5.358f, 0.921f, 1.670f, 0.831f, 1.338f, 2.880f, 1.096f,
    2.710f, 5.008f, 5.728f, 1.451f, 1.838f, 1.819f, 1.445f, 1.794f,
};

struct SrcIn { float hz = 65.4f, tone = 0.5f, age = 0.2f, dread = 0.15f, vel = 1.0f; };

struct Layer {
    static constexpr int kModes = 10, kComb = 4096;
    float ph[8] = {}, inc[8] = {}, g[8] = {};
    Svf f1, f2, f3;
    Mode m[kModes];
    Lorenz lz, lz2;
    Rng rng;
    float comb[kComb] = {};
    int cw = 0, combLen = 100;
    float combFb = 0.6f;
    float lpA = 1.0f, lp = 0, lpS = 0, sideAmt = 0.2f;
    float brown = 0, timer = 0, gap = 1.0f, env = 0, envTo = 0, envUp = 0.01f, envDn = 0.001f;
    float burst = 0, burstDn = 0.99f, click = 0, excite = 0, exciteTo = 0;
    float held = 0, hold = 0, holdInc = 0.01f, crackP = 0, crack = 0, quant = 0, wowCents = 0, sm = 0, sm2 = 0;
    float srate = 44100, age_ = 0;
    int kind = 0;

    void clear(uint32_t seed, float sr) {
        srate = sr;
        for (int i = 0; i < 8; i++) { ph[i] = 0; inc[i] = 0; g[i] = 0; }
        f1.clear(); f2.clear(); f3.clear();
        for (auto& md : m) md.clear();
        std::memset(comb, 0, sizeof comb);
        cw = 0; lp = lpS = brown = env = envTo = burst = click = excite = exciteTo = held = hold = crack = sm = sm2 = 0;
        rng.seed(seed); lz.seed(rng); lz2.seed(rng);
        ph[0] = 0; ph[1] = rng.uni(); ph[2] = rng.uni(); ph[3] = rng.uni(); ph[4] = rng.uni(); ph[5] = rng.uni();
        timer = 0; gap = 0.6f + 2.0f * rng.uni();
    }

    // ---- a new note: strike what can be struck ----------------------------------------------------------------------------
    void strike(float vel) {
        timer = 0; gap = 1.2f + 3.0f * rng.uni();
        switch (kind) {
            case GIANT_BELL: case STEEL_TANK: case CHAINS: case BOWED_PLATE: case GONG_WASH: case ANVIL_DRONE: case BRIDGE_CABLE: case SCRAPED_SPRING:
                burst = 0.9f * vel; envTo = 1.0f; if (kind == GONG_WASH) env = std::max(env, 0.4f); break;
            case SUB_DROP: env = vel; hold = 1.0f; break;
            case HEART_FLOOR: env = 0; hold = 0; break;
            case GASPING: hold = 0; break;
            case DEAD_PUMP: env = vel; hold = 1.0f; break;
            case INTO_CLUSTER: case OUT_CLUSTER: hold = 0; break;
            case LAMENT: hold = 0; break;
            default: env = std::max(env, 0.3f * vel); break;
        }
    }

    // ---- every tick -------------------------------------------------------------------------------------------------------
    void set(int src, const SrcIn& in, float dt) {
        if (src != kind) { kind = src; for (auto& md : m) md.clear(); env = 0; hold = 0; f1.clear(); f2.clear(); f3.clear(); }
        const float sr = srate, d = in.dread, tone = in.tone, age = in.age;
        age_ = age;
        lz.run(dt * (0.25f + 1.0f * d));
        lz2.run(dt * (0.09f + 0.35f * d));
        // age: wow, darkening, crackle, grit
        wowCents = age * (14.0f * lz2.nx() + 4.0f * lz.ny());
        const float hz = in.hz * pow2fast((wowCents - d * 9.0f * (0.5f + 0.5f * lz2.ny())) / 1200.0f);
        lpA = onepole(19000.0f * pow2fast(-3.2f * age - 0.4f * (1.0f - tone)), sr);
        crackP = age * age * 9.0f / sr;
        quant = age > 0.6f ? 1.0f / (4.0f + 120.0f * (1.0f - age) * 2.5f) : 0.0f;
        const float det = 1.0f + 3.0f * d;                                     // detune grows with dread
        auto ratio = [](float cents) { return pow2fast(cents / 1200.0f); };
        sideAmt = 0.15f;

        auto modes = [&](const float* r, int n, float t60, float tilt) {
            for (int i = 0; i < kModes; i++) {
                if (i >= n) { m[i].amp = 0; continue; }
                const float f = hz * r[i] * ratio((i & 1 ? 1.0f : -1.0f) * d * 35.0f * float(i % 3) + lz.nz() * d * 14.0f);
                const float lvl = pow2fast(-float(i) * (1.6f - 1.5f * tilt) * 0.5f);
                m[i].set(f, t60 / (1.0f + 0.22f * float(i) * (1.2f - tone)), lvl, sr);
            }
        };
        auto strikeClock = [&](float base, float spread) {
            timer += dt;
            if (timer < gap) return false;
            timer = 0; gap = base + spread * rng.uni() * (1.2f - 0.6f * d);
            return true;
        };

        switch (kind) {
            case DEEP_SINE: {
                const float beat = 0.07f + 0.5f * d + 0.12f * (lz2.nx() + 1.0f);
                inc[0] = hz / sr; inc[1] = (hz + beat) / sr; inc[2] = 2.0f * hz * ratio(lz.nx() * 3.0f) / sr;
                g[0] = 0.55f; g[1] = 0.45f; g[2] = 0.04f + 0.30f * tone * tone + 0.06f * std::fabs(lz.ny());
                sideAmt = 0.0f;
                break;
            }
            case REESE: {
                const float c = (7.0f + 9.0f * tone + 4.0f * lz2.ny()) * det * 0.6f;
                inc[0] = hz * ratio(-c) / sr; inc[1] = hz * ratio(c) / sr; inc[2] = hz * 0.5f / sr;
                f1.set(hz * (2.0f + 9.0f * tone * tone) * pow2fast(1.1f * lz.nx()) + 60.0f, 1.4f + 2.0f * d, sr);
                g[0] = 0.5f; g[1] = 0.5f; g[2] = 0.35f;
                break;
            }
            case SUB_DROP: {
                if (strikeClock(1.6f, 4.0f)) { env = 1.0f; hold = 1.0f; }
                hold *= std::exp(-dt / (0.09f + 0.3f * (1.0f - tone)));
                env *= std::exp(-dt / (0.9f + 1.5f * tone));
                inc[0] = hz * pow2fast(1.6f * hold) / sr; g[0] = 0.25f + 0.75f * env;
                sideAmt = 0.0f;
                break;
            }
            case TECTONIC: {
                inc[0] = hz * ratio(8.0f * lz.nx() * det) / sr; inc[1] = hz * 0.5f / sr;
                f1.set(hz * (1.4f + 3.0f * tone) + 20.0f * lz2.nz(), 1.2f, sr);
                envTo = 0.45f + 0.55f * std::fabs(lz.nz()); envUp = 0.02f; envDn = 0.01f;
                g[0] = 0.45f; g[1] = 0.2f;
                sideAmt = 0.25f;
                break;
            }
            case GROWL_SUB: {
                const float idx = 0.15f + 0.75f * tone + 0.35f * d * std::fabs(lz.nx()) + 0.2f * lz2.ny();
                inc[0] = hz / sr; inc[1] = hz * (lz2.nz() > 0.15f ? 2.0f : lz2.nz() < -0.25f ? 0.5f : 1.0f) * ratio(4.0f * d) / sr;
                g[1] = clampf(idx, 0.0f, 1.3f) * 0.22f; g[0] = 0.85f;
                sideAmt = 0.0f;
                break;
            }
            case IRON_SQUARE: {
                inc[0] = hz / sr; inc[1] = hz * ratio(6.0f * det) / sr;
                g[2] = clampf(0.5f + 0.3f * lz.nx(), 0.12f, 0.88f); g[3] = clampf(0.5f + 0.32f * lz2.nx(), 0.12f, 0.88f);
                f1.set(hz * (3.0f + 24.0f * tone * tone) * pow2fast(0.6f * lz.ny()), 1.0f, sr);
                break;
            }
            case HEART_FLOOR: {
                timer += dt;
                const float beatLen = 0.95f - 0.35f * d + 0.12f * lz2.nx();
                if (timer >= gap) { timer -= gap; gap = beatLen; env = 1.0f; hold = 0; }
                if (hold == 0 && timer > 0.24f) { env = 0.7f; hold = 1; }
                env *= std::exp(-dt / 0.16f);
                inc[0] = hz * (1.0f + 0.5f * env * env) / sr; inc[1] = hz * 2.0f / sr;
                g[0] = 0.12f + env; g[1] = 0.25f * tone * env;
                sideAmt = 0.0f;
                break;
            }
            case UNDERTOW: {
                inc[0] = hz * 0.5f * ratio(5.0f * lz.nx() * det) / sr; inc[1] = hz * ratio(-7.0f * lz2.ny() * det) / sr;
                inc[2] = (0.3f + 1.6f * std::fabs(lz.ny())) / sr;
                g[0] = 0.65f; g[1] = 0.2f + 0.5f * tone;
                break;
            }
            // ---- metal -----------------------------------------------------------------------------------------------------
            case BOWED_PLATE: {
                static const float r[] = { 1.0f, 1.593f, 2.136f, 2.296f, 2.653f, 2.918f, 3.501f, 4.06f, 4.601f, 5.12f };
                modes(r, 10, 2.6f, 0.45f + 0.4f * tone);
                exciteTo = 0.28f + 0.35f * std::max(0.0f, lz.nx()) + 0.18f * std::fabs(lz2.ny());
                break;
            }
            case SCRAPED_SPRING: {
                static const float r[] = { 1.0f, 2.08f, 3.27f, 4.62f, 6.13f, 7.81f, 9.66f, 11.7f };
                modes(r, 8, 1.8f, 0.6f);
                f1.set(hz * (3.0f + 7.0f * (0.5f + 0.5f * lz.nx())) * (0.6f + tone), 6.0f, sr);
                exciteTo = 0.25f + 0.75f * std::fabs(lz2.nx());
                break;
            }
            case GIANT_BELL: {
                static const float r[] = { 0.5f, 1.0f, 1.19f, 1.5f, 2.0f, 2.51f, 2.66f, 3.01f, 4.1f, 5.4f };
                modes(r, 10, 8.0f, 0.55f + 0.3f * tone);
                if (strikeClock(2.8f, 5.0f)) burst = 0.45f + 0.5f * rng.uni();
                break;
            }
            case CHAINS: {
                static const float r[] = { 5.1f, 6.8f, 8.3f, 11.2f, 13.7f, 16.1f, 19.9f, 23.4f, 3.1f, 1.0f };
                modes(r, 10, 0.35f, 0.9f);
                timer += dt;
                if (timer >= gap) { timer = 0; gap = 0.02f + (0.18f - 0.08f * d) * rng.uni() + (rng.uni() < 0.12f ? 0.6f : 0.0f); burst = 0.15f + 0.45f * rng.uni(); }
                sideAmt = 0.5f;
                break;
            }
            case STEEL_TANK: {
                static const float r[] = { 1.0f, 1.34f, 1.84f, 2.42f, 2.98f, 3.71f, 4.12f, 5.5f };
                modes(r, 8, 4.5f, 0.3f + 0.4f * tone);
                if (strikeClock(3.5f, 6.0f)) burst = 0.6f + 0.4f * rng.uni();
                exciteTo = 0.03f + 0.03f * std::fabs(lz.ny());
                break;
            }
            case ANVIL_DRONE: {
                static const float r[] = { 1.0f, 1.004f, 2.76f, 2.771f, 5.40f, 5.43f, 8.93f, 8.96f };
                modes(r, 8, 3.0f, 0.5f + 0.4f * tone);
                exciteTo = 0.16f + 0.2f * std::max(0.0f, lz2.nz());
                break;
            }
            case BRIDGE_CABLE: {
                static const float r[] = { 1.0f, 2.01f, 3.035f, 4.08f, 5.15f, 6.24f, 7.36f, 8.52f, 9.73f, 11.0f };
                modes(r, 10, 2.2f, 0.4f + 0.45f * tone);
                inc[0] = hz * ratio(9.0f * lz.nx() * d + 3.0f * lz2.ny()) / sr;
                exciteTo = 0.25f + 0.25f * std::fabs(lz.nz());
                break;
            }
            case GONG_WASH: {
                static const float r[] = { 1.0f, 1.15f, 1.47f, 1.79f, 2.09f, 2.41f, 2.73f, 3.19f, 3.67f, 4.2f };
                modes(r, 10, 5.0f, 0.55f + 0.35f * tone);
                if (strikeClock(2.5f, 4.0f)) envTo = 1.0f;
                envTo *= std::exp(-dt / 1.6f); envTo = std::max(envTo, 0.12f); envUp = 0.0035f; envDn = 0.001f;
                sideAmt = 0.45f;
                break;
            }
            // ---- breath ----------------------------------------------------------------------------------------------------
            case WHISPER: {
                const float v = 0.5f + 0.5f * lz.nx();
                const float shift = pow2fast((hz > 0 ? 0.25f * std::log2(hz / 65.4f) : 0.0f) + 0.6f * (tone - 0.5f));
                f1.set((300.0f + 450.0f * v) * shift, 8.0f, sr); f2.set((900.0f + 1300.0f * (0.5f + 0.5f * lz2.ny())) * shift, 10.0f, sr); f3.set(2700.0f * shift, 9.0f, sr);
                envTo = std::fabs(lz.nz()) * 1.2f + 0.15f; envUp = 0.004f; envDn = 0.0015f;
                sideAmt = 0.45f;
                break;
            }
            case HOWL: {
                const float f = hz * 4.0f * pow2fast(0.55f * lz2.nx() + 0.12f * lz.nx() * det);
                f1.set(f, 14.0f + 20.0f * tone, sr); f2.set(f * 1.51f, 18.0f, sr);
                envTo = 0.35f + 0.65f * std::max(0.0f, lz.ny() + 0.3f); envUp = 0.0012f; envDn = 0.0006f;
                sideAmt = 0.35f;
                break;
            }
            case TUNNEL: {
                const float L = sr / std::max(24.0f, hz * ratio(5.0f * lz.nx() * det));
                combLen = int(clampf(L, 4.0f, float(kComb - 2)));
                combFb = 0.86f + 0.1f * tone + 0.02f * d;
                f1.set(400.0f + 2400.0f * tone + 500.0f * lz2.nx(), 0.8f, sr);
                envTo = 0.4f + 0.6f * std::fabs(lz.nx()); envUp = 0.002f; envDn = 0.001f;
                sideAmt = 0.4f;
                break;
            }
            case WIRE_WIND: {
                const float base = hz * 4.0f;
                f1.set(base * 2.0f * pow2fast(0.04f * lz.nx() * det), 45.0f, sr); f2.set(base * 3.0f * pow2fast(0.06f * lz2.ny() * det), 55.0f, sr);
                f3.set(base * pow2fast(0.3f * lz2.nx()), 3.0f, sr);
                envTo = 0.3f + 0.7f * std::max(0.0f, lz.nz() + 0.4f); envUp = 0.0016f; envDn = 0.0008f;
                g[0] = 0.4f + 0.6f * tone;
                sideAmt = 0.45f;
                break;
            }
            case COLD_DRAUGHT: {
                f1.set(120.0f + 900.0f * tone * (0.6f + 0.6f * std::fabs(lz2.nx())) + hz, 0.9f, sr);
                f2.set(hz * 6.0f, 2.5f, sr);
                envTo = 0.25f + 0.75f * std::max(0.0f, lz.nx() * 0.8f + 0.35f); envUp = 0.001f; envDn = 0.0006f;
                sideAmt = 0.35f;
                break;
            }
            case GASPING: {
                timer += dt;
                if (timer >= gap) { timer = 0; gap = 0.8f + 2.6f * rng.uni() * (1.2f - 0.7f * d); hold = rng.uni(); envTo = 1.0f; }
                if (timer > gap * (0.28f + 0.2f * hold)) envTo = 0.0f;
                envUp = 0.0022f + 0.003f * d; envDn = 0.0009f;
                f1.set(500.0f + 900.0f * tone + 500.0f * hold, 2.2f, sr); f2.set(2200.0f + 1400.0f * tone, 3.0f, sr);
                sideAmt = 0.3f;
                break;
            }
            case CAVERN_HISS: {
                combLen = int(clampf(sr * (0.021f + 0.012f * (0.5f + 0.5f * lz2.ny())), 8.0f, float(kComb - 2)));
                combFb = 0.55f + 0.25f * d;
                f1.set(2000.0f + 5000.0f * tone + 900.0f * lz.nx(), 0.7f, sr);
                if (strikeClock(0.5f, 2.2f)) { burst = 0.3f + 0.5f * rng.uni(); f2.set(hz * 8.0f * (1.0f + rng.uni() * 3.0f), 30.0f, sr); }
                sideAmt = 0.5f;
                break;
            }
            case MOAN: {
                const float slide = pow2fast(0.35f * lz2.nx() - d * 0.2f * std::fabs(lz2.ny()));
                inc[0] = hz * 2.0f * slide / sr;
                f1.set(hz * 4.0f * slide, 9.0f, sr); f2.set(700.0f + 500.0f * (0.5f + 0.5f * lz.nx()) * (0.5f + tone), 7.0f, sr);
                envTo = 0.35f + 0.65f * std::max(0.0f, lz.ny() + 0.3f); envUp = 0.0012f; envDn = 0.0007f;
                break;
            }
            // ---- machine ---------------------------------------------------------------------------------------------------
            case MAINS_HUM: {
                inc[0] = hz / sr; inc[1] = 3.0f * hz * ratio(3.0f * d) / sr; inc[2] = 5.0f * hz / sr; inc[3] = 7.0f * hz * ratio(-4.0f * d) / sr; inc[4] = 2.0f * hz / sr;
                g[1] = 0.25f + 0.2f * tone + 0.1f * lz.nx(); g[2] = 0.12f + 0.25f * tone * std::fabs(lz2.ny()); g[3] = 0.04f + 0.2f * tone * tone; g[4] = 0.1f * std::fabs(lz.nz());
                envTo = lz2.nz() > 0.55f ? 0.3f + 0.7f * std::fabs(lz.ny()) : 1.0f; envUp = 0.02f; envDn = 0.02f;
                sideAmt = 0.05f;
                break;
            }
            case RELAYS: {
                timer += dt;
                if (timer >= gap) {
                    timer = 0; gap = (rng.uni() < 0.2f ? 0.5f + rng.uni() : 0.03f + 0.22f * rng.uni()) * (1.2f - 0.5f * d);
                    burst = 0.5f + 0.5f * rng.uni();
                    f1.set(600.0f + 2600.0f * tone + 900.0f * rng.uni(), 9.0f, sr); f2.set(hz * (2.0f + float(int(rng.uni() * 4.0f))), 16.0f, sr);
                }
                inc[0] = hz / sr; g[0] = 0.12f;
                sideAmt = 0.55f;
                break;
            }
            case ENGINE: {
                inc[0] = hz * 0.5f * ratio(30.0f * lz.nx() * (0.4f + d) + 15.0f * lz2.ny()) / sr; inc[1] = inc[0] * 3.02f;
                f1.set(hz * (3.0f + 8.0f * tone) * pow2fast(0.3f * lz.nx()), 2.0f, sr);
                envTo = 0.6f + 0.4f * std::fabs(lz.ny()); envUp = 0.02f; envDn = 0.02f;
                break;
            }
            case DEAD_RADIO: {
                inc[0] = (hz * 8.0f + 700.0f * (0.5f + 0.5f * lz2.nx()) + 600.0f * std::fabs(lz.nx()) * d) / sr;
                inc[1] = hz / sr;
                f1.set(700.0f + 3500.0f * tone * (0.3f + std::fabs(lz.ny())), 4.0f, sr);
                envTo = std::fabs(lz2.ny()) * 1.1f; envUp = 0.006f; envDn = 0.003f;
                sideAmt = 0.4f;
                break;
            }
            case BROKEN_DATA: {
                timer += dt;
                if (timer >= gap) {
                    timer = 0; gap = (rng.uni() < 0.15f ? 0.35f : 0.03f + 0.14f * rng.uni());
                    holdInc = hz * float(1 << (int(rng.uni() * 4.0f))) / sr * (rng.uni() < 0.5f ? 1.0f : 1.5f);
                    envTo = rng.uni() < 0.25f - 0.1f * d ? 0.0f : 1.0f;
                }
                inc[0] = holdInc; envUp = 0.05f; envDn = 0.05f;
                g[0] = clampf(0.5f + 0.4f * lz.nx(), 0.08f, 0.9f);
                f1.set(800.0f + 7000.0f * tone, 0.7f, sr);
                sideAmt = 0.45f;
                break;
            }
            case TURBINE: {
                const float spin = pow2fast(0.35f * lz2.nx());
                inc[0] = hz * spin / sr; inc[1] = hz * spin * ratio(11.0f * det) / sr; inc[2] = hz * spin * 6.02f / sr;
                f1.set(hz * (6.0f + 20.0f * tone) * spin, 2.0f, sr); f2.set(3500.0f + 3000.0f * tone, 1.5f, sr);
                envTo = 0.55f + 0.45f * std::fabs(lz.nz()); envUp = 0.001f; envDn = 0.001f;
                sideAmt = 0.35f;
                break;
            }
            case COUNTER: {
                crackP = std::max(crackP, (6.0f + 80.0f * std::max(0.0f, lz2.nx() + d * 0.5f)) / sr);
                inc[0] = hz / sr; g[0] = 0.22f;
                f1.set(1500.0f + 5000.0f * tone, 3.0f, sr);
                sideAmt = 0.6f;
                break;
            }
            case DEAD_PUMP: {
                if (strikeClock(0.9f, 1.3f)) { env = 1.0f; hold = 1.0f; }
                hold *= std::exp(-dt / 0.06f); env *= std::exp(-dt / (0.3f + 0.3f * tone));
                inc[0] = hz * (1.0f + 1.2f * hold) / sr;
                f1.set(300.0f + 2200.0f * tone, 1.2f, sr);
                sideAmt = 0.3f;
                break;
            }
            // ---- choir -----------------------------------------------------------------------------------------------------
            default: {
                float cents[3] = { -(8.0f + 70.0f * d * d), 0.0f, 9.0f + 95.0f * d * d };
                float semi[3] = { 0, 0, 0 };
                if (kind == INTO_CLUSTER || kind == OUT_CLUSTER) {
                    hold = std::min(1.0f, hold + dt / (7.0f - 3.0f * d));
                    if (hold >= 1.0f && strikeClock(5.0f, 7.0f)) hold = 0;
                    const float t = kind == INTO_CLUSTER ? hold : 1.0f - hold, k = t * t * (3.0f - 2.0f * t);
                    semi[0] = -12.0f + k * 13.0f; semi[1] = 0.0f; semi[2] = 7.0f - k * (5.0f - 0.6f * d);
                } else if (kind == LAMENT) {
                    hold += dt / (4.5f + 2.0f * lz2.nz());
                    if (hold >= 1.0f) hold -= 1.0f;
                    const float fall = -(1.0f + 2.0f * d) * hold * hold * 2.0f;
                    semi[0] = fall; semi[1] = fall * 0.7f + 3.0f; semi[2] = fall * 1.2f + 7.0f;
                    envTo = hold < 0.1f ? hold * 10.0f : 1.0f - 0.7f * std::max(0.0f, hold - 0.7f) / 0.3f;
                }
                for (int i = 0; i < 3; i++)
                    inc[i] = hz * 2.0f * pow2fast((semi[i] * 100.0f + cents[i] + 7.0f * (i == 1 ? lz.ny() : lz2.nx() * float(i - 1))) / 1200.0f) / sr;
                const float drift = lz.nx(), drift2 = lz2.ny(), sh = 0.75f + 0.5f * tone;
                switch (kind) {
                    case CLUSTER_OO: f1.set((310.0f + 60.0f * drift) * sh, 5.0f, sr); f2.set((800.0f + 140.0f * drift2) * sh, 7.0f, sr); break;
                    case CLUSTER_AH: f1.set((680.0f + 90.0f * drift) * sh, 6.0f, sr); f2.set((1120.0f + 200.0f * drift2) * sh, 8.0f, sr); break;
                    case LOW_MONKS: f1.set((400.0f + 90.0f * drift) * sh, 6.0f, sr); f2.set((760.0f + 120.0f * drift2) * sh, 8.0f, sr); f3.set(2400.0f * sh, 9.0f, sr);
                        for (int i = 0; i < 3; i++) inc[i] *= 0.5f;
                        break;
                    default: f1.set(hz * (4.0f + 20.0f * tone * tone) * pow2fast(0.5f * drift), 0.8f, sr); break;
                }
                if (kind != LAMENT) { envTo = 0.7f + 0.3f * std::fabs(lz.nz()); }
                envUp = 0.004f; envDn = 0.002f;
                if (kind == GHOST_PAD) {
                    static const float h[6] = { 1.0f, 1.5f, 2.0f, 2.99f, 4.02f, 6.03f };
                    for (int i = 0; i < 6; i++) {
                        inc[i] = hz * 2.0f * h[i] * ratio((i & 1 ? 6.0f : -6.0f) * det) / sr;
                        const float a = i & 1 ? lz.nx() : lz2.ny(), b = i % 3 == 0 ? lz.nz() : lz2.nz();
                        g[i] = clampf(0.45f + 0.55f * (a * float(i % 2 ? 1 : -1) + 0.6f * b), 0.02f, 1.0f) / (1.0f + float(i) * (1.2f - tone));
                    }
                }
                sideAmt = 0.55f;
                break;
            }
        }
        f1.flush(); f2.flush(); f3.flush();
        for (auto& md : m) md.flush();
    }

    // ---- samples ----------------------------------------------------------------------------------------------------------
    void render(float* mid, float* side, int n) {
        const float gain = kSrcGain[kind];
        const SineTable& S = sine();
        for (int s = 0; s < n; s++) {
            float x = 0, y = 0;                                       // y: an independent part for the side
            const float nz = rng.bi();
            switch (kind) {
                case DEEP_SINE: x = g[0] * wrapSine(ph[0], inc[0]) + g[1] * wrapSine(ph[1], inc[1]) + g[2] * wrapSine(ph[2], inc[2]); break;
                case REESE: {
                    const float v = g[0] * saw(ph[0], inc[0]) + g[1] * saw(ph[1], inc[1]);
                    x = f1.low(v) * 0.8f + g[2] * wrapSine(ph[2], inc[2]); y = v * 0.1f;
                    break;
                }
                case SUB_DROP: x = g[0] * soft(1.3f * wrapSine(ph[0], inc[0])); break;
                case TECTONIC: {
                    brown = 0.995f * brown + 0.06f * nz;
                    env += (envTo > env ? envUp : envDn) * 0.05f * (envTo - env);
                    x = f1.low(brown) * 1.6f * env + g[0] * wrapSine(ph[0], inc[0]) + g[1] * wrapSine(ph[1], inc[1]) * env;
                    y = brown * 0.08f * env;
                    break;
                }
                case GROWL_SUB: { const float md = wrapSine(ph[1], inc[1]); ph[0] += inc[0]; if (ph[0] >= 1) ph[0] -= 1; x = g[0] * S(ph[0] + g[1] * md); break; }
                case IRON_SQUARE: x = f1.low(0.5f * (pulse(ph[0], inc[0], g[2]) + pulse(ph[1], inc[1], g[3]))) * 0.8f; y = x * 0.15f; break;
                case HEART_FLOOR: x = soft(1.2f * (g[0] * wrapSine(ph[0], inc[0]) + g[1] * wrapSine(ph[1], inc[1]))); break;
                case UNDERTOW: {
                    const float a = wrapSine(ph[0], inc[0]), b = wrapSine(ph[1], inc[1]), c = wrapSine(ph[2], inc[2]);
                    x = g[0] * a + g[1] * b * (0.6f + 0.4f * c) * (0.6f + 0.4f * a); y = b * c * 0.08f;
                    break;
                }
                // ---- metal --------------------------------------------------------------------------------------------
                case BOWED_PLATE: case STEEL_TANK: case ANVIL_DRONE: case SCRAPED_SPRING: case GIANT_BELL: case CHAINS: case BRIDGE_CABLE: case GONG_WASH: {
                    excite += 0.0008f * (exciteTo - excite);
                    if (kind == GONG_WASH) env += (envTo > env ? envUp : envDn) * 0.02f * (envTo - env);
                    float bow = 0, hit = 0;
                    if (kind == SCRAPED_SPRING) bow = f1.band(nz) * excite * 1.6f;
                    else if (kind == BRIDGE_CABLE) { const float sw = saw(ph[0], inc[0]); bow = (0.35f * sw + 0.65f * sw * std::fabs(nz)) * excite * 0.35f; }
                    else if (kind == GONG_WASH) bow = nz * env * 0.6f;
                    else if (kind == BOWED_PLATE || kind == ANVIL_DRONE || kind == STEEL_TANK) bow = nz * (excite + excite * excite) * (0.7f + 0.3f * rng.uni());
                    if (burst > 1e-4f) { hit = burst * (kind == CHAINS ? nz * 0.7f : (nz * 0.35f + 0.65f) * 0.16f); burst *= kind == CHAINS ? 0.985f : 0.996f; }
                    float sum = 0, sumS = 0;
                    for (int i = 0; i < kModes; i++) {
                        if (m[i].amp == 0) continue;
                        const float v = m[i].run(bow * m[i].bow + hit * m[i].strike);
                        sum += v; if (i & 1) sumS += v;
                    }
                    x = sum * 0.5f; y = sumS * 0.35f;
                    break;
                }
                // ---- breath -------------------------------------------------------------------------------------------
                case WHISPER: {
                    env += (envTo > env ? envUp : envDn) * 0.05f * (envTo - env);
                    const float a = f1.band(nz), b = f2.band(nz), c = f3.band(nz);
                    x = (a + 0.7f * b + 0.35f * c) * env; y = (a - b) * 0.5f * env;
                    break;
                }
                case HOWL: {
                    env += (envTo > env ? envUp : envDn) * 0.05f * (envTo - env);
                    const float a = f1.band(nz), b = f2.band(nz);
                    x = (a * 2.2f + b * 1.1f) * env; y = (b - a) * 0.6f * env;
                    break;
                }
                case TUNNEL: {
                    env += (envTo > env ? envUp : envDn) * 0.05f * (envTo - env);
                    int rd = cw - combLen; if (rd < 0) rd += kComb;
                    const float back = comb[rd], v = f1.low(nz * 0.18f * env + back * combFb);
                    comb[cw] = clampf(v, -4.0f, 4.0f); cw = (cw + 1) & (kComb - 1);
                    x = v; y = back * 0.3f;
                    break;
                }
                case WIRE_WIND: {
                    env += (envTo > env ? envUp : envDn) * 0.05f * (envTo - env);
                    const float a = f1.band(nz), b = f2.band(nz), c = f3.band(nz);
                    x = (g[0] * (a + 0.8f * b) * 3.0f + 0.35f * c) * env; y = (a - b) * env;
                    break;
                }
                case COLD_DRAUGHT: {
                    env += (envTo > env ? envUp : envDn) * 0.05f * (envTo - env);
                    brown = 0.98f * brown + 0.15f * nz;
                    const float v = f1.low(brown), w = f2.band(nz);
                    x = (v * 1.3f + w * 0.35f) * env; y = w * 0.4f * env;
                    break;
                }
                case GASPING: {
                    env += (envTo > env ? envUp : envDn) * 0.05f * (envTo - env);
                    const float a = f1.band(nz), b = f2.band(nz);
                    x = (a * 1.5f + b * 0.6f) * env * env; y = b * 0.4f * env;
                    break;
                }
                case CAVERN_HISS: {
                    int rd = cw - combLen; if (rd < 0) rd += kComb;
                    float ping = 0;
                    if (burst > 1e-4f) { ping = f2.band(nz * burst); burst *= 0.9985f; } else f2.low(0.0f);
                    const float v = f1.band(nz) * 0.28f + ping * 2.5f + comb[rd] * combFb;
                    comb[cw] = clampf(v, -4.0f, 4.0f); cw = (cw + 1) & (kComb - 1);
                    x = v * 0.8f; y = comb[rd] * 0.5f;
                    break;
                }
                case MOAN: {
                    env += (envTo > env ? envUp : envDn) * 0.05f * (envTo - env);
                    const float src = 0.5f * saw(ph[0], inc[0]) + 0.5f * nz;
                    const float a = f1.band(src), b = f2.band(src);
                    x = (a * 1.6f + b * 0.8f) * env; y = (a - b) * 0.4f * env;
                    break;
                }
                // ---- machine ------------------------------------------------------------------------------------------
                case MAINS_HUM: {
                    env += envUp * 0.05f * (envTo - env);
                    x = (wrapSine(ph[0], inc[0]) + g[1] * wrapSine(ph[1], inc[1]) + g[2] * wrapSine(ph[2], inc[2]) + g[3] * wrapSine(ph[3], inc[3]) + g[4] * soft(6.0f * wrapSine(ph[4], inc[4]))) * 0.55f * env;
                    break;
                }
                case RELAYS: {
                    float c = 0;
                    if (burst > 1e-4f) { c = nz * burst; burst *= 0.975f; }
                    const float a = f1.band(c), b = f2.band(c);
                    x = a * 3.0f + b * 4.0f + g[0] * wrapSine(ph[0], inc[0]); y = a * 1.5f;
                    break;
                }
                case ENGINE: {
                    env += envUp * 0.05f * (envTo - env);
                    float p = saw(ph[0], inc[0]); p = p * p * p * p;                 // a narrow firing pulse
                    float q = saw(ph[1], inc[1]);
                    x = f1.low(p * (1.0f + 0.5f * nz) * 2.0f - 0.4f + q * 0.12f) * env * 1.3f; y = x * 0.2f;
                    break;
                }
                case DEAD_RADIO: {
                    env += (envTo > env ? envUp : envDn) * 0.05f * (envTo - env);
                    const float w = wrapSine(ph[0], inc[0]), st = f1.band(nz);
                    x = st * (0.5f + env) + w * 0.14f * (1.0f - 0.7f * env) + 0.35f * wrapSine(ph[1], inc[1]); y = st * 0.6f * env;
                    break;
                }
                case BROKEN_DATA: {
                    env += envUp * (envTo - env);
                    const float v = f1.low(pulse(ph[0], inc[0], g[0]));
                    x = v * env * 0.6f; y = x * (ph[0] < 0.5f ? 0.5f : -0.5f);
                    break;
                }
                case TURBINE: {
                    env += envUp * 0.05f * (envTo - env);
                    const float a = saw(ph[0], inc[0]), b = saw(ph[1], inc[1]), w = wrapSine(ph[2], inc[2]), air = f2.band(nz);
                    x = (f1.low(a + b) * 0.5f + 0.1f * w + air * 0.4f) * env; y = air * 0.4f * env + (a - b) * 0.04f;
                    break;
                }
                case COUNTER: {
                    float c = 0;
                    if (rng.uni() < crackP) click = 1.0f;
                    if (click > 1e-3f) { c = click * (nz > 0 ? 1.0f : -1.0f); click *= 0.86f; }
                    const float a = f1.band(c);
                    x = a * 2.2f + g[0] * wrapSine(ph[0], inc[0]); y = a * (ph[0] < 0.5f ? 1.0f : -1.0f);
                    break;
                }
                case DEAD_PUMP: {
                    const float hiss = f1.band(nz);
                    x = wrapSine(ph[0], inc[0]) * env + hiss * (1.0f - env) * hold * 2.0f + hiss * env * 0.25f; y = hiss * 0.25f * env;
                    break;
                }
                // ---- choir --------------------------------------------------------------------------------------------
                case GHOST_PAD: {
                    float a = 0, b = 0;
                    for (int i = 0; i < 6; i++) { const float v = wrapSine(ph[i], inc[i]) * g[i]; a += v; if (i & 1) b += v; }
                    x = a * 0.4f; y = b * 0.35f;
                    break;
                }
                default: {
                    env += (envTo > env ? envUp : envDn) * 0.03f * (envTo - env);
                    const float a = saw(ph[0], inc[0]), b = saw(ph[1], inc[1]), c = saw(ph[2], inc[2]);
                    const float v = (a + b + c) * 0.33f + nz * 0.04f;
                    if (kind == CLUSTER_OO || kind == CLUSTER_AH) x = (f1.band(v) * 1.3f + f2.band(v) * 0.9f) * env;
                    else if (kind == LOW_MONKS) x = (f1.band(v) * 1.3f + f2.band(v) * 0.9f + f3.band(v) * 0.3f) * env;
                    else x = f1.low(v) * env;
                    y = (a - c) * 0.12f * env;
                    break;
                }
            }
            // age: crackle, grit, dark
            if (kind != COUNTER && crackP > 0 && rng.uni() < crackP) crack = rng.bi() * 0.5f;
            x += crack; crack *= 0.8f;
            if (quant > 0) { const float v = x / quant; x = float(int(v + (v < 0 ? -0.5f : 0.5f))) * quant; }
            lp += lpA * (x - lp);
            lpS += lpA * (y - lpS);
            mid[s] += lp * gain;
            side[s] += lpS * gain * sideAmt * 2.0f;
        }
        if (!std::isfinite(lp + lpS + brown + env)) { lp = lpS = brown = env = 0; f1.clear(); f2.clear(); f3.clear(); std::memset(comb, 0, sizeof comb); }
    }
};

}  // namespace gl
