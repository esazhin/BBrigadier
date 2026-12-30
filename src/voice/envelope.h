// envelope.h - DADSR envelope (analogue RC segments)
// (split out of voice.h, 2026-12-13: verbatim)
// SPDX-License-Identifier: MIT
#pragma once
#include "settings.h"

namespace excite {


// Delay > Attack > Decay > Sustain > Release, exponential segments (analogue RC shapes). Legato keeps the level.
class DADSR
{
public:
    enum Stage { Idle, Delay, Attack, Decay, Sustain, Release };
    void setSampleRate(double sr) { sr_ = (float)sr; attFloor_ = attCoef(kRetrigMs); attMs_ = decMs_ = relMs_ = -1.0f; }
    void set(float dlyMs, float attMs, float decMs, float sus, float relMs)
    {
        // (a card with routings sets all its envelopes every 16 samples: an exp only for a time that moved)
        dly_ = (int)(dlyMs * 0.001f * sr_); sus_ = sus;
        if (attMs != attMs_) { attMs_ = attMs; att_ = attCoef(attMs); }
        if (decMs != decMs_) { decMs_ = decMs; dec_ = coef(decMs); }
        if (relMs != relMs_) { relMs_ = relMs; rel_ = coef(relMs); }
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
    float attFloor_ = 1.0f, attMs_ = -1.0f, decMs_ = -1.0f, relMs_ = -1.0f;
    bool slowStart_ = false;
    float sr_ = 48000.0f, v_ = 0.0f, att_ = 1, dec_ = 1, rel_ = 1, sus_ = 1;
    int dly_ = 0, cnt_ = 0;
    Stage stage_ = Idle;
};

} // namespace excite
