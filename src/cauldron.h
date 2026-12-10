// cauldron.h - CAULDRON (v0.9, rebuilt 2026-12-09): a granular effect, then BBD harmony voices.
//
// Picture: a pot of water on a flame. Low FLAME: rare, small bubbles. More: more and bigger, now and then a big one.
// Top: a frantic boil. A bubble is a grain. Shared, fed by per-lane sends and CHORUS>CAULDRON / DELAY>CAULDRON.
//
// 1. GRAINS (the method of Grainology / Mini-Grain, MIT, rewritten in float): the POT is a recording buffer of the last
//    DEPTH ms. Up to kGrains grains read it, each at its own speed (linear interpolation: its own pitch, sometimes
//    backwards), behind its own window, panned by SPREAD. Grains come in a steady stream (INTENSITY per second at
//    FLAME 50 %) with jitter that grows with FLAME; sizes are log-normal (BUBBLE SIZE at 50 %; FLAME widens the spread:
//    the occasional big one). Big bubbles (>= kBigMs) are pitched down by their size (PITCH). SOFTNESS = the window:
//    0 a short-edged pop, 50 % no clicks, 100 % a swell (longer bubbles). Output / sqrt(overlap). LID freezes the pot.
// 2. BBD COLOUR: the grain mix through a plain bucket chain per side (with clock-tracking filters); COLOUR = its share
//    and how slow (dark) its clock runs.
// 3. HARMONY (the Seabee Harmochorus idea, our own modes): three BBD pitch shifters (fx.h BbdShifter: two chains with
//    ramped clocks, crossfaded) on the grain mix, VOICE 1 / 2 / 3 semitones (-12 .. +7: one pass of a BBD ramp), voice 1
//    left, 2 right, 3 centre, HARMONY = their level. MODE moves them: Still, Drip, Stream, Bucket, Steam, Waterfall,
//    Tide, Geyser (see harmonyControl). MOTION = the speed of the moving modes.
#pragma once
#include "bbd.h"
#include "fx.h"
#include "gestures.h"
#include "mpc_plugin.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace excite {

class Cauldron
{
public:
    static constexpr int kGrains = 48;
    static constexpr float kBigMs = 90.0f, kMaxMs = 800.0f;
    enum HMode { kStill = 0, kDrip, kStream, kBucket, kSteam, kWaterfall, kTide, kGeyser, kNumHModes };

    void prepare(double sr)
    {
        sr_ = sr;
        int n = 1; while (n < (int)(sr * 2.0)) n <<= 1;                // 1.5 s of pot + the longest grain's reach
        buf_.assign((size_t)n, 0.0f); mask_ = n - 1;
        for (auto& c : colour_) c.prepare(sr, kColourStages, bbd::kJ60In, bbd::kJ60Out, kColourStages);
        for (auto& f : aaC_) f.setSampleRate(sr);
        for (auto& a : rcC_) for (auto& f : a) f.setSampleRate(sr);
        for (auto& v : hv_) v.sh.prepare(sr);
        lmK_ = 1.0f - (float)std::exp(-1.0 / (0.3 * sr));
        for (auto& f : gLp_) f.setSampleRate(sr);
        reset();
    }
    void reset()
    {
        std::fill(buf_.begin(), buf_.end(), 0.0f); w_ = 0;
        for (auto& g : gr_) g = Grain();
        next_ = 0.0; rng_ = 0x9E3779B9u; peak_ = 0.0f; ctl_ = 0; bigEvent_ = false;
        for (auto& c : colour_) c.clear();
        for (auto& f : aaC_) f.reset();
        for (auto& a : rcC_) for (auto& f : a) f.reset();
        for (int k = 0; k < 3; ++k) { hv_[k].sh.reset(); hv_[k].gain = hv_[k].target = 0.0f; hv_[k].ph = k / 3.0; hv_[k].pick = semi_[k]; }
        step_ = 0.0; stepIdx_ = 0;
        lmIn_ = lmOut_ = 0.0f; lmWant_ = lmG_ = 1.0f;
        gT_ = 0.0f; gJit_ = 1.0f; for (auto& f : gLp_) f.reset();
    }
    // FLAME etc. as before; sizeMs / rate at FLAME 50 %; soft 0..1
    void set(float flame, float depthMs, float pitch, float spread, bool lid, float sizeMs = 24.495f, float rate = 7.0711f, float soft = 0.0f)
    {
        flame_ = std::clamp(flame, 0.0f, 1.0f); depthMs_ = std::clamp(depthMs, 50.0f, 1500.0f);
        pitch_ = std::clamp(pitch, 0.0f, 1.0f); spread_ = std::clamp(spread, 0.0f, 1.0f); lid_ = lid;
        rate_ = std::clamp(rate, 0.05f, 100.0f) * std::pow(200.0f, flame_ - 0.5f);   // FLAME: x1/14 .. x14 ...
        medMs_ = std::clamp(sizeMs, 2.0f, 400.0f) * std::pow(6.0f, flame_ - 0.5f);  // ... and x0.4 .. x2.4 together
        sigma_ = 0.3f + 0.75f * flame_;
        soft_ = std::clamp(soft, 0.0f, 1.0f);
        const float meanMs = std::min(medMs_ * std::exp(0.5f * sigma_ * sigma_) * (1.0f + soft_ * soft_), kMaxMs);
        norm_ = 1.0f / std::sqrt(1.0f + rate_ * 0.001f * meanMs);       // overlapping grains add up
    }
    // the BBD stages: colour 0..1, harmony mode, three intervals (semitones), harmony level 0..1, motion Hz
    void setBbd(float colour, int mode, float s1, float s2, float s3, float harmony, float motionHz)
    {
        colour_amt_ = std::clamp(colour, 0.0f, 1.0f);
        colourMs_ = 8.0f + 52.0f * colour_amt_;                         // more colour = a slower clock = darker
        mode_ = std::clamp(mode, 0, (int)kNumHModes - 1);
        semi_[0] = s1; semi_[1] = s2; semi_[2] = s3;
        harm_ = std::clamp(harmony, 0.0f, 1.0f); motion_ = std::clamp(motionHz, 0.02f, 10.0f);
    }
    // adds ret x the wet signal to oL / oR
    void process(const float* inL, const float* inR, float* oL, float* oR, int n, float ret)
    {
        float pk = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            if (!lid_) { buf_[(size_t)w_] = 0.5f * (inL[i] + inR[i]); w_ = (w_ + 1) & mask_; }   // LID: the pot freezes
            next_ -= 1.0;
            while (next_ <= 0.0)
            {   // a steady stream, jitter growing with FLAME (Poisson-like at the top)
                spawn();
                const double jit = 0.15 + 0.85 * flame_;
                next_ += std::max(1.0, sr_ / (rate_ * gDens_) * (1.0 + jit * (2.0 * uniform() - 1.0)));
            }
            float yl = 0.0f, yr = 0.0f;
            for (auto& g : gr_)
            {
                if (g.left <= 0) continue;
                const double p = g.pos; const int i0 = (int)std::floor(p); const float fr = (float)(p - i0);
                const float s0 = buf_[(size_t)(i0 & mask_)], s1 = buf_[(size_t)((i0 + 1) & mask_)];
                const float s = (s0 + fr * (s1 - s0)) * window(g);
                yl += g.gl * s; yr += g.gr * s;
                g.pos += g.inc; --g.left;
            }
            yl *= norm_; yr *= norm_;
            if ((ctl_++ & 31) == 0) control(32);
            if (gOn_)
            {   // the gesture's level and brightness filter (2-pole low-pass, cutoff from the table)
                gGain_ += 0.002f * (gGainT_ - gGain_);
                yl = gLp_[0].process(yl, LP) * gGain_; yr = gLp_[1].process(yr, LP) * gGain_;
            }
            // BBD COLOUR: the grain mix through a bucket chain (crossfade by COLOUR)
            if (colour_amt_ > 0.0f)
            {
                const double clock = 2.0 * kColourStages / (colourMs_ * 0.001 * sr_);
                const float c[2] = { yl, yr };
                float o[2];
                for (int s = 0; s < 2; ++s)
                    o[s] = rcC_[s][1].process(rcC_[s][0].process(colour_[s].tick(aaC_[s].process(c[s], LP), clock), LP), LP);
                yl += colour_amt_ * (o[0] - yl); yr += colour_amt_ * (o[1] - yr);
            }
            // HARMONY: three BBD shifters on the grain mix
            if (harm_ > 0.0f || hv_[0].gain + hv_[1].gain + hv_[2].gain > 1e-4f)
            {
                const float m = 0.5f * (yl + yr);
                static constexpr float kPanL[3] = { 1.0f, 0.3f, 0.7071f }, kPanR[3] = { 0.3f, 1.0f, 0.7071f };
                for (int k = 0; k < 3; ++k)
                {
                    HVoice& v = hv_[k];
                    v.gain += v.gk * (v.target - v.gain);
                    const float h = v.sh.process(m) * v.gain * harm_;
                    yl += kPanL[k] * h; yr += kPanR[k] * h;
                }
            }
            {   // LEVEL MATCH (Eugene: 100 % cauldron was quieter than the dry lane): the wet follows the input's power
                // (~300 ms), within x0.25 .. x16 (sparse bubbles at low FLAME need it). While the input is silent (between notes, or the LID closed) the gain
                // holds: a frozen pot keeps the level it had
                const float pin = 0.5f * (inL[i] * inL[i] + inR[i] * inR[i]), pout = 0.5f * (yl * yl + yr * yr);
                if (!lid_ && pin > 1e-8f) { lmIn_ += lmK_ * (pin - lmIn_); lmOut_ += lmK_ * (pout - lmOut_); }
                if (lmOut_ > 1e-10f && lmIn_ > 1e-8f) lmWant_ = std::clamp(std::sqrt(lmIn_ / lmOut_), 0.25f, 16.0f);
                lmG_ += lmK_ * (lmWant_ - lmG_);
                yl *= lmG_; yr *= lmG_;
            }
            oL[i] += ret * yl; oR[i] += ret * yr;
            pk = std::max(pk, std::fabs(yl) + std::fabs(yr));
        }
        peak_ = pk;
    }
    float peak() const { return peak_; }
    bool lid() const { return lid_; }
    double tailSeconds() const { return 0.001 * (kMaxMs * 2.0 + 300.0) + 0.5; }
    static const char* modeName(int m)
    {
        static const char* n[] = { "Still", "Drip", "Stream", "Bucket", "Steam", "Waterfall", "Tide", "Geyser" };
        return n[std::clamp(m, 0, (int)kNumHModes - 1)];
    }

private:
    static constexpr int kColourStages = 1024;
    static constexpr auto LP = mpc::dsp::SVF::Mode::Lowpass;
    struct Grain { double pos = 0.0, inc = 1.0; int len = 0, left = 0, att = 1; float gl = 0, gr = 0; };
    struct HVoice { BbdShifter sh; float gain = 0, target = 0, gk = 0.01f; double ph = 0.0; float pick = 0.0f, drop = 0.0f; };

    uint32_t next32() { rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5; return rng_; }
    float uniform() { return (float)(next32() >> 8) * (1.0f / 16777216.0f); }
    float gauss() { const float u = std::max(uniform(), 1e-7f), v = uniform(); return std::sqrt(-2.0f * std::log(u)) * std::cos(6.2831853f * v); }

    void spawn()
    {
        Grain* g = nullptr;
        for (auto& c : gr_) if (c.left <= 0) { g = &c; break; }
        if (!g) return;                                                 // the pool is full: this bubble is skipped
        float ms = std::clamp(medMs_ * gSize_ * std::exp(sigma_ * gauss()), 4.0f, kMaxMs);
        // pitch: a little random (FLAME), big bubbles lower by their size (PITCH); now and then backwards (FLAME)
        float semi = (2.0f * uniform() - 1.0f) * 0.3f * flame_;
        if (ms >= kBigMs) { semi -= 12.0f * pitch_ * std::log(ms / kBigMs) / std::log(kMaxMs / kBigMs); bigEvent_ = true; }
        const double ratio = std::exp2(semi / 12.0);
        const bool back = uniform() < 0.15f * flame_ * flame_;
        // SOFTNESS (Eugene): 0 = a pop, 50 % = no clicks, 100 % = swells. The rise is soft x 50 % of the bubble, at
        // least 1.5 .. 10 ms; soft bubbles last up to x2
        int len = (int)(ms * 0.001f * (float)sr_ * (1.0f + soft_ * soft_));
        const float minAtt = (0.0015f + soft_ * 0.0085f) * (float)sr_;
        len = std::max(len, (int)(2.0f * minAtt) + 2);
        g->len = g->left = len;
        g->att = std::max(1, std::min(len / 2, (int)std::max(minAtt, 0.5f * soft_ * (float)len)));
        // where: a random point up to DEPTH back, far enough that a faster-than-1 read never overtakes the writer
        const double reach = (double)len * std::max(0.0, ratio - 1.0) + 64.0;
        const double depth = std::max(reach + 1.0, (double)depthMs_ * 0.001 * sr_);
        double backSmp = reach + uniform() * (depth - reach);
        if (back) backSmp = std::max(backSmp, (double)len * ratio + 64.0);   // backwards: start where it can run back
        if (lid_) backSmp = 64.0 + uniform() * (depthMs_ * 0.001 * sr_);     // frozen: anywhere in the pot
        // never so far back that the grain's travel wraps round the buffer into the newest samples
        backSmp = std::min(backSmp, (double)(mask_ + 1) - (double)len * ratio - 64.0);
        g->pos = (double)w_ - backSmp + (double)(mask_ + 1) * 4.0;
        g->inc = back ? -ratio : ratio;
        const float p = std::min(1.0f, spread_ * gWidth_) * (2.0f * uniform() - 1.0f), a = 0.25f * 3.14159265f * (p + 1.0f);
        g->gl = 1.4142136f * std::cos(a); g->gr = 1.4142136f * std::sin(a);
    }
    // sin^2 rise over att, then the fall: (1-u)^2 (a pop) blended toward cos^2 (round) by SOFTNESS
    float window(const Grain& g) const
    {
        const int t = g.len - g.left;
        if (t < g.att) { const float s = std::sin(1.5707963f * (float)t / (float)g.att); return s * s; }
        const float u = (float)(t - g.att) / (float)std::max(1, g.len - g.att);
        const float pop = (1.0f - u) * (1.0f - u), c = std::cos(1.5707963f * u);
        return pop + soft_ * (c * c - pop);
    }
    // every 32 samples: the harmony voices' intervals and levels by MODE
    void control(int n)
    {
        gesture(n);
        const double dt = (double)n / sr_;
        const bool big = bigEvent_; bigEvent_ = false;
        {   // the colour chain's clock-tracking filters (0.4 x the transfer rate, ~Butterworth)
            const double clock = 2.0 * kColourStages / (colourMs_ * 0.001 * sr_);
            const float fc = (float)std::min(0.4 * clock * sr_ * 0.5, 0.45 * sr_);
            for (int c = 0; c < 2; ++c) { aaC_[c].set(fc, 0.3f); rcC_[c][0].set(fc, 0.3f); rcC_[c][1].set(fc, 0.3f); }
        }
        const float fast = 1.0f - std::exp(-(float)n / (0.01f * (float)sr_)), slow = 1.0f - std::exp(-(float)n / (0.25f * (float)sr_));
        for (int k = 0; k < 3; ++k)
        {
            HVoice& v = hv_[k];
            v.ph += dt * motion_; v.ph -= std::floor(v.ph);
            float semi = semi_[k], target = 1.0f, gk = fast;
            switch (mode_)
            {
            case kStill:  semi += (k == 0 ? -0.06f : k == 1 ? 0.06f : 0.0f); break;   // a little detune: shimmer
            case kDrip:                                                     // droplets: short random openings
                if (uniform() < dt * (0.5 + 4.0 * flame_) * (0.5 + motion_)) v.drop = 1.0f;
                v.drop *= std::exp(-(float)dt / 0.12f); target = v.drop; break;
            case kStream:                                                   // flowing: the pitches drift around their places
                semi += 0.35f * (float)std::sin(6.2831853 * (v.ph + k / 3.0)); break;
            case kBucket:                                                   // a splash on every big bubble, then fading
                if (big) v.drop = 1.0f;
                v.drop *= std::exp(-(float)dt / (0.3f + 1.2f / (0.5f + motion_))); target = v.drop; break;
            case kSteam:                                                    // rising forever: +2 st per cycle, faded at the wrap
            {   const double q = v.ph + k / 3.0 - std::floor(v.ph + k / 3.0);
                semi += 2.0f * (float)q; target = (float)std::sin(3.14159265 * q); gk = 1.0f; break; }
            case kWaterfall:                                                // a cascade: one voice after another, high to low
            {   const int order[3] = { hiIdx(0), hiIdx(1), hiIdx(2) };
                if (k == 0) { step_ += dt * motion_ * 3.0; if (step_ >= 1.0) { step_ -= 1.0; stepIdx_ = (stepIdx_ + 1) % 3; } }
                target = order[stepIdx_] == k ? 1.0f : 0.0f; gk = fast; break; }
            case kTide:                                                     // slow overlapping waves
                target = 0.5f + 0.5f * (float)std::sin(6.2831853 * (v.ph * 0.25 + k / 3.0)); gk = slow; break;
            case kGeyser:                                                   // random jumps among the intervals (and octaves)
                if (big || uniform() < dt * (0.2 + 3.0 * flame_) * (0.5 + motion_))
                {
                    float s = semi_[next32() % 3];
                    const int o = (int)(next32() % 3);
                    if (o == 1 && s - 12.0f >= BbdShifter::kMaxDown) s -= 12.0f;
                    else if (o == 2 && s + 12.0f <= BbdShifter::kMaxUp) s += 12.0f;
                    v.pick = s;
                }
                semi = v.pick; break;
            default: break;
            }
            v.sh.setSemitones(semi);
            v.target = target; v.gk = std::min(1.0f, gk / 32.0f * 1.0f);
        }
    }
    // MODE GESTURES (gestures.h): TIDE so far. Its own clock: a wave every table length x (0.5 Hz / MOTION), each wave
    // 0.8 .. 1.25 x as long (the recordings: 2.8 .. 5.1 s); FLAME blends the gentle and the heavy table
    void gesture(int n)
    {
        gOn_ = mode_ == kTide;
        if (!gOn_) { gDens_ = gSize_ = gWidth_ = 1.0f; return; }
        const float stretch = 0.5f / motion_;
        gT_ += (float)n / (float)sr_ / (stretch * gJit_);
        const float len = kTideGesture[0].length + flame_ * (kTideGesture[1].length - kTideGesture[0].length);
        if (gT_ >= len) { gT_ -= len; gJit_ = 0.8f + 0.45f * uniform(); }
        const GesturePt a = gestureAt(kTideGesture[0], gT_ * kTideGesture[0].length / len), b = gestureAt(kTideGesture[1], gT_ * kTideGesture[1].length / len);
        auto L = [this](float x, float y) { return x + flame_ * (y - x); };
        // in a gesture the TABLE sets how many / how big: FLAME's own x200 / x6 scaling is undone (it blends the tables
        // and adds a moderate x0.6 .. x1.4 instead), and a wave is a dense texture: x4 the INTENSITY knob
        const float undoRate = std::pow(200.0f, 0.5f - flame_), undoSize = std::pow(6.0f, 0.5f - flame_);
        gDens_ = std::max(0.05f, L(a.dens, b.dens)) * undoRate * 4.0f * (0.6f + 0.8f * flame_);
        gSize_ = std::max(0.1f, L(a.size, b.size)) * undoSize;
        gWidth_ = L(a.width, b.width) / 0.6f;                           // 0.6 = the recordings' average width
        gGainT_ = std::pow(10.0f, (L(a.levelDb, b.levelDb) - 12.0f) / 20.0f);   // (the crest a little under unity)
        const float fc = std::clamp(3500.0f * std::exp2(L(a.bright, b.bright)), 300.0f, 0.45f * (float)sr_);
        gLp_[0].set(fc, 0.15f); gLp_[1].set(fc, 0.15f);
    }
    // the index of the voice with the k-th highest interval
    int hiIdx(int k) const
    {
        int idx[3] = { 0, 1, 2 };
        std::sort(idx, idx + 3, [this](int a, int b) { return semi_[a] > semi_[b]; });
        return idx[k];
    }

    double sr_ = 48000.0, next_ = 0.0, step_ = 0.0;
    std::vector<float> buf_;
    int w_ = 0, mask_ = 0, stepIdx_ = 0;
    Grain gr_[kGrains];
    float flame_ = 0.4f, depthMs_ = 400.0f, pitch_ = 0.5f, spread_ = 0.7f, rate_ = 7.0f, medMs_ = 24.5f, sigma_ = 0.6f;
    float soft_ = 0.0f, norm_ = 1.0f, peak_ = 0.0f;
    bool lid_ = false, bigEvent_ = false;
    uint32_t rng_ = 0x9E3779B9u;
    unsigned ctl_ = 0;
    // level match
    float lmIn_ = 0.0f, lmOut_ = 0.0f, lmWant_ = 1.0f, lmG_ = 1.0f, lmK_ = 0.0f;
    // gesture state
    bool gOn_ = false;
    float gT_ = 0.0f, gJit_ = 1.0f, gDens_ = 1.0f, gSize_ = 1.0f, gWidth_ = 1.0f, gGain_ = 0.5f, gGainT_ = 0.5f;
    mpc::dsp::SVF gLp_[2];
    // BBD colour
    bbd::Line colour_[2];
    mpc::dsp::SVF aaC_[2], rcC_[2][2];
    float colour_amt_ = 0.0f, colourMs_ = 8.0f;
    // harmony
    HVoice hv_[3];
    int mode_ = 0;
    float semi_[3] = { 0.0f, 7.0f, -12.0f }, harm_ = 0.0f, motion_ = 0.5f;
};

} // namespace excite
