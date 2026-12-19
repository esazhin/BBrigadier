// fx.h - the shared BBD effects after the lanes: BBD CHORUS and BBD DELAY (send / return, like a mixer).
// Both run the same bucket-brigade model as the resonators (bbd.h): the delay time IS the clock, so moving the time
// repitches what is in the chain (tape-like), and long times give a slow clock: darker, grittier repeats.
// SPDX-License-Identifier: MIT
#pragma once
#include "bbd.h"
#include "dsp/math.h"
#include "dsp/onepole.h"
#include "dsp/svf.h"
#include <algorithm>
#include <cmath>

namespace excite
{

// Juno-style stereo chorus: one short BBD per side (64..1024 stages, default 256 = MN3009-like), triangle LFO in antiphase.
class BbdChorus
{
public:
    static constexpr int kStages = 256, kMaxStages = 1024;
    void prepare(double sr)
    {
        sr_ = sr;
        ns_ = kStages;
        for (auto& l : line_) l.prepare(sr, ns_, bbd::kJ60In, bbd::kJ60Out, kMaxStages);
        for (auto& c : comp_) c.prepare(sr);
        for (auto& f : fbLp_) f.setCutoff(5000.0f, sr);
        for (auto& f : aa_) f.setSampleRate(sr);
        for (auto& a : rc_) for (auto& f : a) f.setSampleRate(sr);
        actK_ = (float)std::exp(-1.0 / (0.08 * sr));
        reset();
    }
    void reset()
    {
        for (auto& l : line_) l.clear();
        for (auto& c : comp_) c.reset();
        fb_[0] = fb_[1] = 0.0f; actEnv_ = 0.0f;
        for (auto& f : fbLp_) f.reset();
        for (auto& f : aa_) f.reset();
        for (auto& a : rc_) for (auto& f : a) f.reset();
        cnt_ = 0;
    }
    // how long the wet output can still be heard after the send stops (s): -100 dB of feedback passes at the longest time
    double tailSeconds() const
    {
        const double passes = fbAmt_ > 0.01f ? std::log(1e-5) / std::log((double)fbAmt_) : 1.0;
        return 0.05 + passes * timeMs_ * (1.0 + 0.9 * depth_) * 0.001;
    }
    // rate Hz, depth 0..1, timeMs = centre delay, fb 0..0.9
    void set(float rate, float depth, float timeMs, float fb) { rate_ = rate; depth_ = depth; timeMs_ = timeMs; fbAmt_ = fb; }
    // v1.0 BBD chip bench: chip 0..3, stages 64..1024, compander 0..1, clock bleed 0..1
    void setChip(int chip, int stages, float comp, float bleed)
    {
        for (auto& l : line_) l.setChip(chip);
        stages = std::clamp(stages, 64, kMaxStages);
        if (stages != ns_) { ns_ = stages; for (auto& l : line_) l.resizeKeep(ns_); }
        compAmt_ = std::clamp(comp, 0.0f, 1.0f);
        bleedAmt_ = std::clamp(bleed, 0.0f, 1.0f);
    }

    // in: the chorus send (stereo); out: added into oL / oR (wet only)
    void process(const float* inL, const float* inR, float* oL, float* oR, int n, float ret)
    {
        const float inc = rate_ / (float)sr_;
        for (int i = 0; i < n; ++i)
        {
            ph_ += inc; if (ph_ >= 1.0f) ph_ -= 1.0f;
            const float tri = 4.0f * std::fabs(ph_ - 0.5f) - 1.0f;            // -1..1
            const float in[2] = { inL[i], inR[i] };
            const float sigPk = std::max(std::fabs(in[0]) + std::fabs(fb_[0]), std::fabs(in[1]) + std::fabs(fb_[1]));
            actEnv_ = std::max(sigPk, actEnv_ * actK_);
            const float actGate = std::min(1.0f, actEnv_ * 30.0f);
            float y[2];
            for (int s = 0; s < 2; ++s)
            {
                const float m = s ? -tri : tri;
                const double ms = std::max(0.6, (double)timeMs_ * (1.0 + 0.9 * depth_ * m));
                const double clock = 2.0 * ns_ / (ms * 0.001 * sr_);
                // clock-tracking filters as the delay has (0.4 x the clock): long times + depth run short stages at a
                // slow clock whose images would sing above the chorus; at the usual times the corner is above the BBD's
                // own filters and changes nothing
                if ((cnt_ & 31) == 0)
                {
                    const float fc = (float)std::min(0.4 * clock * sr_ * 0.5, 0.45 * sr_);
                    aa_[s].set(fc, 0.3f); rc_[s][0].set(fc, 0.3f); rc_[s][1].set(fc, 0.3f);
                }
                float bIn = aa_[s].process(in[s] + fb_[s], mpc::dsp::SVF::Mode::Lowpass);
                if (compAmt_ > 0.0f) bIn = comp_[s].compress(bIn, compAmt_);
                y[s] = line_[s].tick(bIn, clock);
                if (compAmt_ > 0.0f) y[s] = comp_[s].expand(y[s], compAmt_);
                y[s] = rc_[s][1].process(rc_[s][0].process(y[s], mpc::dsp::SVF::Mode::Lowpass), mpc::dsp::SVF::Mode::Lowpass);
                fb_[s] = fbAmt_ * mpc::dsp::fastTanh(fbLp_[s].process(y[s]));
                // (after the feedback tap: fed back, the bleed would hold its own gate open and never stop)
                if (bleedAmt_ > 0.0f) y[s] += line_[s].clockBleed(clock, bleedAmt_, actGate);
            }
            oL[i] += ret * y[0]; oR[i] += ret * y[1];
            ++cnt_;
        }
    }

private:
    double sr_ = 48000.0;
    bbd::Line line_[2];
    bbd::Compander comp_[2];
    mpc::dsp::OnePoleLP fbLp_[2];
    float fb_[2] = {}, ph_ = 0.0f, rate_ = 0.5f, depth_ = 0.5f, timeMs_ = 4.0f, fbAmt_ = 0.0f;
    float compAmt_ = 0.0f, bleedAmt_ = 0.0f, actEnv_ = 0.0f, actK_ = 0.9997f;
    int ns_ = kStages;
    mpc::dsp::SVF aa_[2], rc_[2][2];
    unsigned cnt_ = 0;
};

// MULTI-TAP patterns: where the taps sit along ONE chain (fractions of it: the delay TIME is the last tap, the whole
// chain), and each tap's level and pan (SPREAD scales the pans). MN3011 is the real part: 3328 stages, outputs after
// 396, 662, 1194, 1726, 2790 and 3328 (its uneven spacing is what made it a reverb / room chip); the others run on
// the 4096-stage chain. The feedback is taken from the last tap, as on the hardware.
inline constexpr int kMaxPatternTaps = 6;
struct TapPattern { const char* name; int stages, n; float pos[kMaxPatternTaps], level[kMaxPatternTaps], pan[kMaxPatternTaps]; };
inline constexpr TapPattern kTapPatterns[] = {
    { "MN3011", 3328, 6, { 396 / 3328.f, 662 / 3328.f, 1194 / 3328.f, 1726 / 3328.f, 2790 / 3328.f, 1.0f },
                         { 0.45f, 0.40f, 0.55f, 0.50f, 0.70f, 1.0f }, { -0.8f, 0.7f, -0.4f, 0.9f, -0.6f, 0.0f } },
    { "Even",    4096, 4, { 0.25f, 0.5f, 0.75f, 1.0f }, { 0.50f, 0.60f, 0.75f, 1.0f }, { -0.8f, 0.8f, -0.4f, 0.0f } },
    { "Dotted",  4096, 3, { 0.375f, 0.75f, 1.0f }, { 0.60f, 0.75f, 1.0f }, { -0.7f, 0.7f, 0.0f } },
    { "Triplet", 4096, 3, { 1.0f / 3.0f, 2.0f / 3.0f, 1.0f }, { 0.60f, 0.75f, 1.0f }, { -0.7f, 0.7f, 0.0f } },
};
inline constexpr int kNumTapPatterns = 4;
inline const char* const kTapPatternNames[] = { "MN3011", "Even", "Dotted", "Triplet" };

// PITCH RAMP: the analog pitch shifter - two BBDs whose clocks ramp (sawtooth), crossfaded by VCAs, so the output
// always comes from a line whose delay is sliding. Pitch = the slope of the delay-time ramp: a BBD is a FIFO counted in
// clock ticks, so a sample leaves at f(read) / f(written) times its pitch; with the delay time ramping linearly at
// slope r (seconds per second) that ratio is exactly e^-r, whatever the delay. At the end of its ramp a line's clock
// jumps back - and the buckets still hold samples written at the old rate, which come out at a wrong pitch until they
// have all been clocked through (~ the delay at the jump). So each line's VCA stays shut for that flush time after its
// reset, then fades in while the other fades out (sin^2, the gains sum to 1). Rising pitch flushes slowly (the jump
// goes to the LONG end) and limits up-shifts to about a fifth per pass; down-shifts flush at the short end: an octave.
// Short lines (2048 stages, MN3008-like, 4..60 ms) flush fast; in the delay they sit in the loop, in front of the
// main chain, so every pass (every repeat) is shifted once more. The ramp PERIOD follows the interval, as long as the
// span (40 ms: the clock stays >= 45 kHz on 2048 stages) allows, 80..600 ms: a periodic shifter turns a tone into
// sidebands 1 / period apart (an 80 ms period: 12.5 Hz, a granular, rough low end), and a small shift on a short ramp
// puts the two lines only ~1 ms apart - a comb notch right in the crossfade.
class BbdShifter
{
public:
    static constexpr int kStages = 2048;
    static constexpr double kMinPeriodMs = 80.0, kMaxPeriodMs = 600.0, kSpanMs = 40.0;   // ramp period range, the span aimed for
    static constexpr double kMinMs = 4.0, kSettleMs = 0.5;                                // shortest delay, filters' settling
    static constexpr float kMaxUp = 7.0f, kMaxDown = -12.0f;                   // semitones per pass
    void prepare(double sr)
    {
        sr_ = sr;
        glideK_ = 1.0f - std::exp(-16.0f / (0.03f * (float)sr_));
        for (auto& l : line_) l.prepare(sr, kStages, bbd::kJ60In, bbd::kJ60Out, kStages);
        reset();
    }
    void reset() { for (auto& l : line_) l.clear(); ph_ = 0.0; semiNow_ = semiWant_; ctl_ = 0; update(); }
    void setSemitones(float st) { semiWant_ = std::clamp(st, kMaxDown, kMaxUp); }
    float process(float x)
    {
        if ((ctl_++ & 15) == 0)
        {   // a knob move glides (~30 ms): the ramp's slope and range change smoothly, no jump in the clocks
            semiNow_ += glideK_ * (semiWant_ - semiNow_);
            if (semiNow_ != semiDone_) update();                     // (settled: nothing to recompute)
        }
        ph_ += inc_; if (ph_ >= 1.0) ph_ -= 1.0;
        float y = 0.0f;
        for (int k = 0; k < 2; ++k)
        {
            double p = ph_ + 0.5 * k; if (p >= 1.0) p -= 1.0;
            const double clock = 2.0 * kStages / (tauAt(p) * 0.001 * sr_);
            y += window(p) * line_[k].tick(x, clock);     // both lines always clocked (the shut one is flushing)
        }
        return y;
    }
    // the average time through the shifter (ms): the delay subtracts it from its own chain, so the repeats stay on time
    double meanDelayMs() const { return mean_; }

private:
    // delay (ms) of a line at ramp phase p: down from the long end for rising pitch (r < 0), up from the short end for falling
    double tauAt(double p) const { return kMinMs + span_ * (r_ < 0.0 ? 1.0 - p : p); }
    // a line's VCA: shut while its stale buckets flush (0..d), up over d..0.5, open to 0.5 + d, down to 1 (sums to 1 with the other)
    float window(double p) const
    {
        if (p < d_) return 0.0f;
        const double f = 0.5 - d_;
        if (p < 0.5) { const double u = std::sin(0.5 * M_PI * (p - d_) / f); return (float)(u * u); }
        if (p < 0.5 + d_) return 1.0f;
        const double u = std::cos(0.5 * M_PI * (p - 0.5 - d_) / f); return (float)(u * u);
    }
    void update()
    {
        r_ = -(double)semiNow_ * std::log(2.0) / 12.0;            // the delay-time slope for e^-r = the ratio
        period_ = std::clamp(kSpanMs / std::max(std::fabs(r_), 1e-6), kMinPeriodMs, kMaxPeriodMs);
        span_ = std::fabs(r_) * period_;
        inc_ = 1.0 / (period_ * 0.001 * sr_);
        // flush time after the jump: the buckets turn over once (integral of clock = N): tau0 (e^r - 1) / r
        const double tau0 = tauAt(0.0), kf = std::fabs(r_) > 1e-9 ? (std::exp(r_) - 1.0) / r_ : 1.0;
        d_ = std::min(0.45, (tau0 * kf + kSettleMs) / period_);
        // mean transit (a sample written when the delay was tau(t) e^-r arrives after tau (1 - e^-r) / r), window-weighted
        // over both lines. The window is symmetric about the middle of its open part, (1 + d) / 2, and integrates to
        // 1/2; tau is linear in p: so the mean is exactly tau at that point (it was a 64-step sum of sin / cos)
        const double kt = std::fabs(r_) > 1e-9 ? (1.0 - std::exp(-r_)) / r_ : 1.0;
        mean_ = tauAt(0.5 * (1.0 + d_)) * kt;
        semiDone_ = semiNow_;
    }
    double sr_ = 48000.0, ph_ = 0.0, inc_ = 0.0, r_ = 0.0, span_ = 0.0, d_ = 0.0, mean_ = kMinMs, period_ = kMinPeriodMs;
    float semiWant_ = 0.0f, semiNow_ = 0.0f, semiDone_ = 1e9f, glideK_ = 0.0f;
    unsigned ctl_ = 0;
    bbd::Line line_[2];
};

// Stereo BBD echo: a 4096-stage chain per side (MN3005-like). Time glides (repitch), wow LFO, tone + saturation in the
// loop, optional ping-pong (mono in on the left, repeats cross sides).
// MODES: ECHO (the above), MULTI-TAP (taps along the chain, kTapPatterns), PITCH RAMP (a BbdShifter per side in the
// loop: each repeat a set interval higher or lower), SLAP (one short repeat from a 1024-stage chain, no feedback).
class BbdDelay
{
public:
    static constexpr int kStages = 4096, kMaxStages = 8192;
    static constexpr double kMaxMs = 4000.0;   // a synced 1/1 at 60 bpm (the FREE knob stops at 2 s); long = a slow, dark clock
    enum Mode { kEcho, kMultiTap, kPitchRamp, kSlap, kNumModes };
    // SLAP: one repeat, 40..180 ms, from a 1024-stage chain (MN3207 / MN3007 class) instead of 4096: for the same
    // time the clock is 4x slower, so the clock-tracking filters close to 0.4 x clock = 10 kHz at 40 ms, 4.5 kHz at
    // 90 ms, 2.3 kHz at 180 ms - the dark, slightly gritty slapback of short-chain units. No feedback (Fb and Tone rest);
    // PING-PONG puts the slap on the other side (left in -> right out)
    static constexpr int kSlapStages = 1024;
    static constexpr double kSlapMinMs = 40.0, kSlapMaxMs = 180.0;
    void prepare(double sr)
    {
        sr_ = sr;
        for (auto& l : line_) l.prepare(sr, kStages, bbd::kJ60In, bbd::kJ60Out, kMaxStages);
        for (auto& c : comp_) c.prepare(sr);
        for (auto& h : hp_) h.setCutoff(60.0f, sr);
        for (auto& f : aa_) f.setSampleRate(sr);
        for (auto& a : rc_) for (auto& f : a) f.setSampleRate(sr);
        for (auto& a : rcOut_) for (auto& f : a) f.setSampleRate(sr);
        for (auto& p : shift_) p.prepare(sr);
        actK_ = (float)std::exp(-1.0 / (0.12 * sr));
        reset();
    }
    void reset()
    {
        for (auto& l : line_) l.clear();
        for (auto& c : comp_) c.reset();
        for (auto& f : lp_) f.reset();
        for (auto& h : hp_) h.reset();
        for (auto& f : aa_) f.reset();
        for (auto& a : rc_) for (auto& f : a) f.reset();
        for (auto& a : rcOut_) for (auto& f : a) f.reset();
        for (auto& a : rcBl_) for (auto& f : a) f.reset();
        for (auto& p : shift_) p.reset();
        fb_[0] = fb_[1] = 0.0f; msNow_ = -1.0; trackCnt_ = 0; duckEnv_ = 0.0f; actEnv_ = 0.0f;
        det_ = swFast_ = swSlow_ = 0.0f; swG_ = 1.0f; swPh_ = 1.0f; swState_ = 0; swArmed_ = true;
        applyMode();                      // a cleared delay takes the wanted mode at once (no switch fade)
        sw_ = 1.0f; swDir_ = 0;
    }
    // v1.0 BBD chip bench: chip 0..3, stages 512..8192, compander 0..1, clock bleed 0..1
    void setChip(int chip, int stages, float comp, float bleed)
    {
        for (auto& l : line_) l.setChip(chip);
        stages = std::clamp(stages, 512, kMaxStages);
        if (stages != userStagesWant_) { userStagesWant_ = stages; swDir_ = -1; }
        compAmt_ = std::clamp(comp, 0.0f, 1.0f);
        bleedAmt_ = std::clamp(bleed, 0.0f, 1.0f);
    }
    // timeMs, fb 0..1.1 (above 1: runaway held by the saturator), toneHz, mod 0..1, ping-pong
    void set(double timeMs, float fb, float toneHz, float mod, bool ping)
    {
        timeIn_ = timeMs; fbAmt_ = fb; mod_ = mod; ping_ = ping;
        msTarget_ = targetMs();
        for (auto& f : lp_) f.setCutoff(toneHz, sr_);
        if (msNow_ < 0.0) msNow_ = msTarget_;
    }
    // MODE (Mode) and its settings: the tap PATTERN (kTapPatterns) and SPREAD 0..1 (the taps' pans), the RAMP
    // (semitones per repeat, BbdShifter::kMaxDown..kMaxUp).
    // A change of mode or pattern fades the return out (5 ms), switches, and fades back in: the chain changes length
    // or taps, which would click
    void setMode(int mode, int pattern, float spread, float rampSemitones = 0.0f, double slapMs = 90.0)
    {
        slapMs_ = std::clamp(slapMs, kSlapMinMs, kSlapMaxMs);
        if (mode_ == kSlap) msTarget_ = targetMs();
        for (auto& p : shift_) p.setSemitones(rampSemitones);
        modeWant_ = std::clamp(mode, 0, (int)kNumModes - 1);
        patWant_ = std::clamp(pattern, 0, kNumTapPatterns - 1);
        spread_ = std::clamp(spread, 0.0f, 1.0f);
        if (modeWant_ != mode_ || (mode_ == kMultiTap && patWant_ != pat_)) swDir_ = -1;
    }
    // DUCK (0..1): the repeats are held down while the input plays and bloom when it stops - a VCA on the wet return
    // whose control voltage is an average rectifier on the delay's input (NE570-like: full wave, RC smoothed, a fast
    // attack, RELEASE = the recovery), through a log converter (as dbx / THAT VCA compressors): anything playing above
    // -36 dB takes the full depth (amount x 30 dB), a soft knee down to -60 dB. The loop itself is not touched: the
    // repeats keep building behind the VCA and bloom as the input stops
    void setDuck(float amount, float releaseMs)
    {
        duckDb_ = kDuckMaxDb * std::clamp(amount, 0.0f, 1.0f);
        duckAtt_ = 1.0f - std::exp(-1.0f / (0.004f * (float)sr_));                       // 4 ms: catches a pluck's front
        duckRel_ = 1.0f - std::exp(-5.0f / (std::max(releaseMs, 10.0f) * 0.001f * (float)sr_));   // -43 dB in RELEASE
    }
    // SWELL (attack ms, 0 = off): each repeat fades in instead of starting on its attack - the nearest a BBD gets to
    // "reverse" (a BBD cannot run backwards; a real reverse needs a random-access memory). A VCA on the wet return, as a
    // Slow Gear does on a guitar: an onset detector shuts it (6 ms) and it swells back over the attack time (square law:
    // most of the rise comes late, as a reversed decay would). The detector listens to a LOOKAHEAD tap 10 ms before the
    // chain's end (before every tap in MULTI-TAP) - the same buckets, read early - so the VCA is shut before the
    // repeat's front reaches the output.
    void setSwell(float attackMs)
    {
        const float was = swellMs_;
        swellMs_ = attackMs > 0.5f ? attackMs : 0.0f;
        if (was > 0.0f && swellMs_ <= 0.0f && mode_ == kMultiTap) for (auto& l : line_) l.setTaps(patSt_, kTapPatterns[pat_].n);   // drop the lookahead taps
        if (was <= 0.0f && swellMs_ > 0.0f) lookahead();          // its taps now (the detector would read the pattern's first tap until the next update)
        swFa_ = 1.0f - std::exp(-1.0f / (0.0003f * (float)sr_)); swFr_ = 1.0f - std::exp(-1.0f / (0.015f * (float)sr_));
        swSl_ = 1.0f - std::exp(-1.0f / (0.1f * (float)sr_));
    }
    void process(const float* inL, const float* inR, float* oL, float* oR, int n, float ret)
    {
        const double glide = 1.0 - std::exp(-1.0 / (0.12 * sr_));            // ~120 ms: time changes repitch
        const float winc = 0.55f / (float)sr_;
        const float swStep = 1.0f / (0.005f * (float)sr_);
        float peak = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            if (swDir_ != 0)
            {   // mode switch: fade out, switch (cleared), fade in
                sw_ += (float)swDir_ * swStep;
                if (sw_ <= 0.0f) { sw_ = 0.0f; swDir_ = 1; applyMode(); msTarget_ = targetMs(); msNow_ = msTarget_; if (swellMs_ > 0.0f) lookahead(); }
                else if (sw_ >= 1.0f) { sw_ = 1.0f; swDir_ = 0; }
            }
            msNow_ += glide * (msTarget_ - msNow_);
            wph_ += winc; if (wph_ >= 1.0f) wph_ -= 1.0f;
            const double wow = 1.0 + 0.012 * mod_ * std::sin(2.0 * M_PI * wph_);
            const double clock = 2.0 * ns_ / (msNow_ * wow * 0.001 * sr_);
            // filters that follow the clock (as in hardware echoes): a long time = a slow clock, whose images would
            // otherwise sing above the repeats. Clock Hz = ticks per sample * fs / 2; corner at 0.4 of it
            if ((trackCnt_++ & 31) == 0)
            {
                const float fc = (float)std::min(0.4 * clock * sr_ * 0.5, 0.45 * sr_);
                for (int s = 0; s < 2; ++s) { aa_[s].set(fc, 0.3f); rc_[s][0].set(fc, 0.3f); rc_[s][1].set(fc, 0.3f); rcBl_[s][0].set(fc, 0.3f); rcBl_[s][1].set(fc, 0.3f); }   // ~Butterworth
                if (mode_ == kMultiTap) for (auto& a : rcOut_) { a[0].set(fc, 0.3f); a[1].set(fc, 0.3f); }
                if (swellMs_ > 0.0f) lookahead();
            }
            float x[2];
            if (ping_) { x[0] = 0.5f * (inL[i] + inR[i]) + fb_[1]; x[1] = fb_[0]; }   // repeats cross sides
            else { x[0] = inL[i] + fb_[0]; x[1] = inR[i] + fb_[1]; }
            const float sigPk = std::max({ std::fabs(inL[i]), std::fabs(inR[i]), std::fabs(fb_[0]), std::fabs(fb_[1]) });
            actEnv_ = std::max(sigPk, actEnv_ * actK_);
            actGate_ = std::min(1.0f, actEnv_ * 30.0f);
            float y[2];
            if (mode_ == kMultiTap) multiTap(x, y, clock);
            else if (mode_ == kSlap)
            {
                for (int s = 0; s < 2; ++s)
                {
                    const float in = s ? inR[i] : inL[i];
                    y[s] = lineTick(s, aa_[s].process(in, mpc::dsp::SVF::Mode::Lowpass), clock);
                    y[s] = rc_[s][1].process(rc_[s][0].process(y[s], mpc::dsp::SVF::Mode::Lowpass), mpc::dsp::SVF::Mode::Lowpass);
                }
                if (bleedAmt_ > 0.0f) for (int s = 0; s < 2; ++s) y[s] += bleed(s, clock);
                if (ping_) std::swap(y[0], y[1]);
            }
            else if (mode_ == kPitchRamp)
                for (int s = 0; s < 2; ++s)
                {   // the shifter in front of the chain (inside the loop): the first repeat is shifted once, the next twice ...
                    y[s] = lineTick(s, shift_[s].process(aa_[s].process(x[s], mpc::dsp::SVF::Mode::Lowpass)), clock);
                    y[s] = rc_[s][1].process(rc_[s][0].process(y[s], mpc::dsp::SVF::Mode::Lowpass), mpc::dsp::SVF::Mode::Lowpass);
                    fb_[s] = fbAmt_ * mpc::dsp::fastTanh(hp_[s].process(lp_[s].process(y[s])));
                    if (bleedAmt_ > 0.0f) y[s] += bleed(s, clock);
                }
            else
                for (int s = 0; s < 2; ++s)
                {
                    y[s] = lineTick(s, aa_[s].process(x[s], mpc::dsp::SVF::Mode::Lowpass), clock);
                    y[s] = rc_[s][1].process(rc_[s][0].process(y[s], mpc::dsp::SVF::Mode::Lowpass), mpc::dsp::SVF::Mode::Lowpass);
                    fb_[s] = fbAmt_ * mpc::dsp::fastTanh(hp_[s].process(lp_[s].process(y[s])));
                    if (bleedAmt_ > 0.0f) y[s] += bleed(s, clock);
                }
            if (swellMs_ > 0.0f) swell();
            else swG_ = 1.0f;
            // the duck VCA (amount 0: the return exactly as before)
            float rg = ret;
            if (duckDb_ > 0.0f)
            {
                const float rect = 0.5f * (std::fabs(inL[i]) + std::fabs(inR[i]));
                duckEnv_ += (rect > duckEnv_ ? duckAtt_ : duckRel_) * (rect - duckEnv_);
                const float k = std::clamp((20.0f * std::log10(duckEnv_ + 1e-9f) - kKneeLoDb) / (kKneeHiDb - kKneeLoDb), 0.0f, 1.0f);
                rg *= mpc::dsp::dbToGain(-duckDb_ * k * k * (3.0f - 2.0f * k));
            }
            rg *= sw_ * swG_;
            oL[i] += rg * y[0]; oR[i] += rg * y[1];
            peak = std::max(peak, std::fabs(y[0]) + std::fabs(y[1]));
        }
        peak_ = peak;
    }
    double timeMs() const { return msNow_ > 0.0 ? msNow_ : msTarget_; }
    float peak() const { return peak_; }      // of the last block: the engine idles the delay once it is silent
    int mode() const { return mode_; }

private:
    // the chain for the mode now playing: its length and taps (cleared: the old contents belong to another length)
    void applyMode()
    {
        mode_ = modeWant_; pat_ = patWant_; userStages_ = userStagesWant_;
        ns_ = mode_ == kSlap ? std::min(userStages_, kSlapStages) : userStages_;
        if (mode_ == kMultiTap)
        {
            const TapPattern& p = kTapPatterns[pat_];
            ns_ = (pat_ == 0 && userStages_ == kStages) ? p.stages : userStages_;
            for (int k = 0; k < p.n; ++k) patSt_[k] = std::max(1, (int)std::lround(p.pos[k] * ns_));
            for (auto& l : line_) l.setTaps(patSt_, p.n);
        }
        for (auto& l : line_) { l.setStages(ns_); l.clear(); }
        for (auto& c : comp_) c.reset();
        for (auto& a : rcOut_) for (auto& f : a) f.reset();
        for (auto& a : rcBl_) for (auto& f : a) f.reset();
        for (auto& p : shift_) p.reset();
        fb_[0] = fb_[1] = 0.0f;
    }
    // the main chain's time: PITCH RAMP leaves out the shifter's mean delay (the repeats stay on the beat)
    double targetMs() const
    {
        if (mode_ == kSlap) return slapMs_;
        return std::clamp(timeIn_ - (mode_ == kPitchRamp ? shift_[0].meanDelayMs() : 0.0), 10.0, kMaxMs);
    }
    // a chain's sample: with SWELL on also its lookahead tap (the end is the same value tick() gives)
    float lineTick(int s, float in, double clock)
    {
        if (compAmt_ > 0.0f) in = comp_[s].compress(in, compAmt_);
        float y;
        if (swellMs_ <= 0.0f) y = line_[s].tick(in, clock);
        else
        {
            float pre[bbd::Line::kMaxTaps] = {};
            y = line_[s].tickTaps(in, clock, pre);
            if (s == 0) det_ = 0.0f;
            det_ += std::fabs(pre[0]);
        }
        if (compAmt_ > 0.0f) y = comp_[s].expand(y, compAmt_);
        return y;
    }
    // the clock bleed of a chain, through its own copy of the reconstruction filters: added to the output only, never fed
    // back (it would hold its own gate open and never stop)
    float bleed(int s, double clock)
    {
        return rcBl_[s][1].process(rcBl_[s][0].process(line_[s].clockBleed(clock, bleedAmt_, actGate_), mpc::dsp::SVF::Mode::Lowpass), mpc::dsp::SVF::Mode::Lowpass);
    }
    // the lookahead taps: kLookMs before the end (before each pattern tap), in stages at the current clock
    void lookahead()
    {
        const int L = std::max(1, (int)std::lround(kLookMs / std::max(timeMs(), 1.0) * ns_));
        int st[bbd::Line::kMaxTaps];
        if (mode_ == kMultiTap)
        {
            const TapPattern& p = kTapPatterns[pat_];
            for (int k = 0; k < p.n; ++k) { st[k] = patSt_[k]; st[p.n + k] = std::max(1, patSt_[k] - L); }
            for (auto& l : line_) l.setTaps(st, 2 * p.n);
        }
        else { st[0] = std::max(1, ns_ - L); for (auto& l : line_) l.setTaps(st, 1); }
    }
    // the SWELL VCA: fast / slow envelopes of the lookahead; an onset (fast > 2.5 x slow) shuts it in 6 ms, then it rises
    // over the attack (gain = phase^2); re-armed once the fast envelope settles back near the slow one
    void swell()
    {
        swFast_ += (det_ > swFast_ ? swFa_ : swFr_) * (det_ - swFast_);
        swSlow_ += swSl_ * (det_ - swSlow_);
        if (swArmed_ && swFast_ > 2.5f * swSlow_ + 1e-4f) { swArmed_ = false; swState_ = 1; }
        else if (!swArmed_ && swFast_ < 1.3f * swSlow_) swArmed_ = true;
        if (swState_ == 1)
        {
            swG_ -= 1.0f / (0.006f * (float)sr_);                     // (a gentle shut: it may cut into the last repeat's swell)
            if (swG_ <= 0.0f) { swG_ = 0.0f; swState_ = 2; swPh_ = 0.0f; }
        }
        else if (swState_ == 2)
        {
            swPh_ += 1.0f / (swellMs_ * 0.001f * (float)sr_);
            if (swPh_ >= 1.0f) { swPh_ = 1.0f; swState_ = 0; }
            swG_ = swPh_ * swPh_;
        }
    }

    // MULTI-TAP: both chains with their taps; the feedback from the last tap (the chain's end), the taps mixed by the
    // pattern (levels, pans x SPREAD) and then through clock-tracking reconstruction filters per output side (one pair
    // for all taps: the same clock, so the same images). PING-PONG: the last tap of each chain stays on its side (the
    // repeats still cross), the taps before it are both chains' summed, placed by the pattern
    void multiTap(const float* x, float* y, double clock)
    {
        const TapPattern& p = kTapPatterns[pat_];
        float t[2][bbd::Line::kMaxTaps] = {};
        for (int s = 0; s < 2; ++s)
        {
            float inS = aa_[s].process(x[s], mpc::dsp::SVF::Mode::Lowpass);
            if (compAmt_ > 0.0f) inS = comp_[s].compress(inS, compAmt_);
            float e = line_[s].tickTaps(inS, clock, t[s]);
            if (compAmt_ > 0.0f) e = comp_[s].expand(e, compAmt_);
            e = rc_[s][1].process(rc_[s][0].process(e, mpc::dsp::SVF::Mode::Lowpass), mpc::dsp::SVF::Mode::Lowpass);
            fb_[s] = fbAmt_ * mpc::dsp::fastTanh(hp_[s].process(lp_[s].process(e)));
        }
        float w[2] = { 0.0f, 0.0f };
        for (int k = 0; k < p.n; ++k)
        {
            const float pan = p.pan[k] * spread_, gl = p.level[k] * std::min(1.0f, 1.0f - pan), gr = p.level[k] * std::min(1.0f, 1.0f + pan);
            if (!ping_) { w[0] += gl * t[0][k]; w[1] += gr * t[1][k]; }
            else if (k == p.n - 1) { w[0] += p.level[k] * t[0][k]; w[1] += p.level[k] * t[1][k]; }
            else { const float m = t[0][k] + t[1][k]; w[0] += gl * m; w[1] += gr * m; }
        }
        if (swellMs_ > 0.0f)
        {   // the lookahead taps (after the pattern's), weighted as their taps
            det_ = 0.0f;
            for (int k = 0; k < p.n; ++k) det_ += p.level[k] * (std::fabs(t[0][p.n + k]) + std::fabs(t[1][p.n + k]));
        }
        for (int c = 0; c < 2; ++c)
        {
            y[c] = rcOut_[c][1].process(rcOut_[c][0].process(w[c], mpc::dsp::SVF::Mode::Lowpass), mpc::dsp::SVF::Mode::Lowpass);
            if (bleedAmt_ > 0.0f) y[c] += fbAmt_ * line_[c].clockBleed(clock, bleedAmt_, actGate_);   // (as loud as when it came round the loop)
        }
    }

    double sr_ = 48000.0, msNow_ = -1.0, msTarget_ = 375.0, timeIn_ = 375.0, slapMs_ = 90.0;
    bbd::Line line_[2];
    bbd::Compander comp_[2];
    mpc::dsp::OnePoleLP lp_[2];
    mpc::dsp::OnePoleHP hp_[2];
    float peak_ = 0.0f;
    mpc::dsp::SVF aa_[2], rc_[2][2], rcOut_[2][2], rcBl_[2][2];
    BbdShifter shift_[2];
    unsigned trackCnt_ = 0;
    float fb_[2] = {}, fbAmt_ = 0.4f, mod_ = 0.2f, wph_ = 0.0f;
    float compAmt_ = 0.0f, bleedAmt_ = 0.0f, actEnv_ = 0.0f, actGate_ = 0.0f, actK_ = 0.9998f;
    bool ping_ = true;
    int mode_ = kEcho, modeWant_ = kEcho, pat_ = 0, patWant_ = 0, ns_ = kStages, userStages_ = kStages, userStagesWant_ = kStages, swDir_ = 0;
    float sw_ = 1.0f, spread_ = 0.8f;
    int patSt_[kMaxPatternTaps] = {};
    static constexpr double kLookMs = 10.0;               // SWELL: the detector's lookahead
    float swFa_ = 0.0f, swFr_ = 0.0f, swSl_ = 0.0f;   // the detector's envelope coefficients (attack 0.3 ms, release 15 ms, slow 100 ms)
    float swellMs_ = 0.0f, det_ = 0.0f, swFast_ = 0.0f, swSlow_ = 0.0f, swG_ = 1.0f, swPh_ = 1.0f;
    int swState_ = 0;                                     // 0 open (or rising done), 1 shutting, 2 swelling
    bool swArmed_ = true;
    static constexpr float kDuckMaxDb = 30.0f, kKneeLoDb = -60.0f, kKneeHiDb = -36.0f;   // depth at 100 %, the knee (rectified input)
    float duckDb_ = 0.0f, duckEnv_ = 0.0f, duckAtt_ = 0.0f, duckRel_ = 0.0f;
};

// delay sync divisions, in quarter notes
inline const char* const kDivNames[] = { "1/32", "1/16T", "1/16", "1/16D", "1/8T", "1/8", "1/8D", "1/4T", "1/4", "1/4D", "1/2", "1/2D", "1/1" };
inline constexpr double kDivQuarters[] = { 0.125, 1.0 / 6.0, 0.25, 0.375, 1.0 / 3.0, 0.5, 0.75, 2.0 / 3.0, 1.0, 1.5, 2.0, 3.0, 4.0 };
inline constexpr int kNumDivs = 13;

} // namespace excite
