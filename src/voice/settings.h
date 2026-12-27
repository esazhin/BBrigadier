// settings.h - the panel as the voice cards read it (LaneSet and its parts), shared constants, modulation sources / plans
// (split out of voice.h, 2026-12-13: verbatim)
// SPDX-License-Identifier: MIT
#pragma once
#include "mpc_plugin.h"
#include "dsp/math.h"
#include "dsp/noise.h"
#include "dsp/onepole.h"
#include "dsp/svf.h"
#include "dsp/biquad.h"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <algorithm>

namespace excite {

constexpr float kPi = 3.14159265358979f;
constexpr double kRefHz = 130.81;                 // C3: FB TRACK gives every note this note's decay time


// FEEDBACK knob (0..105 %) -> loop gain per pass. Up to 100 % the knob is spread evenly over decay time (the loss per
// pass, 1 - g, falls as (1 - x)^2): 50 % ~ 0.25 s, 75 % ~ 1 s, 90 % ~ 6 s, 100 % holds; above: the gain itself
// (self-oscillation, held by the saturator).
inline float feedbackGain(float pct)
{
    if (pct >= 100.0f) return pct * 0.01f;
    const float r = 1.0f - mpc::clamp(pct, 0.0f, 100.0f) * 0.01f;
    return 1.0f - 0.9f * r * r;
}

// ---- the panel, as the voices read it (plain values, computed once per block per lane) -------------------------------
// per exciter FILTER parameters (lane-local index kFlt0 + kFltParams * exciter + one of these)
enum FltParam { kFCut, kFRes, kFEnv, kFKey, kFVel, kFMode, kFDrive, kFAcc, kFDly, kFAtt, kFDec, kFSus, kFRel, kFltParams };

struct ExcSet
{
    bool on = true;
    float shape = 2, tune = 0, noise = 0, nrate = 48000, level = 0.7f, vel = 0.7f;
    float dly = 0, att = 0.5f, dec = 40, sus = 0, rel = 60;
    float warp = 0, sync = 0, fold = 0;                    // (v0.7) the oscillator's WARP / SYNC / FOLD, 0..1
};
// a voice FILTER (Sixteen04's eight + its envelope): cutoff Hz, resonance / env +-5 oct / key / vel / mode LP-BP-HP /
// drive / accent 0..1, and the MODEL (0 CLEAN, 1.. the desktop's Surge models). Three per card: exciter 1, exciter 2,
// output (after the resonator)
struct FltSet
{
    float cut = 20000, res = 0, env = 0, key = 0, vel = 0, mode = 0, drive = 0, acc = 0;
    float dly = 0, att = 1, dec = 300, sus = 0, rel = 300;
    int model = 0;
};

// EXCITER 1 / 2 FM (v1.2) and ENVELOPE 1 / 2 > FM: mix / amt 0..1, punch = gain of the hit heard directly, times in ms
struct FmSet { float mix = 0, punch = 1, dly = 0, att = 0.03f, dec = 300, sus = 1, rel = 8000, amt = 1, depth = 0.6f; int ratio = 1; bool hold() const { return rel >= 7999.0f; } };

// the OUTPUT AMP envelope (v0.7): a VCA on the finished voice, after the resonator (the exciter envelopes only set how
// long the loop is fed). Off: the voice as before (the loop rings by FEEDBACK / REL DAMP)
struct AmpSet { float amt = 0;   // 0 = off (transparent) .. 1 = the full VCA
                 float dly = 0, att = 0.5f, dec = 600, sus = 1, rel = 300, vel = 0; };

// EXCITER GRAIN (v0.9 test; exciter 2 too since 2026-12-10, Eugene 2026-12-09): a Grainology-style granular stage on exciter 1's sound, before the
// resonator. mix 0 = off (bit-identical). Times in ms, density per second, pitch = random +- semitones
struct GrainSet { float mix = 0, pos = 0, scan = 0, size = 60, dens = 30, spread = 0.2f, pitch = 0; bool freeze = true; };

// XY morph equal-power law: centre (0.5) = exact 1.0 on both sides (bit-identical on existing presets).
inline float xyWeight(float v, int side)
{
    if (side == 0) return v <= 0.5f ? 1.0f : (v >= 1.0f ? 0.0f : std::cos(kPi * (v - 0.5f)));
    return v >= 0.5f ? 1.0f : (v <= 0.0f ? 0.0f : std::sin(kPi * v));
}

// HAMMER (2026-12-13, Eugene; exciter 2 too since 2026-12-26): an exciter as a struck hammer - a mass with a nonlinear tip (felt .. steel) that hits the
// resonator's loop and is pushed back by it (Hunt-Crossley-free power-law contact, the Chaigne / Bank piano hammer).
// mix 0 = off (bit-identical); hard 0 felt .. 1 steel; mass 0 light .. 1 heavy (press); pos = strike position as a
// fraction of the loop (1/8: the 8th harmonic missing); thud = a low body knock driven by the hammer force, thudHz its pitch
struct HamSet { float mix = 0, hard = 0.3f, mass = 0.4f, pos = 0.125f, thud = 0, thudHz = 80; };

// SAMPLE exciter (voice/sample_player.h): mix 0 = off (bit-identical); data = the bank's file (null: none); start 0..1 of
// the file; len seconds of the file's own time (< 0: to the end); key 0 = fixed pitch .. 1 = tracks the keyboard (C4 =
// the file's own pitch); tune semitones
struct SampleData;
struct SmpSet { float mix = 0, start = 0, len = 0.08f, key = 1, tune = 0; const SampleData* data = nullptr; };

struct LaneSet
{
    ExcSet ex[2];
    GrainSet gr[2];
    SmpSet smp[2];                                           // EXCITER 1 / 2 SAMPLE
    HamSet ham[2];                                           // EXCITER 1 / 2 HAMMER
    AmpSet amp;
    FltSet flt[3];                                           // exciter 1, exciter 2, output
    bool hq = true;                                          // QUALITY: the filter models (desktop) or CLEAN everywhere
    float xyY = 0.5f;                                        // XY Y morph (global, copied in like hq): 0 = exc 1, 0.5 = both full, 1 = exc 2
    // SPLIT OVERLAP (globals, copied in like hq): keys xfLo .. xfLo + xfN - 1 are shared by both lanes, this lane
    // fading out upward (xfSide 1, lane A) or in (2, lane B), equal power. xfN 0 / xfSide 0: no fade
    int xfLo = 60, xfN = 0, xfSide = 0;
    float keyGain(int note) const
    {
        if (xfN <= 0 || xfSide == 0 || note < xfLo || note >= xfLo + xfN) return 1.0f;
        const float x = ((float)(note - xfLo) + 0.5f) / (float)xfN;      // never fully silent on a shared key
        return xfSide == 1 ? std::cos(0.5f * kPi * x) : std::sin(0.5f * kPi * x);
    }
    float blend = 0, ext = 0;
    float inCut = 6000, resTune = 0, fb = 0.95f, fbTrack = 1, fbCut = 7000, drive = 0.2f, hiss = 0.1f, relDamp = 0.3f, mix = 0.9f;
    int pol = 0, stages = 1024, bbdChip = 0, lfoShape = 0;
    float bbdComp = 0.0f, bbdBleed = 0.0f;
    float stiff = 0.0f, bright = 0.0f;   // BRIGHTNESS 0..1: in-loop treble give-back (a shelf against the BBD filters' loss)
                                         // STIFFNESS 0..1: in-loop allpass dispersion (piano-like stretched partials)
    float harm = 0.0f; int harmRatio = 1;  // HARMONICS 0..1 and its operator's ratio (index into kHarmRatios)
    FmSet fm[2];                                             // EXCITER 1 / 2 FM (fm[0]'s envelope also moves HARMONICS)
    float spill = 0.0f, spillLvl = 1.0f;   // SPILL 0..1 (which body), SPILL LEVEL 0..1.5 (how much of it)
    float lfoRate = 4.5f, lfoPitch = 0, lfoFbCut = 0, envPitch = 0;
    int lfo2Shape = 1, lfoMode[2] = { 0, 0 };                // mode: 0 free (per card), 1 retrig (on each note), 2 sync
    float lfo2Rate = 0.3f;
    float glideMs = 0, analog = 0.5f, spread = 0.5f, heat = 0.0f, color = 1000.0f, detune = 0.0f, atRamp = 300.0f;
    bool spreadByVoice = false;
    float pan = 0, level = 0.5f;
};

// ---- modulation: routings (source -> lane parameter, depth in that parameter's normalised range) ---------------------
constexpr int kModSlots = 16, kMaxLaneParams = 320;   // (224 until the SAMPLE exciter, 256 until EXCITER 2 got HAMMER and FM; states store plain values)
inline const char* const kModSrcNames[] = { "Off", "LFO 1", "LFO 2", "Env 1", "Env 2", "Velocity", "Key", "Mod Wheel", "Aftertouch", "Random" };
constexpr int kNumModSrc = 10;
enum ModSrc { kSrcOff, kSrcLfo1, kSrcLfo2, kSrcEnv1, kSrcEnv2, kSrcVel, kSrcKey, kSrcWheel, kSrcAt, kSrcRnd };
inline const char* const kLfoDivNames[] = { "1/32", "1/16T", "1/16", "1/16D", "1/8T", "1/8", "1/8D", "1/4T", "1/4", "1/4D", "1/2", "1/1", "2/1", "4/1", "8/1" };
inline constexpr double kLfoDivQuarters[] = { 0.125, 1.0 / 6.0, 0.25, 0.375, 1.0 / 3.0, 0.5, 0.75, 2.0 / 3.0, 1.0, 1.5, 2.0, 4.0, 8.0, 16.0, 32.0 };
constexpr int kNumLfoDivs = 15;

struct ModPlan { int n = 0; int src[kModSlots] = {}; int k[kModSlots] = {}; float dep[kModSlots] = {}; };
// what the voices of one lane need to modulate their own copy of the panel (built by the engine per block)
struct ModCtx
{
    const ModPlan* plan = nullptr;
    int nParams = 0;
    const float* plain = nullptr;                  // the lane's panel: plain values ...
    const float* norm = nullptr;                   // ... and normalised (the routing depth lives in this space)
    const mpc::Param* const* params = nullptr;     // lane-local index -> its Param (for toPlain)
    void (*fill)(LaneSet&, const float*) = nullptr;
    float wheel = 0.0f, aftertouch = 0.0f;
    double syncPh[2] = {}, syncInc[2] = {};        // SYNC LFOs: phase at the first sample of this render call, per sample
};

} // namespace excite
