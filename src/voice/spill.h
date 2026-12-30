// voice/spill.h - SPILL: the resonator's note runs on into a second body. Behind the loop (never back into it) sit ringing
// combs and a few tones that follow the voice's level; the knob walks through four bodies, none with octaves:
//     odd harmonics (3 5 7 9, hollow)  >  bell (2.35 3.42 4.28 5.78)  >  gong (2.71 3.82 4.66 6.49)  >  bar (3.70 4.89 5.76 8.40)
// Eugene 2026-12-25: "only odd metallic comb stuff", enriching, never thinning; pitch stable, no slide; an even knob.
//  * ADDED to the full voice, so nothing of it gets thinner; a notch at f0 keeps the note itself where it is.
//  * Each body has FIXED ratios; the knob only crossfades neighbours (equal power). Nothing slides.
//  * bell / gong / bar = a delay folded like a hairpin whose halves leak into each other at three places (the middle one
//    with the opposite sign: without that the tones slid down). Odd = one delay of half a period, inverted.
//  * The odd tones lock onto the phase of the harmonic that is already there (free-running ones cancelled it).
//  * kWarp: the knob rescaled so each 10 % makes the same measured change (loudness spectra, 42 bands, his preset + a saw).
// (The first SPILL, 2026-12-24, folded the bucket chain INSIDE the loop: hot spots at 51 / 78 % and gaps - a loop only rings
// where the exciter feeds it. In git: c993571.)
// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace excite {

// four floats at once (GCC / clang vectors: SSE and NEON): SPILL's four tones
typedef float F4 __attribute__((vector_size(16)));
typedef int32_t I4 __attribute__((vector_size(16)));
inline F4 load4(const float* p) { F4 v; std::memcpy(&v, p, 16); return v; }
inline void store4(float* p, F4 v) { std::memcpy(p, &v, 16); }
inline F4 rsqrt4(F4 x)                                       // 1 / sqrt(x), x > 0: within 3e-7
{
    I4 i; std::memcpy(&i, &x, 16); i = 0x5f3759df - (i >> 1);
    F4 y; std::memcpy(&y, &i, 16);
    const F4 h = 0.5f * x;
    y = y * (1.5f - h * y * y); y = y * (1.5f - h * y * y); return y * (1.5f - h * y * y);
}
inline void sincos4(F4 w, F4& s, F4& c)                      // w in 0..pi: series at w / 4, doubled twice
{
    const F4 x = 0.25f * w, z = x * x;
    s = x * (1.0f - z * (1.0f / 6.0f - z * (1.0f / 120.0f - z * (1.0f / 5040.0f - z * (1.0f / 362880.0f)))));
    F4 v = z * (0.5f - z * (1.0f / 24.0f - z * (1.0f / 720.0f - z * (1.0f / 40320.0f))));      // 1 - cos
    for (int k = 0; k < 2; ++k) { const F4 s2 = 2.0f * s * (1.0f - v); v = 2.0f * s * s; s = s2; }
    c = 1.0f - v;
}

class Spill
{
public:
    static constexpr int kBodies = 4, kTones = 4;            // odd, bell, gong, bar
    static double ratio(int body, int i) { return tab().ratio[body][i]; }

    void prepare(double sr)
    {
        sr_ = sr; fc_ = 0.0;
        const double longest = 0.38 * tab().stretch[kBodies - 1] * sr / kLowest + 4.0;
        n_ = 256; while (n_ < longest) n_ <<= 1;
        for (auto& s : slot_) s.mem.assign((size_t)(4 * n_), 0.0f);
        k5ms_ = (float)(1.0 - std::exp(-1.0 / (0.005 * sr))); k10ms_ = (float)(1.0 - std::exp(-1.0 / (0.010 * sr)));
        kp_ = (float)(1.0 - std::exp(-1.0 / (0.004 * sr)));
        reset();
    }
    void reset()
    {
        static constexpr float ph0[2][kTones] = { { 0.0f, 0.3f, 0.6f, 0.1f }, { 0.2f, 0.5f, 0.8f, 0.4f } };
        for (int q = 0; q < 2; ++q)
        {
            Slot& s = slot_[q]; clear(s); s.body = q; s.amp = s.ampT = 0.0f;
            for (int i = 0; i < kTones; ++i) { s.co[i] = std::cos(6.2831853f * ph0[q][i]); s.si[i] = std::sin(6.2831853f * ph0[q][i]); }
        }
        restart();
    }
    void restart() { for (auto& s : slot_) clear(s); e1_ = e2_ = 0.0f; fresh_ = jump_ = true; on_ = false; }   // a note from silence
    void jump() { jump_ = true; }                            // a steal's silent moment: the new pitch at once
    bool on() const { return on_; }

    // every 16 samples. amount, level 0..; f0 = what the loop really rings at
    void control(float amount, float level, double f0)
    {
        float want[kBodies] = {};
        if (amount > 0.0f && level > 0.0f)
        {
            const double x = 20.0 * std::min(1.0, (double)amount); const int j = std::min(19, (int)x);
            const double p = kBodies * (kWarp[j] + (x - j) * (kWarp[j + 1] - kWarp[j])); const int b = std::min(kBodies - 1, (int)p);
            want[b] = level * (float)std::sin(0.5 * M_PI * (p - b));
            if (b > 0) want[b - 1] = level * (float)std::cos(0.5 * M_PI * (p - b));
        }
        else if (!on_) { fresh_ = false; e1_ = e2_ = 0.0f; return; }
        on_ = false;
        for (int q = 0; q < 2; ++q)
        {   // neighbours never share a slot (even / odd bodies); a slot changes its body only once it has faded out
            Slot& s = slot_[q];
            const int b = want[q + 2] > 0.0f ? q + 2 : want[q] > 0.0f ? q : s.body;
            if (b != s.body && s.amp <= 0.0f) { clear(s); s.body = b; s.snap = true; }
            s.ampT = b == s.body ? want[b] : 0.0f;
            if (fresh_) s.amp = s.ampT;
            else if (s.ampT <= 0.0f && s.amp < 1e-3f * std::max(1.0f, level)) s.amp = 0.0f;
            if (s.amp <= 0.0f && s.ampT <= 0.0f && b == s.body) { s.run = false; continue; }
            if (!s.run) { clear(s); s.run = true; s.snap = true; }
            on_ = true;
            // a card taken for another key: the old key's ring must not go on in the new tuning (a click). Start empty, and
            // let the loop settle on the new pitch for ~12 ms first
            if (jump_ && !fresh_) { clear(s); s.run = true; s.amp = 0.0f; s.hold = (int)(0.012 * sr_ / 16.0); }
            if (s.hold > 0) { --s.hold; s.ampT = 0.0f; }
            tune(s, f0, s.snap || jump_);
            s.snap = false;
        }
        fresh_ = jump_ = false;
        if (std::fabs(f0 - fc_) <= 1e-4 * fc_) return;       // (the drift moves f0 all the time: a filter 0.2 ct off is the same filter)
        fc_ = f0;
        const double w = 2.0 * M_PI * std::min(f0, 0.45 * sr_) / sr_, al = std::sin(w) / 3.0;      // the notch, Q 1.5
        n0_ = (float)(1.0 / (1.0 + al)); n1_ = (float)(-2.0 * std::cos(w) / (1.0 + al)); n2_ = (float)((1.0 - al) / (1.0 + al));
        ke_ = (float)(1.0 - std::exp(-1.0 / (sr_ * std::max(0.006, 1.2 / f0))));
        kd_ = (float)(1.0 - std::exp(-2.0 * M_PI * std::min(40.0, 0.1 * f0) / sr_));
    }
    // what is added to the voice x
    float tick(float x)
    {
        e1_ += ke_ * (x * x - e1_); e2_ += ke_ * (e1_ - e2_);
        const float env = 1.414f * std::sqrt(e2_ + 1e-20f);
        float o = 0.0f;
        for (Slot& s : slot_)
        {
            if (!s.run) continue;
            s.amp += k5ms_ * (s.ampT - s.amp);
            const float c = s.combG * (s.body == 0 ? single(s, x) : folded(s, x));
            const float q = n0_ * c + s.z1; s.z1 = n1_ * (c - q) + s.z2; s.z2 = n0_ * c - n2_ * q;
            float t = 0.0f;
            const F4 rc = load4(s.rc), rs = load4(s.rs), c0 = load4(s.co), s0 = load4(s.si), co = c0 * rc - s0 * rs, si = s0 * rc + c0 * rs;
            store4(s.co, co); store4(s.si, si);
            F4 tv;
            if (s.body == 0)
            {   // in step with the harmonic that is there
                F4 i1 = load4(i1_), q1 = load4(q1_), i2 = load4(i2_), q2 = load4(q2_), u1 = load4(u1_), v1 = load4(v1_), u2 = load4(u2_), v2 = load4(v2_);
                i1 += kd_ * (2.0f * x * co - i1); q1 += kd_ * (2.0f * x * si - q1);
                i2 += kd_ * (i1 - i2); q2 += kd_ * (q1 - q2);
                const F4 A = i2 + 0.03f * env, B = q2;
                // (its direction eased twice over ~4 ms: a harmonic fading through nothing comes back turned round, and
                // the tone jumped with it - a click, Eugene's FM Chord Monster)
                const F4 n = rsqrt4(A * A + B * B + 1e-12f);
                u1 += kp_ * (A * n - u1); v1 += kp_ * (B * n - v1);
                u2 += kp_ * (u1 - u2); v2 += kp_ * (v1 - v2);
                store4(i1_, i1); store4(q1_, q1); store4(i2_, i2); store4(q2_, q2); store4(u1_, u1); store4(v1_, v1); store4(u2_, u2); store4(v2_, v2);
                tv = load4(s.g) * (u2 * co + v2 * si);
            }
            else tv = load4(s.g) * si;
            t = tv[0] + tv[1] + tv[2] + tv[3];
            o += s.amp * (1.4f * q + 1.3f * env * t);
        }
        return o;
    }

private:
    static constexpr double kLowest = 20.0;                  // Hz: the lowest note the combs are long enough for
    static constexpr double kAt[3] = { 0.13, 0.47, 0.85 };   // where the halves leak (uneven: no common echo)
    static constexpr double kFold[kBodies] = { 0.0, 0.45, 0.60, 0.84 };
    static constexpr float kG = 0.75f;                       // the combs' ring
    static constexpr double kWarp[21] = { 0, .024, .053, .096, .188, .263, .314, .365, .413, .454, .486, .523, .566, .619, .674, .721, .783, .850, .913, .964, 1 };

    struct Slot
    {
        std::vector<float> mem;                              // four delay pieces, side by side
        int body = 0, w = 0; bool run = false, snap = true, dirty = false;
        int hold = 0; float amp = 0, ampT = 0, s = 0, combG = 0, fb = 0, z1 = 0, z2 = 0;
        double len[4] = { 4, 4, 4, 4 }, lenT[4] = { 4, 4, 4, 4 };
        float co[kTones] = {}, si[kTones] = {}, rc[kTones] = {}, rs[kTones] = {}, g[kTones] = {};
    };
    struct Tab { double stretch[kBodies], ratio[kBodies][kTones]; };

    // the folded delay's phase lag at u (rad over its length), and its slope; and where the lag is t
    static double lag(double u, double sa, double& d)
    {
        double x = u * (1.0 - kAt[2]); d = 1.0 - kAt[2];
        for (int j = 2; j >= 0; --j)
        {
            const double s = j == 1 ? -sa : sa, c = std::cos(x), n = std::sin(x), q = kAt[j] - (j ? kAt[j - 1] : 0.0);
            d *= (1.0 - s * s) / (1.0 + 2.0 * s * c + s * s);
            x -= 2.0 * std::atan2(s * n, 1.0 + s * c);
            x += u * q; d += q;
        }
        return x;
    }
    static double solve(double t, double s)
    {
        double lo = 0.0, hi = 400.0, u = t, d;
        for (int i = 0; i < 60; ++i)
        {
            const double f = lag(u, s, d) - t; (f < 0.0 ? lo : hi) = u;
            double n = u - f / d; if (!(n > lo && n < hi)) n = 0.5 * (lo + hi);
            const bool done = std::fabs(n - u) < 1e-9; u = n;
            if (done) break;
        }
        return u;
    }
    static const Tab& tab()                                  // (first use: prepare, off the audio thread)
    {
        static const Tab t = [] {
            Tab r{}; r.stretch[0] = 0.5; for (int i = 0; i < kTones; ++i) r.ratio[0][i] = 3.0 + 2.0 * i;
            for (int b = 1; b < kBodies; ++b)
            {
                const double s = std::sin(kFold[b]), u0 = solve(2.0 * M_PI, s);
                r.stretch[b] = u0 / (2.0 * M_PI);
                for (int i = 0; i < kTones; ++i) r.ratio[b][i] = solve(2.0 * M_PI * (i + 2), s) / u0;
            }
            return r;
        }();
        return t;
    }

    void clear(Slot& s)
    {
        if (s.dirty) std::fill(s.mem.begin(), s.mem.end(), 0.0f);
        s.dirty = false; s.run = false; s.hold = 0; s.fb = s.z1 = s.z2 = 0.0f;
        if (s.body == 0) for (int i = 0; i < kTones; ++i) i1_[i] = i2_[i] = q1_[i] = q2_[i] = u1_[i] = u2_[i] = v1_[i] = v2_[i] = 0.0f;
    }
    void tune(Slot& s, double f0, bool snap)
    {
        const Tab& t = tab(); const int b = s.body;
        const double T = t.stretch[b] * sr_ / f0;
        const double part[4] = { b ? kAt[0] : 1.0, kAt[1] - kAt[0], kAt[2] - kAt[1], 1.0 - kAt[2] };
        const double shortest = T * part[0];
        s.dirty = true;
        for (int i = 0; i < 4; ++i) { s.lenT[i] = std::clamp(part[i] * T, 2.0, (double)(n_ - 4)); if (snap) s.len[i] = s.lenT[i]; }
        s.s = (float)std::sin(kFold[b]);
        s.combG = (float)std::clamp(shortest - 2.0, 0.0, 1.0);   // (a piece under 3 samples cannot be in tune: tones only)
        static constexpr float gOdd[kTones] = { .46f, .34f, .25f, .18f }, gMetal[kTones] = { .47f, .34f, .22f, .14f };
        float w[kTones];
        for (int i = 0; i < kTones; ++i)
        {
            const double f = f0 * t.ratio[b][i];
            s.g[i] = (b ? gMetal[i] : gOdd[i]) * (float)std::clamp((14000.0 - f) / 6000.0, 0.0, 1.0);
            w[i] = (float)(2.0 * M_PI * std::min(f, 0.5 * sr_) / sr_);   // (silent up there)
            const float m = 1.5f - 0.5f * (s.co[i] * s.co[i] + s.si[i] * s.si[i]);      // (the rotors stay on the circle)
            s.co[i] *= m; s.si[i] *= m;
        }
        F4 rs, rc; sincos4(load4(w), rs, rc); store4(s.rs, rs); store4(s.rc, rc);
    }
    float read(const Slot& s, int line) const                // Hermite
    {
        const double p = s.len[line]; const int n = (int)p, m = n_ - 1; const float f = (float)(p - n);
        const float* v = s.mem.data() + line * n_;
        const float a = v[(s.w - n + 1) & m], c = v[(s.w - n) & m], d = v[(s.w - n - 1) & m], e = v[(s.w - n - 2) & m];
        const float c1 = 0.5f * (d - a), c2 = a - 2.5f * c + 2.0f * d - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (c - d);
        return ((c3 * f + c2) * f + c1) * f + c;
    }
    // both combs: 1 on their resonances, about -0.14 between them
    float single(Slot& s, float x)
    {
        s.len[0] += k10ms_ * (s.lenT[0] - s.len[0]);
        const float y = read(s, 0);
        s.mem[(size_t)s.w] = (1.0f - kG) * x - kG * y; s.w = (s.w + 1) & (n_ - 1);
        return -y;
    }
    float folded(Slot& s, float x)
    {
        for (int i = 0; i < 4; ++i) s.len[i] += k10ms_ * (s.lenT[i] - s.len[i]);
        const float o = read(s, 0), u1 = read(s, 1), u2 = read(s, 2), u3 = read(s, 3), a = s.s;
        const float v1 = o - a * u1, y1 = a * v1 + u1, v2 = v1 + a * u2, y2 = u2 - a * v2, v3 = v2 - a * u3, y3 = a * v3 + u3;
        float* v = s.mem.data() + s.w;
        v[0] = (1.0f - kG) * x + kG * y1; v[n_] = y2; v[2 * n_] = y3; v[3 * n_] = v3; s.w = (s.w + 1) & (n_ - 1);
        return y1;
    }

    Slot slot_[2];
    double sr_ = 48000.0, fc_ = 0.0; int n_ = 256;                // fc_: the note the notch is set for
    float i1_[kTones] = {}, q1_[kTones] = {}, i2_[kTones] = {}, q2_[kTones] = {}, u1_[kTones] = {}, u2_[kTones] = {}, v1_[kTones] = {}, v2_[kTones] = {};
    float e1_ = 0, e2_ = 0, ke_ = 0, kd_ = 0, n0_ = 1, n1_ = 0, n2_ = 0, k5ms_ = 0.004f, k10ms_ = 0.002f, kp_ = 0.006f;
    bool on_ = false, fresh_ = true, jump_ = true;
};

} // namespace excite
