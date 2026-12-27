// hammer.h - HAMMER: a struck mass with a nonlinear tip, pushed back by the loop (+ the THUD body knock)
// (split out of voice.h, 2026-12-13: verbatim)
// SPDX-License-Identifier: MIT
#pragma once
#include "settings.h"

namespace excite {


// The hammer (see HamSet). Units per sample: the hammer's velocity v0 = velocity / 127 x 0.01, its contact time at
// unit mass tcH (hardness: felt 3 ms .. steel 0.08 ms) x sqrt(mass); force F = K cRef (c / cRef)^p (felt p 4 ..
// steel 1.4: a felt hammer hit harder is stiffer = shorter contact = brighter). The string at the contact point moves
// with the loop's returning wave plus F / 2Z (and, from the strike position, the reflection off the near end
// arriving pos x period later, inverted): it pushes the hammer away, so contact time and bounces come from the string.
class Hammer
{
public:
    void prepare(double sr, uint32_t seed = 0x6D2B79F5u) { sr_ = sr; rng_ = seed; std::fill(std::begin(ring_), std::end(ring_), 0.0f); w_ = 0; }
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

} // namespace excite
