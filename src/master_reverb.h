// master_reverb.h - MASTER FX reverb (v0.9). Three engines, one control set:
//   CLOUD   CloudSeedCore (MIT, Ghost Note Audio; external/CloudSeedCore, see external/VENDORED.md for local patches)
//   PLATE   Surge's Reverb 2 (sst-effects, GPL-3.0)
//   HALL    Surge's Reverb 1 (sst-effects, GPL-3.0)
// SIZE: Spoon, Cup, Bowl, Bucket, Tank, Cistern, Silo - each a tuned set (line size, decay, diffusion, pre-delay,
// modulation, brightness), not one knob scaled. DECAY stretches the size's own time (x0.25 .. x4), TONE moves its
// brightness (+-2 octaves), PRE-DELAY adds to its own. 100 % wet out; the caller adds AMOUNT x wet to the mix.
// A SIZE / ENGINE change fades the wet out (25 ms), applies, fades back in (the lines jump: a click otherwise).
// Not realtime in prepare() only (heap: CloudSeed ~26 MB, Surge's two small). process() never allocates.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>

// CloudSeedCore expects these from its own project (Windows / its plugin build)
#ifndef BUFFER_SIZE
#define BUFFER_SIZE 128
#endif
#ifndef MAX_STR_SIZE
#define MAX_STR_SIZE 32
#endif
#include <cstdio>
#if !defined(_WIN32)
inline void strcpy_s(char* dst, size_t n, const char* src) { std::snprintf(dst, n, "%s", src); }
#endif
#include <DSP/ReverbController.h>   // (-isystem external/CloudSeedCore)
#include <DSP/RandomBuffer.cpp>
#include <DSP/Biquad.cpp>
#include <Parameters.cpp>

#ifndef FMT_HEADER_ONLY
#define FMT_HEADER_ONLY   // (fmt for Surge's parameter metadata: header-only, nothing to link)
#endif
#include "sst/effects/ConcreteConfig.h"
#include "sst/effects/Reverb1.h"
#include "sst/effects/Reverb2.h"

namespace excite {

struct RoomSize { const char* name; float lineMs, decayS, diffMs, preMs, modHz, cutHz; int lines; };
inline constexpr RoomSize kRooms[] = {
    { "Spoon",     25.0f,  0.35f, 12.0f,   0.0f, 0.6f, 12000.0f,  4 },
    { "Cup",       45.0f,  0.6f,  20.0f,   3.0f, 0.5f, 11000.0f,  6 },
    { "Bowl",      80.0f,  1.0f,  30.0f,   8.0f, 0.45f, 10000.0f, 8 },
    { "Bucket",   130.0f,  1.8f,  45.0f,  15.0f, 0.4f,  9000.0f, 10 },
    { "Tank",     220.0f,  3.5f,  60.0f,  25.0f, 0.3f,  7500.0f, 12 },
    { "Cistern",  380.0f,  7.0f,  80.0f,  40.0f, 0.22f, 6000.0f, 12 },
    { "Silo",     600.0f, 14.0f, 100.0f,  60.0f, 0.15f, 5000.0f, 12 },
};
inline constexpr int kNumRooms = 7;

class MasterReverb
{
    using Cfg = sst::effects::core::ConcreteConfig;
    using R1 = sst::effects::reverb1::Reverb1<Cfg>;
    using R2 = sst::effects::reverb2::Reverb2<Cfg>;
public:
    enum Engine { kCloud = 0, kPlate, kHall, kNumEngines };

    void prepare(double sr)
    {
        sr_ = sr;
        cloudOk_ = sr <= 96500.0;                                      // CloudSeed's lines are sized for <= 96 kHz
        if (cloudOk_ && !cloud_) cloud_ = std::make_unique<Cloudseed::ReverbController>((int)sr);
        if (cloud_) { cloud_->SetSamplerate((int)sr); cloudBase(); }
        gs_ = std::make_unique<Cfg::GlobalStorage>((float)sr);
        r1_ = std::make_unique<R1>(gs_.get(), &es_, nullptr);
        r2_ = std::make_unique<R2>(gs_.get(), &es_, nullptr);
        for (int i = 0; i < R1::numParams; ++i) r1_->paramStorage[i] = r1_->paramAt(i).defaultVal;
        for (int i = 0; i < R2::numParams; ++i) r2_->paramStorage[i] = r2_->paramAt(i).defaultVal;
        r1_->initialize(); r2_->initialize();
        fadeStep_ = 1.0f / (0.025f * (float)sr);
        applied_ = false; reset();
    }
    void reset()
    {
        if (cloud_) cloud_->ClearBuffers();
        if (r1_) r1_->initialize();
        if (r2_) r2_->initialize();
        std::memset(bL_, 0, sizeof bL_); std::memset(bR_, 0, sizeof bR_); std::memset(oL_, 0, sizeof oL_); std::memset(oR_, 0, sizeof oR_);
        pos_ = 0; fade_ = 1.0f; peak_ = 0.0f;
    }
    // engine, size 0..6, decay 0..1 (0.5 = the size's own), tone 0..1 (0.5 = its own), pre-delay ms added
    void set(int engine, int size, float decay, float tone, float preMs)
    {
        engine = std::clamp(engine, 0, (int)kNumEngines - 1);
        if (engine == kCloud && !cloudOk_) engine = kPlate;
        size = std::clamp(size, 0, kNumRooms - 1);
        wEngine_ = engine; wSize_ = size;
        wDecay_ = std::clamp(decay, 0.0f, 1.0f); wTone_ = std::clamp(tone, 0.0f, 1.0f); wPre_ = std::clamp(preMs, 0.0f, 250.0f);
    }
    // adds amount x wet to oL / oR
    void process(const float* inL, const float* inR, float* oL, float* oR, int n, float amount)
    {
        float pk = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            // a structural change (engine / size) waits for the fade-out; a knob move applies at once
            const bool jump = applied_ && (wEngine_ != engine_ || wSize_ != size_);
            if (!applied_ || (!jump && (wDecay_ != decay_ || wTone_ != tone_ || wPre_ != pre_))) apply();
            if (jump) { fade_ -= fadeStep_; if (fade_ <= 0.0f) { fade_ = 0.0f; apply(); clearEngine(); } }
            else if (fade_ < 1.0f) fade_ = std::min(1.0f, fade_ + 0.4f * fadeStep_);
            // the engines run in 16-sample blocks (Surge's block; CloudSeed takes any): 16 samples of latency
            float l = oL_[pos_], r = oR_[pos_];
            bL_[pos_] = inL[i]; bR_[pos_] = inR[i];
            if (++pos_ == kBlock) { pos_ = 0; runBlock(); }
            l *= fade_ * amount; r *= fade_ * amount;
            oL[i] += l; oR[i] += r;
            pk = std::max(pk, std::fabs(l) + std::fabs(r));
        }
        peak_ = pk;
    }
    float peak() const { return peak_; }
    // how long the output may stay quiet with more still to come: pre-delay + the longest line (its size x 1.5)
    double gapSeconds() const { return 0.1 + 0.001 * (kRooms[size_].preMs + pre_ + 1.5 * kRooms[size_].lineMs); }
    static const char* sizeName(int i) { return kRooms[std::clamp(i, 0, kNumRooms - 1)].name; }

private:
    static constexpr int kBlock = Cfg::blockSize;

    // CloudSeed's normalised parameter for a value (inverses of Parameters.h ScaleParam)
    static double inv2dec(double v, double lo, double span) { return std::log10(1.0 + std::max(0.0, v - lo) * 99.0 / span) / 2.0; }
    static double inv3dec(double v, double lo, double span) { return std::log10(1.0 + std::max(0.0, v - lo) * 999.0 / span) / 3.0; }
    static double inv1dec(double v, double span) { return std::log10(1.0 + std::max(0.0, v) * 9.0 / span); }
    static double inv4oct(double hz) { return std::log2(1.0 + std::max(0.0, hz - 400.0) * 15.0 / 19600.0) / 4.0; }
    void cs(int p, double v) { cloud_->SetParameter(p, std::clamp(v, 0.0, 1.0)); }

    // the fixed part: CloudSeed's "Dark Plate" program with the dry out muted and the late lines at 0 dB
    void cloudBase()
    {
        namespace P = Cloudseed::Parameter;
        cs(P::Interpolation, 1); cs(P::LowCutEnabled, 1); cs(P::LowCut, 0.64); cs(P::HighCutEnabled, 0);
        cs(P::InputMix, 0.2347); cs(P::DryOut, 0); cs(P::EarlyOut, 0); cs(P::LateOut, 1.0);
        cs(P::TapEnabled, 0); cs(P::TapCount, 0.196); cs(P::TapDecay, 1); cs(P::TapLength, 0.9867);
        cs(P::EarlyDiffuseEnabled, 1); cs(P::EarlyDiffuseCount, 0.296); cs(P::EarlyDiffuseFeedback, 0.7707);
        cs(P::EarlyDiffuseModAmount, 0.1439); cs(P::EarlyDiffuseModRate, 0.2467);
        cs(P::LateMode, 1); cs(P::LateDiffuseEnabled, 1); cs(P::LateDiffuseCount, 0.488); cs(P::LateDiffuseDelay, 0.24);
        cs(P::LateDiffuseFeedback, 0.8507); cs(P::LateDiffuseModAmount, 0.1468); cs(P::LateDiffuseModRate, 0.1667);
        cs(P::LateLineModAmount, 0.272);
        cs(P::EqLowShelfEnabled, 0); cs(P::EqHighShelfEnabled, 1); cs(P::EqLowpassEnabled, 1);
        cs(P::EqHighFreq, 0.5134); cs(P::EqHighGain, 0.768); cs(P::EqLowFreq, 0.388); cs(P::EqLowGain, 0.556);
        cs(P::EqCrossSeed, 0); cs(P::SeedTap, 0.334); cs(P::SeedDiffusion, 0.185); cs(P::SeedDelay, 0.2181); cs(P::SeedPostDiffusion, 0.3653);
    }
    void apply()
    {
        engine_ = wEngine_; size_ = wSize_; decay_ = wDecay_; tone_ = wTone_; pre_ = wPre_; applied_ = true;
        const RoomSize& rm = kRooms[size_];
        const float decayS = rm.decayS * std::exp2(4.0f * (decay_ - 0.5f));          // x0.25 .. x4
        const float cutHz = std::clamp(rm.cutHz * std::exp2(4.0f * (tone_ - 0.5f)), 800.0f, 19000.0f);
        const float preMs = rm.preMs + pre_;
        if (engine_ == kCloud && cloud_)
        {
            namespace P = Cloudseed::Parameter;
            cs(P::LateLineSize, inv2dec(rm.lineMs, 20.0, 980.0));
            cs(P::LateLineDecay, inv3dec(decayS, 0.05, 59.95));
            cs(P::LateLineCount, (rm.lines - 1 + 0.5) / 11.999);
            cs(P::LateLineModRate, inv2dec(rm.modHz, 0.0, 5.0));
            cs(P::EarlyDiffuseDelay, (rm.diffMs - 10.0) / 90.0);
            cs(P::TapPredelay, inv1dec(preMs, 500.0)); cs(P::TapEnabled, preMs > 0.5f ? 1 : 0);
            cs(P::EqCutoff, inv4oct(cutHz));
        }
        else if (engine_ == kPlate && r2_)
        {
            const float s = (float)size_ / (float)(kNumRooms - 1);
            r2_->paramStorage[R2::rev2_room_size] = -0.6f + 1.5f * s;
            r2_->paramStorage[R2::rev2_decay_time] = std::log2(std::max(decayS, 0.1f));
            r2_->paramStorage[R2::rev2_predelay] = std::log2(std::max(preMs, 1.0f) / 1000.0f);
            r2_->paramStorage[R2::rev2_hf_damping] = std::clamp(1.0f - std::log2(cutHz / 800.0f) / std::log2(19000.0f / 800.0f), 0.05f, 0.95f);
            r2_->paramStorage[R2::rev2_lf_damping] = 0.2f;
            r2_->paramStorage[R2::rev2_diffusion] = 0.9f; r2_->paramStorage[R2::rev2_buildup] = 0.8f;
            r2_->paramStorage[R2::rev2_modulation] = 0.25f + 0.25f * (1.0f - s);
            r2_->paramStorage[R2::rev2_width] = 3.0f;
            r2_->paramStorage[R2::rev2_mix] = 1.0f;
        }
        else if (engine_ == kHall && r1_)
        {
            const float s = (float)size_ / (float)(kNumRooms - 1);
            r1_->paramStorage[R1::rev1_roomsize] = 0.1f + 0.9f * s;
            r1_->paramStorage[R1::rev1_shape] = (float)std::min(3, size_ / 2);
            // (Hall runs LONGER than the size's nominal time: at the nominal time it was the shortest engine - Bucket 1.7 s
            //  vs Plate 2.4 / Cloud 3.8 - and sounded small and masked, Eugene 2026-12-13)
            static constexpr float kHallLen[kNumRooms] = { 1.6f, 1.6f, 1.6f, 1.6f, 1.4f, 1.2f, 1.0f };
            r1_->paramStorage[R1::rev1_decaytime] = std::clamp(std::log2(std::max(decayS * kHallLen[size_], 0.07f)), -4.0f, 6.0f);
            r1_->paramStorage[R1::rev1_predelay] = std::log2(std::max(preMs, 1.0f) / 1000.0f);
            r1_->paramStorage[R1::rev1_damping] = std::clamp(1.0f - std::log2(cutHz / 800.0f) / std::log2(19000.0f / 800.0f), 0.05f, 0.95f);
            r1_->paramStorage[R1::rev1_mix] = 1.0f;
        }
    }
    void clearEngine()
    {
        // CloudSeed is NOT cleared here: ClearBuffers() zeroes ~26 MB (several ms on an MPC: a dropout); the old tail is
        // faded out and the new size fades in over 60 ms
        if (engine_ == kPlate && r2_) r2_->initialize();
        else if (engine_ == kHall && r1_) r1_->initialize();
    }
    // HALL level per size
    float hallTrim() const
    {
        // (matched per size to the mean of Cloud and Plate +1 dB - the Hall is darker - on a plucked chord: render rvmeasure)
        static constexpr float kHallTrim[kNumRooms] = { 0.318f, 0.462f, 0.426f, 0.307f, 0.278f, 0.286f, 0.291f };
        return kHallTrim[size_];
    }
    void runBlock()
    {
        alignas(16) float l[kBlock], r[kBlock];
        std::memcpy(l, bL_, sizeof l); std::memcpy(r, bR_, sizeof r);
        if (engine_ == kCloud && cloud_) cloud_->Process(bL_, bR_, oL_, oR_, kBlock);
        else
        {
            if (engine_ == kPlate && r2_) r2_->processBlock(l, r);
            else if (r1_) r1_->processBlock(l, r);
            // level trims to CLOUD (measured wet energy, a pluck phrase at Bucket / Silo): Plate +4.7 dB; Hall per size
            const float trim = engine_ == kPlate ? 1.7f : hallTrim();
            for (int i = 0; i < kBlock; ++i) { oL_[i] = trim * l[i]; oR_[i] = trim * r[i]; }
        }
    }

    double sr_ = 48000.0;
    bool cloudOk_ = true, applied_ = false;
    std::unique_ptr<Cloudseed::ReverbController> cloud_;
    std::unique_ptr<Cfg::GlobalStorage> gs_;
    Cfg::EffectStorage es_;
    std::unique_ptr<R1> r1_;
    std::unique_ptr<R2> r2_;
    alignas(16) float bL_[kBlock] = {}, bR_[kBlock] = {}, oL_[kBlock] = {}, oR_[kBlock] = {};
    int pos_ = 0;
    int engine_ = 0, size_ = 3, wEngine_ = 0, wSize_ = 3;
    float decay_ = 0.5f, tone_ = 0.5f, pre_ = 0.0f, wDecay_ = 0.5f, wTone_ = 0.5f, wPre_ = 0.0f;
    float fade_ = 1.0f, fadeStep_ = 0.001f, peak_ = 0.0f;
};

} // namespace excite
