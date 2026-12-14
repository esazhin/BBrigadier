// voice.h - one ExciteBBD voice card: two exciters (each: VCO shape morph + S&H noise + its own DADSR) blended into
// one BBD resonator loop. Every card reads the lane's panel (LaneSet) but has its own components: fixed tolerances
// drawn once from the card's number (the same every time the plugin loads) and a slow pitch drift, both scaled by
// the lane's ANALOG amount - the UB-Xa idea: one panel, sixteen slightly different voices.
// SPDX-License-Identifier: MIT
#pragma once
#include "mpc_plugin.h"
#include "dsp/math.h"
#include "dsp/noise.h"
#include "dsp/onepole.h"
#include "dsp/svf.h"
#include "dsp/biquad.h"
#include "bbd.h"
#ifdef EXCITEBBD_HQ
#include "hq_filter.h"                  // desktop: the Surge filter models (GPL-3.0)
#endif

#include <cmath>
#include <complex>
#include <mutex>
#include <memory>
#include <cstdint>
#include <cstring>

namespace excite {

constexpr float kPi = 3.14159265358979f;
constexpr double kRefHz = 130.81;                 // C3: FB TRACK gives every note this note's decay time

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

// Delay > Attack > Decay > Sustain > Release, exponential segments (analogue RC shapes). Legato keeps the level.
class DADSR
{
public:
    enum Stage { Idle, Delay, Attack, Decay, Sustain, Release };
    void setSampleRate(double sr) { sr_ = (float)sr; attFloor_ = attCoef(kRetrigMs); }
    void set(float dlyMs, float attMs, float decMs, float sus, float relMs)
    {
        dly_ = (int)(dlyMs * 0.001f * sr_);
        att_ = attCoef(attMs); dec_ = coef(decMs); rel_ = coef(relMs); sus_ = sus;
    }
    void gateOn(bool retrigger)
    {
        if (!retrigger && stage_ != Idle && stage_ != Release) return;
        cnt_ = 0; stage_ = dly_ > 0 ? Delay : Attack;
        slowStart_ = v_ > 1e-3f;          // retriggered while it still has a level: see kRetrigMs
    }
    void gateOff() { if (stage_ != Idle) stage_ = Release; }
    void reset() { stage_ = Idle; v_ = 0.0f; slowStart_ = false; }
    bool active() const { return stage_ != Idle; }
    // this sample's level will be exactly 0 (idle, or held at a sustain of 0: a pluck's exciter)
    bool silent() const { return stage_ == Idle || (stage_ == Sustain && sus_ == 0.0f); }
    float process()
    {
        switch (stage_)
        {
            case Idle: break;
            case Delay: if (++cnt_ >= dly_) stage_ = Attack; break;
            case Attack: v_ += (1.3f - v_) * (slowStart_ ? std::min(att_, attFloor_) : att_); if (v_ >= 1.0f) { v_ = 1.0f; stage_ = Decay; slowStart_ = false; } break;
            case Decay: v_ += (sus_ - v_) * dec_; if (std::fabs(v_ - sus_) < 1e-4f) { v_ = sus_; stage_ = Sustain; } break;
            case Sustain: v_ = sus_; break;
            case Release: v_ += (0.0f - v_) * rel_; if (v_ < 1e-5f) { v_ = 0.0f; stage_ = Idle; } break;
        }
        return v_;
    }
private:
    // decay / release: the time to ~1 % (-40 dB) of the way
    float coef(float ms) const { const float n = std::max(1.0f, ms * 0.001f * sr_); return 1.0f - std::exp(-4.6f / n); }
    // ATTACK: an RC charging towards 1.3, cut at 1.0 - it reaches 1.0 AT the time shown: rate ln(1.3 / 0.3) per time.
    // (Until v0.8 it used the decay law, 4.6 per time, and got there at 31.9 % of the time shown; older states are
    // converted on load - ExciteBBD::kOldAttack - so they sound exactly as before)
    float attCoef(float ms) const { const float n = std::max(1.0f, ms * 0.001f * sr_); return 1.0f - std::exp(-kAttLn / n); }
    static constexpr float kAttLn = 1.4663371f;          // ln(1.3 / 0.3)
    // RETRIGGER from a level (a mono note played into a ringing one): the attack runs no faster than this, or a short
    // attack steps the level straight back up - a click on Eugene's Wail (Amp Env, attack 0.16 ms, 2026-12-09). From
    // silence the attack is exactly as set
    static constexpr float kRetrigMs = 3.0f;
    float attFloor_ = 1.0f;
    bool slowStart_ = false;
    float sr_ = 48000.0f, v_ = 0.0f, att_ = 1, dec_ = 1, rel_ = 1, sus_ = 1;
    int dly_ = 0, cnt_ = 0;
    Stage stage_ = Idle;
};

// FEEDBACK knob (0..105 %) -> loop gain per pass. Up to 100 % the knob is spread evenly over decay time (the loss per
// pass, 1 - g, falls as (1 - x)^2): 50 % ~ 0.25 s, 75 % ~ 1 s, 90 % ~ 6 s, 100 % holds; above: the gain itself
// (self-oscillation, held by the saturator).
inline float feedbackGain(float pct)
{
    if (pct >= 100.0f) return pct * 0.01f;
    const float r = 1.0f - mpc::clamp(pct, 0.0f, 100.0f) * 0.01f;
    return 1.0f - 0.9f * r * r;
}

// ---- the panel, as the voices read it (plain values, computed once per block per lane) -------------------------------
// per exciter FILTER parameters (lane-local index kFlt0 + kFltParams * exciter + one of these)
enum FltParam { kFCut, kFRes, kFEnv, kFKey, kFVel, kFMode, kFDrive, kFAcc, kFDly, kFAtt, kFDec, kFSus, kFRel, kFltParams };

struct ExcSet
{
    bool on = true;
    float shape = 2, tune = 0, noise = 0, nrate = 48000, level = 0.7f, vel = 0.7f;
    float dly = 0, att = 0.5f, dec = 40, sus = 0, rel = 60;
    float warp = 0, sync = 0, fold = 0;                    // (v0.7) the oscillator's WARP / SYNC / FOLD, 0..1
};
// a voice FILTER (Sixteen04's eight + its envelope): cutoff Hz, resonance / env +-5 oct / key / vel / mode LP-BP-HP /
// drive / accent 0..1, and the MODEL (0 CLEAN, 1.. the desktop's Surge models). Three per card: exciter 1, exciter 2,
// output (after the resonator)
struct FltSet
{
    float cut = 20000, res = 0, env = 0, key = 0, vel = 0, mode = 0, drive = 0, acc = 0;
    float dly = 0, att = 1, dec = 300, sus = 0, rel = 300;
    int model = 0;
};

// RESONANCE (from Sixteen04): even in dB, Q = 0.5 * 80^r, the peak eased above 2.5 kHz; -> the SDK SVF's 0..1
inline float svfResonance(float r, float cutoffHz)
{
    r = mpc::clamp(r, 0.0f, 1.0f);
    float q = 0.5f * std::pow(80.0f, r);
    if (cutoffHz > 2500.0f) q = 0.5f + (q - 0.5f) * std::sqrt(2500.0f / cutoffHz);
    return mpc::clamp((2.0f - 1.0f / q) / 1.98f, 0.0f, 1.0f);
}
// One voice filter (Sixteen04's): envelope +-5 oct, accent (hard notes) +2.5 oct x env, key track, velocity; MODE
// morphs LP -> BP -> HP with a low cut and a main low-pass; DRIVE before it. The main low-pass is the plain SVF (CLEAN)
// or, on the desktop with QUALITY HQ, one of the Surge models. Wide open, flat, LP and undriven it is bypassed (no
// cost, exact) - and once needed it stays on for the note (a routing sweeping across the top must not switch it).
class VoiceFilter
{
public:
    void setSampleRate(double sr)
    {
        sr_ = (float)sr; env_.setSampleRate(sr); lo_.setSampleRate(sr); hi_.setSampleRate(sr);
#ifdef EXCITEBBD_HQ
        model_.setSampleRate(sr);
#endif
    }
    void reset() { env_.reset(); level_ = 0.0f; on_ = false; clear(); }
    void gateOn(bool retrigger) { env_.gateOn(retrigger); }
    void gateOff() { env_.gateOff(); }
    void unlatch() { on_ = false; }                          // a fresh card: bypassed until a setting needs it
    // the OUTPUT filter: its CLEAN mode loses passband as the resonance rises, as a ladder does (Q 40: -10.5 dB), so a
    // peak on a harmonic does not jump +30 dB (the exciter filters need not: the loop's saturator follows them)
    void setCompensate(bool c) { compensate_ = c; }
    void setEnv(const FltSet& f, float tm) { env_.set(f.dly * tm, f.att * tm, f.dec * tm, f.sus, f.rel * tm); }
    bool envActive() const { return env_.active(); }
    float envLevel() const { return level_; }
    // control rate: the cutoff from the settings and this note (pitch in semitones, vel 0..1, tolOct = the card's
    // offset in octaves); returns it (Hz)
    float update(const FltSet& f, float pitch, float vel, float tolOct, bool hq)
    {
        const float acc = f.acc * std::max(0.0f, (vel - 0.6f) / 0.4f);
        const float oct = f.env * 5.0f * level_ + acc * 2.5f * level_ + f.key * (pitch - 60.0f) / 12.0f
                        + f.vel * 2.0f * (vel - 0.6f) + tolOct;
        const float fc = std::min(std::max(f.cut * std::exp2(oct), 20.0f), 18000.0f);
        const bool on = on_ || !(fc >= 17900.0f && f.res <= 0.0f && f.mode <= 0.0f && f.drive <= 0.0f);
        if (on && !on_) clear();
        on_ = on;
        if (!on) return fc;
        const float m = f.mode;
        const float lo = m < 0.5f ? std::pow(10.0f, 1.0f - 2.0f * m) * std::pow(fc, 2.0f * m) : fc;
        const float hi = m > 0.5f ? std::pow(fc, 2.0f - 2.0f * m) * std::pow(20000.0f, 2.0f * m - 1.0f) : fc;
        const float w = std::min(std::max((m - 0.4f) / 0.2f, 0.0f), 1.0f);       // resonance: main -> low cut
        const float nyq = 0.45f * sr_;
        lo_.set(std::min(lo, nyq), svfResonance(f.res * w, lo));
        hi_.set(std::min(hi, nyq), svfResonance(f.res * (1.0f - w), hi));
        drv_ = 1.0f + 6.0f * f.drive; drvN_ = 1.0f / mpc::dsp::fastTanh(drv_);
        comp_ = compensate_ ? std::min(1.0f, std::pow(0.7071f / (0.5f * std::pow(80.0f, f.res)), 0.3f)) : 1.0f;
#ifdef EXCITEBBD_HQ
        const int md = hq ? f.model : 0;
        if (md != model_.model()) model_.setModel(md);          // (built at activate: no allocation here)
        useModel_ = md > 0;
        if (useModel_) model_.set(std::min(hi, nyq), f.res * (1.0f - w));
#else
        (void)hq;
#endif
        return fc;
    }
    // per sample: the envelope (always, so it keeps time while the filter is bypassed)
    float envStep() { return level_ = env_.process(); }
    bool on() const { return on_; }
    float process(float x)                                  // only when on()
    {
        if (drv_ > 1.001f) x = mpc::dsp::fastTanh(x * drv_) * drvN_;               // a full-scale wave keeps its peak
        x = lo_.process(x, mpc::dsp::SVF::Mode::Highpass);
#ifdef EXCITEBBD_HQ
        if (useModel_ && model_.ready()) return model_.process(x);
#endif
        return comp_ * hi_.process(x, mpc::dsp::SVF::Mode::Lowpass);
    }
private:
    void clear()
    {
        lo_.reset(); hi_.reset();
#ifdef EXCITEBBD_HQ
        model_.reset();
#endif
    }
    float sr_ = 48000.0f, level_ = 0.0f, drv_ = 1.0f, drvN_ = 1.0f, comp_ = 1.0f;
    bool on_ = false, compensate_ = false;
    DADSR env_;
    mpc::dsp::SVF lo_, hi_;
#ifdef EXCITEBBD_HQ
    excitehq::ModelLowpass model_;
    bool useModel_ = false;
#endif
};

// the OUTPUT AMP envelope (v0.7): a VCA on the finished voice, after the resonator (the exciter envelopes only set how
// long the loop is fed). Off: the voice as before (the loop rings by FEEDBACK / REL DAMP)
struct AmpSet { float amt = 0;   // 0 = off (transparent) .. 1 = the full VCA
                 float dly = 0, att = 0.5f, dec = 600, sus = 1, rel = 300, vel = 0; };

// EXCITER GRAIN (v0.9 test; exciter 2 too since 2026-12-10, Eugene 2026-12-09): a Grainology-style granular stage on exciter 1's sound, before the
// resonator. mix 0 = off (bit-identical). Times in ms, density per second, pitch = random +- semitones
struct GrainSet { float mix = 0, pos = 0, scan = 0, size = 60, dens = 30, spread = 0.2f, pitch = 0; bool freeze = true; };

// XY morph equal-power law: centre (0.5) = exact 1.0 on both sides (bit-identical on existing presets).
inline float xyWeight(float v, int side)
{
    if (side == 0) return v <= 0.5f ? 1.0f : (v >= 1.0f ? 0.0f : std::cos(kPi * (v - 0.5f)));
    return v >= 0.5f ? 1.0f : (v <= 0.0f ? 0.0f : std::sin(kPi * v));
}

// HAMMER (2026-12-13, Eugene): exciter 1 as a struck hammer - a mass with a nonlinear tip (felt .. steel) that hits the
// resonator's loop and is pushed back by it (Hunt-Crossley-free power-law contact, the Chaigne / Bank piano hammer).
// mix 0 = off (bit-identical); hard 0 felt .. 1 steel; mass 0 light .. 1 heavy (press); pos = strike position as a
// fraction of the loop (1/8: the 8th harmonic missing); thud = a low body knock driven by the hammer force, thudHz its pitch
struct HamSet { float mix = 0, hard = 0.3f, mass = 0.4f, pos = 0.125f, thud = 0, thudHz = 80; };

struct LaneSet
{
    ExcSet ex[2];
    GrainSet gr[2];
    HamSet ham;                                          // EXCITER 1 / 2 GRAIN
    AmpSet amp;
    FltSet flt[3];                                           // exciter 1, exciter 2, output
    bool hq = true;                                          // QUALITY: the filter models (desktop) or CLEAN everywhere
    float xyY = 0.5f;                                        // XY Y morph (global, copied in like hq): 0 = exc 1, 0.5 = both full, 1 = exc 2
    // SPLIT OVERLAP (globals, copied in like hq): keys xfLo .. xfLo + xfN - 1 are shared by both lanes, this lane
    // fading out upward (xfSide 1, lane A) or in (2, lane B), equal power. xfN 0 / xfSide 0: no fade
    int xfLo = 60, xfN = 0, xfSide = 0;
    float keyGain(int note) const
    {
        if (xfN <= 0 || xfSide == 0 || note < xfLo || note >= xfLo + xfN) return 1.0f;
        const float x = ((float)(note - xfLo) + 0.5f) / (float)xfN;      // never fully silent on a shared key
        return xfSide == 1 ? std::cos(0.5f * kPi * x) : std::sin(0.5f * kPi * x);
    }
    float blend = 0, ext = 0;
    float inCut = 6000, resTune = 0, fb = 0.95f, fbTrack = 1, fbCut = 7000, drive = 0.2f, hiss = 0.1f, relDamp = 0.3f, mix = 0.9f;
    int pol = 0, stages = 1024, bbdChip = 0, lfoShape = 0;
    float bbdComp = 0.0f, bbdBleed = 0.0f;
    float stiff = 0.0f, bright = 0.0f;   // BRIGHTNESS 0..1: in-loop treble give-back (a shelf against the BBD filters' loss)
                                         // STIFFNESS 0..1: in-loop allpass dispersion (piano-like stretched partials)
    float lfoRate = 4.5f, lfoPitch = 0, lfoFbCut = 0, envPitch = 0;
    int lfo2Shape = 1, lfoMode[2] = { 0, 0 };                // mode: 0 free (per card), 1 retrig (on each note), 2 sync
    float lfo2Rate = 0.3f;
    float glideMs = 0, analog = 0.5f, spread = 0.5f, heat = 0.0f, color = 1000.0f, detune = 0.0f, atRamp = 300.0f;
    bool spreadByVoice = false;
    float pan = 0, level = 0.5f;
};

// ---- modulation: routings (source -> lane parameter, depth in that parameter's normalised range) ---------------------
constexpr int kModSlots = 16, kMaxLaneParams = 224;
inline const char* const kModSrcNames[] = { "Off", "LFO 1", "LFO 2", "Env 1", "Env 2", "Velocity", "Key", "Mod Wheel", "Aftertouch", "Random" };
constexpr int kNumModSrc = 10;
enum ModSrc { kSrcOff, kSrcLfo1, kSrcLfo2, kSrcEnv1, kSrcEnv2, kSrcVel, kSrcKey, kSrcWheel, kSrcAt, kSrcRnd };
inline const char* const kLfoDivNames[] = { "1/32", "1/16T", "1/16", "1/16D", "1/8T", "1/8", "1/8D", "1/4T", "1/4", "1/4D", "1/2", "1/1", "2/1", "4/1", "8/1" };
inline constexpr double kLfoDivQuarters[] = { 0.125, 1.0 / 6.0, 0.25, 0.375, 1.0 / 3.0, 0.5, 0.75, 2.0 / 3.0, 1.0, 1.5, 2.0, 4.0, 8.0, 16.0, 32.0 };
constexpr int kNumLfoDivs = 15;

struct ModPlan { int n = 0; int src[kModSlots] = {}; int k[kModSlots] = {}; float dep[kModSlots] = {}; };
// what the voices of one lane need to modulate their own copy of the panel (built by the engine per block)
struct ModCtx
{
    const ModPlan* plan = nullptr;
    int nParams = 0;
    const float* plain = nullptr;                  // the lane's panel: plain values ...
    const float* norm = nullptr;                   // ... and normalised (the routing depth lives in this space)
    const mpc::Param* const* params = nullptr;     // lane-local index -> its Param (for toPlain)
    void (*fill)(LaneSet&, const float*) = nullptr;
    float wheel = 0.0f, aftertouch = 0.0f;
    double syncPh[2] = {}, syncInc[2] = {};        // SYNC LFOs: phase at the first sample of this render call, per sample
};

// ---- EXCITER GRAIN (the method of Grainology / Mini-Grain, MIT: Hann-windowed grains, steady stream + jitter,
// linear interpolation, output / sqrt(overlap)). FREEZE keeps the first ~0.7 s after note on (a "sample" of the
// attack, its envelope and filter sweep included) and the grains roam it while the key is held; off: they read the
// live exciter. After note off the grains fade (300 ms).
// One per exciter per card (Voice::gran_[2]); exciter 1's seed is the old one (presets unchanged)
struct Granulator
{
    struct GV { double pos = 0.0, inc = 1.0, ph = 0.0, dph = 0.0; int left = 0; };
    static constexpr int kGV = 16;
    std::vector<float> gBuf_;
    GV gv_[kGV];
    int gMask_ = 0, gW_ = 0, gCap_ = 0;
    bool gFull_ = false, gStarted_ = false;
    double gCapSum_ = 0.0;
    float gCapPow_ = 0.0f, gPx_ = 0.0f, gPy_ = 0.0f, gAgc_ = 1.0f, gPk_ = 0.0f;
    double gScan_ = 0.0, gNext_ = 0.0;
    float gFade_ = 1.0f, gFadeK_ = 1.0f;
    uint32_t gRng_ = 1u;
    float gU() { gRng_ ^= gRng_ << 13; gRng_ ^= gRng_ >> 17; gRng_ ^= gRng_ << 5; return (float)(gRng_ >> 8) * (1.0f / 16777216.0f); }
    float run(const GrainSet& g, float x, bool sounding, bool gate_, double sr_)
    {
        const int cap = gMask_ + 1;
        // FREEZE: the capture ends when the buffer is full OR the exciter's envelope has gone silent (a pluck: its few
        // ms of strike, not a buffer of silence); then the grains roam what was caught
        if (g.freeze && gCap_ > 0 && !sounding) gFull_ = true;
        if (!g.freeze || (!gFull_ && gCap_ < cap))
        {
            gBuf_[(size_t)gW_] = x; gW_ = (gW_ + 1) & gMask_;
            if (gCap_ < cap) { ++gCap_; gCapSum_ += (double)x * x; gCapPow_ = (float)(gCapSum_ / gCap_); }
        }
        if (gCap_ >= cap) gFull_ = true;
        if (!gate_) gFade_ *= gFadeK_;
        const int minCap = (int)(0.02 * sr_);
        float y = 0.0f;
        if (gCap_ >= minCap && gFade_ > 1e-4f)
        {
            const double len = std::max(16.0, (double)g.size * 0.001 * sr_);
            gScan_ += (double)g.scan / sr_; gScan_ -= std::floor(gScan_);
            gNext_ -= 1.0;
            while (gNext_ <= 0.0)
            {
                gNext_ += std::max(1.0, sr_ / std::max(0.5f, g.dens) * (1.0 + 0.3 * (2.0 * gU() - 1.0)));
                GV* v = nullptr; for (auto& c : gv_) if (c.left <= 0) { v = &c; break; }
                if (!v) break;
                const double ratio = std::exp2((double)g.pitch * (2.0 * gU() - 1.0) / 12.0);
                const double avail = (double)gCap_ - 2.0;
                double L = std::min(len, avail / std::max(1.0, ratio) * 0.95);
                if (L < 16.0) break;
                double where = (double)g.pos + gScan_ + (double)g.spread * (gU() - 0.5);
                where -= std::floor(where);
                const double room = avail - L * ratio;                  // a grain stays inside what was captured
                double start;
                if (g.freeze && gFull_) start = where * std::max(0.0, room);                 // frozen: 0 = the note's start
                else start = (double)gW_ - 2.0 - L * std::max(0.0, ratio - 1.0) - where * std::max(0.0, room);   // back from now
                v->pos = start; v->inc = ratio; v->ph = 0.0; v->dph = 1.0 / L; v->left = (int)L;
            }
            for (auto& v : gv_)
            {
                if (v.left <= 0) continue;
                const double p = v.pos; const int i0 = (int)std::floor(p); const float fr = (float)(p - i0);
                const float a = gBuf_[(size_t)(i0 & gMask_)], b = gBuf_[(size_t)((i0 + 1) & gMask_)];
                const float hann = 0.5f - 0.5f * std::cos(6.2831853f * (float)v.ph);
                y += (a + fr * (b - a)) * hann;
                v.pos += v.inc; v.ph += v.dph; --v.left;
            }
            y *= gFade_ / std::sqrt(1.0f + 0.5f * g.dens * g.size * 0.001f);
            // LEVEL MATCH (Eugene: 100 % was quieter than the original): grains of a periodic sound sum in random
            // phase, so their level depends on size / density / pitch. Follow the power of what was captured and of
            // the grains (~100 ms) and scale the grains to match, within x0.25 .. x4
            const float src = gFull_ && g.freeze ? gCapPow_ : x * x;
            gPx_ += gPk_ * (src - gPx_); gPy_ += gPk_ * (y * y - gPy_);
            if (gFull_ && g.freeze && gCapPow_ == 0.0f) {}              // (nothing caught: no reference)
            const float want = gPy_ > 1e-12f ? std::sqrt(gPx_ / gPy_) : 1.0f;
            gAgc_ += gPk_ * (std::clamp(want, 0.25f, 4.0f) - gAgc_);
            y *= gAgc_;
        }
        else if (gCap_ < minCap) return x;                              // too little caught yet: the plain exciter (the strike)
        if (!gStarted_) { bool any = false; for (auto& v : gv_) any |= v.left > 0; if (!any) return x; gStarted_ = true; }
        return x + g.mix * (y - x);
    }
    void prepare(double sr, uint32_t seed)
    {   // ~0.7 s of the exciter (a power of 2), allocated here only
        int n = 1; while (n < (int)(0.68 * sr)) n <<= 1;
        gBuf_.assign((size_t)n, 0.0f); gMask_ = n - 1; gRng_ = seed;
        gFadeK_ = (float)std::exp(-1.0 / (0.3 * sr));
        gPk_ = 1.0f - (float)std::exp(-1.0 / (0.1 * sr));          // the level match's ~100 ms
    }
    void noteOn() { gW_ = 0; gCap_ = 0; gFull_ = false; gStarted_ = false; gCapSum_ = 0.0; gCapPow_ = gPx_ = gPy_ = 0.0f; gAgc_ = 1.0f; gScan_ = 0.0; gNext_ = 0.0; gFade_ = 1.0f; for (auto& g : gv_) g.left = 0; }
};

// STIFFNESS (2026-12-13): the in-loop allpass coefficient per resonator note and knob position, so the partials stretch
// like a piano's: inharmonicity B (f_n = n f0 sqrt(1 + B n^2)) = kStiffMax s^2 x Bpiano(note), i.e. 50 % = a piano
// (Eugene's reference recording: B ~8e-5 at C2, 1e-4 C3, 2.3e-4 C4, 1e-3 C5, 2e-3 C6), 100 % = 4x (bells / metal).
// Built once per sample rate (shared, never freed) by solving the loop's phase for partials 1..8 and bisecting the
// coefficient; the runtime only interpolates.
struct StiffTable
{
    static constexpr int kSteps = 16, kN = 4;                    // knob grid, allpass sections
    static constexpr double kStiffMax = 4.0;
    double fs = 0.0;
    float a[128][kSteps + 1] = {};
    static double bPiano(double note) { return std::pow(10.0, -4.1 + 1.4 * std::clamp((note - 36.0) / 48.0, 0.0, 1.25)); }
    // the loop's B for coefficient a at f0: total phase w D0 + kN phi(w) = 2 pi n, D0 chosen so n = 1 lands on f0
    static double bOf(double a, double f0, double fs)
    {
        auto phi = [a](double w) { const std::complex<double> z = std::exp(std::complex<double>(0.0, -w)); return -std::arg((a + z) / (1.0 + a * z)); };
        const double w0 = 2.0 * M_PI * f0 / fs, D0 = (2.0 * M_PI - kN * phi(w0)) / w0;
        if (D0 <= 0.0) return 1.0;
        double sx = 0, sy = 0, sxx = 0, sxy = 0; int cnt = 0;
        for (int n = 2; n <= 8; ++n)
        {
            double lo = 0.0, hi = M_PI;
            if (hi * D0 + kN * phi(hi - 1e-9) < 2.0 * M_PI * n) break;
            for (int it = 0; it < 40; ++it) { const double m = 0.5 * (lo + hi); (m * D0 + kN * phi(m) < 2.0 * M_PI * n ? lo : hi) = m; }
            const double r = 0.5 * (lo + hi) / (n * w0), y = r * r - 1.0, x = (double)n * n;
            sx += x; sy += y; sxx += x * x; sxy += x * y; ++cnt;
        }
        if (cnt < 2) return 0.0;
        return (cnt * sxy - sx * sy) / (cnt * sxx - sx * sx);
    }
    void build(double rate)
    {
        fs = rate;
        for (int note = 0; note < 128; ++note)
        {
            const double f0 = 440.0 * std::pow(2.0, (note - 69) / 12.0);
            for (int k = 0; k <= kSteps; ++k)
            {
                const double sk = (double)k / kSteps, want = kStiffMax * sk * sk * bPiano(note);
                if (k == 0) { a[note][k] = 0.0f; continue; }
                double lo = -0.995, hi = 0.0;                         // more negative = more stretch
                if (bOf(lo, f0, fs) < want) { a[note][k] = (float)lo; continue; }
                for (int it = 0; it < 30; ++it) { const double m = 0.5 * (lo + hi); (bOf(m, f0, fs) < want ? hi : lo) = m; }
                a[note][k] = (float)(0.5 * (lo + hi));
            }
        }
    }
    static const StiffTable& get(double rate)
    {
        static std::mutex mx;
        static std::vector<std::unique_ptr<StiffTable>> cache;
        std::lock_guard<std::mutex> l(mx);
        for (auto& t : cache) if (t->fs == rate) return *t;
        cache.push_back(std::make_unique<StiffTable>());
        cache.back()->build(rate);
        return *cache.back();
    }
    double coef(double note, double s) const
    {
        const double n = std::clamp(note, 0.0, 127.0), k = std::clamp(s, 0.0, 1.0) * kSteps;
        const int n0 = std::min((int)n, 126), k0 = std::min((int)k, kSteps - 1);
        const double fn = n - n0, fk = k - k0;
        const double a0 = a[n0][k0] + fk * (a[n0][k0 + 1] - a[n0][k0]), a1 = a[n0 + 1][k0] + fk * (a[n0 + 1][k0 + 1] - a[n0 + 1][k0]);
        return a0 + fn * (a1 - a0);
    }
};

// The hammer (see HamSet). Units per sample: the hammer's velocity v0 = velocity / 127 x 0.01, its contact time at
// unit mass tcH (hardness: felt 3 ms .. steel 0.08 ms) x sqrt(mass); force F = K cRef (c / cRef)^p (felt p 4 ..
// steel 1.4: a felt hammer hit harder is stiffer = shorter contact = brighter). The string at the contact point moves
// with the loop's returning wave plus F / 2Z (and, from the strike position, the reflection off the near end
// arriving pos x period later, inverted): it pushes the hammer away, so contact time and bounces come from the string.
class Hammer
{
public:
    void prepare(double sr) { sr_ = sr; std::fill(std::begin(ring_), std::end(ring_), 0.0f); w_ = 0; }
    void start(const HamSet& h, int vel)
    {
        const double tcH = 0.003 * std::pow(0.08 / 3.0, (double)h.hard) * sr_;          // samples, unit mass
        m_ = std::pow(20.0, 2.0 * (double)h.mass - 1.0);                                   // 0.05 .. 20
        p_ = 4.0 - 2.6 * (double)h.hard;                                                // felt 4 (stiffens hard when squeezed) .. steel 1.4
        K_ = std::pow(M_PI / tcH, 2.0);                                                    // (unit mass)
        cRef_ = 0.01 * tcH / M_PI;
        Z_ = 0.6 * m_ * M_PI / (tcH * std::sqrt(m_));                                      // ~ the hammer's own impedance
        v_ = 0.01 * std::pow((double)vel / 127.0, 1.5);                                   // (a key's velocity curve)
        x_ = 0.0; xs_ = 0.0; t_ = 0; on_ = true;
        const double tc = tcH * std::sqrt(m_);
        life_ = (int)(tc * 8.0 + 0.06 * sr_);
        // the THUD (v2, Eugene: "pitched noise, a complex sound", heard as one with the strike): noise shaped by the
        // hammer's force (and a short tail: 12 .. 45 ms with mass) through four body modes at thudHz x 1, 1.47, 2.09,
        // 2.83 (soundboard-like, inharmonic), Q 6
        static constexpr double kModes[4] = { 1.0, 1.47, 2.09, 2.83 }, kModeG[4] = { 1.0, 0.7, 0.5, 0.35 };
        for (int i = 0; i < 4; ++i)
        {
            const double f = std::min(std::clamp((double)h.thudHz, 20.0, 1000.0) * kModes[i], 0.45 * sr_);
            const double w = 2.0 * M_PI * f / sr_, bw = w / 6.0, r = std::exp(-0.5 * bw);
            mA1_[i] = (float)(2.0 * r * std::cos(w)); mA2_[i] = (float)(-r * r); mG_[i] = (float)((1.0 - r) * kModeG[i]);
            m1_[i] = m2_[i] = 0.0f;
        }
        thEnvK_ = (float)std::exp(-1.0 / ((0.012 + 0.033 * (double)h.mass) * sr_));
        thEnv_ = 0.0f; fPk_ = (float)std::max(1e-9, K_ * cRef_);
    }
    // one sample: yRet = the loop's returning wave (audio units); returns the wave injected into the loop (audio units)
    float tick(float yRet, double posDelay)
    {
        if (!on_) { push(0.0f); return 0.0f; }
        const double c = x_ - xs_;
        const double F = c > 0.0 ? K_ * cRef_ * std::pow(c / cRef_, p_) : 0.0;
        const double u = F / (2.0 * Z_);                                                   // velocity wave into the string
        const double refl = read(posDelay);                                                 // its reflection off the near end
        const double vs = (double)yRet / kG + u - refl;
        v_ -= F / m_; x_ += v_; xs_ += vs;
        push((float)u);
        force_ = (float)F;
        if (++t_ > life_) on_ = false;
        return (float)((u - refl) * kG);
    }
    float thud(float amount)
    {
        // envelope: follows the force (instant attack: the knock starts with the contact), then the tail
        const float fN = force_ / fPk_;
        thEnv_ = std::max(fN, thEnv_ * thEnvK_);
        rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
        const float n = ((float)(rng_ >> 8) * (1.0f / 8388608.0f) - 1.0f) * std::min(thEnv_, 1.0f) * amount;
        float y = 0.0f;
        for (int i = 0; i < 4; ++i)
        {
            const float m = mA1_[i] * m1_[i] + mA2_[i] * m2_[i] + mG_[i] * n;
            m2_[i] = m1_[i]; m1_[i] = m; y += m;
        }
        force_ = 0.0f;
        return y * 0.2f;
    }
    bool on() const { return on_ || thEnv_ > 1e-5f; }
    void clear() { on_ = false; thEnv_ = 0.0f; for (int i = 0; i < 4; ++i) m1_[i] = m2_[i] = 0.0f; std::fill(std::begin(ring_), std::end(ring_), 0.0f); }
private:
    static constexpr double kG = 100.0;                                                    // (x2: Eugene found it very quiet)                                                     // velocity wave -> audio units
    void push(float v) { ring_[w_] = v; w_ = (w_ + 1) & (kRing - 1); }
    double read(double d) const
    {
        if (d < 1.0) return 0.0;
        d = std::min(d, (double)kRing - 2.0);
        const double rp = (double)w_ - d; const int i0 = (int)std::floor(rp); const double fr = rp - i0;
        const float a = ring_[i0 & (kRing - 1)], b = ring_[(i0 + 1) & (kRing - 1)];
        return a + fr * (b - a);
    }
    static constexpr int kRing = 8192;
    float ring_[kRing] = {};
    int w_ = 0, t_ = 0, life_ = 0;
    double sr_ = 48000.0, m_ = 1.0, p_ = 2.0, K_ = 1.0, cRef_ = 1.0, Z_ = 1.0, v_ = 0.0, x_ = 0.0, xs_ = 0.0;
    bool on_ = false;
    float force_ = 0.0f, fPk_ = 1.0f, thEnv_ = 0.0f, thEnvK_ = 0.0f, mA1_[4] = {}, mA2_[4] = {}, mG_[4] = {}, m1_[4] = {}, m2_[4] = {};
    uint32_t rng_ = 0x6D2B79F5u;
};

// ---- one voice card ------------------------------------------------------------------------------------------------
class Voice
{
public:
    static constexpr double kMaxClock =
#if defined(EXCITEBBD_DESKTOP) && !defined(EXCITEBBD_MPC_DSP)      // (EXCITEBBD_MPC_DSP: the test tools in the MPC's setting)
        256.0;                                  // ticks per sample (bounds the cost at the top of the keyboard)
#else
        48.0;                                   // MPC: to be measured on the devices
#endif

    // card = 0..15 (fixed: its tolerances), slot = 0..7 inside the lane (its place in the stereo spread)
    void prepare(double sr, int card, int slot)
    {
        sr_ = sr; card_ = card; slot_ = slot; fadeLen_ = std::max(1, (int)(0.008 * sr)); riseLen_ = std::max(1, (int)(0.010 * sr));
        {   // the VCO model's smoothing (control rate, 16 samples): wander ~0.4 s, jitter below 15 Hz, its rms scale
            const float dtc = 16.0f / (float)sr;
            vcoAw_ = 1.0f - std::exp(-dtc / 0.4f); vcoAj_ = 1.0f - std::exp(-2.0f * kPi * 15.0f * dtc);
            vcoJScale_ = 0.6f / std::sqrt((1.0f / 3.0f) * vcoAj_ / (2.0f - vcoAj_));
        }
        // smoothing as times, the same at every rate: per sample (gain 10 ms, noise and steal peak 70 ms), per
        // control step of 16 samples (drift 80 ms, a unison stack re-sharing 7 ms)
        auto per = [&](double ms, double steps) { return (float)(1.0 - std::exp(-steps / (0.001 * ms * sr))); };
        kGain_ = per(10.0, 1.0); kGainSlow_ = per(40.0, 1.0); kPeak_ = (float)std::exp(-1.0 / (0.070 * sr)); kDrift_ = per(80.0, 16.0); kUni_ = per(7.0, 16.0);
        for (int k = 0; k < 2; ++k) { osc_[k].setSampleRate(sr); env_[k].setSampleRate(sr); }
        ampEnv_.setSampleRate(sr);
        inLp_.setSampleRate(sr); heatBp_.setSampleRate(sr);
        gran_[0].prepare(sr, 0x2545F491u + (uint32_t)card * 977u);    // EXCITER GRAIN (exciter 1: the old seed)
        gran_[1].prepare(sr, 0x9E3779B9u + (uint32_t)card * 1013u);
        for (auto& f : flt_) f.setSampleRate(sr);
        flt_[2].setCompensate(true);
        stagesNow_ = stagesSel_ = 1024;
        bbd_.prepare(sr, stagesNow_, bbd::kJ60In, bbd::kJ60Out, 4096);     // (v1.0: up to 4096 stages per resonator)
        comp_.prepare(sr);
        dc_.prepare(sr, 10.0f);
        stiffTab_ = &StiffTable::get(sr);
        ham_.prepare(sr);
        hpR_ = (float)(1.0 - 2.0 * M_PI * 0.5 / sr);   // in-loop DC block: 0.5 Hz (3 Hz left low fundamentals ~10 ct sharp of their overtones)
        // tolerances: a fixed draw per card (as -1..1, scaled by ANALOG when used)
        mpc::dsp::Xorshift32 r(0xC0FFEEu + 7919u * (uint32_t)card);
        for (float& t : tol_) t = r.nextBipolar();
        rng_.reseed(0x5EEDu + 104729u * (uint32_t)card);
        rng2_.reseed(0xB0B5u + 7907u * (uint32_t)card);
        rng3_.reseed(0xA7A1u + 15485863u * (uint32_t)card);
        reset();
    }
    void reset()
    {
        bbd_.clear(); comp_.reset(); inLp_.reset(); heatBp_.reset(); eqFb_.reset(); dc_.reset(); for (int i = 0; i < kApN; ++i) apX_[i] = apY_[i] = 0.0f; shelf_.reset(); shF0_ = -1.0; ham_.clear(); hamY_ = 0.0f;
        for (auto& f : flt_) f.reset();
        for (int k = 0; k < 2; ++k) { env_[k].reset(); osc_[k].reset(); nHold_[k] = 0; nPh_[k] = 0; }
        ampEnv_.reset();
        fbLp_ = fbOut_ = hpX_ = hpY_ = fbNow_ = fbStep_ = 0.0f;
        clockNow_ = clockStep_ = 0.0; pitchNow_ = -1.0f; gate_ = false; active_ = false; peak_ = 0.0f; fadeLeft_ = 0; riseLeft_ = 0; pendChirp_ = false; panSlow_ = false;
        lfoPh_ = 0.5f + 0.5f * tol_[kTLfoPh]; lfoHold_ = 0.0f; lfo2Ph_ = 0.5f - 0.5f * tol_[kTLfoPh]; lfo2Hold_ = 0.0f; cur_ = nullptr; drift_ = driftTarget_ = 0.0f; driftCount_ = 0;
        wyNow_[0] = wyNow_[1] = 1.0f;
        for (int c = 0; c < 3; ++c) { vcoW_[c] = vcoT_[c] = vcoJ_[c] = 0.0f; vcoN_[c] = 0; }
    }

    bool active() const { return active_; }
    bool gate() const { return gate_; }
    int note() const { return note_; }
    // UNISON: this card is member idx of n on its note; detCt = the stack's whole detune spread (cents), width = its
    // stereo spread (0..2 = 0..200 %). snap: a card starting from silence takes its place at once, a re-shared one glides.
    // Engineered for immense Oberheim OB-Xa / Tom Sawyer wall-of-sound unison (8 -> 16 voices genuinely grows wider,
    // denser, and heavier instead of collapsing):
    //   * Alternating detune polarity across stereo pairs: BOTH L and R receive the full +/- detune swarm centered on
    //     concert pitch (eliminates static left-flat / right-sharp tilt and doubles internal beating bandwidth per ear).
    //   * Stereo field: pairs fan smoothly from a solid chest-anchoring center out to the walls (no hollow center hole
    //     at 150% width, and no lopsided pileup on low keys).
    //   * Pitch spread: weighted detune (tight core + wider outer wings scaling with stack size, golden-angle irrational
    //     offsets to prevent periodic comb-lock) + subtle analog CV-offset linear Hz component so sub-bass notes (A0)
    //     billow immediately like vintage VCO cards instead of freezing.
    //   * Level law: n^(-0.25) gives true analog summing mass (+4.5 dB at 8v, +6.0 dB at 16v vs 1v; +1.5 dB going 8->16).
    void setUnison(int idx, int n, float detCt, float width, bool snap)
    {
        float pan = 0.0f, u = 0.0f;
        const bool centre = n % 2 == 1;
        if (n > 1 && !(centre && idx == 0))
        {
            const int k = centre ? idx - 1 : idx, pairs = n / 2, j = k / 2;
            const float side = k % 2 == 0 ? -1.0f : 1.0f;
            const float detSign = (j & 1) ? -side : side;                                       // alternate +/- across L/R pairs
            // Smooth wall-to-wall stereo fan: inner pair anchors center chest, outer wings open wide L/R
            const float rNorm = pairs > 1 ? (float)(pairs - 1 - j) / (float)(pairs - 1) : 1.0f; // j=0 outermost (1.0) .. innermost (0.0)
            const float basePan = 0.15f + 0.85f * std::pow(rNorm, 0.75f);                       // 0.15..1.00 (solid center + wide walls)
            const float wScale = width <= 1.0f ? width : (1.0f + 0.55f * (width - 1.0f));       // >100% widens outer wings without hollowing center
            pan = side * std::min(1.0f, basePan * wScale);
            // Weighted detune: slightly wider outer wings as stacks grow past 4 voices, with golden-angle spread
            const float stackBoost = n > 4 ? (1.0f + 0.15f * std::log2((float)n * 0.25f)) : 1.0f;
            float m = 0.14f + 0.86f * (0.45f * rNorm + 0.55f * rNorm * rNorm);
            if (j > 0 && pairs > 1) m += 0.22f * (1.0f / (float)pairs) * std::sin(2.39996f * (float)j);
            u = detSign * m * stackBoost;
        }
        uniDetT_ = 0.5f * detCt * u * 0.01f;                                   // semitones
        uniDetHzT_ = (n > 1 && detCt > 0.0f) ? (u * std::min(detCt, 100.0f) * 0.01f * 0.45f) : 0.0f; // subtle analog CV-offset Hz floor for sub-bass churn
        uniPan_ = pan;
        uniGain_ = 1.0f / std::pow((float)std::max(1, n), 0.25f);
        uniN_ = n;
        if (snap) { uniDet_ = uniDetT_; uniDetHz_ = uniDetHzT_; } else panSlow_ = true; // re-shared: members move over (40 ms pan / level)
        panDirty_ = true;
    }
    // polyphonic aftertouch / CLAP note pressure for this card's note (0..1); the AFTERTOUCH source takes the larger of
    // it and the channel pressure
    void setPressure(float p) { pressure_ = p; }
    float pressure() const { return gate_ ? pressure_ : 0.0f; }
    float atRamped() const { return atSm_; }
    // meters: this card's peaks since the last call, max'ed into m[0..2] (exciter 1, exciter 2, into the resonator)
    void takeMeters(float* m) { for (int j = 0; j < 3; ++j) { m[j] = std::max(m[j], mPk_[j]); mPk_[j] = 0.0f; } }
    uint32_t age() const { return age_; }

    // clean = a STEAL of a sounding card: fade the old loop out (~5 ms), then start the note on a cleared chain.
    // Otherwise (CHIRP) the old ring stays in the buckets and sweeps to the new pitch as the clock moves.
    void noteOn(int note, int vel, uint32_t age, const LaneSet& s, bool retrigger, bool clean = false)
    {
        // a sounding card taken for a new note: its output dips out first (8 ms) and the note starts at the bottom.
        //  CLEAN: then on a cleared chain. CHIRP, when the pitch would jump (another key, no glide): then on the same
        //  chain, rising back in over 10 ms. A self-oscillating loop is at full level at once, so a card switched in
        //  place started its new note with no attack at all - a click on every Dynamic unison note (Eugene's Cello)
        const bool jump = retrigger && note != note_ && s.glideMs <= 0.5f;
        if (!starting_ && active_ && peak_ > 1e-3f && (clean || jump || fadeLeft_ > 0))
        {
            note_ = note; age_ = age; gate_ = true; pendVel_ = vel; pendOff_ = false; pressure_ = 0.0f; atSm_ = 0.0f;
            // (relMute_ is left alone: the old note's damped feed stays damped through the dip; noteOn at the bottom un-mutes)
            pendChirp_ = !clean;          // a card re-stolen mid-dip: the latest steal's mode
            if (fadeLeft_ == 0)
            {   // from where a rise left off, so a card retaken again mid-rise does not jump
                const float g = riseLeft_ > 0 ? 0.5f - 0.5f * std::cos(kPi * (1.0f - (float)riseLeft_ / (float)riseLen_)) : 1.0f;
                fadeLeft_ = std::max(1, (int)((float)fadeLen_ * (1.0f - std::acos(mpc::clamp(2.0f * g - 1.0f, -1.0f, 1.0f)) / kPi)));
                riseLeft_ = 0;
            }
            return;
        }
        note_ = note; age_ = age; if (retrigger && !active_) snapPan_ = true;   // a stolen card glides, no click
        pressure_ = 0.0f; atSm_ = 0.0f;
        target_ = (float)note;
        velNorm_ = (float)vel / 127.0f;
        if (retrigger)
        {
            uint32_t h = (age + 1u) * 2654435761u ^ (uint32_t)card_ * 40503u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
            rnd_ = (float)(h & 0xFFFFFF) / 8388608.0f - 1.0f;     // RANDOM: per note (its own hash: the card's noise stays as it was)
            if (s.lfoMode[0] == 1) lfoPh_ = 0.0f;                 // RETRIG LFOs restart
            if (s.lfoMode[1] == 1) lfo2Ph_ = 0.0f;
        }
        velGain_[0] = 1.0f - s.ex[0].vel + s.ex[0].vel * (float)vel / 127.0f;
        velGain_[1] = 1.0f - s.ex[1].vel + s.ex[1].vel * (float)vel / 127.0f;
        if (s.ham.mix > 0.0f) ham_.start(s.ham, vel);                 // HAMMER: struck at note on
        ampVel_ = 1.0f - s.amp.vel + s.amp.vel * (float)vel / 127.0f;
        if (pitchNow_ < 0.0f || !active_ || s.glideMs <= 0.5f) pitchNow_ = target_;    // glide only from a sounding pitch
        if (!active_)
        {
            for (auto& f : flt_) f.unlatch();
            // a fresh card: free-running oscillators (random start phases), the chain at the selected length
            osc_[0].reset(rng_.nextFloat()); osc_[1].reset(rng_.nextFloat());
            stagesNow_ = stagesSel_; bbd_.resizeKeep(stagesNow_); clockNow_ = 0.0;
            wyNow_[0] = xyWeight(s.xyY, 0); wyNow_[1] = xyWeight(s.xyY, 1);
        }
        if (retrigger && stagesNow_ != stagesSel_) { stagesNow_ = stagesSel_; bbd_.resizeKeep(stagesNow_); clockNow_ = 0.0; }
        quietSamples_ = 0;
        gate_ = true; active_ = true; peak_ = 1.0f; ctrl_ = 0;   // (ctrl_ 0: the first sample runs a control step)
        relMute_ = 1.0f;
        gran_[0].noteOn(); gran_[1].noteOn();                         // GRAIN: a new capture
        setEnvTimes(s);                                               // set envelope delays/times before gateOn so Delay stage starts on the first note
        env_[0].gateOn(retrigger); env_[1].gateOn(retrigger); for (auto& f : flt_) f.gateOn(retrigger);
        ampEnv_.gateOn(retrigger);
        panDirty_ = true;
    }
    // mono legato: a new pitch without retriggering
    void slideTo(int note) { note_ = note; target_ = (float)note; panDirty_ = true; }
    void noteOff() { if (fadeLeft_ > 0) { pendOff_ = true; return; } gate_ = false; env_[0].gateOff(); env_[1].gateOff(); for (auto& f : flt_) f.gateOff(); ampEnv_.gateOff(); }

    // per block: the panel's envelope times with this card's tolerance, the chain length
    void beginBlock(const LaneSet& s)
    {
        bbd_.setChipAndStage(s.bbdChip, s.stages);
        if (s.stages != stagesSel_) { stagesSel_ = s.stages; stagesNow_ = stagesSel_; bbd_.setStages(stagesNow_); clockNow_ = 0.0; }
        // the envelope times / place from the panel: at the card's next control step (every 16 samples on its own
        // count), not here - a host block boundary falls anywhere, and a place set there (between a steal, a legato
        // slide or a stack re-share and the next step) made the sound depend on the block size
        panDirty_ = true;
    }
    // envelope times with this card's per-card tolerance (called before gateOn and on control steps)
    void setEnvTimes(const LaneSet& s)
    {
        const float a = s.analog;
        for (int k = 0; k < 2; ++k)
        {
            const ExcSet& e = s.ex[k];
            const float tm = 1.0f + 0.12f * a * tol_[kTEnv0 + k];
            env_[k].set(e.dly * tm, e.att * tm, e.dec * tm, e.sus, e.rel * tm);
            flt_[k].setEnv(s.flt[k], tm);
        }
        flt_[2].setEnv(s.flt[2], 1.0f + 0.12f * a * tol_[kTEnv2]);
        { const float tm = 1.0f + 0.12f * a * tol_[kTEnv2]; ampEnv_.set(s.amp.dly * tm, s.amp.att * tm, s.amp.dec * tm, s.amp.sus, s.amp.rel * tm); }
    }
    // the envelope times and the stereo place from a panel (per block, or per control step when modulated)
    void envPan(const LaneSet& s)
    {
        const float a = s.analog;
        setEnvTimes(s);
        // in a steal's dip the OLD sound is still fading out where it was: the new key's place / gain wait for the bottom
        // (noteOn there marks them due again); set here, at whatever host block boundary fell inside the dip, they would
        // move the old sound and make the result depend on the block size
        if (fadeLeft_ > 0) { panDirty_ = true; return; }
        // stereo place, SPREAD = width, + a little per-card scatter with ANALOG:
        //  KEY   like a piano, C0 left .. C3 centre .. C6 right: one key always sits in one place
        //  VOICE each card its own place (OB / UB-Xa): chords fan out, but a key lands wherever its card is
        static const float kPos[16] = {
            -0.15f, 0.15f, -0.45f, 0.45f, -0.75f, 0.75f, -1.0f, 1.0f,
            -0.08f, 0.08f, -0.30f, 0.30f, -0.60f, 0.60f, -0.88f, 0.88f
        };
        // (a unison stack sits centered with wall-to-wall stereo spread; tame key-spread on large stacks so low bass
        //  like A0 stays balanced L/R instead of getting shoved into one speaker)
        const float rawPos = s.spreadByVoice && uniN_ < 2 ? kPos[slot_ & 15] : mpc::clamp(((float)note_ - 60.0f) / 36.0f, -1.0f, 1.0f);
        const float pos = uniN_ >= 2 ? rawPos / std::sqrt((float)uniN_) : rawPos;
        const float centre = mpc::clamp(s.pan + s.spread * pos + 0.05f * a * tol_[kTPan], -1.0f, 1.0f);
        const float pan = mpc::clamp(centre + uniPan_ * (uniPan_ < 0.0f ? 1.0f + centre : 1.0f - centre), -1.0f, 1.0f);
        float gl, gr; mpc::dsp::equalPowerPan(pan, gl, gr);
        const float lvl = s.level * mpc::dsp::dbToGain(1.0f * a * tol_[kTLevel]) * 0.7071f * uniGain_ * s.keyGain(note_);   // -6 dB per voice: a 4-note chord fits
        gLt_ = gl * lvl; gRt_ = gr * lvl;
    }

    // add n samples into L / R; ext = the lane's external input (mono)
    void render(const LaneSet& s, const ModCtx& mc, float bendSt, const float* ext, float* L, float* R, int n)
    {
        if (!cur_) cur_ = &s;
        for (int i = 0; i < n; ++i)
        {
            if ((ctrl_++ & 15) == 0)
            {
                control(s, mc, bendSt, i);
                if (snapPan_) { gL_ = gLt_; gR_ = gRt_; snapPan_ = false; }   // a new note starts in place (after its routings)
                if (panSlow_ && std::fabs(gLt_ - gL_) + std::fabs(gRt_ - gR_) < 1e-4f) panSlow_ = false;
            }
            float y = sample(*cur_, ext ? ext[i] : 0.0f);
            dbgY_ = y;
            {   // OUTPUT AMP: runs always (its state stays valid if turned up mid-note); AMOUNT blends dry .. VCA
                const float ae = ampEnv_.process();
                const float a = cur_->amp.amt;
                if (a > 0.0f) y *= (1.0f - a) + a * (ae * ampVel_);   // a = 1: exactly ae * ampVel_ as before
            }
            if (fadeLeft_ > 0)                                      // a steal: dip out, then start the note (noteOn)
            {
                y *= 0.5f + 0.5f * std::cos(kPi * (1.0f - (float)fadeLeft_ / (float)fadeLen_));
                if (--fadeLeft_ == 0)
                {
                    const int nt = note_; const uint32_t ag = age_; const bool off = pendOff_;
                    if (pendChirp_)
                    {   // CHIRP: the same chain at the new pitch, in its new place at once (silent now), rising back in
                        pendChirp_ = false; starting_ = true;
                        noteOn(nt, pendVel_, ag, s, true);
                        starting_ = false;
                        uniDet_ = uniDetT_; uniDetHz_ = uniDetHzT_; snapPan_ = true; riseLeft_ = riseLen_;
                    }
                    else { reset(); cur_ = &s; noteOn(nt, pendVel_, ag, s, true); beginBlock(s); }
                    if (off) noteOff();
                }
            }
            else if (riseLeft_ > 0) { y *= 0.5f - 0.5f * std::cos(kPi * (1.0f - (float)riseLeft_ / (float)riseLen_)); --riseLeft_; }
            const float kg = panSlow_ ? kGainSlow_ : kGain_;        // ~10 ms: pan moves with legato keys, no clicks;
            gL_ += kg * (gLt_ - gL_); gR_ += kg * (gRt_ - gR_);     // 40 ms: a unison stack re-sharing
            L[i] += y * gL_; R[i] += y * gR_;
            if (!gate_ && quietSamples_ >= quietWindow_) break;
        }
        // Preserve the original peak and fully closed VCA exits.
        if (!gate_ && (quietSamples_ >= quietWindow_ ||
                       (!env_[0].active() && !env_[1].active() && peak_ < 1e-4f) ||
                       (cur_ && cur_->amp.amt >= 1.0f && !ampEnv_.active())))
        {
            active_ = false; bbd_.clear(); fbLp_ = fbOut_ = hpX_ = hpY_ = 0.0f; eqFb_.reset();
        }
        if (bad_ || !std::isfinite(peak_)) { bad_ = false; reset(); }   // went non-finite (should not happen): start clean
    }

    double debugClock() const { return clockNow_; }
    float debugFc(int k) const { return dbgFc_[k]; }
    // per-pass gain components at harmonic n of the current note (BBD filters, feedback low-pass, Fb Track EQ)
    void debugLoss(int n, double& bbdG, double& lpG, double& eqG) const
    {
        const double f = dbgF0_ * n, w = 2.0 * M_PI * f / sr_;
        const std::complex<double> z = std::exp(std::complex<double>(0.0, -w));
        const double al = 1.0 - fbG_;
        lpG = std::abs((1.0 - al) / (1.0 - al * z));
        bbdG = bbd_.filterGain(f);
        const auto& c = eqFb_.coeffs();
        const std::complex<double> z2 = z * z;
        eqG = std::abs(((double)c.b0 + (double)c.b1 * z + (double)c.b2 * z2) / (1.0 + (double)c.a1 * z + (double)c.a2 * z2));
    }
    int debugStages() const { return stagesNow_; }

private:
    enum { kTVco0, kTVco1, kTClock, kTLoss, kTFbCut, kTInCut, kTEnv0, kTEnv1, kTLevel, kTPan, kTLfoRate, kTLfoPh, kTDrive, kTFlt0, kTFlt1, kTFlt2, kTEnv2, kNumTol };   // append only: the draw order is each card's character

    static float lfoWave(int shape, float ph, float hold)
    {
        switch (shape)
        {
            case 0: return std::sin(2.0f * kPi * ph);
            case 1: return ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph;
            case 2: return 1.0f - 2.0f * ph;
            case 3: return ph < 0.5f ? 1.0f : -1.0f;
            default: return hold;
        }
    }
    // one LFO step: FREE / RETRIG run on the card's own clock (rate +-8 % with ANALOG), SYNC follows the lane's phase
    float lfoStep(int k, const LaneSet& s, const ModCtx& mc, float dtc, int i)
    {
        float& ph = k ? lfo2Ph_ : lfoPh_;
        float& hold = k ? lfo2Hold_ : lfoHold_;
        const int shape = k ? s.lfo2Shape : s.lfoShape;
        if (s.lfoMode[k] == 2)
        {
            const double p = mc.syncPh[k] + mc.syncInc[k] * i;
            const float np = (float)(p - std::floor(p));
            if (np < ph) hold = k ? rng2_.nextBipolar() : rng_.nextBipolar();
            ph = np;
        }
        else
        {
            ph += (k ? s.lfo2Rate : s.lfoRate) * (1.0f + 0.08f * s.analog * tol_[kTLfoRate]) * dtc;
            if (ph >= 1.0f) { ph -= std::floor(ph); hold = k ? rng2_.nextBipolar() : rng_.nextBipolar(); }   // LFO 2: own generator
        }
        return lfoWave(shape, ph, hold);
    }

    void control(const LaneSet& base, const ModCtx& mc, float bendSt, int i)
    {
        const float dtc = 16.0f / (float)sr_;
        // the LFOs run from the panel as last modulated (an LFO can move the other's rate)
        const LaneSet& prev = cur_ ? *cur_ : base;
        const float lfo = lfoStep(0, prev, mc, dtc, i), lfo2 = lfoStep(1, prev, mc, dtc, i);
        // AFTERTOUCH, smoothed (PRESSURE RAMP: ms to ~95 %, both ways): keyboards send pressure only once the key is
        // pushed into the bed, a beat after the note, and often in a burst; unsmoothed that lands as a second attack
        atSm_ += (1.0f - std::exp(-dtc * 3000.0f / std::max(1.0f, prev.atRamp))) * (std::max(mc.aftertouch, pressure_) - atSm_);
        // modulation: this card's own copy of the panel, with every routing applied in normalised space
        cur_ = &base;
        if (mc.plan && mc.plan->n > 0)
        {
            const float src[kNumModSrc] = { 0.0f, lfo, lfo2, envLevel_[0], envLevel_[1], velNorm_,
                                            ((float)note_ - 60.0f) / 60.0f, mc.wheel, atSm_, rnd_ };
            int ks[kModSlots]; float off[kModSlots]; int nk = 0;
            for (int j = 0; j < mc.plan->n; ++j)
            {
                const int k = mc.plan->k[j];
                const float d = mc.plan->dep[j] * src[mc.plan->src[j]];
                int t = 0; while (t < nk && ks[t] != k) ++t;
                if (t == nk) { ks[nk] = k; off[nk++] = 0.0f; }
                off[t] += d;
            }
            float p[kMaxLaneParams];
            std::memcpy(p, mc.plain, sizeof(float) * (size_t)mc.nParams);
            for (int t = 0; t < nk; ++t) p[ks[t]] = mc.params[ks[t]]->toPlain(mpc::clamp(mc.norm[ks[t]] + off[t], 0.0f, 1.0f));
            mc.fill(mod_, p);
            mod_.hq = base.hq;                                    // (globals: not in the lane's panel)
            mod_.xfLo = base.xfLo; mod_.xfN = base.xfN; mod_.xfSide = base.xfSide;
            mod_.xyY = base.xyY;
            cur_ = &mod_;
            envPan(mod_);
        }
        // a new note / stack place since the last step: its key pan, overlap gain and stack gain now, not at the next
        // host block (that made steals, re-shared stacks and legato depend on the block size)
        else if (panDirty_) envPan(base);
        if (fadeLeft_ == 0) panDirty_ = false;                    // (in a steal's dip envPan keeps it due)
        const LaneSet& s = *cur_;
        const float a = s.analog;
        // the voice filters: exciter 1, exciter 2 (before the resonator), output (after it); each card's cutoff off
        // by up to +-0.12 oct (ANALOG 100 %); every control step (16 samples), so the envelopes sweep smoothly
        for (int k = 0; k < 3; ++k)
            dbgFc_[k] = flt_[k].update(s.flt[k], pitchNow_, velNorm_, 0.12f * a * tol_[k < 2 ? kTFlt0 + k : kTFlt2], s.hq);

        if (s.glideMs > 0.5f && pitchNow_ >= 0.0f) pitchNow_ += (target_ - pitchNow_) * (1.0f - std::exp(-dtc * 1000.0f / s.glideMs * 2.3f));
        else pitchNow_ = target_;
        // drift: a slow random walk of the card's tuning (+-6 ct at ANALOG 100 %), a new target every 0.3..1.5 s
        if (--driftCount_ <= 0) { driftTarget_ = rng_.nextBipolar() * 6.0f; driftCount_ = (int)((0.3f + 1.2f * rng_.nextFloat()) / dtc); }
        drift_ += (driftTarget_ - drift_) * kDrift_;
        const float driftSt = drift_ * a * 0.01f;
        uniDet_ += kUni_ * (uniDetT_ - uniDet_);                              // a re-shared stack glides (~7 ms)
        uniDetHz_ += kUni_ * (uniDetHzT_ - uniDetHz_);
        float uniHzSt = 0.0f;
        if (std::fabs(uniDetHz_) > 1e-5f)
        {
            const float baseHz = std::max(16.0f, mpc::dsp::midiToHz(mpc::clamp(pitchNow_ + bendSt, 0.0f, 127.0f)));
            uniHzSt = 12.0f * std::log2(mpc::clamp(1.0f + uniDetHz_ / baseHz, 0.92f, 1.08f));
        }
        const float common = pitchNow_ + bendSt + driftSt + uniDet_ + uniHzSt;
        // the VCO model (as in a UB-Xa voice: oscillators that never quite agree): exciter 1, exciter 2 and the resonator
        // clock each wander on their own (+-3 ct, a new target every 0.5..2 s, ~0.4 s glide) plus a fast jitter (noise FM,
        // ~0.6 ct rms below 15 Hz). Independent per oscillator: the exciters and the loop slowly phase against each other,
        // which breaks up the regular beating between chord notes
        {
            const float aw = vcoAw_, aj = vcoAj_, jScale = vcoJScale_;          // (sample-rate constants: prepare)
            for (int c = 0; c < 3; ++c)
            {
                if (--vcoN_[c] <= 0) { vcoT_[c] = rng3_.nextBipolar() * 3.0f; vcoN_[c] = (int)((0.5f + 1.5f * rng3_.nextFloat()) / dtc); }
                vcoW_[c] += aw * (vcoT_[c] - vcoW_[c]);
                vcoJ_[c] += aj * (rng3_.nextBipolar() * jScale - vcoJ_[c]);
            }
        }
        // DETUNE: the exciters and the resonator split around the note (the heard pitch stays centred); the side
        // alternates by card, so chord notes do not all lean the same way
        const float half = 0.005f * s.detune * ((card_ & 1) ? 1.0f : -1.0f);
        for (int k = 0; k < 2; ++k)
            osc_[k].setFrequency(mpc::dsp::midiToHz(common + s.ex[k].tune + 0.04f * a * tol_[kTVco0 + k] + 0.01f * a * (vcoW_[k] + vcoJ_[k]) - half));
        const float resNote = common + s.resTune + 0.03f * a * tol_[kTClock] + 0.01f * a * (vcoW_[2] + vcoJ_[2]) + half
                            + lfo * s.lfoPitch * 0.01f + s.envPitch * envLevel_[0];
        inLp_.set(mpc::clamp(s.inCut * std::exp2(0.12f * a * tol_[kTInCut]), 20.0f, 0.45f * (float)sr_), 0.0f);
        if (s.heat > 0.0f)
        {
            heatBp_.set(mpc::clamp(s.color, 100.0f, 8000.0f), 0.35f);
            heatD_ = 1.0f + 12.0f * s.heat; heatBias_ = 0.3f * s.heat; heatTb_ = mpc::dsp::fastTanh(heatBias_); heatSq_ = std::sqrt(heatD_);
        }

        // the BBD clock & stage-fidelity filter: total loop delay = 1 / f0 (polarity -: half a period).
        // Each (chip, selected stages) pair uses its exact pre-cached 5th-order Holters-Parker filter table so
        // 64..4096 stages progress smoothly from dark/gloomy lo-fi to bright hi-fi with exact phase compensation,
        // and fbLp_ adds a clock-tracking Nyquist guard (0.42 * F_bbd) to prevent low-stage aliasing resonance.
        bbd_.setChipAndStage(s.bbdChip, stagesSel_);
        const double maxClk = (s.bbdChip == bbd::kChipHiFi) ? (kMaxClock * 2.0) : kMaxClock;
        const double f0 = mpc::dsp::midiToHz(mpc::clamp(resNote, 0.0f, 127.0f));
        dbgF0_ = f0;
        const double fBbdEst = (double)stagesNow_ * f0;
        const float nyqCap = (float)std::max(140.0, 0.42 * fBbdEst);
        const float fc = std::min(mpc::clamp(s.fbCut * std::exp2(lfo * s.lfoFbCut * 2.0f + 0.12f * a * tol_[kTFbCut]), 20.0f, 0.45f * (float)sr_), nyqCap);
        const float g = std::tan(kPi * fc / (float)sr_);
        fbG_ = g / (1.0f + g);

        const double period = (s.pol == 1 ? 0.5 : 1.0) / f0;
        hamPos_ = (double)s.ham.pos * sr_ / f0;                           // HAMMER: the near-end reflection's delay
        const double w = 2.0 * M_PI * f0 / sr_;
        const std::complex<double> z = std::exp(std::complex<double>(0.0, -w));
        const double al = 1.0 - fbG_;
        const std::complex<double> hLp = (1.0 - al) / (1.0 - al * z);
        const std::complex<double> hHp = (1.0 - z) / (1.0 - (double)hpR_ * z);
        // STIFFNESS: kApN first-order allpasses (coefficient apA_ < 0) in the loop: low partials see more delay than high
        // ones, so the upper partials run sharp (a stiff string). Their delay at f0 is taken out of the chain; at most
        // half the period goes to them (high notes get less)
        apOn_ = s.stiff > 0.0f;
        double apDelay = 0.0;
        if (apOn_)
        {
            double a = stiffTab_->coef(std::log2(f0 / 440.0) * 12.0 + 69.0, s.stiff);
            // samples per section at DC ((1-a)/(1+a)): at most 35 % of the period, and only what the chain can give up (its
            // 4-sample floor and the other filters' delay: a note near the top of the range has no room)
            const double rest0 = bbd_.filterPhaseDelay(f0) - std::arg(hLp) / (2.0 * M_PI * f0) + 1.0 / sr_;
            const double room = (period - rest0) * sr_ - 6.0;
            const double maxT = std::min(0.35 * period * sr_, 0.8 * room) / kApN;
            if ((1.0 - a) / (1.0 + a) > maxT) a = (1.0 - maxT) / (1.0 + maxT);
            if (a > -0.02) apOn_ = false;                                 // (no room on a very short loop: off, not a pure delay)
            else
            {
                apA_ = (float)a;
                const std::complex<double> hAp = (a + z) / (1.0 + a * z);
                apDelay = -kApN * std::arg(hAp) / w / sr_;
            }
        }
        // BRIGHTNESS: a high shelf in the loop giving back part of the treble the BBD filters / FB CUT take on every pass
        // (a C5 passes ~500 times a second: its overtones were -40..-80 dB after 0.1 s). The shelf (corner 2.5 f0) gets
        // s.bright of the loss at 4 f0 (max 18 dB), then is scaled down until no frequency up to 12 f0 gets back more
        // than it lost relative to f0 (loop gain never above the fundamental's: no runaway partial). Recomputed only
        // when f0 / the knob / FB CUT move.
        shOn_ = s.bright > 0.0f;
        double shDelay = 0.0;
        if (shOn_)
        {
            if (std::fabs(f0 - shF0_) > 0.002 * f0 || s.bright != shB_ || fbG_ != shG_)
            {
                shF0_ = f0; shB_ = s.bright; shG_ = fbG_;
                auto loss = [&](double f) {
                    const std::complex<double> zz = std::exp(std::complex<double>(0.0, -2.0 * M_PI * f / sr_));
                    return bbd_.filterGain(f) * std::abs((1.0 - al) / (1.0 - al * zz));
                };
                auto shMag = [&](const mpc::dsp::BiquadCoeffs& c, double f) {
                    const std::complex<double> z1 = std::exp(std::complex<double>(0.0, -2.0 * M_PI * f / sr_)), z2 = z1 * z1;
                    return std::abs(((double)c.b0 + (double)c.b1 * z1 + (double)c.b2 * z2) / (1.0 + (double)c.a1 * z1 + (double)c.a2 * z2));
                };
                const double fTop = std::min(4.0 * f0, 0.4 * sr_);
                const double l0 = loss(f0);
                double db = std::min(18.0, (double)s.bright * 20.0 * std::log10(l0 / std::max(1e-6, loss(fTop))));
                const float fc = (float)std::min(2.5 * f0, 0.4 * sr_);
                mpc::dsp::BiquadCoeffs c = mpc::dsp::BiquadCoeffs::highShelf(sr_, fc, 0.6f, (float)db);
                for (int it = 0; it < 4 && db > 0.05; ++it)
                {
                    double worst = 0.0;                              // dB a frequency would gain over f0's loop gain
                    for (int k = 1; k <= 24; ++k)
                    {
                        const double f = f0 * (1.0 + 11.0 * k / 24.0);
                        if (f > 0.45 * sr_) break;
                        worst = std::max(worst, 20.0 * std::log10(shMag(c, f) * loss(f) / (shMag(c, f0) * l0)));
                    }
                    if (worst <= 0.01) break;
                    db = std::max(0.0, db - worst - 0.1);
                    c = mpc::dsp::BiquadCoeffs::highShelf(sr_, fc, 0.6f, (float)db);
                }
                // normalise the shelf to unity at f0 (the fundamental's loop gain stays FB / FB TRACK's business)
                const double g0 = shMag(c, f0);
                c.b0 = (float)(c.b0 / g0); c.b1 = (float)(c.b1 / g0); c.b2 = (float)(c.b2 / g0);
                shC_ = c; shDb_ = db;
                shelf_.setCoeffs(c);
            }
            const std::complex<double> z2 = z * z;
            const std::complex<double> hSh = ((double)shC_.b0 + (double)shC_.b1 * z + (double)shC_.b2 * z2) / (1.0 + (double)shC_.a1 * z + (double)shC_.a2 * z2);
            shDelay = -std::arg(hSh) / w / sr_;
        }
        const double rest = bbd_.filterPhaseDelay(f0) - std::arg(hLp) / (2.0 * M_PI * f0) + 1.0 / sr_ + apDelay + shDelay;
        const double chain = std::max(period - rest, 4.0 / sr_);
        bool jump = clockNow_ <= 0.0;
        // the clock bounds the cost: past maxClk the chain halves; when a doubled chain would run below 80 % of it
        // (hysteresis: no flapping) it grows back towards the selected length (a bend / glide / LFO that went up and came
        // down again). (It used to wait for half of maxClk: a note whose own clock sits in the top half - which note-on
        // picks - never got its length back after a bend; MPC, kMaxClock 48: 512 stages before, 256 after)
        while (2.0 * stagesNow_ / (chain * sr_) > maxClk && stagesNow_ > 64) { stagesNow_ >>= 1; bbd_.resizeKeep(stagesNow_); jump = true; }
        while (stagesNow_ < stagesSel_ && 4.0 * stagesNow_ / (chain * sr_) < 0.8 * maxClk) { stagesNow_ <<= 1; bbd_.resizeKeep(stagesNow_); jump = true; }
        const double clockTarget = std::min(2.0 * stagesNow_ / (chain * sr_), maxClk);
        if (jump) clockNow_ = clockTarget;
        clockStep_ = (clockTarget - clockNow_) / 16.0;

        // When the bucket chain hits its floor (4 samples) or the clock ceiling (maxClk), the loop's actual period
        // is longer than 1/f0 and its real resonant mode sits below f0. Pointing the FB TRACK peak EQ at the
        // unreachable f0 over-boosts that lower mode past unity (infinite self-oscillation that defeats REL DAMP).
        // Past that ceiling, drop the EQ boost to 0 dB (loop magnitude <= 1 everywhere) and match REL DAMP to the
        // actual loop period; unclamped notes are completely untouched.
        const bool clamped = (period - rest < 4.0 / sr_) || (2.0 * stagesNow_ / (chain * sr_) > maxClk);
        double eqPeriod = period;
        if (clamped)
        {
            const double actualChain = 2.0 * stagesNow_ / (clockTarget * sr_);
            eqPeriod = actualChain + rest;
        }

        // Require at least two loop periods of continuous quiet, even on low notes.
        quietWindow_ = (int)std::ceil(sr_ * std::max(0.040, 2.0 * eqPeriod));

        // FB TRACK: a peak EQ at f0 gives back the loop's loss there; the per-pass feedback is scaled so every note
        // decays like C3. In deep filter stopbands (e.g. 64 stages / SAD1024 on high notes), taper the EQ boost cleanly
        // so passband frequencies below f0 are never pushed past unity (prevents excessive low-stage resonance).
        const double rawLoss = bbd_.filterGain(f0) * std::abs(hLp * hHp);
        const double loss = std::max(0.25, rawLoss);
        const double stopTaper = mpc::clamp((rawLoss - 0.15) / 0.35, 0.0, 1.0);
        double eqGiveBack = clamped ? 0.0 : (double)s.fbTrack * stopTaper;
        // this card's loop: its loss per pass differs by up to +-10 % (ANALOG 100 %); after note off the loop always
        // decays, even when it self-oscillates while held
        float gNow = s.fb;
        if (!gate_) gNow = std::min(gNow, 0.999f);
        if (gNow < 1.0f) gNow = 1.0f - (1.0f - gNow) * (1.0f + 0.1f * a * tol_[kTLoss]);
        if (!clamped && gNow < 1.0f && gNow > 0.0f && stopTaper > 0.0)
        {
            const double t = s.fbTrack * stopTaper, fb = gNow, r0 = -std::log(fb * loss) * f0, r1 = -std::log(fb) * kRefHz;
            const double gt = std::exp(-std::pow(r0, 1.0 - t) * std::pow(r1, t) / f0);
            eqGiveBack = loss < 1.0 ? std::clamp(1.0 - std::log(gt / fb) / std::log(loss), t, 1.0) : t;
            gNow = (float)(gt / std::pow(loss, 1.0 - eqGiveBack));
        }
        // Progressive resonance width across stage counts: tighter/more focused in lower modes (64..256),
        // smoothly widening towards open broadband resonance at 2048..4096 (no harsh Q=2 / +9 dB filter spikes).
        static constexpr float kStageEqQ[bbd::kNumStageBins] = { 1.45f, 1.30f, 1.15f, 1.00f, 0.88f, 0.72f, 0.58f };
        const float eqQ = kStageEqQ[bbd::stageBinOf(stagesSel_)];
        const float eqDb = (float)std::min(6.0, -20.0 * std::log10(loss) * eqGiveBack);
        eqFb_.setCoeffs(clamped || eqDb < 0.05f ? mpc::dsp::BiquadCoeffs::identity()
                                                : mpc::dsp::BiquadCoeffs::peak(sr_, (float)std::min(f0, 0.45 * sr_), eqQ, eqDb));
        // REL DAMP: a hand on the string after note off. The knob is a decay time (T60), even by ear: 4 s x 0.01^d
        // (30 % ~1 s, 50 % 400 ms, 70 % 160 ms, 100 % 40 ms), the same for every note; the exciter's feed into the loop
        // (its own release) is muted at the same rate, or a long exciter release keeps the string ringing
        muteK_ = 1.0f;
        if (!gate_ && s.relDamp > 0.0f)
        {
            const double t60 = 4.0 * std::pow(0.01, (double)s.relDamp);
            gNow = std::min(gNow, (float)std::pow(10.0, -3.0 * eqPeriod / t60));
            muteK_ = (float)std::pow(10.0, -3.0 / (t60 * sr_));
        }
        fbStep_ = (gNow - fbNow_) / 16.0f;
        drive_ = 0.35f + 2.5f * mpc::clamp(s.drive * (1.0f + 0.1f * a * tol_[kTDrive]), 0.0f, 1.0f);
    }

    float sample(const LaneSet& s, float extIn)
    {
        // exciters
        float exc = 0.0f;
        for (int k = 0; k < 2; ++k)
        {
            const ExcSet& e = s.ex[k];
            // BLEND (hidden; 50 % = both at full level) * XY Y (50 % = exact 1.0 on both exciters)
            const float wb = k == 0 ? std::min(1.0f, 2.0f - 2.0f * s.blend) : std::min(1.0f, 2.0f * s.blend);
            const float wyT = xyWeight(s.xyY, k);
            if (wyNow_[k] != wyT) { wyNow_[k] += kGain_ * (wyT - wyNow_[k]); if (std::fabs(wyT - wyNow_[k]) < 1e-6f) wyNow_[k] = wyT; }
            const float w = wb * wyNow_[k];
            if (!e.on || w <= 0.0f) { envLevel_[k] = env_[k].process(); flt_[k].envStep(); continue; }
            // (a silent envelope gives 0 x the oscillator: it only keeps its phase - the same sound, bit for bit)
            float vco = 0.0f;
            if (!env_[k].silent()) vco = osc_[k].process(e.shape, e.warp, e.sync, e.fold); else osc_[k].skip();
            nPh_[k] += e.nrate / (float)sr_;
            if (nPh_[k] >= 1.0f) { nPh_[k] -= std::floor(nPh_[k]); nHold_[k] = rng_.nextBipolar(); }
            float src = (1.0f - e.noise) * vco + e.noise * nHold_[k] * 1.2f;
            // EXT IN: up to 50 % the audio input is added (full level at 50 %); from there the oscillator / noise fade
            // out instead, so 100 % = the input alone
            if (k == 0 && s.ext > 0.0f) src = src * std::min(1.0f, 2.0f - 2.0f * s.ext) + extIn * std::min(1.0f, 2.0f * s.ext);
            flt_[k].envStep();
            envLevel_[k] = env_[k].process();
            // the amp envelope FIRST, then the filter: a resonant filter rings on after a short envelope
            src *= envLevel_[k] * velGain_[k];
            if (flt_[k].on()) src = flt_[k].process(src);
            if (s.gr[k].mix > 0.0f) src = gran_[k].run(s.gr[k], src, !env_[k].silent(), gate_, sr_);
            float contrib = w * src * e.level;
            if (k == 0 && s.ham.mix > 0.0f) contrib *= 1.0f - s.ham.mix;   // (HAMMER replaces exciter 1's oscillator by its mix)
            mPk_[k] = std::max(mPk_[k], std::fabs(contrib));
            exc += contrib;
        }
        // HAMMER: its wave into the loop (it hears the loop's last returning sample), scaled like exciter 1
        float thud = 0.0f;
        hamDirect_ = 0.0f;
        if (s.ham.mix > 0.0f)
        {
            const float w0 = std::min(1.0f, 2.0f - 2.0f * s.blend);
            hamDirect_ = s.ham.mix * w0 * s.ex[0].level * ham_.tick(hamY_, hamPos_);
            exc += hamDirect_;
            if (s.ham.thud > 0.0f) { thud = ham_.thud(s.ham.thud * s.ham.mix); exc += 0.5f * thud; }   // (it drives the string too)
        }
        // HEAT: mid-band analog-style saturation (around COLOR): the band pushed up and bent (a little asymmetric:
        // even harmonics), the rest untouched
        if (s.heat > 0.0f)
        {
            const float b = heatBp_.process(exc, mpc::dsp::SVF::Mode::Bandpass);
            const float d = heatD_, bias = heatBias_;                 // (per control step: control())
            const float sat = (mpc::dsp::fastTanh(d * b + bias) - heatTb_) * 0.8f / heatSq_;
            exc += s.heat * (sat - b) + 0.35f * s.heat * sat;
        }
        // resonator
        if (!gate_) relMute_ *= muteK_;
        const float x = inLp_.process(exc, mpc::dsp::SVF::Mode::Lowpass) * relMute_;
        mPk_[2] = std::max(mPk_[2], std::fabs(x));
        clockNow_ += clockStep_;
        fbNow_ += fbStep_;
        // hiss & clock bleed follow the voice (a closing VCA): they fade with the loop after note off, so the card can sleep
        const float actGate = gate_ ? 1.0f : std::min(1.0f, peak_ * 30.0f);
        const float hiss = s.hiss * 0.004f * rng_.nextBipolar() * actGate;
        float bbdIn = x + fbOut_ + hiss;
        if (s.bbdComp > 0.0f) bbdIn = comp_.compress(bbdIn, s.bbdComp);
        float y = bbd_.tick(bbdIn, clockNow_);
        hamY_ = y;
        if (s.bbdComp > 0.0f) y = comp_.expand(y, s.bbdComp);
        const float bleed = s.bbdBleed > 0.0f ? bbd_.clockBleed(clockNow_, s.bbdBleed, actGate) : 0.0f;
        fbLp_ += fbG_ * (y - fbLp_);
        const float hp = fbLp_ - hpX_ + hpR_ * hpY_;
        hpX_ = fbLp_; hpY_ = hp;
        float eq = eqFb_.process(hp);
        if (shOn_) eq = shelf_.process(eq);
        if (apOn_)
            for (int i = 0; i < kApN; ++i)
            {
                const float yv = apA_ * (eq - apY_[i]) + apX_[i];
                apX_[i] = eq; apY_[i] = yv; eq = yv;
            }
        // Per-chip silicon loop saturation (derivative <= 1 everywhere -> strictly feedback-safe):
        //  Juno-60: balanced symmetric; MN3005: warm even-harmonic asymmetry; SAD1024: gritty asymmetric bite; Hi-Fi: extra headroom
        float sat;
        switch (s.bbdChip)
        {
            case bbd::kChipMn3005: { const float d = drive_ * 1.12f; sat = (mpc::dsp::fastTanh(eq * d + 0.14f) - 0.139092f) / d; break; }
            case bbd::kChipSad1024:{ const float d = drive_ * 1.28f; sat = (mpc::dsp::fastTanh(eq * d - 0.22f) + 0.216518f) / d; break; }
            case bbd::kChipHiFi:   { const float d = drive_ * 0.72f; sat = mpc::dsp::fastTanh(eq * d) / d; break; }
            default:               sat = mpc::dsp::fastTanh(eq * drive_) / drive_; break;
        }
        fbOut_ = mpc::dsp::sanitize((s.pol == 1 ? -fbNow_ : fbNow_) * sat);
        // (HAMMER: the wave it launches reaches the bridge at once - heard with the loop's output, not one loop trip later)
        const float out = dc_.process((1.0f - s.mix) * exc + s.mix * (y + bleed + hamDirect_)) + thud;
        peak_ = std::max(std::fabs(out), peak_ * kPeak_);
        // OUTPUT FILTER: the finished voice (dry exciter + resonator), with its own envelope
        flt_[2].envStep();
        float o = out;
        if (flt_[2].on())
        {   // through the OUTPUT FILTER, with a soft ceiling as an analog filter has (drive, a model's own gain, a peak on
            // a harmonic): untouched below full scale, bent above it, never past 2
            o = flt_[2].process(out);
            const float a = std::fabs(o);
            if (a > 1.0f) o = std::copysign(1.0f + mpc::dsp::fastTanh(a - 1.0f), o);
        }
        if (!std::isfinite(o)) { bad_ = true; return 0.0f; }      // a broken state: silent, cleared at the block's end
        if (o != out) peak_ = std::max(peak_, std::fabs(o));      // a resonant output filter rings on: the card sleeps after it
        // Keep peak_ unchanged for hiss, clock bleed and voice stealing. Check both
        // sides of the output filter so a ringing filter or a closed cutoff cannot
        // hide a tail. Sparse grains can have silent gaps, so retain their old rule.
        if (!gate_)
        {
            const bool quiet = std::fabs(out) < 1e-4f && std::fabs(o) < 1e-4f &&
                               s.gr[0].mix <= 0.0f && s.gr[1].mix <= 0.0f &&
                               !env_[0].active() && !env_[1].active();
            quietSamples_ = quiet ? quietSamples_ + 1 : 0;
        }
        return o;
    }

    int quietSamples_ = 0, quietWindow_ = 0;
    double sr_ = 48000.0;
    int card_ = 0, slot_ = 0;
    float tol_[kNumTol] = {};
    MorphOsc osc_[2];
    DADSR env_[2], ampEnv_;                                   // (ampEnv_: the OUTPUT AMP envelope)
    float ampVel_ = 1.0f;
    float wyNow_[2] = { 1.0f, 1.0f };
    mpc::dsp::SVF inLp_, heatBp_;
    float heatD_ = 1.0f, heatBias_ = 0.0f, heatTb_ = 0.0f, heatSq_ = 1.0f;   // HEAT's shaper, from the panel (control())
    VoiceFilter flt_[3];                    // exciter 1, exciter 2, output
    float dbgFc_[3] = {};
    double dbgF0_ = 100.0;
    bool bad_ = false;                      // the output went non-finite: reset at the block's end
    float kGain_ = 0.002f, kGainSlow_ = 0.0005f, kPeak_ = 0.9997f, kDrift_ = 0.004f, kUni_ = 0.05f;   // smoothing coefficients (prepare)
    mpc::dsp::DCBlocker dc_;
    static constexpr int kApN = StiffTable::kN;
    const StiffTable* stiffTab_ = nullptr;
    Hammer ham_; float hamY_ = 0.0f, hamDirect_ = 0.0f; double hamPos_ = 0.0;
    bool shOn_ = false; double shF0_ = -1.0, shDb_ = 0.0; float shB_ = -1.0f, shG_ = -1.0f;
    mpc::dsp::BiquadCoeffs shC_; mpc::dsp::Biquad shelf_;
    bool apOn_ = false; float apA_ = 0.0f, apX_[kApN] = {}, apY_[kApN] = {};
    mpc::dsp::Biquad eqFb_;
    mpc::dsp::Xorshift32 rng_{ 0x5EEDu };
    bbd::Line bbd_;
    bbd::Compander comp_;
    int stagesNow_ = 1024, stagesSel_ = 1024;
    float hpR_ = 0.9996f, hpX_ = 0, hpY_ = 0, fbLp_ = 0, fbOut_ = 0, fbG_ = 0.5f, fbNow_ = 0, fbStep_ = 0, drive_ = 1;
    double clockNow_ = 0, clockStep_ = 0;
    float nHold_[2] = {}, nPh_[2] = {}, envLevel_[2] = {}, velGain_[2] = { 1, 1 };
    float lfoPh_ = 0, lfoHold_ = 0, lfo2Ph_ = 0, lfo2Hold_ = 0, drift_ = 0, driftTarget_ = 0, velNorm_ = 0.7f, rnd_ = 0.0f;
    mpc::dsp::Xorshift32 rng2_, rng3_;   // rng3_: the VCO model (wander + jitter); never draw new randomness from rng_
    // three free-running 'VCOs' per card (exciter 1, exciter 2, resonator clock): each its own slow wander and fast jitter,
    // in cents at ANALOG 100 %
    float vcoW_[3] = {}, vcoT_[3] = {}, vcoJ_[3] = {};
    int vcoN_[3] = {};
    float vcoAw_ = 0.0f, vcoAj_ = 0.0f, vcoJScale_ = 1.0f;
    float relMute_ = 1.0f, muteK_ = 1.0f;
    Granulator gran_[2];                                                  // EXCITER GRAIN, one per exciter
    // REL DAMP: the exciter's feed into the loop after note off
    float pressure_ = 0.0f, atSm_ = 0.0f;     // AFTERTOUCH: this note's own pressure, and the ramped value the routings get
    float dbgY_ = 0.0f;                                                   // the last output sample (tests)
    float uniDet_ = 0.0f, uniDetT_ = 0.0f, uniDetHz_ = 0.0f, uniDetHzT_ = 0.0f, uniPan_ = 0.0f, uniGain_ = 1.0f; int uniN_ = 1;   // UNISON place (setUnison)
    float mPk_[3] = {};   // meters: peak of exciter 1, exciter 2 (after their levels) and of the resonator's input
    const LaneSet* cur_ = nullptr;           // the panel this card plays: the lane's, or mod_ when routings apply
    LaneSet mod_;
    int driftCount_ = 0;
    float gL_ = 0, gR_ = 0, gLt_ = 0, gRt_ = 0, peak_ = 0;
    bool snapPan_ = true, pendOff_ = false;
    int fadeLen_ = 384, fadeLeft_ = 0, pendVel_ = 100, riseLen_ = 480, riseLeft_ = 0;
    bool pendChirp_ = false, panSlow_ = false, starting_ = false, panDirty_ = false;
    float pitchNow_ = -1, target_ = 60;
    int note_ = -1;
    uint32_t age_ = 0;
    bool gate_ = false, active_ = false;
    unsigned ctrl_ = 0;
};

} // namespace excite
