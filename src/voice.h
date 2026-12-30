// voice.h - one ExciteBBD voice card: two exciters (each: VCO shape morph + S&H noise + its own DADSR) blended into
// one BBD resonator loop. Every card reads the lane's panel (LaneSet) but has its own components: fixed tolerances
// drawn once from the card's number (the same every time the plugin loads) and a slow pitch drift, both scaled by
// the lane's ANALOG amount - the UB-Xa idea: one panel, sixteen slightly different voices.
// SPDX-License-Identifier: MIT
#pragma once
#include "bbd.h"
#include "voice/settings.h"
#include "voice/osc.h"
#include "voice/envelope.h"
#include "voice/filter.h"
#include "voice/granulator.h"
#include "voice/stiffness.h"
#include "voice/hammer.h"
#include "voice/sample_player.h"
#include "voice/spill.h"
#include "voice/harmonics.h"
#include "voice/fm_strike.h"
#include <complex>
#include <memory>
#include <mutex>

namespace excite {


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
        ampEnv_.setSampleRate(sr); for (auto& e : fmEnv_) e.setSampleRate(sr);
        grainWindow_ = (int)(0.35 * sr);
        inLp_.setSampleRate(sr); heatBp_.setSampleRate(sr); inCutWas_ = inAWas_ = colorWas_ = -1.0f;
        gran_[0].prepare(sr, 0x2545F491u + (uint32_t)card * 977u);    // EXCITER GRAIN (exciter 1: the old seed)
        gran_[1].prepare(sr, 0x9E3779B9u + (uint32_t)card * 1013u);
        for (auto& f : flt_) f.setSampleRate(sr);
        flt_[2].setCompensate(true);
        stagesNow_ = stagesSel_ = 1024;
        bbd_.prepare(sr, stagesNow_, bbd::kJ60In, bbd::kJ60Out, 4096);     // (v1.0: up to 4096 stages per resonator)
        bbd_.setFast(true);
        comp_.prepare(sr);
        dc_.prepare(sr, 10.0f);
        stiffTab_ = &StiffTable::get(sr);
        ham_[0].prepare(sr); ham_[1].prepare(sr, 0x3C6EF372u);          // (their own thud noise: two would add up as one)
        harm_.prepare(sr);
        spill_.prepare(sr);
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
        bbd_.clear(); comp_.reset(); inLp_.reset(); heatBp_.reset(); eqFb_.reset(); dc_.reset(); for (int i = 0; i < kApN; ++i) apX_[i] = apY_[i] = 0.0f; shelf_.reset(); shF0_ = -1.0; shTab_ = -1; for (auto& h : ham_) h.clear(); hamY_ = 0.0f; harm_.reset(); spill_.reset(); startPend_ = false;
        for (auto& f : flt_) f.reset();
        for (int k = 0; k < 2; ++k) { env_[k].reset(); osc_[k].reset(); nHold_[k] = 0; nPh_[k] = 0; }
        ampEnv_.reset(); for (int k = 0; k < 2; ++k) { fmEnv_[k].reset(); fmLvl_[k] = 0.0f; fmOpen_[k] = 1.0f; fmOsc_[k].reset(); } fmDirect_ = 0.0f;
        fbLp_ = fbOut_ = hpX_ = hpY_ = fbNow_ = fbStep_ = 0.0f;
        clockNow_ = clockStep_ = 0.0; pitchNow_ = -1.0f; gate_ = false; active_ = false; peak_ = sigPk_ = 0.0f; fadeLeft_ = 0; riseLeft_ = 0; pendChirp_ = false; panSlow_ = false;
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
        // HAMMER / SAMPLE: struck / started at the note's first control step, from the card's panel AFTER its routings
        // (here only the lane's plain panel is known: routings to Hardness / Mass / Start / Length / Mix did nothing)
        startPend_ = true; startVel_ = vel;
        ampVel_ = 1.0f - s.amp.vel + s.amp.vel * (float)vel / 127.0f;
        if (pitchNow_ < 0.0f || !active_ || s.glideMs <= 0.5f) pitchNow_ = target_;    // glide only from a sounding pitch
        if (!active_)
        {
            for (auto& f : flt_) f.unlatch();
            harm_.restart(); spill_.restart();
            // a fresh card: free-running oscillators (random start phases), the chain at the selected length
            osc_[0].reset(rng_.nextFloat()); osc_[1].reset(rng_.nextFloat());
            stagesNow_ = stagesSel_; bbd_.resizeKeep(stagesNow_); clockNow_ = 0.0;
            wyNow_[0] = xyWeight(s.xyY, 0); wyNow_[1] = xyWeight(s.xyY, 1);
        }
        if (retrigger && stagesNow_ != stagesSel_) { stagesNow_ = stagesSel_; bbd_.resizeKeep(stagesNow_); clockNow_ = 0.0; }
        if (starting_) spill_.jump();                                 // (a steal: silent now)
        quietSamples_ = grainQuiet_ = 0;
        gate_ = true; active_ = true; peak_ = sigPk_ = 1.0f; ctrl_ = 0;   // (ctrl_ 0: the first sample runs a control step)
        relMute_ = 1.0f;
        gran_[0].noteOn(); gran_[1].noteOn();                         // GRAIN: a new capture
        setEnvTimes(s);                                               // set envelope delays/times before gateOn so Delay stage starts on the first note
        env_[0].gateOn(retrigger); env_[1].gateOn(retrigger); for (auto& f : flt_) f.gateOn(retrigger);
        ampEnv_.gateOn(retrigger); for (auto& e : fmEnv_) e.gateOn(retrigger);
        panDirty_ = true;
    }
    // mono legato: a new pitch without retriggering
    void slideTo(int note) { note_ = note; target_ = (float)note; panDirty_ = true; }
    void noteOff() { if (fadeLeft_ > 0) { pendOff_ = true; return; } gate_ = false; env_[0].gateOff(); env_[1].gateOff(); for (auto& f : flt_) f.gateOff(); ampEnv_.gateOff(); for (int k = 0; k < 2; ++k) if (!fmHold_[k]) fmEnv_[k].gateOff(); }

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
            const FmSet& f = s.fm[k];
            fmEnv_[k].set(f.dly * tm, f.att * tm, f.dec * tm, f.sus, f.rel * tm); fmHold_[k] = f.hold();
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
    double debugShelfDb() const { return shOn_ ? shDb_ : -1.0; }   // BRIGHTNESS shelf gain in force (-1: off)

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
        if (startPend_)
        {   // (noteOn sets ctrl_ = 0: this is the note's first sample, nothing has ticked the hammer / players since)
            startPend_ = false;
            for (int k = 0; k < 2; ++k)
            {
                if (s.ham[k].mix > 0.0f) ham_[k].start(s.ham[k], startVel_);
                fmOpen_[k] = 0.0f;                                        // FM: the strike first, the ring's operator as it closes
                if (envLevel_[k] < 1e-3f) fmOsc_[k].reset();
            }
            for (int k = 0; k < 2; ++k) { if (s.smp[k].mix > 0.0f) smp_[k].start(s.smp[k]); else smp_[k].stop(); }
        }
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
        for (int k = 0; k < 2; ++k)   // SAMPLE: the file's ROOT key (its name, else C4) = as recorded; KEY scales the keyboard's span (bend / glide / drift / unison included)
            if (s.smp[k].mix > 0.0f)
                smp_[k].setRate(smp_[k].fileRate() / sr_ * std::exp2((double)(s.smp[k].key * (common - smp_[k].root()) + s.smp[k].tune - half) / 12.0));
        const float resNote = common + s.resTune + 0.03f * a * tol_[kTClock] + 0.01f * a * (vcoW_[2] + vcoJ_[2]) + half
                            + lfo * s.lfoPitch * 0.01f + s.envPitch * envLevel_[0];
        if (s.inCut != inCutWas_ || a != inAWas_)
        {
            inCutWas_ = s.inCut; inAWas_ = a;
            inLp_.set(mpc::clamp(s.inCut * std::exp2(0.12f * a * tol_[kTInCut]), 20.0f, 0.45f * (float)sr_), 0.0f);
        }
        if (s.heat > 0.0f)
        {
            if (s.color != colorWas_) { colorWas_ = s.color; heatBp_.set(mpc::clamp(s.color, 100.0f, 8000.0f), 0.35f); }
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
        for (int k = 0; k < 2; ++k) hamPos_[k] = (double)s.ham[k].pos * sr_ / f0;                           // HAMMER: the near-end reflection's delay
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
            // (no room: off. maxT <= 0 used to give a = (1 - maxT) / (1 + maxT) outside (-1, 0) - below -1 an
            // unstable allpass: a full-scale burst, then NaN, and the card's loop stayed dead until a reset)
            if (room <= 0.0 || maxT <= 0.0) a = 0.0;
            else if ((1.0 - a) / (1.0 + a) > maxT) a = (1.0 - maxT) / (1.0 + maxT);
            a = std::clamp(a, -0.9999, 0.0);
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
            const int shTab = s.bbdChip * 64 + bbd::stageBinOf(stagesSel_);   // (the BBD filter the loss is read from)
            if (std::fabs(f0 - shF0_) > 0.002 * f0 || s.bright != shB_ || fbG_ != shG_ || shTab != shTab_)
            {
                shF0_ = f0; shB_ = s.bright; shG_ = fbG_; shTab_ = shTab;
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
                // (every shelf is checked, the last one too - it used to stop after 4 cuts unchecked - and one that still
                // lifts a frequency over f0 after kTries cuts is dropped: no shelf)
                constexpr int kTries = 24;
                for (int it = 0; db > 0.05; ++it)
                {
                    double worst = 0.0;                              // dB a frequency would gain over f0's loop gain
                    for (int k = 1; k <= 24; ++k)
                    {
                        const double f = f0 * (1.0 + 11.0 * k / 24.0);
                        if (f > 0.45 * sr_) break;
                        worst = std::max(worst, 20.0 * std::log10(shMag(c, f) * loss(f) / (shMag(c, f0) * l0)));
                    }
                    if (worst <= 0.01) break;
                    db = it + 1 < kTries ? std::max(0.0, db - worst - 0.1) : 0.0;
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

        // HARMONICS: the period the loop really rings at (inverted: two trips per period)
        // (ENVELOPE 1 > FM moves its depth. While an exciter's own FM strike sounds the ring's operator waits: FM of an FM tone
        // is a dense cluster - "an overdriven attack", Eugene; it opens as the strike's envelope closes, over ~40 ms at least: faster dents the note at ratio 1)
        float fmGate = 1.0f;
        for (int k = 0; k < 2; ++k)
        {
            fmOpen_[k] += (1.0f - std::exp(-dtc / 0.042f)) * (std::max(0.0f, 1.0f - envLevel_[k]) - fmOpen_[k]);
            fmGate *= 1.0f - (s.ex[k].on ? s.fm[k].mix : 0.0f) * (1.0f - fmOpen_[k]);
        }
        harm_.control(s.harm, s.harmRatio, (s.pol == 1 ? 2.0 : 1.0) * eqPeriod, fmLvl_[0] * fmGate, s.fm[0].amt);
        for (int k = 0; k < 2; ++k)
        {
            const FmSet& f = s.fm[k];
            if (f.mix > 0.0f)
                fmOsc_[k].control(f.amt > 0.0f ? (float)Harmonics::topIndex(f0, f.ratio) * f.depth * f.depth * fmLvl_[k] * (0.35f + 0.65f * velNorm_) : 0.0f, f.ratio, f.amt, f0, sr_);
        }

        // SPILL: the second body, tuned to what the loop really rings at
        spill_.control(s.spill, s.spillLvl, (s.pol == 1 ? 0.5 : 1.0) / eqPeriod);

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
            // (the T60 is the WHOLE loop's: the loop filters' own loss at f0, after the FB TRACK give-back, is already
            // part of every pass, so the flat gain only makes up the rest - else long times decayed up to ~30 % faster)
            // A CLAMPED note's real mode sits below f0, where the loop filters lose less than the loss at f0 says: there
            // the flat gain takes the whole T60 (netLoss 1), so the loop decays at least that fast (the 2026-12-10 fix)
            const double netLoss = clamped ? 1.0 : std::min(1.0, eqDb < 0.05f ? loss : loss * std::pow(10.0, eqDb / 20.0));
            gNow = std::min(gNow, (float)(std::pow(10.0, -3.0 * eqPeriod / t60) / netLoss));
            muteK_ = (float)std::pow(10.0, -3.0 / (t60 * sr_));
        }
        fbStep_ = (gNow - fbNow_) / 16.0f;
        drive_ = 0.35f + 2.5f * mpc::clamp(s.drive * (1.0f + 0.1f * a * tol_[kTDrive]), 0.0f, 1.0f);
    }

    float sample(const LaneSet& s, float extIn)
    {
        // exciters
        float exc = 0.0f;
        for (int k = 0; k < 2; ++k) fmLvl_[k] = fmEnv_[k].process();
        fmDirect_ = 0.0f;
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
            const bool heard = !env_[k].silent(), covered = s.fm[k].mix >= 1.0f || s.smp[k].mix >= 1.0f;   // (covered: FM / SAMPLE at 100 % replace it)
            if (heard && !covered) vco = osc_[k].process(e.shape, e.warp, e.sync, e.fold); else osc_[k].skip();
            nPh_[k] += e.nrate / (float)sr_;
            if (nPh_[k] >= 1.0f) { nPh_[k] -= std::floor(nPh_[k]); nHold_[k] = rng_.nextBipolar(); }
            float src = (1.0f - e.noise) * vco + e.noise * nHold_[k] * 1.2f;
            // SAMPLE: crossfades the oscillator / noise out (100 % = the file alone), before EXT IN, the envelope and filter
            if (s.smp[k].mix > 0.0f) src += s.smp[k].mix * (smp_[k].tick() - src);
            if (s.fm[k].mix > 0.0f) { if (heard) src += s.fm[k].mix * (fmOsc_[k].tick() - src); else fmOsc_[k].skip(); }   // FM: crossfades them out the same way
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
            if (s.ham[k].mix > 0.0f) contrib *= 1.0f - s.ham[k].mix;   // (HAMMER replaces the exciter's oscillator by its mix)
            mPk_[k] = std::max(mPk_[k], std::fabs(contrib));
            if (s.fm[k].mix > 0.0f) fmDirect_ += s.fm[k].mix * s.fm[k].punch * contrib;   // (heard at once, as the HAMMER: else the note starts a loop trip late)
            exc += contrib;
        }
        // HAMMER: its wave into the loop (it hears the loop's last returning sample), scaled like its exciter
        float thud = 0.0f;
        hamDirect_ = 0.0f;
        for (int k = 0; k < 2; ++k)
        {
            const HamSet& h = s.ham[k];
            if (h.mix <= 0.0f || !s.ex[k].on) continue;
            // (the exciter's weight: BLEND x XY Y, its valve and its LEVEL - the hammer and its thud ARE the exciter's source;
            // they used to sound with the valve shut / XY at the other one, and the thud ignored the level)
            const float wk = (k == 0 ? std::min(1.0f, 2.0f - 2.0f * s.blend) : std::min(1.0f, 2.0f * s.blend)) * wyNow_[k];
            if (wk <= 0.0f) continue;
            const float d = h.mix * wk * s.ex[k].level * ham_[k].tick(hamY_, hamPos_[k]);
            float th = 0.0f;
            hamDirect_ += d; exc += d;
            if (h.thud > 0.0f) { th = ham_[k].thud(h.thud * h.mix) * (wk * s.ex[k].level); exc += 0.5f * th; thud += th; }   // (it drives the string too)
            mPk_[k] = std::max(mPk_[k], std::fabs(d + 0.5f * th));   // (the BLENDER meter: the hammer is the exciter's source)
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
        // (with BLEED on, the level they follow is the voice WITHOUT the bleed: it used to hold its own gate open after
        // note off - an endless whine at the clock's pitch, Eugene's Night Bees)
        const float actGate = gate_ ? 1.0f : std::min(1.0f, (s.bbdBleed > 0.0f ? sigPk_ : peak_) * 30.0f);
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
        const float harm = harm_.on() ? harm_.tick(y) : 0.0f;             // (after the loop: nothing of it goes back in)
        const float over = spill_.on() ? spill_.tick(y + hamDirect_ + fmDirect_ + harm) : 0.0f;    // SPILL (after the loop too)
        const float out = dc_.process((1.0f - s.mix) * exc + s.mix * (y + bleed + hamDirect_ + fmDirect_ + harm + over)) + thud;
        peak_ = std::max(std::fabs(out), peak_ * kPeak_);
        sigPk_ = std::max(std::fabs(out - s.mix * bleed), sigPk_ * kPeak_);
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
        // hide a tail.
        if (!gate_)
        {
            // Quiet = -80 dB of the card, or -94 dB in the mix (a lane turned far down by LEVEL OUT kept cards running that
            // nobody could hear). The exciters' releases only have to be past the time shown (-40 dB): waiting for their
            // very end (-100 dB, 2.5 x that time) held silent cards for a second and more (Eugene 2026-12-26)
            // What counts of them is what still gets through: REL DAMP closes their way into the loop (relMute_), and only the
            // dry share goes past it. FM Chord Monster ran silent cards on for its 890 ms exciter release (Eugene 2026-12-29)
            const float lim = std::clamp(2e-5f / std::max(1e-6f, std::max(gL_, gR_)), 1e-4f, 1e-3f);
            // Sparse grains have silent gaps: they fade within 300 ms of note off, so a card with GRAIN has to be quiet for that long.
            // Its level counts after the output filter (before it: 20 dB more allowed; judging the unfiltered voice alone ran
            // Busy Radio Space, Near Race Track and Answering the Prayer on for 2 to 5 silent seconds)
            const bool grains = s.gr[0].mix > 0.0f || s.gr[1].mix > 0.0f;
            const bool quiet = std::fabs(out) < (grains ? 10.0f * lim : lim) && std::fabs(o) < lim &&
                               std::max(envLevel_[0], envLevel_[1]) * std::max(relMute_, 1.0f - s.mix) < 0.01f;
            if (quiet && grains) { if (++grainQuiet_ >= grainWindow_) quietSamples_ = quietWindow_; }
            else { grainQuiet_ = 0; quietSamples_ = quiet ? quietSamples_ + 1 : 0; }
        }
        return o;
    }

    int quietSamples_ = 0, quietWindow_ = 0, grainQuiet_ = 0, grainWindow_ = 1 << 30;
    float inCutWas_ = -1.0f, inAWas_ = -1.0f, colorWas_ = -1.0f;      // (what the filters were last set for)
    double sr_ = 48000.0;
    int card_ = 0, slot_ = 0;
    float tol_[kNumTol] = {};
    MorphOsc osc_[2];
    DADSR fmEnv_[2]; FmStrike fmOsc_[2]; float fmLvl_[2] = {}, fmOpen_[2] = { 1.0f, 1.0f }, fmDirect_ = 0.0f; bool fmHold_[2] = { true, true };   // FM (ENVELOPE x > FM, EXCITER x > FM)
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
    SamplePlayer smp_[2];
    Harmonics harm_;
    Spill spill_;
    Hammer ham_[2]; float hamY_ = 0.0f, hamDirect_ = 0.0f; double hamPos_[2] = {};
    bool shOn_ = false; double shF0_ = -1.0, shDb_ = 0.0; float shB_ = -1.0f, shG_ = -1.0f; int shTab_ = -1;
    bool startPend_ = false; int startVel_ = 0;   // HAMMER / SAMPLE start due at the next control step (noteOn)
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
    float gL_ = 0, gR_ = 0, gLt_ = 0, gRt_ = 0, peak_ = 0, sigPk_ = 0;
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
