// voice/fm_strike.h - an exciter's FM source (tab FM; one per exciter): a two-operator FM tone that replaces the oscillator by FM MIX, as
// SAMPLE does - before the exciter's envelope and filter, so its envelope's AMP page shapes the hit. DEPTH and RATIO are its own
// (the ring's are HARMONICS / HARM RATIO, voice/harmonics.h); its envelope's FM page moves the depth (ENVELOPE 1's the ring's too). (Eugene 2026-12-24)
//  * The carrier is the resonator's note. As the index moves, a plain FM tone's share of the note passes zero and flips:
//    the ring it had built was cancelled and built again, heard as a DOUBLE STRIKE (-40 dB, 70 ms in). So the note's own
//    share c(index) is topped up to a steady level that only falls gently with the depth.
//  * AMT 0 = the plain sine, 100 = the full FM tone: it mixes the overtones only.
// SPDX-License-Identifier: MIT
#pragma once
#include "harmonics.h"

namespace excite {

class FmStrike
{
public:
    void reset() { car_ = op_ = 0.0; idx_ = idxS_ = note_ = noteS_ = amt_ = amtS_ = 0.0f; first_ = true; }
    // Bessel J_m (index <= 5: 14 terms are exact to float)
    static double bessel(int m, double x)
    {
        double t = 1.0; for (int k = 1; k <= m; ++k) t *= 0.5 * x / k;
        double s = t; for (int k = 1; k < 14; ++k) { t *= -0.25 * x * x / (k * (double)(k + m)); s += t; }
        return s;
    }
    // the same from a table (index 0..5 in 1024 steps, straight lines: within 2e-6; built when the plugin loads)
    static float besselTab(int m, float x)
    {
        const float p = std::clamp(x, 0.0f, 5.0f) * (1024.0f / 5.0f); const int i = std::min(1023, (int)p);
        const float* t = kTab.v[m == 4 ? 3 : m]; return t[i] + (p - i) * (t[i + 1] - t[i]);
    }
    // every control step: index (0..5), ratio, amt 0..1, the note in Hz
    void control(float index, int ratio, float amt, double f0, double sr)
    {
        const double r = kHarmRatios[std::clamp(ratio, 0, kNumHarmRatios - 1)];
        inc_ = std::min(f0 / sr, 0.45); opInc_ = inc_ * r;
        double c = besselTab(0, index);                                      // the note's share: J0, + the sideband folded onto it
        const int m = r <= 2.0 && std::fabs(2.0 / r - std::round(2.0 / r)) < 1e-6 ? (int)std::lround(2.0 / r) : 0;
        if (m) c += ((m & 1) ? 1.0 : -1.0) * besselTab(m, index);        // (m = 4, 2, 1 for ratios 0.5, 1, 2)
        // sine x (1 - amt) + FM x amt, + what the note lacks
        const float want = 1.0f - 0.35f * amt * (1.0f - std::exp(-index));
        const float add = want - amt * (float)c;
        if (first_) { idx_ = index; note_ = add; amt_ = amt; first_ = false; }
        idxS_ = (index - idx_) / 16.0f; noteS_ = (add - note_) / 16.0f; amtS_ = (amt - amt_) / 16.0f;
    }
    float tick()
    {
        idx_ += idxS_; note_ += noteS_; amt_ += amtS_;
        const float c = (float)car_;
        const float fm = mpc::dsp::WavetableSine::lookup(c + idx_ * (1.0f / (2.0f * (float)M_PI)) * mpc::dsp::WavetableSine::lookup((float)op_));
        const float o = amt_ * fm + note_ * mpc::dsp::WavetableSine::lookup(c);
        car_ += inc_; if (car_ >= 1.0) car_ -= 1.0;
        op_ += opInc_; if (op_ >= 1.0) op_ -= std::floor(op_);
        return kGain * o;
    }
    void skip()                                               // a silent exciter: only time passes
    {
        idx_ += idxS_; note_ += noteS_; amt_ += amtS_;
        car_ += inc_; if (car_ >= 1.0) car_ -= 1.0;
        op_ += opInc_; if (op_ >= 1.0) op_ -= std::floor(op_);
    }
private:
    struct Tab { float v[4][1025]; Tab() { for (int k = 0; k < 4; ++k) for (int i = 0; i <= 1024; ++i) v[k][i] = (float)bessel(k == 3 ? 4 : k, i * (5.0 / 1024.0)); } };
    static const Tab kTab;
    static constexpr float kGain = 0.6f;                      // (all of a sine is the note: at 1 it drove a chord into the master's soft clip)
    double car_ = 0.0, op_ = 0.0, inc_ = 0.0, opInc_ = 0.0;
    float idx_ = 0, idxS_ = 0, note_ = 0, noteS_ = 0, amt_ = 0, amtS_ = 0;
    bool first_ = true;
};
inline const FmStrike::Tab FmStrike::kTab;

} // namespace excite
