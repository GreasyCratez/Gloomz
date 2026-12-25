// Small realtime-safe pieces shared by the sources and the effects of Gloomz. No allocation, no libm in the sample loops.
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 GreasyCratez
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace gl {

constexpr float kTau = 6.28318530718f;
constexpr int TICK = 32;                      // control rate: every 32 samples

inline float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }

// sine from a table: phase in cycles (any value)
struct SineTable {
    static constexpr int N = 2048;
    float t[N + 1];
    SineTable() { for (int i = 0; i <= N; i++) t[i] = float(std::sin(6.283185307179586 * i / N)); }
    float operator()(float p) const {
        const float x = p * N;                               // no floor(): it is a library call on some targets
        int i = int(x);
        i -= x < float(i);
        const float f = x - float(i);
        const int j = i & (N - 1);
        return t[j] + (t[j + 1] - t[j]) * f;
    }
};
inline const SineTable& sine() { static const SineTable s; return s; }

// 2^x from a table (x in -12..12), for modulation in the sample loop
inline float pow2fast(float x) {
    x = clampf(x, -20.0f, 20.0f);
    const float fl = std::floor(x), f = x - fl;
    const float p = 1.0f + f * (0.6958f + f * (0.2251f + f * 0.0791f));
    union { float v; uint32_t u; } s; s.u = uint32_t(int(fl) + 127) << 23;
    return s.v * p;
}

// soft clipper, a polynomial stand-in for tanh, exact at 0, flat at +-1
inline float soft(float x) {
    const float a = clampf(x, -3.0f, 3.0f), a2 = a * a;
    return a * (27.0f + a2) / (27.0f + 9.0f * a2);
}

struct Rng {
    uint32_t s = 0x2545F491u;
    void seed(uint32_t v) { s = v * 2654435761u + 0x9e3779b9u; if (!s) s = 1; }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return float(next() >> 8) * (1.0f / 16777216.0f); }          // 0..1
    float bi() { return float(int32_t(next())) * (1.0f / 2147483648.0f); }     // -1..1
};

// Cytomic / Zavalishin state variable filter
struct Svf {
    float ic1 = 0, ic2 = 0, a1 = 0, a2 = 0, a3 = 0, k = 1.4f;
    void clear() { ic1 = ic2 = 0; }
    void set(float hz, float q, float sr) {
        const float g = std::tan(3.14159265f * clampf(hz, 8.0f, sr * 0.45f) / sr);
        k = 1.0f / std::max(0.3f, q);
        a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    void copy(const Svf& o) { a1 = o.a1; a2 = o.a2; a3 = o.a3; k = o.k; }
    // returns low; band and high through the pointers
    float run(float x, float& band, float& high) {
        const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
        band = v1; high = x - k * v1 - v2;
        return v2;
    }
    float low(float x) { float b, h; return run(x, b, h); }
    float band(float x) { float b, h; run(x, b, h); return b * k; }           // unity gain at the centre
    float high(float x) { float b, h; run(x, b, h); return h; }
    float pick(float x, int type) { float b, h; const float l = run(x, b, h); return type == 0 ? l : type == 1 ? b * k : h; }
    void flush() { if (!(std::fabs(ic1) > 1e-20f)) ic1 = 0; if (!(std::fabs(ic2) > 1e-20f)) ic2 = 0; if (!std::isfinite(ic1) || !std::isfinite(ic2)) clear(); }
};

struct Lp {
    float z = 0;
    float run(float x, float a) { z += a * (x - z); return z; }
    void clear() { z = 0; }
};
inline float onepole(float hz, float sr) { return 1.0f - std::exp(-kTau * clampf(hz, 0.01f, sr * 0.45f) / sr); }

struct Dc {
    float x1 = 0, y1 = 0;
    float run(float x, float r) { const float y = x - x1 + r * y1; x1 = x; y1 = y + 1e-18f - 1e-18f; return y; }
    void clear() { x1 = y1 = 0; }
};

// Lorenz attractor at control rate: the source of movement that never comes round again
struct Lorenz {
    float x = 1.0f, y = 1.0f, z = 20.0f;
    void seed(Rng& r) { x = 0.5f + 8.0f * r.uni(); y = 0.5f + 8.0f * r.uni(); z = 14.0f + 16.0f * r.uni(); }
    void run(float dt) {                       // dt in "attractor seconds"
        int n = 1 + int(dt / 0.008f);
        n = n > 8 ? 8 : n;
        const float h = std::min(0.012f, dt / float(n));
        for (int i = 0; i < n; i++) {
            const float dx = 10.0f * (y - x), dy = x * (28.0f - z) - y, dz = x * y - (8.0f / 3.0f) * z;
            x += dx * h; y += dy * h; z += dz * h;
        }
        if (!std::isfinite(x + y + z) || std::fabs(x) > 60 || std::fabs(z) > 90) { x = 1; y = 1; z = 20; }
    }
    float nx() const { return clampf(x / 18.0f, -1.0f, 1.0f); }
    float ny() const { return clampf(y / 24.0f, -1.0f, 1.0f); }
    float nz() const { return clampf((z - 25.0f) / 20.0f, -1.0f, 1.0f); }
};

// one resonant mode: y = in + 2 r cos(w) y1 - r^2 y2
struct Mode {
    float y1 = 0, y2 = 0, a1 = 0, a2 = 0, strike = 0, bow = 0, amp = 0;
    void clear() { y1 = y2 = 0; }
    void set(float hz, float t60, float level, float sr) {
        if (hz > sr * 0.42f || hz < 8.0f) { a1 = a2 = strike = bow = amp = 0; y1 = y2 = 0; return; }
        const float w = kTau * hz / sr, r = std::exp(-6.908f / (std::max(0.02f, t60) * sr));
        a1 = 2.0f * r * std::cos(w); a2 = -r * r;
        const float s = std::sin(w);
        strike = s; bow = s * std::sqrt(std::max(0.0f, 1.0f - r * r)); amp = level;
    }
    float run(float in) {
        const float y = in + a1 * y1 + a2 * y2;
        y2 = y1; y1 = y;
        return y * amp;
    }
    void flush() { if (std::fabs(y1) + std::fabs(y2) < 1e-18f) y1 = y2 = 0; if (!std::isfinite(y1 + y2) || std::fabs(y1) > 1e4f) y1 = y2 = 0; }
};

// polyBLEP correction for a saw / pulse edge; t and dt in cycles
inline float blep(float t, float dt) {
    if (t < dt) { const float x = t / dt; return x + x - x * x - 1.0f; }
    if (t > 1.0f - dt) { const float x = (t - 1.0f) / dt; return x * x + x + x + 1.0f; }
    return 0.0f;
}
inline float saw(float& ph, float inc) {
    ph += inc; if (ph >= 1.0f) ph -= 1.0f;
    return 2.0f * ph - 1.0f - blep(ph, inc);
}
inline float pulse(float& ph, float inc, float width) {
    ph += inc; if (ph >= 1.0f) ph -= 1.0f;
    float v = ph < width ? 1.0f : -1.0f;
    v += blep(ph, inc);
    float t = ph - width; if (t < 0) t += 1.0f;
    v -= blep(t, inc);
    return v;
}
inline float wrapSine(float& ph, float inc) { ph += inc; if (ph >= 1.0f) ph -= 1.0f; return sine()(ph); }

}  // namespace gl
