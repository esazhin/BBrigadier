// granulator.h - EXCITER GRAIN: the per-card granulator
// (split out of voice.h, 2026-12-13: verbatim)
// SPDX-License-Identifier: MIT
#pragma once
#include "settings.h"

namespace excite {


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

} // namespace excite
