// osc.h - the exciter oscillator: PolyBLEP helpers, half-band decimators, MorphOsc (shape morph, WARP / SYNC / FOLD)
// (split out of voice.h, 2026-12-13: verbatim)
// SPDX-License-Identifier: MIT
#pragma once
#include "settings.h"

namespace excite {

// PolyBLEP residual
inline float blep(float t, float dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}

// sin(2 pi t), t in turns (any value): a Taylor series to x^9 on a quarter turn, |error| < 2e-6. For the oversampled
// oscillator (4 x 2 x 16 calls per sample when every card warps / folds: std::sin is the cost there)
inline float sinTurns(float t)
{
    t -= std::floor(t + 0.5f);                                     // -0.5 .. 0.5
    if (t > 0.25f) t = 0.5f - t; else if (t < -0.25f) t = -0.5f - t;
    const float x = 2.0f * kPi * t, x2 = x * x;
    return x * (1.0f + x2 * (-1.0f / 6.0f + x2 * (1.0f / 120.0f + x2 * (-1.0f / 5040.0f + x2 * (1.0f / 362880.0f)))));
}

// Half-band decimators (by 2), Kaiser-windowed sinc, linear phase. Every other tap is zero, so a pair of inputs costs
// (N + 1) / 4 multiplies. Designed for the exciter's 4x oversampling (192 -> 96 -> 48 kHz at 48 kHz):
//  Hb19 (192 -> 96): flat to 19 kHz (+-0.003 dB), -74 dB from 77 kHz (what would fold onto 0..19 kHz)
//  Hb47 (96 -> 48):  flat to 19 kHz (+-0.002 dB), -75 dB from 29 kHz (folds onto 19..24 kHz at most: inaudible)
struct Hb19 { static constexpr int N = 19; static constexpr float c = 0.500074797f;
              static constexpr float k[5] = { 3.058421694e-01f, -7.333011292e-02f, 2.155883383e-02f, -4.318100941e-03f, 2.098121827e-04f }; };
struct Hb47 { static constexpr int N = 47; static constexpr float c = 0.499995791f;
              static constexpr float k[12] = { 3.162130929e-01f, -9.996198914e-02f, 5.388201098e-02f, -3.267446871e-02f, 2.030793301e-02f, -1.242161788e-02f,
                                               7.283419502e-03f, -3.996598404e-03f, 1.991983617e-03f, -8.594664140e-04f, 2.894138483e-04f, -5.160865181e-05f }; };
template <class C>
class HalfbandDown
{
public:
    static constexpr int kC = (C::N - 1) / 2, kK = (C::N + 1) / 4;    // centre tap (the delay, in input samples), pairs
    void reset() { std::memset(e_, 0, sizeof e_); std::memset(o_, 0, sizeof o_); pe_ = po_ = 0; }
    // two inputs -> one output. Polyphase: the taps either side of the centre all fall on the newer inputs (a line of
    // 2 kK), the centre on an older one kK - 1 pairs back (a ring of kK)
    float process(float older, float newer)
    {
        if (--pe_ < 0) pe_ = 2 * kK - 1;
        e_[pe_] = e_[pe_ + 2 * kK] = newer;                              // mirrored: one window, no wrap
        const float* h = e_ + pe_;                                       // h[j] = the newer input j pairs ago
        o_[po_] = older;
        if (++po_ >= kK) po_ = 0;
        float y0 = C::c * o_[po_], y1 = 0.0f;                            // (two sums: half the add latency chain)
        for (int i = 0; i < kK; i += 2)
        {
            y0 += C::k[i] * (h[kK - 1 - i] + h[kK + i]);
            if (i + 1 < kK) y1 += C::k[i + 1] * (h[kK - 2 - i] + h[kK + 1 + i]);
        }
        return y0 + y1;
    }
private:
    float e_[4 * kK] = {}, o_[kK] = {};
    int pe_ = 0, po_ = 0;
};

// One phase, four shapes, continuous morph 0..3 (sine, triangle, saw, square). Band-limited where it matters.
// v0.7: WARP / SYNC / FOLD on any shape (see process(morph, warp, sync, fold)); all three at 0 = the original
// oscillator, sample for sample (process(morph), untouched).
class MorphOsc
{
public:
    void setSampleRate(double sr)
    {
        sr_ = (float)sr;
        holdLen_ = std::max(1, (int)(0.1 * sr));                      // the oversampled path stays 100 ms after the amounts reach 0
        xfStep_ = 1.0f / std::max(1.0f, 0.005f * sr_);                // 5 ms crossfades between the two paths
        kSm_ = 1.0f - std::exp(-1.0f / (0.002f * sr_));               // the amounts: 2 ms smoothing (routings move per 16 samples)
        kLead_ = 1.0f - std::exp(-1.0f / (0.002f * sr_));
    }
    void setFrequency(float hz) { inc_ = mpc::clamp(hz / sr_, 0.0f, 0.45f); }
    void reset(float ph = 0.0f) { ph_ = ph - std::floor(ph); os_ = false; fresh_ = true; xf_ = 0.0f; hold_ = 0; sW_ = sS_ = sF_ = 0.0f; }

    // WARP / SYNC / FOLD (0..1 each), applied in this order to the SHAPE morph:
    //  WARP: the phase is bent - the first half of a cycle squeezed into b = 0.5 .. 0.02 of it, the second half stretched.
    //        Square: pulse width 50 .. 2 % (PWM); triangle: skews to a saw; sine: Casio CZ-style phase distortion.
    //  SYNC: hard sync. The (warped) wave runs at 1x .. 8x the note (exponential: 33 % = x2, 67 % = x4) and restarts on
    //        every cycle of the note, so the pitch stays the note's and the ratio sweeps a formant through its harmonics.
    //  FOLD: a sine wavefolder, sin(pi/2 g x), gain 1 .. 7.5 (faded in over the first 20 %). A square barely changes:
    //        two levels fold to two levels, only their height moves (through silence at g = 2, 4, 6: ~15, 46, 77 %; at
    //        8 it would end silent, hence 7.5) - expected, folding needs slopes (sine, triangle, saw).
    // These make hard edges and harmonics far above Nyquist, so with any amount > 0 the oscillator runs 4x oversampled
    // (polyBLEP steps at 192 kHz, every jump - sync restarts included - then two half-band decimators). All at 0: the
    // exact original path. Between the two: the oversampled one is kept 100 ms after the amounts reach 0 (an LFO
    // through 0 does not toggle it), then a 5 ms crossfade; it leads in phase by the decimators' delay, so the two
    // paths line up and the crossfade cannot comb.
    float process(float morph, float warp, float sync, float fold)
    {
        const bool want = warp > 0.0f || sync > 0.0f || fold > 0.0f;
        if (!os_ && !want) { fresh_ = false; return process(morph); }   // the original oscillator, exactly
        tW_ = warp; tS_ = sync; tF_ = fold;
        if (want) { if (!os_) start(morph); hold_ = holdLen_; }
        else if (hold_ > 0) --hold_;
        fresh_ = false;
        auto smooth = [this](float& x, float to) { x += kSm_ * (to - x); if (std::fabs(to - x) < 1e-6f) x = to; };   // (settles exactly)
        smooth(sW_, tW_); smooth(sS_, tS_); smooth(sF_, tF_);
        lead_ += kLead_ * (kLatency * inc_ - lead_);
        const float yo = renderOs(morph, ph_);
        xf_ = hold_ > 0 ? std::min(1.0f, xf_ + xfStep_) : std::max(0.0f, xf_ - xfStep_);
        float y;
        if (xf_ >= 1.0f) { ph_ += inc_; if (ph_ >= 1.0f) ph_ -= 1.0f; y = yo; }   // (the phase as process(morph) moves it)
        else { const float yd = process(morph); y = yd + xf_ * (yo - yd); }
        if (hold_ == 0 && xf_ <= 0.0f) { os_ = false; sW_ = sS_ = sF_ = 0.0f; }
        return y;
    }
    bool oversampling() const { return os_; }
    // a sample nobody hears (the exciter's envelope is idle): the phase moves on exactly as process() moves it, nothing
    // is computed, and the 4x path starts afresh (primed, at full weight) when the envelope opens again - a plucked
    // card rings for seconds on an exciter that sounded for 40 ms
    void skip()
    {
        ph_ += inc_; if (ph_ >= 1.0f) ph_ -= 1.0f;
        if (os_) { os_ = false; xf_ = 0.0f; hold_ = 0; sW_ = sS_ = sF_ = 0.0f; }
        fresh_ = true;
    }
    // the oversampled path's delay (base samples): sub-sample j of a sample sits j/4 later, one sub-sample for the
    // BLEP's look-back, 9 (Hb19, at 4x) + 23 (Hb47, at 2x) for the decimators: (1 + 9) / 4 - 3 / 4 + 23 / 2
    static constexpr float kLatency = (1.0f + (float)HalfbandDown<Hb19>::kC) / 4.0f - 0.75f + (float)HalfbandDown<Hb47>::kC / 2.0f;

    float process(float morph)
    {
        const float t = ph_, dt = inc_;
        const int seg = mpc::clamp((int)morph, 0, 2);
        const float f = mpc::clamp(morph - (float)seg, 0.0f, 1.0f);
        auto wave = [&](int w) -> float {
            switch (w)
            {
                case 0: return std::sin(2.0f * kPi * t);
                case 1: return t < 0.5f ? 4.0f * t - 1.0f : 3.0f - 4.0f * t;
                case 2: return 2.0f * t - 1.0f - blep(t, dt);
                default:
                {
                    float y = t < 0.5f ? 1.0f : -1.0f;
                    y += blep(t, dt);
                    float t2 = t + 0.5f; if (t2 >= 1.0f) t2 -= 1.0f;
                    y -= blep(t2, dt);
                    return y;
                }
            }
        };
        const float y = f <= 0.0f ? wave(seg) : (1.0f - f) * wave(seg) + f * wave(seg + 1);
        ph_ += dt; if (ph_ >= 1.0f) ph_ -= 1.0f;
        return y;
    }
private:
    // the oversampled path switched on: clean decimators, filled by running the last 32 samples' phases through it
    // (silently), so its first output is already settled. A fresh note (after reset) starts on it at once, with its
    // amounts; a sounding one crossfades over from the original path, its amounts rising from 0
    void start(float morph)
    {
        os_ = true; d1_.reset(); d2_.reset();
        lead_ = kLatency * inc_;
        if (fresh_) { sW_ = tW_; sS_ = tS_; sF_ = tF_; xf_ = 1.0f; }
        else { sW_ = sS_ = sF_ = 0.0f; xf_ = 0.0f; }
        // primed (the decimators' history filled, 32 samples) only when it takes over from the plain path mid-note; a
        // FRESH start (a note, or the envelope opening from silence) starts from empty filters - the exciter's envelope
        // rises from 0 over their warm-up, and priming there made every chord's onset cost 32 extra 4x samples per
        // oscillator in one buffer (16 cards x 2: ~1000 samples' work on the MPC at once)
        const int kPrime = fresh_ ? 0 : 32;
        float t = ph_ - (float)(kPrime + 1) * inc_; t -= std::floor(t);
        float pm = t + lead_ + 0.75f * inc_; pm -= std::floor(pm);
        pmPrev_ = pm; sPrev_ = pm * ratio(); rawPrev_ = 0.0f; kPrev_ = std::floor(sPrev_); frPrev_ = sPrev_ - kPrev_;
        for (int i = kPrime; i >= 1; --i) { float ti = ph_ - (float)i * inc_; ti -= std::floor(ti); (void)renderOs(morph, ti); }
    }
    // SYNC's ratio: x1 .. x8 (exponential), the slave held below 0.4 cycle per sub-sample (only the very top notes)
    float ratio()
    {
        if (sS_ != rS_) { rS_ = sS_; r0_ = std::exp2(3.0f * sS_); }      // (exp2 only while SYNC moves)
        return std::min(r0_, std::max(1.0f, 1.6f / std::max(inc_, 1e-6f)));
    }

    // the wave (this sample's shape mix and warp) at slave phase p in [0, 1] (1 = the end of a cycle, the left limit),
    // naive: its steps get BLEPs in renderOs
    struct Shape
    {
        float aSin, aTri, aSaw, aSq, b, kA, kB;
        float operator()(float p) const
        {
            const float wp = p < b ? p * kA : 0.5f + (p - b) * kB;              // WARP
            float y = aSaw * (2.0f * wp - 1.0f);
            if (aTri != 0.0f) y += aTri * (wp < 0.5f ? 4.0f * wp - 1.0f : 3.0f - 4.0f * wp);
            if (aSq != 0.0f) y += aSq * (wp < 0.5f ? 1.0f : -1.0f);
            if (aSin != 0.0f) y += aSin * sinTurns(wp);
            return y;
        }
    };
    // FOLD: sin(pi/2 g x), faded in over the first 20 % (c)
    struct Folder
    {
        float c, gq;
        float operator()(float x) const { return c > 0.0f ? x + c * (sinTurns(gq * x) - x) : x; }
    };

    // this sample's wave, folder and ratio from the (smoothed) amounts, the shape and the pitch; kept while they hold
    void setup(float morph)
    {
        cMorph_ = morph; cInc_ = inc_; cW_ = sW_; cS_ = sS_; cF_ = sF_;
        const float q = 0.25f * inc_;
        const float r = cR_ = ratio();
        const int seg = mpc::clamp((int)morph, 0, 2);
        const float f = mpc::clamp(morph - (float)seg, 0.0f, 1.0f);
        float a[4] = { 0.0f, 0.0f, 0.0f, 0.0f };                             // sine, tri, saw, square
        a[seg] = 1.0f - f; a[seg + 1] = f;
        // band limits, so that 4x is enough (high notes with high SYNC are where they bite):
        //  WARP: the squeezed half lasts at least kWarpA sub-samples - shorter, its ramp is a step that no BLEP sees
        //        (C7 saw, warp 100 + sync 100: aliasing -31 dBFS unlimited, -61 dBFS limited)
        //  FOLD: the folder turns at most kFoldTurns cycles per sub-sample on the wave's steepest slope, i.e. its gain
        //        is lowered at the top of the keyboard with high SYNC (C7 sine, all at 100 %: aliasing -9 dBFS unlimited,
        //        -39 dBFS limited; most of what it makes then lies where the decimators remove it)
        const float b = std::max(0.5f - 0.48f * sW_, std::min(0.5f, r * q * kWarpA));
        const Shape W = cShape_ = { a[0], a[1], a[2], a[3], b, 0.5f / b, 0.5f / (1.0f - b) };
        const float slope = r * q * W.kA * (2.0f * kPi * a[0] + 4.0f * a[1] + 2.0f * a[2]);   // per sub-sample, the squeezed half
        const float g = std::min(1.0f + kFoldGain * sF_, std::max(1.0f, 4.0f * kFoldTurns / std::max(slope, 1e-6f)));
        // FOLD bends the NAIVE wave, and the steps get BLEPs of the folded jump: folding a BLEP'd step instead sweeps its
        // in-between samples through the folder's turns (measured: -23 dB of aliasing on a folded 880 Hz saw, vs -80 dB)
        cFold_ = { std::min(1.0f, 5.0f * sF_), 0.25f * g };
    }
    // one sample of the 4x path at master phase t (the sample's own; + lead_)
    float renderOs(float morph, float t)
    {
        const float q = 0.25f * inc_;
        if (morph != cMorph_ || inc_ != cInc_ || sW_ != cW_ || sS_ != cS_ || sF_ != cF_) setup(morph);   // (steady: no divisions)
        const float r = cR_, b = cShape_.b;
        const Shape W = cShape_;
        const Folder F = cFold_;
        float base = t + lead_; base -= std::floor(base);
        float o[4];
        for (int j = 0; j < 4; ++j)
        {
            float pm = base + (float)j * q; if (pm >= 1.0f) pm -= 1.0f;
            float step = pm - pmPrev_;
            bool wrap = false;
            if (step < -0.5f) { step += 1.0f; wrap = true; }                   // the master (the note) starts a cycle
            const float S = r * pm;                                             // the slave: r cycles per master cycle
            const float kS = std::floor(S), fr = S - kS;
            float cur = F(W(fr));
            // a step since the previous sub-sample: the slave wrapped, passed the square's edge, or the master restarted
            if (step > 0.0f && (wrap || kS != kPrev_ || (frPrev_ < b && fr >= b)))
                steps(W, F, r, b, S, step, wrap, cur);
            o[j] = rawPrev_;                                                    // (the previous sub-sample: now complete)
            rawPrev_ = cur; sPrev_ = S; pmPrev_ = pm; kPrev_ = kS; frPrev_ = fr;
        }
        const float z0 = d1_.process(o[0], o[1]);                             // (in this order: not as two arguments)
        return d2_.process(z0, d1_.process(o[2], o[3]));
    }
    // the steps between the previous sub-sample and this one, each a 2-point polyBLEP at its master phase pe (unwrapped)
    void steps(const Shape& W, const Folder& F, float r, float b, float S, float step, bool wrap, float& cur)
    {
        const float w0 = F(W(0.0f));
        const float hWrap = w0 - F(W(1.0f));                                  // the slave's own wrap (saw, square)
        const float hEdge = W.aSq != 0.0f ? F(W(b + 1e-6f)) - F(W(b - 1e-6f)) : 0.0f;   // the square's edge at p = b
        const float pb = pmPrev_ + step, inv = 1.0f / step;
        auto ev = [&](float pe, float h) {
            const float d = mpc::clamp((pb - pe) * inv, 0.0f, 1.0f);
            cur -= h * 0.5f * (1.0f - d) * (1.0f - d); rawPrev_ += h * 0.5f * d * d;
        };
        // the slave's wraps (k) and square edges (k + b) at slave positions in (lo, hi), hi included or not
        auto cross = [&](float lo, float hi, bool incl, float pe0) {
            if (std::fabs(hWrap) > 1e-6f) for (float k = std::floor(lo) + 1.0f; incl ? k <= hi : k < hi; k += 1.0f) ev(pe0 + k / r, hWrap);
            if (std::fabs(hEdge) > 1e-6f) for (float k = std::floor(lo - b) + 1.0f + b; incl ? k <= hi : k < hi; k += 1.0f) ev(pe0 + k / r, hEdge);
        };
        if (wrap)
        {
            cross(sPrev_, r, false, 0.0f);                                      // up to the master's restart
            const float e = r - std::ceil(r) + 1.0f;                            // where the slave was cut off (0, 1]
            ev(1.0f, w0 - F(W(e)));                                             // SYNC: the restart's step
            cross(0.0f, S, true, 1.0f);
        }
        else cross(sPrev_, S, true, 0.0f);
    }

public:
    static constexpr float kWarpA = 3.0f, kFoldTurns = 0.25f;               // the band limits (renderOs; chosen by `render wave`)
    static constexpr float kFoldGain = 6.5f;                                // FOLD 100 % = gain 7.5 (8 would fold a square to silence)
private:
    float sr_ = 48000.0f, ph_ = 0.0f, inc_ = 0.0f;
    // the oversampled path (WARP / SYNC / FOLD)
    HalfbandDown<Hb19> d1_;
    HalfbandDown<Hb47> d2_;
    bool os_ = false, fresh_ = true;
    int hold_ = 0, holdLen_ = 4800;
    float xf_ = 0.0f, xfStep_ = 0.004f, kSm_ = 0.01f, kLead_ = 0.01f, lead_ = 0.0f;
    float tW_ = 0, tS_ = 0, tF_ = 0, sW_ = 0, sS_ = 0, sF_ = 0;            // the amounts: targets, smoothed
    float pmPrev_ = 0, sPrev_ = 0, rawPrev_ = 0, kPrev_ = 0, frPrev_ = 0;   // the last sub-sample: master, slave, wave
    float rS_ = -1.0f, r0_ = 1.0f;                                          // SYNC's ratio, cached
    float cMorph_ = -1.0f, cInc_ = -1.0f, cW_ = -1.0f, cS_ = -1.0f, cF_ = -1.0f, cR_ = 1.0f;   // setup(): what it was made from
    Shape cShape_{ 0, 0, 1, 0, 0.5f, 1, 1 };
    Folder cFold_{ 0, 0.25f };
};

} // namespace excite
