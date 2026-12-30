// voice/harmonics.h - HARMONICS: one FM reader on the resonator's ring, AFTER the loop (the ring itself never changes).
// The BBD's output runs on into a history two note periods long; a read head sits one period back and an operator at
// RATIO x the note swings it: phase modulation of whatever is ringing. Added to the output: swung head - resting head,
// with a notch at the note, so the fundamental stays exactly the ring's own (Eugene 2026-12-24: "I think this works").
//  * KNOB h: index = top x h^2 (opens gradually); top = 4 / sqrt(ratio), 5 at most, less on high notes (sidebands of the
//    fundamental stay below ~13 kHz).
//  * The operator is locked to the RING's phase (a lock-in on the resting head): the oscillators start anywhere, so with
//    a free operator the same key gave another tone on every press.
//  * What it bends is mostly the NOTE (own(): 4 poles at 1.6 x the note). Bending the whole ring, every overtone sprouted
//    sidebands of its own: chords sounded overdriven though nothing clipped (Eugene; roughness of a pad chord 0.67 -> 0.24).
//  * The swinging head plays the ring up to 1 + index x ratio times as fast: a low-pass in front of the history keeps
//    what it reads below Nyquist.
// SPDX-License-Identifier: MIT
#pragma once
#include "dsp/oscillator.h"
#include "dsp/svf.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace excite {

inline const char* const kHarmRatioNames[] = { "0.5", "1", "2", "3", "5", "7", "1.41", "2.76", "3.5" };   // whole ones, then the metallic ones (2.76 = a bar's 2nd partial)
inline constexpr float kHarmRatios[] = { 0.5f, 1.0f, 2.0f, 3.0f, 5.0f, 7.0f, 1.41f, 2.76f, 3.5f };
constexpr int kNumHarmRatios = 9;

class Harmonics
{
public:
    void prepare(double sr)
    {
        sr_ = sr;
        size_t n = 1024; while ((double)n < 0.25 * sr) n <<= 1;          // 1.8 periods of the lowest note (8.2 Hz)
        buf_.assign(n, 0.0f); mask_ = (int)n - 1; fc_ = lpc_ = 0.0;
        lp_.setSampleRate(sr); mixStep_ = (float)(1.0 / (0.005 * sr));
        reset();
    }
    void reset() { on_ = false; restart(); }
    // a card starting from silence: what lies before the note is silence (nothing to wait for)
    void restart() { fill_ = 0; fresh_ = true; clearState(); }
    bool on() const { return on_; }

    // the FM index at knob 100 % for a note (shared with EXCITER 1's FM strike)
    static double topIndex(double f0, int ratio)
    {
        const double r = kHarmRatios[std::clamp(ratio, 0, kNumHarmRatios - 1)];
        // 7 and the metallic ones fold sooner: lower ceilings (the first five as tuned by ear)
        return std::clamp(((ratio > 4 ? 11000.0 : 13000.0) / f0 - 1.0) / r - 1.0, 0.0, std::min(5.0, 4.0 / std::sqrt(r)));
    }
    // every control step (16 samples): knob 0..1, ratio index, the note's period in seconds; depth 0..1 = the FM envelope
    // (and the hand-over from the FM strike), amt 0..1 = how much of the overtones is heard (0 = bypassed)
    void control(float h, int ratio, double period, float depth = 1.0f, float amt = 1.0f)
    {
        if (amt <= 0.0f) h = 0.0f;
        if (h <= 0.0f && (!on_ || mix_ <= 0.0f)) { if (on_) { on_ = false; } fresh_ = false; return; }
        ratio = std::clamp(ratio, 0, kNumHarmRatios - 1);
        const double per = std::clamp(period * sr_, 4.0, (double)(mask_ - 8) / 1.8), f0 = sr_ / per;
        if (!on_) { on_ = true; if (!fresh_) fill_ = 0; clearState(); r_ = ratio; op_ = 0.0; per_ = per; idx_ = 0.0f; }
        want_ = ratio;
        if (r_ != want_ && mix_ <= 0.0f) { r_ = want_; op_ = kHarmRatios[r_] * car_; op_ -= std::floor(op_); }                      // a new RATIO: out, switch, in (5 ms each)
        const double r = kHarmRatios[r_];
        const bool fast = r_ > 4;
        const float idxT = (float)(topIndex(f0, r_) * h * h) * depth;
        inv_ = 1.0 / per_; invStep_ = (1.0 / per - inv_) / 16.0;           // (turns per sample: no division per sample)
        perStep_ = (per - per_) / 16.0; idxStep_ = (idxT - idx_) / 16.0f;
        const bool ready = fresh_ || (double)fill_ > 1.85 * per;          // switched on in the middle of a note: once the history is full
        mixT_ = r_ == want_ && ready ? std::min(1.0f, 10.0f * h) * amt : 0.0f;
        // (filters are set anew only once they are 0.2 ct off: the drift moves the note all the time)
        const double lpc = std::max(2.5 * f0, (fast ? 0.32 : 0.45) * sr_ / (1.0 + std::max(idx_, idxT) * r));
        if (std::fabs(lpc - lpc_) > 1e-4 * lpc_) { lpc_ = lpc; lp_.set((float)lpc, 0.0f); }
        if (std::fabs(f0 - fc_) > 1e-4 * fc_)
        {
            fc_ = f0;
            const double K = std::tan(M_PI * std::min(kOwn * f0, 0.45 * sr_) / sr_);
            static constexpr double q[2] = { 0.54119610, 1.3065630 };
            for (int j = 0; j < 2; ++j) { const double n = 1.0 / (1.0 + K / q[j] + K * K); own_[j].b0 = (float)(K * K * n); own_[j].a1 = (float)(2.0 * (K * K - 1.0) * n); own_[j].a2 = (float)((1.0 - K / q[j] + K * K) * n); }
            const double w = 2.0 * M_PI * std::min(f0, 0.45 * sr_) / sr_, al = std::sin(w) / 3.0;   // notch, Q 1.5
            n0_ = (float)(1.0 / (1.0 + al)); n1_ = (float)(-2.0 * std::cos(w) / (1.0 + al)); n2_ = (float)((1.0 - al) / (1.0 + al));
        }
        lockK_ = (float)(1.0 / std::max(1.0 * per, 0.004 * sr_));         // (two poles)
        // the ring's phase against the carrier, unwrapped (RATIO 0.5 needs whole turns), moved over the next 16 samples
        float d = 0.0f;
        if (i2_ * i2_ + q2_ * q2_ > 1e-14f)
        {
            d = std::atan2(q2_, i2_) / (2.0f * (float)M_PI) - ph_; d -= std::floor(d + 0.5f);
            // at once while the note starts, then slowly: the lock-in's ripple (2 f0, 3 f0 ...) read every 16 samples folds
            // down on high notes and shook the operator (C6: tones 140 Hz beside every harmonic, -27 dB)
            if (lockN_ < 24) ++lockN_; else d *= 0.06f;
        }
        phStep_ = d / 16.0f;
    }

    // one sample: y = the resonator's output; returns what HARMONICS adds
    float tick(float y)
    {
        w_ = (w_ + 1) & mask_; buf_[(size_t)w_] = own(lp_.process(y, mpc::dsp::SVF::Mode::Lowpass)); if (fill_ <= mask_) ++fill_;
        per_ += perStep_; inv_ += invStep_; idx_ += idxStep_; ph_ += phStep_;
        car_ += inv_; if (car_ >= 2.0) car_ -= 2.0;
        op_ += kHarmRatios[r_] * inv_; if (op_ >= 1.0) op_ -= std::floor(op_);   // its own phase: 1.41 x a wrapped carrier would jump
        const float c = (float)car_;
        const float rest = at(per_);
        i_ += lockK_ * (rest * mpc::dsp::WavetableSine::lookup(c) - i_);
        q_ += lockK_ * (rest * mpc::dsp::WavetableSine::lookup(c + 0.25f) - q_);
        i2_ += lockK_ * (i_ - i2_); q2_ += lockK_ * (q_ - q2_);
        const float op = mpc::dsp::WavetableSine::lookup((float)op_ + kHarmRatios[r_] * ph_);
        const float x = at(per_ * (1.0 + (double)(idx_ * op) * (1.0 / (2.0 * M_PI)))) - rest;
        const float o = n0_ * x + s1_; s1_ = n1_ * (x - o) + s2_; s2_ = n0_ * x - n2_ * o;
        mix_ += std::clamp(mixT_ - mix_, -mixStep_, mixStep_);
        return mix_ * o;
    }

private:
    // the operator reads mostly the NOTE: a 4-pole Butterworth a little above it (a rich ring made every overtone of every
    // note sprout sidebands of its own: chords sounded overdriven though nothing clipped)
    float own(float x)
    {
        for (auto& b : own_) { const float o = b.b0 * x + b.z1; b.z1 = 2.0f * b.b0 * x - b.a1 * o + b.z2; b.z2 = b.b0 * x - b.a2 * o; x = o; }
        return x;
    }
    static constexpr double kOwn = 1.6;                       // x the note
    struct Own { float b0 = 1, a1 = 0, a2 = 0, z1 = 0, z2 = 0; } own_[2];
    void clearState() { lp_.reset(); for (auto& b : own_) b.z1 = b.z2 = 0.0f; lockN_ = 0; i_ = q_ = i2_ = q2_ = s1_ = s2_ = mix_ = mixT_ = 0.0f; ph_ = phStep_ = idxStep_ = 0.0f; car_ = op_ = perStep_ = invStep_ = 0.0; }
    float at(double d) const
    {
        const int k = (int)d;
        if (k + 1 >= fill_) return 0.0f;
        const float f = (float)(d - k), a = buf_[(size_t)((w_ - k) & mask_)], b = buf_[(size_t)((w_ - k - 1) & mask_)];
        return a + f * (b - a);
    }
    std::vector<float> buf_;
    mpc::dsp::SVF lp_;
    double sr_ = 48000.0, per_ = 100.0, perStep_ = 0.0, car_ = 0.0, op_ = 0.0, inv_ = 0.01, invStep_ = 0.0, fc_ = 0.0, lpc_ = 0.0;   // fc_, lpc_: what the filters are set for
    int mask_ = 0, w_ = 0, fill_ = 0, r_ = 1, want_ = 1;
    int lockN_ = 0;
    bool on_ = false, fresh_ = true;
    float idx_ = 0, idxStep_ = 0, ph_ = 0, phStep_ = 0, i_ = 0, q_ = 0, i2_ = 0, q2_ = 0, lockK_ = 0.01f;
    float n0_ = 1, n1_ = 0, n2_ = 0, s1_ = 0, s2_ = 0, mix_ = 0, mixT_ = 0, mixStep_ = 0.004f;
};

} // namespace excite
