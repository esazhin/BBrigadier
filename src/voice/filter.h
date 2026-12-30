// filter.h - the voice filter (Sixteen04's: envelope, accent, key, velocity, LP-BP-HP morph, drive, Surge models on the desktop)
// (split out of voice.h, 2026-12-13: verbatim)
// SPDX-License-Identifier: MIT
#pragma once
#include "settings.h"
#include "envelope.h"
#ifdef EXCITEBBD_HQ
#include "hq_filter.h"                  // desktop: the Surge filter models (GPL-3.0)
#endif

namespace excite {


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
        loWas_ = hiWas_ = -1.0f;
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
        const float lo = m <= 0.0f ? 10.0f : m < 0.5f ? std::pow(10.0f, 1.0f - 2.0f * m) * std::pow(fc, 2.0f * m) : fc;
        const float hi = m > 0.5f ? std::pow(fc, 2.0f - 2.0f * m) * std::pow(20000.0f, 2.0f * m - 1.0f) : fc;
        const float w = std::min(std::max((m - 0.4f) / 0.2f, 0.0f), 1.0f);       // resonance: main -> low cut
        const float nyq = 0.45f * sr_;
        const float rl = f.res * w, rh = f.res * (1.0f - w);
        if (lo != loWas_ || rl != rlWas_) { loWas_ = lo; rlWas_ = rl; lo_.set(std::min(lo, nyq), svfResonance(rl, lo)); }    // (only what moved)
        if (hi != hiWas_ || rh != rhWas_) { hiWas_ = hi; rhWas_ = rh; hi_.set(std::min(hi, nyq), svfResonance(rh, hi)); }
        drv_ = 1.0f + 6.0f * f.drive; drvN_ = 1.0f / mpc::dsp::fastTanh(drv_);
        if (f.res != resWas_) { resWas_ = f.res; compAt_ = std::min(1.0f, std::pow(0.7071f / (0.5f * std::pow(80.0f, f.res)), 0.3f)); }
        comp_ = compensate_ ? compAt_ : 1.0f;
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
    float loWas_ = -1.0f, rlWas_ = 0.0f, hiWas_ = -1.0f, rhWas_ = 0.0f, resWas_ = -1.0f, compAt_ = 1.0f;
    float sr_ = 48000.0f, level_ = 0.0f, drv_ = 1.0f, drvN_ = 1.0f, comp_ = 1.0f;
    bool on_ = false, compensate_ = false;
    DADSR env_;
    mpc::dsp::SVF lo_, hi_;
#ifdef EXCITEBBD_HQ
    excitehq::ModelLowpass model_;
    bool useModel_ = false;
#endif
};

} // namespace excite
