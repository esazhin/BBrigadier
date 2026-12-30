// tube.h - Per-lane cascaded vacuum-tube preamp -> Baxandall 3-band EQ -> power amp / Edison tungsten filament.
// Tuned for modern, articulated, tight-low-end high-gain synth clarity (Soldano SLO / Bogner Uberschall / Revv style)
// alongside warm studio triodes and a real incandescent tungsten bulb filament limiter.
//
// Signal flow per lane (stereo, post-voice-sum, pre-FX sends so chords intermodulate & glue naturally):
//   [2x OS] Preamp Stage 1A (asymmetric triode + grid-conduction bias shift)
//         -> Inter-stage tight coupling HPF + Miller LPF (removes harsh digital fizz)
//         -> Preamp Stage 1B (Soldano 39k-style cold-clipper cascade as Pre Drive climbs)
//         -> Preamp live VU meter
//   -> Baxandall 3-band EQ (Bass 110 Hz shelf, Mid 720 Hz bell, Treble 3.6 kHz shelf; flat at 0 dB)
//   -> [2x OS] Power Amp Stage 2 (6L6 / EL34 / KT88 push-pull ADAA + iron transformer low-end warmth,
//      OR Edison incandescent tungsten bulb thermal resistance limiter)
//         + Shared-rail Power-Supply Sag (tracks L+R current draw, dips virtual B+ rail on heavy chords)
//         + Negative-feedback Presence shelf (~3.2 kHz)
//         -> Power Amp live VU meter
//
// Zero-allocation, block-size invariant, exact zero-CPU bypass when idle (both drives 0% and EQ/Presence flat).
#pragma once
#include <algorithm>
#include <cmath>
#include "dsp/biquad.h"
#include "dsp/onepole.h"
#include "dsp/math.h"

namespace excite {

enum PreTube { kPre12AX7 = 0, kPre12AU7 = 1, kPreEF86 = 2, kPre6SN7 = 3, kNumPreTubes = 4 };
inline const char* const kPreTubeNames[kNumPreTubes] = { "12AX7", "12AU7", "EF86", "6SN7" };

enum AmpTube { kAmp6L6 = 0, kAmpEL34 = 1, kAmpKT88 = 2, kAmpEdison = 3, kNumAmpTubes = 4 };
inline const char* const kAmpTubeNames[kNumAmpTubes] = { "6L6", "EL34", "KT88", "Edison" };

class LaneTube
{
public:
    void prepare(double sr)
    {
        sr_ = std::max(8000.0, sr);
        osSr_ = sr_ * 2.0;
        // Grid-conduction & power-supply sag RC time constants at 2x oversampled rate
        gridAtt_ = 1.0f - (float)std::exp(-1.0 / (0.0012 * osSr_));
        gridRel_ = 1.0f - (float)std::exp(-1.0 / (0.028  * osSr_));
        sagAtt_  = 1.0f - (float)std::exp(-1.0 / (0.006  * osSr_));
        sagRel_  = 1.0f - (float)std::exp(-1.0 / (0.065  * osSr_));
        filHeat_ = 1.0f - (float)std::exp(-1.0 / (0.042  * osSr_));   // tungsten bulb heating (~42 ms)
        filCool_ = 1.0f - (float)std::exp(-1.0 / (0.145  * osSr_));   // tungsten bulb cooling (~145 ms)
        // Output transformer low-pass for subtle iron low-frequency core saturation (~180 Hz)
        xfmrK_   = 1.0f - (float)std::exp(-2.0 * 3.14159265 / (osSr_ / 180.0));
        // Gentle 2x half-band anti-imaging / anti-aliasing filter at ~0.43 * base sr
        const float osFc = (float)(0.42 * sr_);
        const float g = std::tan(3.14159265f * osFc / (float)osSr_);
        osLpG_ = g / (1.0f + g);
        drvSmK_ = 1.0f - (float)std::exp(-1.0 / (0.010 * sr_));
        for (int c = 0; c < 2; ++c) dc_[c].prepare(sr_, 12.0f);
        reset();
    }

    void reset()
    {
        for (int c = 0; c < 2; ++c)
        {
            upPrev_[c] = 0.0f;
            osLpIn_[c] = osLpOut_[c] = 0.0f;
            hp1X_[c] = hp1Y_[c] = 0.0f;
            hp2X_[c] = hp2Y_[c] = 0.0f;
            miller_[c] = 0.0f;
            miller2_[c] = 0.0f;
            gridEnv_[c] = 0.0f;
            adaa1X_[c] = adaa1F_[c] = 0.0;
            stage2_[c] = stage3_[c] = {};
            adaaPwrX_[c] = adaaPwrF_[c] = 0.0;
            xfmrLp_[c] = 0.0f;
            edisonLp_[c] = 0.0f;
            eqPreInLo_[c].reset(); eqPreInHi_[c].reset();
            eqPre_[c].reset();
            eqBass_[c].reset(); eqMid_[c].reset(); eqTreb_[c].reset(); eqPres_[c].reset();
            eqCharLo_[c].reset(); eqCharHi_[c].reset();
            dc_[c].reset();
        }
        sagEnv_ = 0.0f;
        filTemp_ = 0.0f;
        preSm_ = ampSm_ = 0.0f;
        smInit_ = false; seed_ = true;
        preMeter_ = ampMeter_ = 0.0f;
        eqDirty_ = true;
    }

    void set(int preTube, float preDrive01, float bassDb, float midDb, float trebDb,
             int ampTube, float ampDrive01, float pres01, float sag01)
    {
        preTube = std::clamp(preTube, 0, kNumPreTubes - 1);
        ampTube = std::clamp(ampTube, 0, kNumAmpTubes - 1);
        preDrive01 = std::clamp(preDrive01, 0.0f, 1.0f);
        ampDrive01 = std::clamp(ampDrive01, 0.0f, 1.0f);
        pres01 = std::clamp(pres01, 0.0f, 1.0f);
        sag01 = std::clamp(sag01, 0.0f, 1.0f);
        bassDb = std::clamp(bassDb, -12.0f, 12.0f);
        midDb  = std::clamp(midDb,  -12.0f, 12.0f);
        trebDb = std::clamp(trebDb, -12.0f, 12.0f);

        // Smooth C0 ramp from 0.0 at 0% drive -> 1.0 at 33% drive (no step jump when waking from 0%)
        const float preAmt = preDrive01 > 0.001f ? std::min(1.0f, preDrive01 * 3.0f) : 0.0f;
        const float ampAmt = ampDrive01 > 0.001f ? std::min(1.0f, ampDrive01 * 3.0f) : 0.0f;
        if (eqDirty_ || bassDb != bassDb_ || midDb != midDb_ || trebDb != trebDb_
            || pres01 != pres_ || ampTube != ampTube_ || preTube != preTube_
            || std::fabs(preAmt - preCharAmt_) > 0.02f || std::fabs(ampAmt - ampCharAmt_) > 0.02f)
        {
            bassDb_ = bassDb; midDb_ = midDb; trebDb_ = trebDb; pres_ = pres01;
            preTube_ = preTube; ampTube_ = ampTube;
            preCharAmt_ = preAmt; ampCharAmt_ = ampAmt;
            const auto cb = std::fabs(bassDb_) > 0.05f ? mpc::dsp::BiquadCoeffs::lowShelf(sr_, 110.0f, 0.707f, bassDb_) : mpc::dsp::BiquadCoeffs::identity();
            const auto cm = std::fabs(midDb_)  > 0.05f ? mpc::dsp::BiquadCoeffs::peak(sr_, 720.0f, 0.85f, midDb_)       : mpc::dsp::BiquadCoeffs::identity();
            const auto ct = std::fabs(trebDb_) > 0.05f ? mpc::dsp::BiquadCoeffs::highShelf(sr_, 3600.0f, 0.707f, trebDb_): mpc::dsp::BiquadCoeffs::identity();
            // Negative-feedback Presence shelf (~3.2 kHz, up to +7.5 dB cut & modern air)
            const auto cp = pres_ > 0.005f ? mpc::dsp::BiquadCoeffs::highShelf(sr_, 3200.0f, 0.75f, pres_ * 7.5f) : mpc::dsp::BiquadCoeffs::identity();

            // Authentic Guitar-Amp Input Pre-Emphasis (Cathode Bypass Cap + Bright Cap BEFORE clipping!)
            // Lifts upper harmonics & bow/exciter noise up to the fundamental's level before the grids clip, so the
            // ENTIRE spectrum saturates together instead of the fundamental swallowing the upper harmonics & noise!
            // Post-cascade de-emphasis (`eqPre_`) restores full warm low-end weight after saturation.
            mpc::dsp::BiquadCoeffs cPreInLo = mpc::dsp::BiquadCoeffs::identity();
            mpc::dsp::BiquadCoeffs cPreInHi = mpc::dsp::BiquadCoeffs::identity();
            mpc::dsp::BiquadCoeffs cPre     = mpc::dsp::BiquadCoeffs::identity();
            if (preAmt > 0.0f)
            {
                const float pe = std::min(1.0f, preDrive01 * 1.6f);   // smooth pre-emphasis ramp 0%..62%
                switch (preTube_)
                {
                    case kPre12AX7: // Soldano SLO / Revv G3: tight bass cut + bright cathode-bypass pre-emphasis -> full-band roar
                        cPreInLo = mpc::dsp::BiquadCoeffs::lowShelf(sr_,  260.0f, 0.70f, -6.5f * pe);
                        cPreInHi = mpc::dsp::BiquadCoeffs::highShelf(sr_,1200.0f, 0.70f, 10.5f * pe);
                        cPre     = mpc::dsp::BiquadCoeffs::lowShelf(sr_,  200.0f, 0.70f,  4.5f * pe); // restore tight punchy bass
                        break;
                    case kPre12AU7: // Warm studio dual-triode: gentle open pre-emphasis + warm velvet glue
                        cPreInLo = mpc::dsp::BiquadCoeffs::lowShelf(sr_,  180.0f, 0.70f, -2.0f * pe);
                        cPreInHi = mpc::dsp::BiquadCoeffs::highShelf(sr_,1800.0f, 0.70f,  4.5f * pe);
                        cPre     = mpc::dsp::BiquadCoeffs::lowShelf(sr_,  170.0f, 0.70f,  3.2f * pe);
                        break;
                    case kPreEF86:  // Vox/Matchless glassy pentode: lean bass + massive upper-harmonic shimmer into clipping
                        cPreInLo = mpc::dsp::BiquadCoeffs::lowShelf(sr_,  300.0f, 0.70f, -8.0f * pe);
                        cPreInHi = mpc::dsp::BiquadCoeffs::highShelf(sr_,1500.0f, 0.70f, 12.5f * pe);
                        cPre     = mpc::dsp::BiquadCoeffs::highShelf(sr_,2800.0f, 0.70f,  2.5f * pe);
                        break;
                    case kPre6SN7:  // Bogner Uberschall octal growl: thick mid-heavy pre-emphasis + massive warm low restoration
                        cPreInLo = mpc::dsp::BiquadCoeffs::lowShelf(sr_,  200.0f, 0.70f, -5.0f * pe);
                        cPreInHi = mpc::dsp::BiquadCoeffs::peak(sr_,      950.0f, 0.65f, 10.0f * pe);
                        cPre     = mpc::dsp::BiquadCoeffs::lowShelf(sr_,  220.0f, 0.75f,  6.0f * pe);
                        break;
                }
            }

            // Distinct Power Amp / Transformer / Bulb voicing (2-stage Lo + Hi character, active when Amp Drive > 0):
            //  6L6:    Modern American glassy scooped V (-4.8 dB scoop @ 550 Hz + +5.2 dB glassy shimmer @ 3.2 kHz)
            //  EL34:   British Marshall/Bogner midrange roar (-3.5 dB tight bass @ 110 Hz + +6.0 dB bark @ 1.3 kHz)
            //  KT88:   Diezel/Uberschall seismic sub-monster (+6.5 dB sub-weight @ 90 Hz + -2.5 dB silky top @ 3.5 kHz)
            //  Edison: Warm glowing amber tungsten filament body (+3.6 dB @ 420 Hz + dynamic thermal darkening & -6 dB bloom)
            mpc::dsp::BiquadCoeffs cLo = mpc::dsp::BiquadCoeffs::identity();
            mpc::dsp::BiquadCoeffs cHi = mpc::dsp::BiquadCoeffs::identity();
            if (ampAmt > 0.0f)
            {
                switch (ampTube_)
                {
                    case kAmp6L6:
                        cLo = mpc::dsp::BiquadCoeffs::peak(sr_,      550.0f, 0.75f, -4.8f * ampAmt);
                        cHi = mpc::dsp::BiquadCoeffs::highShelf(sr_,3200.0f, 0.75f,  5.2f * ampAmt);
                        break;
                    case kAmpEL34:
                        cLo = mpc::dsp::BiquadCoeffs::lowShelf(sr_,  110.0f, 0.75f, -3.5f * ampAmt);
                        cHi = mpc::dsp::BiquadCoeffs::peak(sr_,     1300.0f, 0.85f,  6.0f * ampAmt);
                        break;
                    case kAmpKT88:
                        cLo = mpc::dsp::BiquadCoeffs::lowShelf(sr_,   90.0f, 0.75f,  6.5f * ampAmt);
                        cHi = mpc::dsp::BiquadCoeffs::highShelf(sr_,3500.0f, 0.70f, -2.5f * ampAmt);
                        break;
                    case kAmpEdison:
                        cLo = mpc::dsp::BiquadCoeffs::peak(sr_,      420.0f, 0.80f,  3.6f * ampAmt);
                        cHi = mpc::dsp::BiquadCoeffs::highShelf(sr_,3800.0f, 0.70f, -2.8f * ampAmt);
                        break;
                }
            }
            for (int c = 0; c < 2; ++c)
            {
                eqPreInLo_[c].setCoeffs(cPreInLo); eqPreInHi_[c].setCoeffs(cPreInHi);
                eqPre_[c].setCoeffs(cPre);
                eqBass_[c].setCoeffs(cb); eqMid_[c].setCoeffs(cm); eqTreb_[c].setCoeffs(ct);
                eqPres_[c].setCoeffs(cp);
                eqCharLo_[c].setCoeffs(cLo); eqCharHi_[c].setCoeffs(cHi);
            }
            eqDirty_ = false;
        }
        preDrive_ = preDrive01;
        ampDrive_ = ampDrive01;
        if (!smInit_) { preSm_ = preDrive_; ampSm_ = ampDrive_; smInit_ = true; }
        sag_ = sag01;
        eqActive_ = (std::fabs(bassDb_) > 0.05f || std::fabs(midDb_) > 0.05f || std::fabs(trebDb_) > 0.05f);
        active_ = (preDrive_ > 0.001f || ampDrive_ > 0.001f || preSm_ > 1e-4f || ampSm_ > 1e-4f || eqActive_ || pres_ > 0.005f);
    }

    bool active() const { return active_; }
    float preMeter() const { return preMeter_; }
    float ampMeter() const { return ampMeter_; }

    void process(float* L, float* R, int n)
    {
        const float mDec = std::exp(-(float)n / (0.22f * (float)sr_));
        // a silent lane (its cards asleep: exact zeros) idles after 0.5 s, once the amp's own ring-out is long gone
        // (Eugene 2026-12-15: Belle's Keys idled at 21 % on the MPC: tube, chorus and reverb ran on silence)
        float inPk = 0.0f;
        for (int i = 0; i < n; ++i) inPk = std::max(inPk, std::max(std::fabs(L[i]), std::fabs(R[i])));
        quiet_ = inPk < 1e-9f ? std::min(quiet_ + n, 1 << 30) : 0;
        if (active_ && quiet_ > (int)(0.5 * sr_))
        {
            preMeter_ *= mDec; ampMeter_ *= mDec;
            std::fill(L, L + n, 0.0f); std::fill(R, R + n, 0.0f);
            return;
        }
        if (!active_)
        {
            // Exact zero-CPU bypass: still track clean lane peak so VU gauges show live input level
            float pk = 0.0f;
            for (int i = 0; i < n; ++i) pk = std::max(pk, std::max(std::fabs(L[i]), std::fabs(R[i])));
            const float cleanLv = std::min(1.0f, pk * 0.55f);
            preMeter_ = std::max(cleanLv, preMeter_ * mDec);
            ampMeter_ = std::max(cleanLv, ampMeter_ * mDec);
            return;
        }

        // Preamp tube parameters (real 3-stage guitar-amp cascade: V1A -> inter-stage HPF -> V1B -> V2A cold clipper)
        float preGainMax = 24.0f, asym1 = 0.22f, bias2 = -0.40f, gridDepth = 0.30f, millerHz = 7800.0f, coupHz = 180.0f;
        switch (preTube_)
        {
            case kPre12AX7: preGainMax = 26.0f; asym1 = 0.24f; bias2 = -0.44f; gridDepth = 0.32f; millerHz =  7800.0f; coupHz = 210.0f; break; // Soldano SLO / Revv G3 tight full-band cascade
            case kPre12AU7: preGainMax =  7.5f; asym1 = 0.24f; bias2 = -0.12f; gridDepth = 0.14f; millerHz = 15000.0f; coupHz =  45.0f; break; // Warm hi-fi studio dual-triode velvet glue
            case kPreEF86:  preGainMax = 18.0f; asym1 = 0.36f; bias2 = -0.24f; gridDepth = 0.45f; millerHz = 15500.0f; coupHz = 260.0f; break; // Vox/Matchless glassy pentode full-band chime
            case kPre6SN7:  preGainMax = 30.0f; asym1 = 0.32f; bias2 = -0.58f; gridDepth = 0.40f; millerHz =  3400.0f; coupHz = 130.0f; break; // Bogner thick dark chewy octal monster
        }
        // Inter-stage coupling HPF prevents the low fundamental from starving upper harmonics & bow noise in V1B/V2A
        const float hpHz = 22.0f + preDrive_ * preDrive_ * (coupHz - 22.0f);
        const float hpR  = (float)std::exp(-2.0 * 3.14159265 * hpHz / osSr_);
        // Post-cascade plate Miller LPF: wide open at low drive, smoothly tames ultrasonic fizz only at high saturation
        const float mEnv = preDrive_ * preDrive_;
        const float mFc  = 24000.0f * std::pow(millerHz / 24000.0f, mEnv);
        const float mG   = std::tan(3.14159265f * std::min(mFc, (float)(0.44 * osSr_)) / (float)osSr_);
        const float mK   = mG / (1.0f + mG);

        // Power amp tube parameters (distinct saturation knee, headroom, transformer iron & Edison thermal dynamics)
        float pwrGainMax = 11.0f, pwrAsym = 0.05f, xfmrAmt = 0.28f;
        switch (ampTube_)
        {
            case kAmp6L6:    pwrGainMax = 11.5f; pwrAsym = 0.05f; xfmrAmt = 0.35f; break; // Modern American 6L6 scooped glassy punch
            case kAmpEL34:   pwrGainMax = 18.0f; pwrAsym = 0.32f; xfmrAmt = 0.42f; break; // Hot-rodded British EL34 midrange grind & crunch
            case kAmpKT88:   pwrGainMax =  6.5f; pwrAsym = 0.02f; xfmrAmt = 1.15f; break; // Massive ultralinear KT88 seismic sub-iron authority
            case kAmpEdison: pwrGainMax =  9.5f; pwrAsym = 0.22f; xfmrAmt = 0.25f; break; // Incandescent tungsten bulb thermal limiter
        }

        const bool preRun = (preDrive_ > 0.001f || preSm_ > 1e-4f);
        const bool ampRun = (ampDrive_ > 0.001f || ampSm_ > 1e-4f);
        float prePk = 0.0f, ampPk = 0.0f;
        float* chs[2] = { L, R };
        // A stationary drive has the same gains throughout the block. Recompute
        // on every change during smoothing, including the first sample.
        float lastDrive = -1.0f;
        float preG1 = 1, preG2 = 1, preG3 = 1, invG1 = 1, invG2 = 1, invG3 = 1;
        float s2Mix = 0, s3Mix = 0, b2 = 0, b3 = 0, tb2 = 0, tb3 = 0, ta1 = 0;
        float preWet = 0, milMix = 0;

        if (seed_)
        {   // after a reset the stages start at their resting bias: from 0 the first ADAA difference was a step (a tick at
            // -30 dB when the plugin started, tube on)
            seed_ = false;
            const double r1 = asym1 * preSm_, r2 = bias2 * std::clamp((preSm_ - 0.12f) / 0.88f, 0.0f, 1.0f),
                         r3 = -bias2 * 0.75f * std::clamp((preSm_ - 0.42f) / 0.58f, 0.0f, 1.0f), rp = pwrAsym * ampSm_;
            for (int c = 0; c < 2; ++c)
            {
                adaa1X_[c] = r1; adaa1F_[c] = f1Tanh(r1); adaaPwrX_[c] = rp; adaaPwrF_[c] = f1Tanh(rp);
                stage2_[c].x = r2; stage2_[c].f = f1Tanh(r2); stage3_[c].x = r3; stage3_[c].f = f1Tanh(r3);
            }
        }
        for (int i = 0; i < n; ++i)
        {
            // Per-sample smoothers (~10 ms): completely eliminates clicks & zipper noise across 0%..100%
            preSm_ += drvSmK_ * (preDrive_ - preSm_);
            ampSm_ += drvSmK_ * (ampDrive_ - ampSm_);
            if (preDrive_ <= 0.001f && preSm_ < 1e-5f) preSm_ = 0.0f;
            if (ampDrive_ <= 0.001f && ampSm_ < 1e-5f) ampSm_ = 0.0f;
            const float pd = preSm_;
            const float ad = ampSm_;
            // Authentic 3-stage guitar-amp gain cascade (V1A -> V1B -> V2A cold clipper) with pre-emphasis:
            //   0..30%: open warm glue, full upper-band air intact
            //  30..65%: V1A + V1B saturate full spectrum (harmonics + bow/exciter noise saturate right with fundamental)
            //  65..100%: V2A cold-clipper 3rd stage escalates into singing high-gain wall of harmonics & sustain
            if (preRun && pd != lastDrive)
            {
                lastDrive = pd;
                preG1 = 1.0f + pd * (preGainMax * 0.28f) + pd * pd * (preGainMax * 0.25f);
                s2Mix = std::clamp((pd - 0.12f) / 0.88f, 0.0f, 1.0f);
                preG2 = 1.0f + s2Mix * (preGainMax * 0.42f);
                s3Mix = std::clamp((pd - 0.42f) / 0.58f, 0.0f, 1.0f);   // 3rd cascade stage wakes 42% -> 100%!
                preG3 = 1.0f + s3Mix * s3Mix * (preGainMax * 0.45f);
                invG1 = 1.0f / std::pow(preG1, 0.62f);
                invG2 = 1.0f / std::pow(preG2, 0.58f);
                invG3 = 1.0f / std::pow(preG3, 0.50f);
                b2 = bias2 * s2Mix;
                tb2 = mpc::dsp::fastTanh(b2);
                b3 = -bias2 * 0.75f * s3Mix;                            // opposite-polarity 3rd stage restores even+odd balance
                tb3 = mpc::dsp::fastTanh(b3);
                ta1 = mpc::dsp::fastTanh(asym1 * pd);
                preWet = std::min(1.0f, pd * 3.5f);                     // smooth open-air blend 0%..28%
                milMix = std::min(1.0f, pd * pd * 1.4f);                // post-cascade plate smoothing only at high saturation
            }

            float mid[2];
            // ---- 1. Preamp Cascade (Input Pre-Emphasis -> 2x OS 3-stage double-ADAA -> De-Emphasis) ----
            if (preRun)
            {
                for (int c = 0; c < 2; ++c)
                {
                    const float in = chs[c][i];
                    // Input bright-cap & cathode-bypass pre-emphasis BEFORE clipping!
                    const float preIn = eqPreInHi_[c].process(eqPreInLo_[c].process(in));
                    const float s0 = 0.5f * (upPrev_[c] + preIn);
                    const float s1 = preIn;
                    upPrev_[c] = preIn;
                    float y0 = 0.0f, yLast = 0.0f;
                    for (int k = 0; k < 2; ++k)
                    {
                        const float x = (k == 0) ? s0 : s1;
                        // V1A: input triode + grid-conduction cathode bias shift
                        const float d1 = x * preG1;
                        const float pos = std::max(0.0f, d1);
                        gridEnv_[c] += (pos > gridEnv_[c] ? gridAtt_ : gridRel_) * (pos - gridEnv_[c]);
                        const float shift = -gridDepth * pd * std::min(1.2f, gridEnv_[c] * 0.45f);
                        float y1 = (adaaTanh(d1 + asym1 * pd + shift, adaa1X_[c], adaa1F_[c]) - ta1) * invG1;
                        // Inter-stage coupling HPF keeps V1B tight and lets upper harmonics/noise saturate freely!
                        const float hp = y1 - hp1X_[c] + hpR * hp1Y_[c];
                        hp1X_[c] = y1; hp1Y_[c] = hp;
                        const float y2 = cascade(hp, s2Mix, preG2, b2, tb2, invG2, stage2_[c]);
                        const float y3 = cascade(y2, s3Mix, preG3, b3, tb3, invG3, stage3_[c]);
                        // Post-cascade plate Miller smoothing (SINGLE stage AFTER all clipping, never starves V1B/V2A!)
                        miller_[c] += mK * (y3 - miller_[c]);
                        const float y = y3 + milMix * (miller_[c] - y3);
                        if (k == 0) y0 = y; else yLast = y;
                    }
                    const float out = 0.25f * y0 + 0.75f * yLast;
                    // Post-cascade de-emphasis restores tight warm bass while keeping saturated upper-harmonic roar
                    const float shaped = eqPre_[c].process(out);
                    mid[c] = in + preWet * (shaped - in);
                    // Meter reflects preamp output level + internal cascade saturation push into red zone!
                    const float satPush = std::min(1.12f, std::fabs(preIn) * (0.55f + 0.35f * preG1 + 0.10f * preG2));
                    prePk = std::max(prePk, std::max(std::fabs(mid[c]) * (0.65f + 1.15f * pd), satPush * pd));
                }
            }
            else
            {
                mid[0] = L[i]; mid[1] = R[i];
                prePk = std::max(prePk, std::max(std::fabs(mid[0]), std::fabs(mid[1])) * 0.55f);
            }

            // ---- 2. Baxandall 3-Band Inter-Stage EQ (100% flat when centered) ----
            if (eqActive_)
            {
                for (int c = 0; c < 2; ++c)
                {
                    float e = eqBass_[c].process(mid[c]);
                    e = eqMid_[c].process(e);
                    mid[c] = eqTreb_[c].process(e);
                }
            }

            // ---- 3. Power Amp / Edison Tungsten Filament Stage (2x oversampled + ADAA) ----
            if (ampRun)
            {
                const float pwrG = 1.0f + ad * ad * pwrGainMax;
                if (pwrG != pwrGWas_) { pwrGWas_ = pwrG; pwrGPow_ = std::pow(pwrG, 0.62f); }      // (moves only with the knob)
                const float pwrComp = (1.0f + 0.25f * ad) / pwrGPow_;
                const float ampWet = std::min(1.0f, ad * 25.0f);               // smooth wake-up 0%..4%
                const float tPwrA = mpc::dsp::fastTanh(pwrAsym * ad);
                // Shared-rail power-supply sag tracks combined stereo current draw!
                const float draw = (std::fabs(mid[0]) + std::fabs(mid[1])) * (0.5f * pwrG);
                for (int k = 0; k < 2; ++k)
                {
                    sagEnv_ += (draw > sagEnv_ ? sagAtt_ : sagRel_) * (draw - sagEnv_);
                    // Responsive tungsten filament heating (squared current -> real dramatic thermal glow!)
                    const float pwrSq = std::min(6.0f, draw * draw * 2.4f);
                    filTemp_ += (pwrSq > filTemp_ ? filHeat_ : filCool_) * (pwrSq - filTemp_);
                }
                const float railDip = 1.0f / (1.0f + sag_ * 0.55f * sagEnv_);
                const float filHot = std::min(1.0f, filTemp_ * 0.45f);
                const float filGain = (ampTube_ == kAmpEdison)
                    ? (1.0f / (1.0f + (1.8f + 2.4f * sag_) * ad * filHot))
                    : 1.0f;
                // Dynamic amber-glow LPF for Edison bulb: cold filament is open (11 kHz), hot orange filament warms to 2.2 kHz!
                float edK = 0.0f;
                if (ampTube_ == kAmpEdison)                                    // (a tan per sample: the bulb alone needs it)
                {
                    const float edFc = 11000.0f - 8800.0f * filHot * ad;
                    const float edG = std::tan(3.14159265f * std::min(edFc, (float)(0.42 * sr_)) / (float)sr_);
                    edK = edG / (1.0f + edG);
                }

                for (int c = 0; c < 2; ++c)
                {
                    float x = mid[c];
                    // Tight sub-DC coupling into power stage
                    const float hp = x - hp2X_[c] + 0.996f * hp2Y_[c];
                    hp2X_[c] = x; hp2Y_[c] = hp;
                    // Output transformer low-end iron warmth (softly saturates sub-180 Hz weight; huge on KT88)
                    xfmrLp_[c] += xfmrK_ * (hp - xfmrLp_[c]);
                    const float iron = hp + xfmrAmt * ad * (mpc::dsp::fastTanh(xfmrLp_[c] * 2.6f) - xfmrLp_[c]);
                    float y;
                    if (ampTube_ == kAmpEdison)
                    {
                        // Real tungsten bulb thermal compression + dynamic amber glow + warm asymmetric filament saturation
                        const float drv = iron * pwrG * filGain * railDip;
                        y = adaaTanh(drv + pwrAsym * ad, adaaPwrX_[c], adaaPwrF_[c]) - tPwrA;
                        y *= pwrComp * (1.0f + 0.45f * ad);
                        edisonLp_[c] += edK * (y - edisonLp_[c]);
                        y = eqCharHi_[c].process(eqCharLo_[c].process(edisonLp_[c]));
                    }
                    else
                    {
                        // Push-pull power tubes (6L6 / EL34 / KT88) with shared-rail B+ sag & 2-band transformer/cabinet voicing
                        const float drv = iron * pwrG * railDip;
                        y = adaaTanh(drv + pwrAsym * ad, adaaPwrX_[c], adaaPwrF_[c]) - tPwrA;
                        y = eqCharHi_[c].process(eqCharLo_[c].process(y * pwrComp * (0.85f + 0.15f * railDip)));
                    }
                    y = x + ampWet * (y - x);
                    if (pres_ > 0.005f) y = eqPres_[c].process(y);
                    chs[c][i] = dc_[c].process(mpc::dsp::sanitize(y));
                    const float satPush = std::min(1.12f, std::fabs(x) * (0.65f + 0.42f * pwrG));
                    const float heatMeter = (ampTube_ == kAmpEdison)
                        ? std::max(std::fabs(y) * (0.75f + 1.15f * ad), std::min(1.08f, filHot * 0.78f + ad * 0.25f))
                        : std::max(std::fabs(y) * (0.65f + 1.25f * ad), satPush * ad);
                    ampPk = std::max(ampPk, heatMeter);
                }
            }
            else
            {
                for (int c = 0; c < 2; ++c)
                {
                    float y = pres_ > 0.005f ? eqPres_[c].process(mid[c]) : mid[c];
                    chs[c][i] = mpc::dsp::sanitize(y);
                    ampPk = std::max(ampPk, std::fabs(y) * 0.55f);
                }
            }
        }
        preMeter_ = std::max(std::min(1.15f, prePk), preMeter_ * mDec);
        ampMeter_ = std::max(std::min(1.15f, ampPk), ampMeter_ * mDec);
    }

private:
    // Overflow-safe, double-precision 1st-order ADAA of tanh(x): F1(x) = ln(cosh(x)) = |x| + ln(0.5 * (1 + exp(-2*|x|))).
    // Double precision prevents catastrophic cancellation in (f - prevF) / dx at high drive (eliminates HF digital crackle).
    static double f1Tanh(double x)
    {
        const double ax = std::fabs(x);
        return ax + std::log(0.5 * (1.0 + std::exp(-2.0 * ax)));
    }
    static float adaaTanh(float xf, double& prevX, double& prevF)
    {
        const double x = (double)xf;
        const double f = x == prevX ? prevF : f1Tanh(x);
        const double dx = x - prevX;
        const double y = std::fabs(dx) > 1e-5 ? (f - prevF) / dx : std::tanh(0.5 * (x + prevX));
        prevX = x; prevF = f;
        return (float)y;
    }

    float pwrGWas_ = -1.0f, pwrGPow_ = 1.0f;
    struct Stage { double x = 0, f = 0; bool deferred = false; };
    Stage stage2_[2], stage3_[2];

    // With zero mix, gain is one and bias is zero. Only the last input
    // matters for the first ADAA difference when this stage becomes audible.
    static float cascade(float x, float mix, float gain, float bias, float offset, float inv, Stage& state)
    {
        if (mix == 0.0f)
        {
            state.x = x;
            state.deferred = true;
            return x;
        }
        if (state.deferred)
        {
            state.f = f1Tanh(state.x);
            state.deferred = false;
        }
        const float wet = (adaaTanh(x * gain + bias, state.x, state.f) - offset) * inv;
        return x + mix * (wet - x);
    }

    double sr_ = 48000.0, osSr_ = 96000.0;
    int preTube_ = kPre12AX7, ampTube_ = kAmp6L6;
    float preDrive_ = 0.0f, ampDrive_ = 0.0f, sag_ = 0.35f, pres_ = 0.0f;
    float preSm_ = 0.0f, ampSm_ = 0.0f, drvSmK_ = 0.002f;
    float preCharAmt_ = 0.0f, ampCharAmt_ = 0.0f;
    float bassDb_ = 0.0f, midDb_ = 0.0f, trebDb_ = 0.0f;
    bool active_ = false, eqActive_ = false, eqDirty_ = true, smInit_ = false, seed_ = true;
    int quiet_ = 0;                // samples of silent input (the idle check)

    float gridAtt_ = 0.01f, gridRel_ = 0.0005f, sagAtt_ = 0.002f, sagRel_ = 0.0002f;
    float filHeat_ = 0.00025f, filCool_ = 0.00007f, xfmrK_ = 0.01f, osLpG_ = 0.5f;

    float upPrev_[2] = {}, osLpIn_[2] = {}, osLpOut_[2] = {};
    float hp1X_[2] = {}, hp1Y_[2] = {}, hp2X_[2] = {}, hp2Y_[2] = {};
    float miller_[2] = {}, miller2_[2] = {}, gridEnv_[2] = {};
    double adaa1X_[2] = {}, adaa1F_[2] = {};
    double adaaPwrX_[2] = {}, adaaPwrF_[2] = {};
    float xfmrLp_[2] = {}, edisonLp_[2] = {};
    float sagEnv_ = 0.0f, filTemp_ = 0.0f;
    float preMeter_ = 0.0f, ampMeter_ = 0.0f;

    mpc::dsp::Biquad eqPreInLo_[2], eqPreInHi_[2], eqPre_[2];
    mpc::dsp::Biquad eqBass_[2], eqMid_[2], eqTreb_[2], eqPres_[2], eqCharLo_[2], eqCharHi_[2];
    mpc::dsp::DCBlocker dc_[2];
};

} // namespace excite
