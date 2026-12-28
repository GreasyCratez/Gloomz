// The master chain of Gloomz.
//
//   layers -> split at 120 Hz (Linkwitz-Riley 4th order)
//     low:  summed to mono, only Rot's gentle level-matched saturation: it never meets an effect
//     high: Shatter -> Rot -> Circle -> Abyss (echo + long reverb) -> Hall -> width, tone
//   -> low + high + the sub (dry, mono) -> one 6 Hz DC blocker
//
// Every buffer is allocated in the constructor. Settings arrive once per tick (32 samples).
//
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 GreasyCratez
#pragma once
#include "gc_memory.h"
#include "gl_dsp.h"
#include <vector>

namespace gl {

struct FxSet {
    float shatter = 0, grain = 0.09f, crush = 0.5f, wave = 0.4f, waveHz = 1.2f;
    float rot = 0.1f, noise = 0.3f, chaos = 0.35f, bits = 0; int rotMode = 0;
    float circle = 0, cRate = 0.12f, cDepth = 0.7f, flutter = 0.3f, cFeed = 0.45f;
    float abyss = 0.25f, echoSec = 0.4f, repeats = 0.55f, aSize = 0.8f, aDark = 0.55f;
    float hall = 0.18f, hSize = 0.55f, damp = 0.45f, pre = 0.02f;
    float width = 1.1f, tone = 0, weight = 0, dread = 0;
};

// eight-line feedback delay network (from our own Pondz reverb): bounded, decays to nothing
class Fdn {
public:
    static constexpr int N = 8, kLine = 1 << 13, kDiff = 1 << 11, kPre = 1 << 16;
    void alloc() { for (auto& l : line_) l.assign(kLine, 0); for (auto& d : diff_) d.assign(kDiff, 0); preL_.assign(kPre, 0); preR_.assign(kPre, 0); }
    void prepare(float fs, float scale) {
        fs_ = fs;
        static const float ms[N] = { 47.3f, 55.9f, 63.7f, 71.9f, 80.3f, 89.1f, 97.7f, 107.3f }, dm[4] = { 5.3f, 7.9f, 11.3f, 16.1f };
        for (int k = 0; k < N; k++) len_[k] = std::min(float(kLine - 64), ms[k] * scale * 0.001f * fs);
        for (int k = 0; k < 4; k++) { dl_[k] = std::min(kDiff - 1, int(dm[k] * 0.001f * fs)); dl_[k + 4] = std::min(kDiff - 1, int(dm[k] * 1.13f * 0.001f * fs)); }
        clear();
    }
    void tend(int n) { for (auto& l : line_) l.tend(n); for (auto& d : diff_) d.tend(n); preL_.tend(n); preR_.tend(n); }
    void clear() {
        for (auto& l : line_) l.clear();
        for (auto& d : diff_) d.clear();
        preL_.clear(); preR_.clear();
        for (float& x : lp_) x = 0;
        for (float& x : hpz_) x = 0;
        pos_ = dpos_ = ppos_ = 0; mod_ = 0;
    }
    // size 0..1, t60 seconds, damp 0..1 (darker), pre seconds, hpHz: the reverb's own low cut (dry signal untouched)
    void set(float size, float t60, float damp, float pre) {
        sizeT_ = 0.55f + 0.75f * size;
        for (int k = 0; k < N; k++) fb_[k] = std::min(0.985f, std::pow(10.0f, -3.0f * len_[k] * sizeT_ / (std::max(0.2f, t60) * fs_)));
        dampA_ = onepole(1200.0f * pow2fast(3.4f * (1.0f - damp)), fs_);
        preN_ = clampf(pre * fs_, 1.0f, float(kPre - 4));
        hpA_ = onepole(150.0f, fs_);
    }
    void run(float inL, float inR, float& outL, float& outR) {
        preL_[ppos_] = inL; preR_[ppos_] = inR;
        const int r = (ppos_ - int(preN_)) & (kPre - 1);
        float l = preL_[r], rr = preR_[r];
        ppos_ = (ppos_ + 1) & (kPre - 1);
        for (int k = 0; k < 8; k++) {                                    // two chains of four all-passes
            float& x = k < 4 ? l : rr;
            gc::Twin<float>& b = diff_[k];
            const float d = b[(dpos_ - dl_[k]) & (kDiff - 1)], v = x + 0.62f * d;
            b[dpos_] = v; x = d - 0.62f * v;
        }
        dpos_ = (dpos_ + 1) & (kDiff - 1);
        mod_ += 0.37f / fs_; if (mod_ >= 1) mod_ -= 1;
        float o[N], sum = 0;
        for (int k = 0; k < N; k++) {
            float len = len_[k] * sizeT_;
            if (k < 2) len += 9.0f * sine()(mod_ + 0.5f * float(k));
            len = std::min(len, float(kLine - 2));
            if (k >= 2) { o[k] = line_[k][(pos_ - int(len)) & (kLine - 1)]; sum += o[k]; continue; }
            float rp = float(pos_) - len + float(kLine);
            const int i0 = int(rp);
            const float f = rp - float(i0);
            const float a = line_[k][i0 & (kLine - 1)], b = line_[k][(i0 + 1) & (kLine - 1)];
            o[k] = a + (b - a) * f;
            sum += o[k];
        }
        const float house = sum * (2.0f / N);
        for (int k = 0; k < N; k++) {
            float v = o[k] - house;                                       // Householder mixing: lossless before fb
            lp_[k] += dampA_ * (v - lp_[k]);
            hpz_[k] += hpA_ * (lp_[k] - hpz_[k]);
            v = (lp_[k] - hpz_[k] * 0.35f) * fb_[k];
            v = clampf(v, -4.0f, 4.0f);
            line_[k][pos_] = v + (k & 1 ? rr : l) * 0.45f + 1e-18f;
        }
        pos_ = (pos_ + 1) & (kLine - 1);
        outL = (o[0] - o[2] + o[4] - o[6]) * 0.55f;
        outR = (o[1] - o[3] + o[5] - o[7]) * 0.55f;
    }
private:
    gc::Twin<float> line_[N], diff_[8], preL_, preR_;      // two copies: a preset pick swaps them, it wipes nothing
    float fs_ = 44100, len_[N] = {}, fb_[N] = {}, lp_[N] = {}, hpz_[N] = {}, dampA_ = 0.5f, hpA_ = 0.02f, sizeT_ = 1, preN_ = 1, mod_ = 0;
    int dl_[8] = {}, pos_ = 0, dpos_ = 0, ppos_ = 0;
};

class Fx {
public:
    static constexpr int kEcho = 1 << 19, kShat = 1 << 14;
    Fx() {
        el_.assign(kEcho, 0); er_.assign(kEcho, 0); sl_.assign(kShat, 0); sr_.assign(kShat, 0);
        abyssRv_.alloc(); hallRv_.alloc();
    }
    void prepare(float fs) {
        fs_ = fs;
        abyssRv_.prepare(fs, 1.0f); hallRv_.prepare(fs, 0.72f);
        const float g = std::tan(3.14159265f * 120.0f / fs);
        k_ = 1.41421356f; a1_ = 1.0f / (1.0f + g * (g + k_)); a2_ = g * a1_; a3_ = g * a2_;
        dcR_ = 1.0f - kTau * 6.0f / fs;
        clear();
    }
    // once a block, before run()
    void tend(int n) { el_.tend(n); er_.tend(n); sl_.tend(n); sr_.tend(n); abyssRv_.tend(n); hallRv_.tend(n); }
    void clear() {
        el_.clear(); er_.clear();
        sl_.clear(); sr_.clear();
        abyssRv_.clear(); hallRv_.clear();
        std::memset(xo_, 0, sizeof xo_);
        for (auto& v : ap_) for (float& x : v) x = 0;
        sideHp_[0] = sideHp_[1] = 0;
        fbL_ = fbR_ = elp_[0] = elp_[1] = ehp_[0] = ehp_[1] = 0;
        cFbL_ = cFbR_ = 0; wav_[0].clear(); wav_[1].clear(); dcl_.clear(); dcr_.clear(); tl_ = tr_ = 0; wl_.clear(); wr_.clear();
        epos_ = spos_ = 0; echoNow_ = -1; phase_ = 0; wphase_ = 0; flut_ = 0; flutT_ = 0; wowPh_ = 0;
        pkLeft_ = 0; pkLen_ = 1; stut_ = false; holdL_ = holdR_ = 0; holdPh_ = 1; dsStep_ = 1; gate_ = gateT_ = 1; follow_ = 0;
        rng_.seed(9931);
        for (float& x : sm_) x = 0;
        snap_ = true;
    }
    void set(const FxSet& s, float dt) {
        tgt_ = s;
        const float k = snap_ ? 1.0f : 1.0f - std::exp(-dt / 0.05f);
        auto sm = [&](int i, float v) { sm_[i] += k * (v - sm_[i]); return sm_[i]; };
        sh_ = sm(0, s.shatter); rot_ = sm(1, s.rot); circ_ = sm(2, s.circle); ab_ = sm(3, clampf(s.abyss + 0.35f * s.dread, 0, 1));
        hall_ = sm(4, clampf(s.hall + 0.2f * s.dread, 0, 1)); width_ = sm(5, s.width); tone_ = sm(6, s.tone); weight_ = sm(7, s.weight);
        rep_ = sm(8, clampf(s.repeats * 0.9f + 0.05f * s.dread, 0, 0.93f));
        snap_ = false;
        lz_.run(dt * (0.3f + s.chaos * 1.5f));
        lz2_.run(dt * 0.17f);
        // Rot
        rotDrive_ = 1.0f + rot_ * rot_ * 11.0f * (1.0f + 0.9f * s.chaos * lz_.nx());
        rotComp_ = 1.0f / (1.0f + 0.45f * rot_ * rot_ * 4.0f);
        lowDrive_ = 1.0f + rot_ * 1.3f;
        // Shatter wave: a band that sweeps
        waveA_ = s.wave;
        wphase_ += s.waveHz * dt; wphase_ -= std::floor(wphase_);
        const float wf = 900.0f * pow2fast(2.2f * sine()(wphase_) + 0.4f * lz2_.nx());
        wav_[0].set(wf, 2.0f, fs_); wav_[1].set(wf * 1.19f, 2.0f, fs_);
        // Circle
        phase_ += s.cRate * dt; phase_ -= std::floor(phase_);
        flutT_ += dt;
        if (flutT_ > 0.07f) { flutT_ = 0; flutTo_ = rng_.bi(); }
        flut_ += (flutTo_ - flut_) * 0.2f;
        for (int ch = 0; ch < 2; ch++) {
            const float lfo = sine()(phase_ + ch * 0.25f) * s.cDepth + flut_ * s.flutter * 0.7f;
            const float f = 500.0f * pow2fast(2.3f * lfo);
            const float t = std::tan(3.14159265f * clampf(f, 40.0f, fs_ * 0.4f) / fs_);
            apC_[ch] = (t - 1.0f) / (t + 1.0f);
        }
        cFeed_ = s.cFeed * 0.75f;
        // Abyss
        const float want = clampf(s.echoSec * fs_, 64.0f, float(kEcho - 1024));
        echoT_ = want;
        if (echoNow_ < 0) echoNow_ = want;
        eDamp_ = onepole(700.0f * pow2fast(3.6f * (1.0f - s.aDark)), fs_);
        eHp_ = onepole(160.0f, fs_);
        abyssRv_.set(0.45f + 0.55f * s.aSize, 1.5f + 19.0f * s.aSize * s.aSize * (0.35f + 0.65f * ab_) + 2.0f * s.dread, 0.35f + 0.6f * s.aDark, 0.03f);
        hallRv_.set(s.hSize, 0.6f + 5.0f * s.hSize, s.damp, s.pre);
        // weight and tone
        lowGain_ = pow2fast(weight_ * 1.0f);
        toneA_ = onepole(1500.0f, fs_);
        sideA_ = onepole(140.0f, fs_);
        // Shatter packets
        pkLen_ = std::max(64, int(s.grain * fs_));
        crush_ = s.crush;
        bits_ = s.bits; noise_ = s.noise; mode_ = s.rotMode;
    }

    void run(float& L, float& R, float subMono) {
        // ---- split -----------------------------------------------------------------------------------------------------------
        float lowL = lr4(L, 0, 0), lowR = lr4(R, 1, 0), hiL = lr4(L, 0, 1), hiR = lr4(R, 1, 1);
        float low = 0.5f * (lowL + lowR);
        low = soft(low * lowDrive_ * 0.8f) / (0.8f * lowDrive_) * (1.0f + 0.12f * rot_) * lowGain_ * 1.0f;
        // ---- Shatter ---------------------------------------------------------------------------------------------------------
        if (sh_ > 0.001f) shatter(hiL, hiR);
        else { sl_[spos_] = hiL; sr_[spos_] = hiR; spos_ = (spos_ + 1) & (kShat - 1); }
        // ---- Rot -------------------------------------------------------------------------------------------------------------
        const float env = std::max(std::fabs(hiL), std::fabs(hiR));
        follow_ += (env > follow_ ? 0.01f : 0.0005f) * (env - follow_);
        if (rot_ > 0.001f || bits_ > 0.001f) {
            const float n = rng_.bi() * noise_ * rot_ * rot_ * follow_ * 0.8f;
            float l = hiL + n, r = hiR - n * 0.6f;
            if (mode_ == 1) {                                            // fold
                const float d = 1.0f + rot_ * rot_ * 4.0f;
                l = sine()(l * d * 0.16f) * 1.1f * rotComp_ * 1.4f / std::sqrt(d); r = sine()(r * d * 0.16f) * 1.1f * rotComp_ * 1.4f / std::sqrt(d);
            } else {
                const float bias = 0.12f * rot_;
                l = (soft(l * rotDrive_ + bias) - soft(bias)) / (0.4f + 0.6f * rotDrive_) * 1.3f;
                r = (soft(r * rotDrive_ + bias) - soft(bias)) / (0.4f + 0.6f * rotDrive_) * 1.3f;
            }
            float steps = 0;
            if (mode_ == 2) steps = 2.0f + 80.0f * (1.0f - rot_) * (1.0f - rot_);
            if (bits_ > 0.001f) { const float b = 2.0f + 250.0f * (1.0f - bits_) * (1.0f - bits_) * (1.0f - bits_); steps = steps > 0 ? std::min(steps, b) : b; }
            if (steps > 0) { l = std::floor(l * steps + 0.5f) / steps; r = std::floor(r * steps + 0.5f) / steps; }
            const float wet = mode_ == 2 || bits_ > 0.001f ? 1.0f : clampf(rot_ * 6.0f, 0, 1);
            hiL += (l - hiL) * wet; hiR += (r - hiR) * wet;
        }
        // ---- Circle: six all-passes a side, with feedback ----------------------------------------------------------------------
        if (circ_ > 0.001f) {
            float a = hiL + cFbL_ * cFeed_ * circ_, b = hiR + cFbR_ * cFeed_ * circ_;
            a = soft(a * 0.5f) * 2.0f; b = soft(b * 0.5f) * 2.0f;
            for (int s = 0; s < 6; s++) {
                const float ya = apC_[0] * a + ap_[0][s]; ap_[0][s] = a - apC_[0] * ya; a = ya;
                const float yb = apC_[1] * b + ap_[1][s]; ap_[1][s] = b - apC_[1] * yb; b = yb;
            }
            cFbL_ = a; cFbR_ = b;
            const float norm = 1.0f / (1.0f + 0.35f * circ_);
            hiL = (hiL + circ_ * a) * norm; hiR = (hiR + circ_ * b) * norm;
        }
        // ---- Abyss: ping-pong echo into a long dark reverb -----------------------------------------------------------------------
        echoNow_ += (echoT_ - echoNow_) * 0.00012f;
        float rp = float(epos_) - echoNow_ + float(kEcho);
        const int i0 = int(rp);
        const float f = rp - float(i0);
        const float dl = el_[i0 & (kEcho - 1)] + (el_[(i0 + 1) & (kEcho - 1)] - el_[i0 & (kEcho - 1)]) * f;
        const float dr = er_[i0 & (kEcho - 1)] + (er_[(i0 + 1) & (kEcho - 1)] - er_[i0 & (kEcho - 1)]) * f;
        const float send = ab_ > 0.001f ? std::min(1.0f, ab_ * 1.4f) : 0.0f;
        {
            float a = hiL * send * 0.55f + dr * rep_, b = hiR * send * 0.55f + dl * rep_;
            elp_[0] += eDamp_ * (a - elp_[0]); elp_[1] += eDamp_ * (b - elp_[1]);
            ehp_[0] += eHp_ * (elp_[0] - ehp_[0]); ehp_[1] += eHp_ * (elp_[1] - ehp_[1]);
            el_[epos_] = soft((elp_[0] - ehp_[0] * 0.5f) * 0.8f) * 1.25f + 1e-18f;
            er_[epos_] = soft((elp_[1] - ehp_[1] * 0.5f) * 0.8f) * 1.25f + 1e-18f;
            epos_ = (epos_ + 1) & (kEcho - 1);
        }
        float vl, vr;
        abyssRv_.run(hiL * send * 0.4f + dl * 0.5f * send, hiR * send * 0.4f + dr * 0.5f * send, vl, vr);
        float ml = hiL * (1.0f - 0.25f * ab_) + (dl * 0.75f + vl) * ab_, mr = hiR * (1.0f - 0.25f * ab_) + (dr * 0.75f + vr) * ab_;
        // ---- Hall --------------------------------------------------------------------------------------------------------------
        float hl, hr;
        hallRv_.run(ml * hall_, mr * hall_, hl, hr);
        ml += hl * hall_ * 1.1f; mr += hr * hall_ * 1.1f;
        // ---- width and tone (the high band only) --------------------------------------------------------------------------------
        const float mid = 0.5f * (ml + mr);
        float side = 0.5f * (ml - mr) * width_;
        for (float& z : sideHp_) { z += sideA_ * (side - z); side -= z; }           // nothing wide below 120 Hz
        ml = mid + side; mr = mid - side;
        tl_ += toneA_ * (ml - tl_); tr_ += toneA_ * (mr - tr_);
        if (tone_ != 0) {
            const float lg = 1.0f - 0.45f * tone_, hg = 1.0f + 0.7f * tone_;
            ml = tl_ * lg + (ml - tl_) * hg; mr = tr_ * lg + (mr - tr_) * hg;
        }
        const float bass = low + subMono;
        L = dcl_.run(ml + bass, dcR_); R = dcr_.run(mr + bass, dcR_);
    }

    bool finite() const { return std::isfinite(fbL_ + tl_ + tr_ + cFbL_ + cFbR_ + elp_[0] + elp_[1]) && std::isfinite(dcl_.y1 + dcr_.y1); }

private:
    // Linkwitz-Riley 4th order: two cascaded Butterworth SVFs per band and channel
    float lr4(float x, int ch, int hi) {
        for (int stage = 0; stage < 2; stage++) {
            float* z = xo_[ch][hi][stage];
            const float v3 = x - z[1], v1 = a1_ * z[0] + a2_ * v3, v2 = z[1] + a2_ * z[0] + a3_ * v3;
            z[0] = 2 * v1 - z[0]; z[1] = 2 * v2 - z[1];
            x = hi ? x - k_ * v1 - v2 : v2;
        }
        return x;
    }
    void shatter(float& L, float& R) {
        sl_[spos_] = L; sr_[spos_] = R;
        if (--pkLeft_ <= 0) {
            pkLeft_ = int(float(pkLen_) * (0.5f + rng_.uni()));
            pkTotal_ = pkLeft_;
            const float u = rng_.uni();
            dsStep_ = 1.0f + rng_.uni() * rng_.uni() * crush_ * 40.0f * (0.25f + 1.5f * sh_ * sh_);      // worse all the way up
            stut_ = u < 0.1f + 0.35f * sh_;
            stutLen_ = std::max(32, int(float(pkLeft_) * (rng_.uni() < 0.5f ? 0.25f : 0.5f)));
            stutStart_ = (spos_ - stutLen_) & (kShat - 1); stutPos_ = 0;
            gateT_ = u > 0.95f - 0.22f * sh_ ? 0.0f : 1.0f;
        }
        float l = L, r = R;
        if (stut_) { const int i = (stutStart_ + stutPos_) & (kShat - 1); l = sl_[i]; r = sr_[i]; if (++stutPos_ >= stutLen_) stutPos_ = 0; }
        holdPh_ += 1.0f;
        if (holdPh_ >= dsStep_) { holdPh_ -= dsStep_; holdL_ = l; holdR_ = r; }
        l = holdL_; r = holdR_;
        gate_ += 0.02f * (gateT_ - gate_);
        l *= gate_; r *= gate_;
        if (waveA_ > 0.001f) { const float bl = wav_[0].band(l), br = wav_[1].band(r); l += (bl * 1.8f - l) * waveA_ * 0.65f; r += (br * 1.8f - r) * waveA_ * 0.65f; }
        const float m = sh_ < 0.5f ? sh_ * 2.0f : 1.0f;
        L += (l - L) * m; R += (r - R) * m;
        spos_ = (spos_ + 1) & (kShat - 1);
    }

    gc::Twin<float> el_, er_, sl_, sr_;
    Fdn abyssRv_, hallRv_;
    FxSet tgt_;
    float fs_ = 44100, a1_ = 0, a2_ = 0, a3_ = 0, k_ = 1.414f, dcR_ = 0.999f;
    float xo_[2][2][2][2] = {};
    float ap_[2][6] = {}, apC_[2] = {}, cFbL_ = 0, cFbR_ = 0, cFeed_ = 0, phase_ = 0, flut_ = 0, flutTo_ = 0, flutT_ = 0, wowPh_ = 0;
    float fbL_ = 0, fbR_ = 0, elp_[2] = {}, ehp_[2] = {}, eDamp_ = 0.5f, eHp_ = 0.02f, echoT_ = 1000, echoNow_ = -1;
    float sh_ = 0, rot_ = 0, circ_ = 0, ab_ = 0, hall_ = 0, width_ = 1, tone_ = 0, weight_ = 0, rep_ = 0, sm_[9] = {};
    float rotDrive_ = 1, rotComp_ = 1, lowDrive_ = 1, waveA_ = 0, wphase_ = 0, lowGain_ = 1, toneA_ = 0.2f, sideA_ = 0.02f, sideHp_[2] = {}, tl_ = 0, tr_ = 0;
    float crush_ = 0.5f, bits_ = 0, noise_ = 0, holdL_ = 0, holdR_ = 0, holdPh_ = 1, dsStep_ = 1, gate_ = 1, gateT_ = 1, follow_ = 0;
    int mode_ = 0, epos_ = 0, spos_ = 0, pkLeft_ = 0, pkLen_ = 4000, pkTotal_ = 0, stutLen_ = 1000, stutStart_ = 0, stutPos_ = 0;
    bool stut_ = false, snap_ = true;
    Lorenz lz_, lz2_;
    Rng rng_;
    Svf wav_[2], wl_, wr_;
    Dc dcl_, dcr_;
};

}  // namespace gl
