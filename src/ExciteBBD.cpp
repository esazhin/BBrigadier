// ExciteBBD - an exciter / BBD-resonator synthesizer (reference: Morphor ECHON 6's per-voice exciter -> bucket-brigade
// resonator; voice cards after the UB-Xa: one panel per lane, every card its own slightly different components).
//
//   2 LANES (A, B), each a full panel, up to 8 voices each (VOICES 0..8: what is not added costs nothing; voices that
//   have died away sleep). Lanes play as LAYER (every note on both), SPLIT (A below the split key, B from it up) or
//   CHANNEL (A on MIDI channel 1, B on channel 2, others on both).
//   VOICE (voice.h): EXCITER 1 + EXCITER 2 (each VCO morph + S&H noise + DADSR; 2 can be switched off), BLEND ->
//   12 dB input low-pass -> BBD loop (Holters/Parker model, pitch-compensated clock, feedback low-pass, FB TRACK EQ,
//   saturation, polarity) -> dry/wet. Per-card tolerances and drift scaled by ANALOG; stereo SPREAD across the cards.
//
// Same engine for both builds: the MPC (VST2 through the inMusic SDK) and the desktop CLAP (EXCITEBBD_DESKTOP).
// Lane A keeps the v0 parameter ids (presets saved with v0 load into lane A); lane B's ids are "b_" + A's.
// Parameters are matched by id in saved states; once shared, the order is APPEND-ONLY.
// SPDX-License-Identifier: MIT
#include "mpc_plugin.h"
#include "voice.h"
#include "fx.h"
#include "tube.h"
#include "cauldron.h"
#include "master_reverb.h"
#ifndef EXCITEBBD_DESKTOP
#include "cpu_log.h"
#endif
#include "preset_file.h"

#include <atomic>
#include <cassert>
#include <cmath>
#include <cstring>
#include <string>

// FILTER MODELS: CLEAN (the plain SVF, both builds) and, with EXCITEBBD_HQ (desktop), the Surge models
inline const char* const kModelNames[] = { "CLEAN", "OB 12", "OB 24", "LADDER", "DIODE", "K35", "WARM", "SURGE" };
constexpr int kNumModelNames = 8;
#ifdef EXCITEBBD_HQ
constexpr bool kHasModels = true;
static_assert(excitehq::kNumModels == kNumModelNames, "the model list must match desktop/hq_filter.h");
#else
constexpr bool kHasModels = false;
#endif

class ExciteBBD : public mpc::Plugin
{
public:
    // lane-local parameters, signal-flow order. Index = lane * kLaneParams + k; then the globals.
    enum P
    {
        // exciter 1 (+ the EXT input) and its envelope
        kExcShape, kExcTune, kExcFine, kExcNoise, kNoiseRate, kExcExt, kExcLevel,
        kEnvDelay, kEnvAttack, kEnvDecay, kEnvSustain, kEnvRelease, kEnvVel,
        // exciter 2 (ADD: on / off), blend, its envelope
        kEx2On, kBlend, kEx2Shape, kEx2Tune, kEx2Fine, kEx2Noise, kEx2NoiseRate, kEx2Level,
        kEnv2Delay, kEnv2Attack, kEnv2Decay, kEnv2Sustain, kEnv2Release, kEnv2Vel,
        // input filter
        kInCut,
        // resonator
        kResTune, kResFine, kFeedback, kFbTrack, kPolarity, kStages, kHiss, kRelDamp,
        // feedback path
        kFbCut, kDrive,
        // output
        kMix, kPan, kLevel,
        // modulation
        kLfoShape, kLfoRate, kLfoPitch, kLfoFbCut, kEnvPitch,
        // voices
        kVoices, kAnalog, kSpread, kGlide, kLegato, kBendRange,
        kSpreadMode,                                                   // appended (v0.3): Key / Voice
        kAssign, kSteal, kKeepLow,                                     // appended (v0.3): voice allocation
        kSendCh, kSendDl,                                              // appended (v0.3): sends to the shared FX
        // appended (v0.3): LFO 1 mode / sync division, LFO 2, the modulation routings (source -> lane param, depth)
        kLfoMode, kLfoDiv, kLfo2Shape, kLfo2Rate, kLfo2Mode, kLfo2Div,
        kMod0,                                                         // slot s: kMod0 + 3 s + { source, target, depth }
        kModEnd = kMod0 + 3 * excite::kModSlots,
        // appended (v0.4): a filter + filter envelope per exciter, kFlt0 + kFltParams * exciter + FP
        kFlt0 = kModEnd,
        kHeat = kFlt0 + 2 * excite::kFltParams, kColor,                // (v0.4) BLENDER: mid-band saturation
        kDetune,                                                       // (v0.5) exciters vs resonator, cents (split)
        kAtRamp,                                                       // (v0.5) aftertouch smoothing: ms to ~95 %
        kOutFlt0,                                                      // (v0.5) OUTPUT FILTER, kOutFlt0 + FltParam
        kFModel0 = kOutFlt0 + excite::kFltParams, kFModel1, kFModelOut, // (v0.5) filter models: exciter 1, 2, output
        kUnison, kUniDetune, kUniWidth,                                // (v0.5) UNISON: Off / Dynamic / 2 / 4 / 8
        kExWarp, kExSync, kExFold, kEx2Warp, kEx2Sync, kEx2Fold,       // (v0.7) the exciter oscillators: WARP / SYNC / FOLD
        kAmpOn, kAmpDelay, kAmpAttack, kAmpDecay, kAmpSustain, kAmpRelease, kAmpVel,   // (v0.7) OUTPUT AMP envelope (a VCA after the resonator)
        kAmpAmt,                                                        // (v0.9) AMP AMOUNT 0 = transparent .. 100 = the full VCA (replaces kAmpOn on screen)
        kSendCa,                                                        // (v0.9) send to the CAULDRON (shared granular FX)
        kGrMix, kGrPos, kGrScan, kGrSize, kGrDens, kGrSpread, kGrPitch, kGrFreeze,   // (v0.9) EXCITER 1 GRAIN (voice.h GrainSet)
        kGr2Mix, kGr2Pos, kGr2Scan, kGr2Size, kGr2Dens, kGr2Spread, kGr2Pitch, kGr2Freeze,   // (v0.9) EXCITER 2 GRAIN
        kBbdChip, kBbdComp, kBbdBleed,                                 // (v1.0) BBD chip model, NE570 compander, clock bleed
        kEx1On, kLaneMute,                                             // (v1.0) quick-mute: Exciter 1 valve & per-lane output mute
        kPreTube, kPreDrive, kTubeBass, kTubeMid, kTubeTreble,         // (v1.0) per-lane cascaded tube preamp + Baxandall 3-band EQ
        kAmpTube, kAmpDrive, kTubePres, kTubeSag,                      // (v1.0) per-lane power amp / Edison filament + Presence / Sag
        kStiff, kBright,                                               // (v1.1) RESONATOR stiffness (dispersion) / brightness (treble give-back)
        kHamMix, kHamHard, kHamMass, kHamPos, kHamThud, kHamThudHz,    // (v1.1) EXCITER 1 HAMMER (voice.h HamSet)
        kLaneParams
    };
    // filter x (0 exciter 1, 1 exciter 2, 2 output): its parameter i (excite::FltParam), and its MODEL
    static constexpr int fp(int x, int i) { return x < 2 ? kFlt0 + excite::kFltParams * x + i : kOutFlt0 + i; }
    static constexpr int fm(int x) { return kFModel0 + x; }
    static_assert(kLaneParams <= excite::kMaxLaneParams, "a card's panel copy is sized by kMaxLaneParams");
    static int modSrc(int slot) { return kMod0 + 3 * slot; }
    static int modDst(int slot) { return kMod0 + 3 * slot + 1; }
    static int modDep(int slot) { return kMod0 + 3 * slot + 2; }
    enum G
    {
        kMode = 2 * kLaneParams, kSplit, kMaster,
        // shared FX (v0.3): BBD chorus, BBD delay (sends per lane, returns here)
        kChRate, kChDepth, kChTime, kChFb, kChRet,
        kDlSync, kDlTime, kDlDiv, kDlFb, kDlTone, kDlMod, kDlPing, kDlRet, kChToDl,
        kChLow, kChHigh, kDlLow, kDlHigh,                              // (v0.4) filters in front of each effect
        kQuality,                                                      // (v0.5) ECO: CLEAN filters only / HQ: the models
        kChOn, kDlOn,                                                  // (v0.6) effect on / bypassed (the input stops, the tail rings out)
        kSplitFade,                                                    // (v0.6) SPLIT overlap: keys from SPLIT up shared, A fading out, B in
        kDlDuck, kDlDuckRel,                                           // (v0.6) delay DUCK: repeats held down while the input plays
        kDlMode, kDlTaps, kDlSpread,                                   // (v0.6) delay MODE (Echo / Multi-Tap ...), tap pattern, its stereo spread
        kDlRamp,                                                       // (v0.6) PITCH RAMP: semitones per repeat
        kDlSlap,                                                       // (v0.6) SLAP: its time (ms)
        kDlSwell,                                                      // (v0.6) SWELL: each repeat fades in (Off, 15 ms .. 1.5 s)
        kSkin,                                                         // (v0.8) UI skin: Steamworks (animated, default) / Steampunk (static) / Digital (Classic)
        kCaFlame, kCaDepth, kCaPitch, kCaSpread, kCaRet, kCaLid, kCaOn,   // (v0.9) CAULDRON (cauldron.h)
        kChToCa, kDlToCa,                                              // (v0.9) chorus / delay returns into the cauldron
        kRvOn, kRvEngine, kRvSize, kRvDecay, kRvTone, kRvPre, kRvAmt,  // (v0.9) MASTER REVERB (master_reverb.h)
        kCaSize, kCaRate, kCaSoft,                                     // (v0.9) CAULDRON bubble size / intensity at FLAME 50 %, softness
        kCaHMode, kCaV1, kCaV2, kCaV3, kCaHarm, kCaMotion, kCaColour,  // (v0.9) CAULDRON BBD harmony voices + BBD colour
        kCaToCh, kCaToDl,                                              // (v0.9) the cauldron's own sends to the chorus / delay
        kXyX, kXyY,                                                    // (v0.9) XY MORPH: X = lane A <-> B, Y = exciter 1 <-> 2
        kChChip, kChStages, kChComp, kChBleed,                         // (v1.0) BBD Chorus chip bench
        kDlChip, kDlStages, kDlComp, kDlBleed,                         // (v1.0) BBD Delay chip bench
        kNumParams
    };
    static constexpr int kLanes = 2, kVoicesPerLane = 16;
    static int laneIndex(int lane, int k) { return lane * kLaneParams + k; }

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "BBrigadier";
        i.vendor = "esazhin";
        i.uniqueId = MPC_FOURCC('E', 'B', 'B', 'D');
        i.version = 2;
        i.isInstrument = true;
        i.numInputs = 2;           // the exciter's EXT input
        i.numOutputs = 2;
        return i;
    }

    ExciteBBD() : mpc::Plugin(makeInfo())
    {
        for (int l = 0; l < kLanes; ++l) addLaneParams(l);
        addParam(mpc::choiceParam("mode", "Lane Mode", { "Layer", "Split", "Channel" }, 0));
        addParam(mpc::intParam("split", "Split Key", 0, 127, 60));
        addParam(mpc::floatParam("master", "Master", -36.0f, 6.0f, 0.0f, "dB", 1));
        // shared FX
        addParam(mpc::logParam  ("chrate",  "Chorus Rate", 0.05f, 10.0f, 0.5f, "Hz", 2));
        addParam(mpc::floatParam("chdepth", "Chorus Depth", 0.0f, 100.0f, 50.0f, "%", 0));
        addParam(mpc::logParam  ("chtime",  "Chorus Time", 1.5f, 20.0f, 4.0f, "ms", 1));
        addParam(mpc::floatParam("chfb",    "Chorus Fb", 0.0f, 90.0f, 0.0f, "%", 0));
        addParam(mpc::floatParam("chret",   "Chorus Return", 0.0f, 100.0f, 100.0f, "%", 0));
        addParam(mpc::choiceParam("dlsync", "Delay Sync", { "Free", "Sync" }, 1));
        addParam(mpc::logParam  ("dltime",  "Delay Time", 20.0f, 2000.0f, 375.0f, "ms", 0));
        addParam(mpc::choiceParam("dldiv",  "Delay Div", std::vector<std::string>(excite::kDivNames, excite::kDivNames + excite::kNumDivs), 6));
        addParam(mpc::floatParam("dlfb",    "Delay Fb", 0.0f, 110.0f, 40.0f, "%", 0));
        addParam(mpc::logParam  ("dltone",  "Delay Tone", 500.0f, 10000.0f, 3000.0f, "Hz", 0));
        addParam(mpc::floatParam("dlmod",   "Delay Wow", 0.0f, 100.0f, 20.0f, "%", 0));
        addParam(mpc::boolParam ("dlping",  "Ping-Pong", true));
        addParam(mpc::floatParam("dlret",   "Delay Return", 0.0f, 100.0f, 80.0f, "%", 0));
        addParam(mpc::floatParam("chtodl",  "Chorus>Delay", 0.0f, 100.0f, 0.0f, "%", 0));
        // what goes into each effect (Eugene: a BBD chorus fed lows is mud): low cut / high cut, both 2-pole
        addParam(mpc::logParam  ("chlow",   "Chorus Low Cut", 20.0f, 2000.0f, 250.0f, "Hz", 0));
        addParam(mpc::logParam  ("chhigh",  "Chorus High Cut", 1000.0f, 20000.0f, 20000.0f, "Hz", 0));
        addParam(mpc::logParam  ("dllow",   "Delay Low Cut", 20.0f, 2000.0f, 80.0f, "Hz", 0));
        addParam(mpc::logParam  ("dlhigh",  "Delay High Cut", 1000.0f, 20000.0f, 20000.0f, "Hz", 0));
        // QUALITY: HQ runs the filter models (desktop only: the MPC build has CLEAN only, so it defaults to ECO)
        addParam(mpc::choiceParam("quality", "Quality", { "ECO", "HQ" }, kHasModels ? 1 : 0));
        addParam(mpc::choiceParam("chon", "Chorus On", { "Off", "On" }, 1));
        addParam(mpc::choiceParam("dlon", "Delay On", { "Off", "On" }, 1));
        addParam(mpc::intParam("splitfade", "Overlap", 0, 48, 0));
        addParam(mpc::floatParam("dlduck",  "Delay Duck", 0.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::logParam  ("dlduckrel", "Duck Release", 50.0f, 3000.0f, 400.0f, "ms", 0));
        addParam(mpc::choiceParam("dlmode", "Delay Mode", { "Echo", "Multi-Tap", "Pitch Ramp", "Slap" }, 0));
        addParam(mpc::choiceParam("dltaps", "Tap Pattern", std::vector<std::string>(excite::kTapPatternNames, excite::kTapPatternNames + excite::kNumTapPatterns), 0));
        addParam(mpc::floatParam("dlspread", "Tap Spread", 0.0f, 100.0f, 80.0f, "%", 0));
        addParam(mpc::floatParam("dlramp",  "Pitch Ramp", excite::BbdShifter::kMaxDown, excite::BbdShifter::kMaxUp, 5.0f, "st", 1));
        addParam(mpc::logParam  ("dlslap",  "Slap Time", (float)excite::BbdDelay::kSlapMinMs, (float)excite::BbdDelay::kSlapMaxMs, 90.0f, "ms", 0));
        addParam(mpc::floatParam("dlswell", "Delay Swell", 0.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::choiceParam("skin", "Skin", { "Steamworks", "Steampunk", "Digital" }, 0));
        // (v0.9) CAULDRON: bubbles (grains) from bucket brigades
        addParam(mpc::floatParam("caflame",  "Flame", 0.0f, 100.0f, 40.0f, "%", 0));
        addParam(mpc::floatParam("cadepth",  "Pot Depth", 50.0f, 1500.0f, 400.0f, "ms", 0, 0.5f));
        addParam(mpc::floatParam("capitch",  "Bubble Pitch", 0.0f, 100.0f, 50.0f, "%", 0));
        addParam(mpc::floatParam("caspread", "Bubble Spread", 0.0f, 100.0f, 70.0f, "%", 0));
        addParam(mpc::floatParam("caret",    "Cauldron Return", 0.0f, 100.0f, 100.0f, "%", 0));   // (100 % = level with its input: the level match)
        addParam(mpc::choiceParam("calid",   "Lid", { "Off", "On" }, 0));
        addParam(mpc::choiceParam("caon",    "Cauldron On", { "Off", "On" }, 1));
        addParam(mpc::floatParam("chtoca",   "Chorus>Cauldron", 0.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::floatParam("dltoca",   "Delay>Cauldron", 0.0f, 100.0f, 0.0f, "%", 0));
        // (v0.9) MASTER REVERB: on the whole mix (after the lane FX, before MASTER)
        addParam(mpc::choiceParam("rvon",    "Reverb On", { "Off", "On" }, 0));
        addParam(mpc::choiceParam("rveng",   "Reverb Engine", { "Cloud", "Plate", "Hall" }, 0));
        addParam(mpc::choiceParam("rvsize",  "Reverb Size", { "Spoon", "Cup", "Bowl", "Bucket", "Tank", "Cistern", "Silo" }, 3));
        addParam(mpc::floatParam("rvdecay",  "Reverb Decay", 0.0f, 100.0f, 50.0f, "%", 0));
        addParam(mpc::floatParam("rvtone",   "Reverb Tone", 0.0f, 100.0f, 50.0f, "%", 0));
        addParam(mpc::floatParam("rvpre",    "Reverb Pre-Delay", 0.0f, 250.0f, 0.0f, "ms", 0));
        addParam(mpc::floatParam("rvamt",    "Reverb Amount", 0.0f, 100.0f, 25.0f, "%", 0));
        // (v0.9) CAULDRON: the bubbles FLAME starts from (its 50 %), and how soft they rise and burst
        addParam(mpc::logParam  ("casize",   "Bubble Size", 2.0f, 400.0f, 24.495f, "ms", 1));
        addParam(mpc::logParam  ("carate",   "Intensity", 0.05f, 100.0f, 7.0711f, "/s", 2));
        addParam(mpc::floatParam("casoft",   "Softness", 0.0f, 100.0f, 0.0f, "%", 0));
        // (v0.9) CAULDRON BBD stages: three harmony voices (BBD pitch shifters) and the BBD colour chain
        addParam(mpc::choiceParam("cahmode", "Harmony Mode", { "Still", "Drip", "Stream", "Bucket", "Steam", "Waterfall", "Tide", "Geyser" }, 0));
        addParam(mpc::intParam   ("cav1",    "Voice 1", -12, 7, 7, "st"));
        addParam(mpc::intParam   ("cav2",    "Voice 2", -12, 7, -5, "st"));
        addParam(mpc::intParam   ("cav3",    "Voice 3", -12, 7, -12, "st"));
        addParam(mpc::floatParam("caharm",   "Harmony", 0.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::logParam  ("camotion", "Motion", 0.02f, 10.0f, 0.5f, "Hz", 2));
        addParam(mpc::floatParam("cacolour", "BBD Colour", 0.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::floatParam("catoch",   "Cauldron>Chorus", 0.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::floatParam("catodl",   "Cauldron>Delay", 0.0f, 100.0f, 0.0f, "%", 0));
        // (v0.9) XY MORPH: X = lane A <-> B (before sends), Y = exciter 1 <-> 2 (both lanes); 50/50 = exact unity
        addParam(mpc::floatParam("xyx",      "XY X", 0.0f, 100.0f, 50.0f, "%", 0));
        addParam(mpc::floatParam("xyy",      "XY Y", 0.0f, 100.0f, 50.0f, "%", 0));
        // (v1.0) BBD CHORUS & DELAY chip bench (same 4 controls as resonator CHIP tab; defaults bit-identical to v0.9)
        const std::vector<std::string> chips(bbd::kChipNames, bbd::kChipNames + bbd::kNumChips);
        addParam(mpc::choiceParam("chchip",   "Chorus Chip",      chips, 0));
        addParam(mpc::choiceParam("chstages", "Chorus Stages",    { "64", "128", "256", "512", "1024" }, 2));
        addParam(mpc::floatParam ("chcomp",   "Chorus Compander", 0.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::floatParam ("chbleed",  "Chorus Bleed",     0.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::choiceParam("dlchip",   "Delay Chip",       chips, 0));
        addParam(mpc::choiceParam("dlstages", "Delay Stages",     { "512", "1024", "2048", "4096", "8192" }, 3));
        addParam(mpc::floatParam ("dlcomp",   "Delay Compander",  0.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::floatParam ("dlbleed",  "Delay Bleed",      0.0f, 100.0f, 0.0f, "%", 0));
        addPrograms();
    }

    // ---- lifecycle ------------------------------------------------------------------------------------------------
    void prepare(double sr, int) override
    {
        sr_ = sr;
        for (int l = 0; l < kLanes; ++l)
        {
            for (int v = 0; v < kVoicesPerLane; ++v)
                lanes_[l].v[v].prepare(sr, v < 8 ? (l * 8 + v) : (16 + l * 8 + (v - 8)), v);
            tube_[l].prepare(sr);
        }
        chorus_.prepare(sr); delay_.prepare(sr); cauldron_.prepare(sr); reverb_.prepare(sr);
        for (auto& a : fxLo_) for (auto& f : a) f.setSampleRate(sr);
        for (auto& a : fxHi_) for (auto& f : a) f.setSampleRate(sr);
        for (int k = 0; k < kLaneParams; ++k) ptab_[k] = &param(k);      // lane A's: same ranges in lane B
        for (auto& ln : lanes_) ln.valid = false;                        // (the cards were prepared afresh: tell them the panel)
        kXySm_ = 1.0f - (float)std::exp(-1.0 / (0.008 * sr));
        xyInit_ = false; xySm_[0] = xySm_[1] = 1.0f;
#ifndef EXCITEBBD_DESKTOP
        cpu_.start([this] { return std::string(programName(currentProgram())); });   // excitebbd-cpu.txt (cpu_log.h)
#endif
    }
    void reset() override
    {
        for (auto& ln : lanes_) { for (auto& v : ln.v) v.reset(); ln.nHeld = 0; ln.sustain = false; for (bool& s : ln.sustained) s = false; }
        for (int l = 0; l < kLanes; ++l) tube_[l].reset();
        bend_ = 0.0f; age_ = 0;
        chorus_.reset(); delay_.reset(); cauldron_.reset(); caTail_ = 0; reverb_.reset(); rvTail_ = 0;
        xyInit_ = false; xySm_[0] = xySm_[1] = 1.0f;
        for (auto& a : fxLo_) for (auto& f : a) f.reset();
        for (auto& a : fxHi_) for (auto& f : a) f.reset();
    }

    bool formatValue(int index, float v, std::string& out) override
    {
        char b[32];
        if (index == kSplit) { out = noteName((int)std::lround(v)); return true; }
        if (index < 2 * kLaneParams && (index % kLaneParams == kHamHard || index % kLaneParams == kHamMass))
        {   // HAMMER dials show what the hammer is (Eugene): tip material / weight, then the value
            static const char* const tip[] = { "Felt", "Felt/Wood", "Wood", "Plastic", "Steel" };
            static const char* const wt[] = { "Light", "Mallet", "Hammer", "Sledge", "Forge", "Press" };
            const bool hard = index % kLaneParams == kHamHard;
            const int z = hard ? std::min(4, (int)(v / 20.0f)) : std::min(5, (int)(v / 16.67f));
            std::snprintf(b, sizeof b, "%s %d", hard ? tip[z] : wt[z], (int)std::lround(v)); out = b;
            return true;
        }
        if (index == kCaV1 || index == kCaV2 || index == kCaV3)
        {   // (the host's value comes back as -0.0 just below the middle: show "0 st", never "-0 st")
            const int st = (int)std::lround(v);
            if (st == 0) out = "0 st"; else { std::snprintf(b, sizeof b, "%+d st", st); out = b; }
            return true;
        }
        if (index == kSplitFade)
        {
            const int n = (int)std::lround(v);
            if (n <= 0) out = "Off"; else { std::snprintf(b, sizeof b, "%d st", n); out = b; }
            return true;
        }
        if (index == kDlSwell)
        {
            const float ms = swellMs(v);
            if (ms <= 0.0f) out = "Off"; else if (ms >= 1000.0f) { std::snprintf(b, sizeof b, "%.2f s", ms / 1000.0f); out = b; } else { std::snprintf(b, sizeof b, "%.0f ms", ms); out = b; }
            return true;
        }
        if (index == kDlRamp)
        {   // semitones per repeat
            if (std::fabs(v) < 0.05f) out = "0 st"; else { std::snprintf(b, sizeof b, "%+.1f st", v); out = b; }
            return true;
        }
        if (index == kDlDuckRel)
        {
            if (v >= 1000.0f) std::snprintf(b, sizeof b, "%.2f s", v / 1000.0f); else std::snprintf(b, sizeof b, "%.0f ms", v);
            out = b; return true;
        }
        if (index == kChLow || index == kChHigh || index == kDlLow || index == kDlHigh)
        {
            if (v >= 1000.0f) std::snprintf(b, sizeof b, "%.1f kHz", v / 1000.0f); else std::snprintf(b, sizeof b, "%.0f Hz", v);
            if ((index == kChLow || index == kDlLow) && v <= 20.5f) std::snprintf(b, sizeof b, "Off");
            if ((index == kChHigh || index == kDlHigh) && v >= 19900.0f) std::snprintf(b, sizeof b, "Off");
            out = b; return true;
        }
        if (index >= 2 * kLaneParams) return false;
        const int lk = index % kLaneParams;
        if (lk == kTubeBass || lk == kTubeMid || lk == kTubeTreble)
        {
            if (std::fabs(v) < 0.05f) out = "0.0 dB"; else { std::snprintf(b, sizeof b, "%+.1f dB", v); out = b; }
            return true;
        }
        if (lk == kPreDrive || lk == kAmpDrive)
        {
            if (v < 0.5f) out = "Off"; else { std::snprintf(b, sizeof b, "%.0f %%", v); out = b; }
            return true;
        }
        if (lk == kExcExt)
        {   // 0..50 %: the input added; 50..100 %: the oscillator fading out (100 % = the input only)
            if (v <= 0.0f) out = "Off";
            else if (v <= 50.0f) { std::snprintf(b, sizeof b, "%.0f %%", v); out = b; }
            else if (v >= 99.5f) out = "Input only";
            else { std::snprintf(b, sizeof b, "Osc %.0f %%", 200.0f - 2.0f * v); out = b; }
            return true;
        }
        if (index < 2 * kLaneParams && (index % kLaneParams == kSendCh || index % kLaneParams == kSendDl))
        {
            if (v <= 0.0f) out = "Off"; else { std::snprintf(b, sizeof b, "%.1f dB", 20.0f * std::log10(sendGain(v))); out = b; }
            return true;
        }
        if (index % kLaneParams == fp(0, excite::kFMode) || index % kLaneParams == fp(1, excite::kFMode) || index % kLaneParams == fp(2, excite::kFMode))
        {
            static const char* n[] = { "LP", "BP", "HP" };
            const int s = std::min((int)(v / 50.0f), 1); const float f = (v - 50.0f * s) / 50.0f;
            if (f < 0.02f) out = n[s]; else if (f > 0.98f) out = n[s + 1];
            else { std::snprintf(b, sizeof b, "%s>%s %d%%", n[s], n[s + 1], (int)std::lround(f * 100)); out = b; }
            return true;
        }
        if (index % kLaneParams >= kMod0 && index % kLaneParams < kModEnd && (index % kLaneParams - kMod0) % 3 == 1)      // a routing's target: its name
        {
            const int t = (int)std::lround(v);
            out = t < 0 || t >= kLaneParams ? "-" : param(t).name.substr(2);                                   // lane A's name without "A "
            return true;
        }
        switch (index % kLaneParams)
        {
            case kExWarp: case kExFold: case kEx2Warp: case kEx2Fold:
                if (v <= 0.0f) out = "Off"; else { std::snprintf(b, sizeof b, v < 1.0f ? "%.1f %%" : "%.0f %%", v); out = b; }
                return true;
            case kExSync: case kEx2Sync:
            {   // with the ratio the oscillator runs at (x1 .. x8 the note, exponential)
                if (v <= 0.0f) { out = "Off"; return true; }
                std::snprintf(b, sizeof b, "%.0f%% x%.2g", v, std::exp2(0.03f * v));
                if (v >= 99.95f) std::snprintf(b, sizeof b, "100%% x8");
                out = b; return true;
            }
            case kExcShape: case kEx2Shape:
            {
                static const char* n[] = { "Sine", "Tri", "Saw", "Square" };
                const int s = (int)v; const float f = v - s;
                if (f < 0.02f || s >= 3) std::snprintf(b, sizeof b, "%s", n[std::min(s, 3)]);
                else std::snprintf(b, sizeof b, "%s>%s %d%%", n[s], n[s + 1], (int)std::lround(f * 100));
                out = b; return true;
            }
            case kNoiseRate: case kEx2NoiseRate: case kInCut: case kFbCut: case fp(0, excite::kFCut): case fp(1, excite::kFCut): case fp(2, excite::kFCut):
                if (v >= 1000.0f) std::snprintf(b, sizeof b, "%.1f kHz", v / 1000.0f); else std::snprintf(b, sizeof b, "%.0f Hz", v);
                if ((index % kLaneParams == kNoiseRate || index % kLaneParams == kEx2NoiseRate) && v >= 47000.0f) std::snprintf(b, sizeof b, "White");
                out = b; return true;
            case kEnvAttack: case kEnvDecay: case kEnvRelease: case kEnvDelay: case kGlide:
            case kEnv2Attack: case kEnv2Decay: case kEnv2Release: case kEnv2Delay:
            case fp(0, excite::kFDly): case fp(0, excite::kFAtt): case fp(0, excite::kFDec): case fp(0, excite::kFRel):
            case fp(1, excite::kFDly): case fp(1, excite::kFAtt): case fp(1, excite::kFDec): case fp(1, excite::kFRel): case kAtRamp:
            case fp(2, excite::kFDly): case fp(2, excite::kFAtt): case fp(2, excite::kFDec): case fp(2, excite::kFRel):
            case kAmpDelay: case kAmpAttack: case kAmpDecay: case kAmpRelease:
                if (v >= 1000.0f) std::snprintf(b, sizeof b, "%.2f s", v / 1000.0f);
                else std::snprintf(b, sizeof b, v < 1.0f ? "%.2f ms" : (v < 10.0f ? "%.1f ms" : "%.0f ms"), v);
                out = b; return true;
            case kRelDamp:
            {   // the decay after note off (T60), as the voice computes it
                if (v < 0.05f) { out = "Off"; return true; }
                const float t = 4.0f * std::pow(0.01f, v * 0.01f);
                if (t >= 1.0f) std::snprintf(b, sizeof b, "%.1f s", t); else std::snprintf(b, sizeof b, "%.0f ms", t * 1000.0f);
                out = b; return true;
            }
            case kFeedback:
            {
                // with the decay time at C3 (what every note gets with FB TRACK 100 %)
                const float g = excite::feedbackGain(v);
                if (v >= 100.05f) std::snprintf(b, sizeof b, "%.1f%% osc", v);
                else if (v >= 99.95f) std::snprintf(b, sizeof b, "100%% hold");
                else
                {
                    const float t60 = g > 0.0f ? -3.0f / (std::log10(g) * (float)excite::kRefHz) : 0.0f;
                    if (t60 >= 60.0f) std::snprintf(b, sizeof b, "%.1f%% >1min", v);
                    else if (t60 >= 10.0f) std::snprintf(b, sizeof b, "%.0f%% %.0fs", v, t60);
                    else if (t60 >= 1.0f) std::snprintf(b, sizeof b, "%.0f%% %.1fs", v, t60);
                    else std::snprintf(b, sizeof b, "%.0f%% %.0fms", v, t60 * 1000.0f);
                }
                out = b; return true;
            }
            case kPan:
                if (std::fabs(v) < 0.5f) std::snprintf(b, sizeof b, "C"); else std::snprintf(b, sizeof b, "%s%.0f", v < 0 ? "L" : "R", std::fabs(v));
                out = b; return true;
            case kVoices:
                if (v < 0.5f) out = "Off"; else if (v < 1.5f) out = "Mono"; else { std::snprintf(b, sizeof b, "%d", (int)std::lround(v)); out = b; }
                return true;
            default: return false;
        }
    }
    static std::string noteName(int n)
    {
        static const char* k[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        char b[16]; std::snprintf(b, sizeof b, "%s%d", k[((n % 12) + 12) % 12], n / 12 - 2);   // 60 = C3
        return b;
    }

    // ---- state version ----------------------------------------------------------------------------------------------
    // The extra state carries "EBX" + a version. 1 (v0.8): attack times are the real time to full level. A state
    // without it is older: its envelope ATTACK values were written for the old law (full level at 31.9 % of the time
    // shown) and are converted on load - multiplied by kOldAttack - so an old project / preset sounds exactly as it did.
    // The wrapper calls beginStateLoad() before internalLoadState() and endStateLoad() after it (the SDK's own VST2
    // chunk path does not: the MPC has no states from before v0.8)
    static constexpr float kOldAttack = 0.3187689f;          // ln(1.3 / 0.3) / 4.6
    void saveExtraState(std::vector<uint8_t>& out) override { out = { 'E', 'B', 'X', 1 }; }
    void loadExtraState(const uint8_t* d, size_t n) override { if (n >= 4 && d[0] == 'E' && d[1] == 'B' && d[2] == 'X') stateVer_ = d[3]; }
    void beginStateLoad() { stateVer_ = 0; }
    void endStateLoad()
    {
        if (stateVer_ < 1)
            for (int l = 0; l < kLanes; ++l)
                for (int k : { (int)kEnvAttack, (int)kEnv2Attack, (int)fp(0, excite::kFAtt), (int)fp(1, excite::kFAtt), (int)fp(2, excite::kFAtt), (int)kAmpAttack })
                    set(laneIndex(l, k), get(laneIndex(l, k)) * kOldAttack);
        for (int l = 0; l < kLanes; ++l)   // (v0.9) AMP ENV On (the switch, now off screen) -> AMP AMOUNT 100 %
            if (get(laneIndex(l, kAmpOn)) >= 0.5f) { set(laneIndex(l, kAmpAmt), 100.0f); set(laneIndex(l, kAmpOn), 0.0f); }
        stateVer_ = 1;
    }

    // ---- audio ----------------------------------------------------------------------------------------------------
    void process(mpc::ProcessContext& ctx) override
    {
#ifndef EXCITEBBD_DESKTOP
        const auto cpuT0 = cpu_.begin();
#endif
        for (int l = 0; l < kLanes; ++l) readLane(l);
        mode_ = getInt(kMode); split_ = getInt(kSplit); splitFade_ = mode_ == 1 ? getInt(kSplitFade) : 0;
        const float master = mpc::dsp::dbToGain(get(kMaster));
        // shared FX settings (per block)
        const double bpm = ctx.transport.tempoValid && ctx.transport.bpm > 1.0 ? ctx.transport.bpm : 120.0;
        chorus_.set(get(kChRate), get(kChDepth) * 0.01f, get(kChTime), get(kChFb) * 0.01f);
        chorus_.setChip(getInt(kChChip), 64 << mpc::clamp(getInt(kChStages), 0, 4), get(kChComp) * 0.01f, get(kChBleed) * 0.01f);
        const double dlMs = getInt(kDlSync) == 1 ? excite::kDivQuarters[mpc::clamp(getInt(kDlDiv), 0, excite::kNumDivs - 1)] * 60000.0 / bpm : (double)get(kDlTime);
        delay_.set(dlMs, get(kDlFb) * 0.01f, get(kDlTone), get(kDlMod) * 0.01f, getInt(kDlPing) != 0);
        delay_.setChip(getInt(kDlChip), 512 << mpc::clamp(getInt(kDlStages), 0, 4), get(kDlComp) * 0.01f, get(kDlBleed) * 0.01f);
        delay_.setDuck(get(kDlDuck) * 0.01f, get(kDlDuckRel));
        delay_.setMode(getInt(kDlMode), getInt(kDlTaps), get(kDlSpread) * 0.01f, get(kDlRamp), get(kDlSlap));
        delay_.setSwell(swellMs(get(kDlSwell)));
        const float chRet = get(kChRet) * 0.01f, dlRet = get(kDlRet) * 0.01f, chToDl = get(kChToDl) * 0.01f;
        // SYNC LFOs: locked to the song position while the host plays, else free at the host tempo
        for (int l = 0; l < kLanes; ++l)
            for (int k = 0; k < 2; ++k)
            {
                Lane& ln = lanes_[l];
                const double q = excite::kLfoDivQuarters[mpc::clamp((int)std::lround(ln.plain[k ? kLfo2Div : kLfoDiv]), 0, excite::kNumLfoDivs - 1)];
                ln.syncInc[k] = bpm / 60.0 / q / sr_;
                if (ctx.transport.playing && ctx.transport.ppqValid) ln.syncPh[k] = ctx.transport.ppqPos / q;
                else { ln.syncPh[k] = ln.freePh[k]; ln.freePh[k] += ln.syncInc[k] * ctx.numFrames; ln.freePh[k] -= std::floor(ln.freePh[k]); }
                ln.syncPh[k] -= std::floor(ln.syncPh[k]);
            }
        float sendCh[kLanes], sendDl[kLanes];
        for (int l = 0; l < kLanes; ++l) { sendCh[l] = sendGain(get(laneIndex(l, kSendCh))); sendDl[l] = sendGain(get(laneIndex(l, kSendDl))); }
        // CAULDRON: lane sends + the chorus / delay returns (their own amounts), all zero while it is switched off
        const bool caEnabled = getInt(kCaOn) != 0;
        float caMix[kLanes];   // (v0.9) CAULDRON MIX: an insert, linear: 0 = dry .. 100 % = only the cauldron
        for (int l = 0; l < kLanes; ++l) caMix[l] = caEnabled ? mpc::clamp(get(laneIndex(l, kSendCa)) * 0.01f, 0.0f, 1.0f) : 0.0f;
        // EQUAL POWER (Eugene: 50 % sounded at 85 %): the cauldron is level-matched to its input, so dry cos / wet sin
        float caDry[kLanes], caWet[kLanes];
        for (int l = 0; l < kLanes; ++l)
        {
            caDry[l] = caMix[l] <= 0.0f ? 1.0f : caMix[l] >= 1.0f ? 0.0f : std::cos(1.5707963f * caMix[l]);
            caWet[l] = caMix[l] <= 0.0f ? 0.0f : caMix[l] >= 1.0f ? 1.0f : std::sin(1.5707963f * caMix[l]);
        }
        const float caToCh = caEnabled ? get(kCaToCh) * 0.01f : 0.0f, caToDl = caEnabled ? get(kCaToDl) * 0.01f : 0.0f;
        const float chToCa = caEnabled ? get(kChToCa) * 0.01f : 0.0f, dlToCa = caEnabled ? get(kDlToCa) * 0.01f : 0.0f;
        const float caRet = get(kCaRet) * 0.01f;
        const bool rvOn = getInt(kRvOn) != 0;
        const float rvAmt = get(kRvAmt) * 0.01f;
        for (int l = 0; l < kLanes; ++l)
        {
            tube_[l].set(
                getInt(laneIndex(l, kPreTube)),   get(laneIndex(l, kPreDrive)) * 0.01f,
                get(laneIndex(l, kTubeBass)),     get(laneIndex(l, kTubeMid)), get(laneIndex(l, kTubeTreble)),
                getInt(laneIndex(l, kAmpTube)),   get(laneIndex(l, kAmpDrive)) * 0.01f,
                get(laneIndex(l, kTubePres)) * 0.01f, get(laneIndex(l, kTubeSag)) * 0.01f);
        }
        const float xyX = mpc::clamp(get(kXyX) * 0.01f, 0.0f, 1.0f);
        const float xyG[kLanes] = {
            getInt(laneIndex(0, kLaneMute)) != 0 ? 0.0f : excite::xyWeight(xyX, 0),
            getInt(laneIndex(1, kLaneMute)) != 0 ? 0.0f : excite::xyWeight(xyX, 1)
        };
        if (!xyInit_) { xySm_[0] = xyG[0]; xySm_[1] = xyG[1]; xyInit_ = true; }
        reverb_.set(getInt(kRvEngine), getInt(kRvSize), get(kRvDecay) * 0.01f, get(kRvTone) * 0.01f, get(kRvPre));
        cauldron_.set(get(kCaFlame) * 0.01f, get(kCaDepth), get(kCaPitch) * 0.01f, get(kCaSpread) * 0.01f, getInt(kCaLid) != 0,
                      get(kCaSize), get(kCaRate), get(kCaSoft) * 0.01f);
        cauldron_.setBbd(get(kCaColour) * 0.01f, getInt(kCaHMode), (float)getInt(kCaV1), (float)getInt(kCaV2), (float)getInt(kCaV3),
                         get(kCaHarm) * 0.01f, get(kCaMotion));
        // an effect switched off gets no input (its tail rings out, then it idles); the chorus feeds a switched-off delay nothing
        const bool chEnabled = getInt(kChOn) != 0, dlEnabled = getInt(kDlOn) != 0;
        for (int l = 0; l < kLanes; ++l) { if (!chEnabled) sendCh[l] = 0.0f; if (!dlEnabled) sendDl[l] = 0.0f; }
        const float chToDlNow = dlEnabled ? chToDl : 0.0f;
        for (int c = 0; c < 2; ++c)
        {
            fxLo_[0][c].set(get(kChLow), 0.0f); fxHi_[0][c].set(std::min(get(kChHigh), 0.45f * (float)sr_), 0.0f);
            fxLo_[1][c].set(get(kDlLow), 0.0f); fxHi_[1][c].set(std::min(get(kDlHigh), 0.45f * (float)sr_), 0.0f);
        }
        const bool chLo = get(kChLow) > 20.5f, chHi = get(kChHigh) < 19900.0f, dlLo = get(kDlLow) > 20.5f, dlHi = get(kDlHigh) < 19900.0f;
        // (any of these may be null: a VST2 host can pass channel arrays with null channels to an instrument)
        float* outL = ctx.outputs && ctx.numOutputs > 0 ? ctx.outputs[0] : nullptr;
        float* outR = ctx.outputs && ctx.numOutputs > 1 ? ctx.outputs[1] : nullptr;
        const float* in0 = ctx.inputs && ctx.numInputs > 0 ? ctx.inputs[0] : nullptr;
        const float* in1 = ctx.inputs && ctx.numInputs > 1 ? ctx.inputs[1] : nullptr;
        if (!in0) std::swap(in0, in1);
        int ev = 0;
        for (int start = 0; start < ctx.numFrames; start += kChunk)
        {
            const int n = std::min(kChunk, ctx.numFrames - start);
            chunkPos_ = start;
            float inPk = 0.0f;
            // the input first (in-place buffers), then a clean sum
            for (int i = 0; i < n; ++i)
            {
                float e = 0.0f;
                if (in0) e = in1 ? 0.5f * (in0[start + i] + in1[start + i]) : in0[start + i];
                ext_[i] = e;
                inPk = std::max(inPk, std::fabs(e));
                for (int l = 0; l < kLanes; ++l) laneL_[l][i] = laneR_[l][i] = 0.0f;
            }
            inMeter_ = std::max(inPk, inMeter_ * std::exp(-(float)n / (0.3f * (float)sr_)));   // the editor's AUDIO IN meter
            // render between MIDI events (sample accurate)
            int pos = 0;
            while (pos < n)
            {
                while (ev < ctx.numMidiEvents && ctx.midi[ev].sampleOffset <= start + pos) handleMidi(ctx.midi[ev++]);
                int end = n;
                if (ev < ctx.numMidiEvents) end = mpc::clamp(ctx.midi[ev].sampleOffset - start, pos + 1, n);
                renderVoices(pos, end - pos);
                pos = end;
            }
            // Per-lane cascaded Tube Preamp -> Baxandall 3-Band EQ -> Power Amp / Edison Filament (post-voice-sum, pre-FX sends)
            for (int l = 0; l < kLanes; ++l) tube_[l].process(laneL_[l], laneR_[l], n);
            // lanes -> CAULDRON insert (v0.9: per lane CAULDRON MIX, 0 = dry .. 100 % = only the cauldron) -> dry sum +
            // sends; cauldron (its output also sends to the chorus / delay); chorus (its return feeds the delay by
            // CHORUS>DELAY); delay. CHORUS>CAULDRON / DELAY>CAULDRON come back one chunk late (a loop: the cauldron's
            // input is soft-limited, so it cannot run away)
            const float mDec = std::exp(-(float)n / (0.28f * (float)sr_));
            bool chOn = false, dlOn = false, caOn = false;
            for (int l = 0; l < kLanes; ++l) { chOn |= sendCh[l] > 0.0f; dlOn |= sendDl[l] > 0.0f; caOn |= caMix[l] > 0.0f; }
            const bool caFb = (chToCa > 0.0f && chTail_ > 0) || (dlToCa > 0.0f && dlTail_ > 0);
            caOn |= caFb || (caEnabled && cauldron_.lid());
            float lPk[kLanes] = {};
            for (int i = 0; i < n; ++i)
            {
                sumL_[i] = sumR_[i] = cL_[i] = cR_[i] = dL_[i] = dR_[i] = 0.0f;
                caL_[i] = caFb ? chToCa * prevChL_[i] + dlToCa * prevDlL_[i] : 0.0f;
                caR_[i] = caFb ? chToCa * prevChR_[i] + dlToCa * prevDlR_[i] : 0.0f;
                for (int l = 0; l < kLanes; ++l)
                {
                    if (xySm_[l] != xyG[l]) { xySm_[l] += kXySm_ * (xyG[l] - xySm_[l]); if (std::fabs(xyG[l] - xySm_[l]) < 1e-6f) xySm_[l] = xyG[l]; }
                    const float lx = xySm_[l] * laneL_[l][i], rx = xySm_[l] * laneR_[l][i];
                    lPk[l] = std::max(lPk[l], std::max(std::fabs(lx), std::fabs(rx)));
                    const float dw = caDry[l];                        // (1 exactly without the cauldron: bit-identical)
                    const float xl = dw * lx, xr = dw * rx;
                    sumL_[i] += xl; sumR_[i] += xr;
                    cL_[i] += sendCh[l] * xl; cR_[i] += sendCh[l] * xr;
                    dL_[i] += sendDl[l] * xl; dR_[i] += sendDl[l] * xr;
                    caL_[i] += caWet[l] * lx; caR_[i] += caWet[l] * rx;
                }
            }
            for (int l = 0; l < kLanes; ++l) laneOutMeter_[l] = std::max(lPk[l], laneOutMeter_[l] * mDec);
            if (caOn || caTail_ > 0)
            {
                if (caFb) for (int i = 0; i < n; ++i) { caL_[i] = mpc::dsp::softClip(caL_[i]); caR_[i] = mpc::dsp::softClip(caR_[i]); }
                std::fill(fxL_, fxL_ + n, 0.0f); std::fill(fxR_, fxR_ + n, 0.0f);
                cauldron_.process(caL_, caR_, fxL_, fxR_, n, 1.0f);
                for (int i = 0; i < n; ++i)
                {   // its output: RETURN into the mix, and its own sends to the chorus / delay
                    sumL_[i] += caRet * fxL_[i]; sumR_[i] += caRet * fxR_[i];
                    cL_[i] += caToCh * fxL_[i]; cR_[i] += caToCh * fxR_[i];
                    dL_[i] += caToDl * fxL_[i]; dR_[i] += caToDl * fxR_[i];
                }
                chOn |= caToCh > 0.0f && chEnabled; dlOn |= caToDl > 0.0f && dlEnabled;
                caMeter_ = std::max(cauldron_.peak(), caMeter_ * mDec);
                caTail_ = caOn || cauldron_.peak() > 1e-5f ? (int)(cauldron_.tailSeconds() * sr_) : std::max(0, caTail_ - n);
                if (caTail_ == 0) cauldron_.reset();
            }
            else caMeter_ *= mDec;
            float chPk = 0.0f, dlPk = 0.0f;
            if (chOn || chTail_ > 0)
            {
                std::fill(fxL_, fxL_ + n, 0.0f); std::fill(fxR_, fxR_ + n, 0.0f);
                fxFilter(0, cL_, cR_, n, chLo, chHi);
                chorus_.process(cL_, cR_, fxL_, fxR_, n, 1.0f);
                for (int i = 0; i < n; ++i)
                {
                    chPk = std::max(chPk, std::max(std::fabs(fxL_[i]), std::fabs(fxR_[i])) * chRet);
                    sumL_[i] += chRet * fxL_[i]; sumR_[i] += chRet * fxR_[i]; dL_[i] += chToDlNow * fxL_[i]; dR_[i] += chToDlNow * fxR_[i];
                }
                if (chToCa > 0.0f) { std::copy(fxL_, fxL_ + n, prevChL_); std::copy(fxR_, fxR_ + n, prevChR_); }   // (next chunk's cauldron)
                chTail_ = chOn ? (int)((0.5 + chorus_.tailSeconds()) * sr_) : std::max(0, chTail_ - n);   // (a fixed 0.5 s cut a long feedback tail)
                if (chTail_ == 0) chorus_.reset();                    // idle: nothing left over for the next time
                dlOn |= chToDlNow > 0.0f && chOn;
            }
            else std::fill(prevChL_, prevChL_ + kChunk, 0.0f), std::fill(prevChR_, prevChR_ + kChunk, 0.0f);
            chMeter_ = std::max(chPk, chMeter_ * mDec);
            if (dlOn || dlTail_ > 0)
            {
                fxFilter(1, dL_, dR_, n, dlLo, dlHi);
                if (dlToCa > 0.0f)
                {   // DELAY>CAULDRON: the delay's wet on its own first (only then: else bit-identical to before)
                    std::fill(fxL_, fxL_ + n, 0.0f); std::fill(fxR_, fxR_ + n, 0.0f);
                    delay_.process(dL_, dR_, fxL_, fxR_, n, 1.0f);
                    for (int i = 0; i < n; ++i) { sumL_[i] += dlRet * fxL_[i]; sumR_[i] += dlRet * fxR_[i]; }
                    std::copy(fxL_, fxL_ + n, prevDlL_); std::copy(fxR_, fxR_ + n, prevDlR_);   // (next chunk's cauldron)
                }
                else delay_.process(dL_, dR_, sumL_, sumR_, n, dlRet);
                dlPk = delay_.peak() * dlRet;
                // idle once nothing is sent and the output has been below -100 dB for half a second plus a whole delay
                // time (a long delay is silent between a hit and its first repeat); then cleared, so a send raised later
                // does not replay old repeats
                dlTail_ = (dlOn || delay_.peak() > 1e-5f) ? (int)((0.5 + 0.001 * delay_.timeMs()) * sr_) : std::max(0, dlTail_ - n);
                if (dlTail_ == 0) delay_.reset();
            }
            else std::fill(prevDlL_, prevDlL_ + kChunk, 0.0f), std::fill(prevDlR_, prevDlR_ + kChunk, 0.0f);
            dlMeter_ = std::max(dlPk, dlMeter_ * mDec);
            // MASTER REVERB on the whole mix; off: no input, the tail rings out, then idle (not cleared: see master_reverb.h)
            if (rvOn || rvTail_ > 0)
            {
                if (!rvOn) { std::fill(rvL_, rvL_ + n, 0.0f); std::fill(rvR_, rvR_ + n, 0.0f); }
                else { std::copy(sumL_, sumL_ + n, rvL_); std::copy(sumR_, sumR_ + n, rvR_); }
                reverb_.process(rvL_, rvR_, sumL_, sumR_, n, rvAmt);
                rvTail_ = rvOn ? (int)(reverb_.tailSeconds() * sr_) : std::max(0, rvTail_ - n);
            }
            float outPk = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                // (values below 1e-30, ~-600 dB, are zeroed: a slowly dying tail of some patch would otherwise hand the
                // host tiny floats for seconds - host_sim's parameter sweep found one; inaudible either way)
                float l = mpc::dsp::softClip(sumL_[i] * master), r = mpc::dsp::softClip(sumR_[i] * master);
                if (std::fabs(l) < 1e-30f) l = 0.0f;
                if (std::fabs(r) < 1e-30f) r = 0.0f;
                outPk = std::max(outPk, std::max(std::fabs(l), std::fabs(r)));
                if (outL) outL[start + i] = l;
                if (outR) outR[start + i] = r;
            }
            outMeter_ = std::max(outPk, outMeter_ * mDec);
        }
        while (ev < ctx.numMidiEvents) handleMidi(ctx.midi[ev++]);
        publishLive();
#ifndef EXCITEBBD_DESKTOP
        cpu_.end(cpuT0, ctx.numFrames, sr_, gui_.voices.load(std::memory_order_relaxed));
#endif
    }

    // test / tooling access: lane A, card 0
    double debugClock() const { return lanes_[0].v[0].debugClock(); }
    float debugFc() const { for (auto& v : lanes_[0].v) if (v.active()) return v.debugFc(0); return -1; }
    int debugPlan() const { return lanes_[0].plan.n; }
    // live values for the editor, read from the GUI thread: the audio thread publishes them at the end of every
    // process() into relaxed atomics (the GUI used to read the voices' own fields while process() wrote them: a data race)
    float liveWheel() const { return gui_.wheel.load(std::memory_order_relaxed); }
    float liveAftertouchRamped() const { return gui_.atRamped.load(std::memory_order_relaxed); }
    // which: 0 / 1 exciter 1 / 2 (after their levels), 2 resonator input, 3 audio input (raw, both lanes),
    //        4 chorus wet peak, 5 delay wet peak, 6 master output peak, 7 lane resonator output peak, 8 cauldron peak
    float liveMeter(int lane, int which) const
    {
        if (which == 3) return gui_.in.load(std::memory_order_relaxed);
        if (which == 4) return gui_.ch.load(std::memory_order_relaxed);
        if (which == 5) return gui_.dl.load(std::memory_order_relaxed);
        if (which == 6) return gui_.out.load(std::memory_order_relaxed);
        if (which == 7) return lane >= 0 && lane < kLanes ? gui_.laneOut[lane].load(std::memory_order_relaxed) : 0.0f;
        if (which == 8) return gui_.ca.load(std::memory_order_relaxed);
        if (which == 9)  return lane >= 0 && lane < kLanes ? gui_.preTube[lane].load(std::memory_order_relaxed) : 0.0f;
        if (which == 10) return lane >= 0 && lane < kLanes ? gui_.ampTube[lane].load(std::memory_order_relaxed) : 0.0f;
        return lane >= 0 && lane < kLanes && which >= 0 && which < 3 ? gui_.meter[lane][which].load(std::memory_order_relaxed) : 0.0f;
    }
    float liveAftertouch() const { return gui_.at.load(std::memory_order_relaxed); }
    int activeVoices() const { return gui_.voices.load(std::memory_order_relaxed); }
    const excite::Voice* debugVoice() const { for (auto& v : lanes_[0].v) if (v.active()) return &v; return nullptr; }
    int debugStages() const { return lanes_[0].v[0].debugStages(); }
    // lane A card playing this note (-1: none); for the allocation tests
    // UNISON test: how many of lane A's gated cards play this note
    int debugStack(int note) const { int c = 0; for (auto& v : lanes_[0].v) c += v.gate() && v.note() == note; return c; }
    int debugCardOf(int note) const { for (int i = 0; i < kVoicesPerLane; ++i) if (lanes_[0].v[i].gate() && lanes_[0].v[i].note() == note) return i; return -1; }
    bool canMap(int k) const { return mappable(k); }      // the editor: can a routing target lane parameter k

private:
    static constexpr int kChunk = 256;
    struct Lane
    {
        excite::LaneSet s;
        excite::Voice v[kVoicesPerLane];
        int voices = 0;
        bool valid = false;                        // plain / norm / s hold the current values (readLane)
        bool legato = false, rotate = true, clean = false, keepLow = true;
        int unison = 0; float uniDet = 40.0f, uniWidth = 1.5f;   // UNISON: 0 off, 1 dynamic, 2/3/4 = stacks of 2/4/8
        int next = 0;                              // ROTATE: where the search for a free card starts
        float bendRange = 2;
        int held[16] = {}, heldVel[16] = {}, nHeld = 0;   // mono: the held notes (and their velocities), last = sounding
        bool sustain = false, sustained[kVoicesPerLane] = {};
        float plain[kLaneParams] = {}, norm[kLaneParams] = {};
        excite::ModPlan plan;
        double syncPh[2] = {}, syncInc[2] = {}, freePh[2] = {};   // SYNC LFOs: phase at the block start, per sample
    };
    Lane lanes_[kLanes];

    // ---- parameters ------------------------------------------------------------------------------------------------
    void addLaneParams(int l)
    {
        using namespace mpc;
        const std::string pre = l == 0 ? "" : "b_", nm = l == 0 ? "A " : "B ";
        auto P_ = [&](Param p) { p.id = pre + p.id; p.name = nm + p.name; addParam(p); };
        // exciter 1
        P_(floatParam("exshape", "Shape", 0.0f, 3.0f, 2.0f, "", 2));
        P_(intParam  ("extune",  "Tune", -24, 24, 0, "st"));
        P_(floatParam("exfine",  "Fine", -100.0f, 100.0f, 0.0f, "ct", 0));
        P_(floatParam("exnoise", "Noise Mix", 0.0f, 100.0f, 0.0f, "%", 0));
        P_(logParam  ("nrate",   "Noise Rate", 100.0f, 48000.0f, 48000.0f, "Hz", 0));
        P_(floatParam("exext",   "Ext In", 0.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam("exlvl",   "Level", 0.0f, 100.0f, 70.0f, "%", 0));
        P_(floatParam("edly",    "Delay", 0.0f, 2000.0f, 0.0f, "ms", 0, 0.45f));
        P_(floatParam("eatt",    "Attack", 0.03f, 5000.0f, 0.16f, "ms", 2, 0.28f));
        P_(floatParam("edec",    "Decay", 1.0f, 8000.0f, 40.0f, "ms", 0, 0.333f));
        P_(floatParam("esus",    "Sustain", 0.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam("erel",    "Release", 1.0f, 8000.0f, 60.0f, "ms", 0, 0.333f));
        P_(floatParam("evel",    "Velocity", 0.0f, 100.0f, 70.0f, "%", 0));
        // exciter 2
        P_(boolParam ("x2on",    "Exciter 2", false));
        P_(floatParam("blend",   "Blend", 0.0f, 100.0f, 50.0f, "%", 0));
        P_(floatParam("x2shape", "Shape 2", 0.0f, 3.0f, 0.0f, "", 2));
        P_(intParam  ("x2tune",  "Tune 2", -24, 24, 12, "st"));
        P_(floatParam("x2fine",  "Fine 2", -100.0f, 100.0f, 0.0f, "ct", 0));
        P_(floatParam("x2noise", "Noise Mix 2", 0.0f, 100.0f, 0.0f, "%", 0));
        P_(logParam  ("x2nrate", "Noise Rate 2", 100.0f, 48000.0f, 48000.0f, "Hz", 0));
        P_(floatParam("x2lvl",   "Level 2", 0.0f, 100.0f, 70.0f, "%", 0));
        P_(floatParam("x2dly",   "Delay 2", 0.0f, 2000.0f, 0.0f, "ms", 0, 0.45f));
        P_(floatParam("x2att",   "Attack 2", 0.03f, 5000.0f, 0.16f, "ms", 2, 0.28f));
        P_(floatParam("x2dec",   "Decay 2", 1.0f, 8000.0f, 40.0f, "ms", 0, 0.333f));
        P_(floatParam("x2sus",   "Sustain 2", 0.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam("x2rel",   "Release 2", 1.0f, 8000.0f, 60.0f, "ms", 0, 0.333f));
        P_(floatParam("x2vel",   "Velocity 2", 0.0f, 100.0f, 70.0f, "%", 0));
        // input filter
        P_(logParam  ("incut",   "Input Cut", 40.0f, 18000.0f, 6000.0f, "Hz", 0));
        // resonator
        P_(intParam  ("rtune",   "Res Tune", -24, 24, 0, "st"));
        P_(floatParam("rfine",   "Res Fine", -100.0f, 100.0f, 0.0f, "ct", 0));
        P_(floatParam("fb",      "Feedback", 0.0f, 105.0f, 76.4f, "%", 1));     // knob -> excite::feedbackGain()
        P_(floatParam("fbtrack", "Fb Track", 0.0f, 100.0f, 100.0f, "%", 0));
        P_(choiceParam("pol",    "Polarity", { "+", "-" }, 0));
        P_(choiceParam("stages", "BBD Stages", { "64", "128", "256", "512", "1024", "2048", "4096" }, 4));
        P_(floatParam("hiss",    "BBD Hiss", 0.0f, 100.0f, 10.0f, "%", 0));
        P_(floatParam("rdamp",   "Rel Damp", 0.0f, 100.0f, 30.0f, "%", 0));
        // feedback path
        P_(logParam  ("fbcut",   "Fb Cut", 100.0f, 20000.0f, 7000.0f, "Hz", 0));
        P_(floatParam("drive",   "Drive", 0.0f, 100.0f, 20.0f, "%", 0));
        // output
        P_(floatParam("mix",     "Dry/Wet", 0.0f, 100.0f, 90.0f, "%", 0));
        P_(floatParam("pan",     "Pan", -100.0f, 100.0f, 0.0f, "", 0));
        P_(floatParam("level",   "Level Out", -36.0f, 6.0f, -6.0f, "dB", 1));
        // modulation
        P_(choiceParam("lshape", "LFO 1 Shape", { "Sine", "Triangle", "Ramp", "Square", "S&H" }, 0));
        P_(logParam  ("lrate",   "LFO 1 Rate", 0.05f, 30.0f, 4.5f, "Hz", 2));
        P_(floatParam("lpitch",  "LFO>Pitch", 0.0f, 100.0f, 0.0f, "ct", 0));
        P_(floatParam("lfbcut",  "LFO>Fb Cut", 0.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam("epitch",  "Env>Pitch", -24.0f, 24.0f, 0.0f, "st", 1));
        // voices
        P_(intParam  ("voices",  "Voices", 0, kVoicesPerLane, l == 0 ? 8 : 0));
        P_(floatParam("analog",  "Analog", 0.0f, 100.0f, 40.0f, "%", 0));
        P_(floatParam("spread",  "Spread", 0.0f, 100.0f, 50.0f, "%", 0));
        P_(floatParam("glide",   "Glide", 0.0f, 2000.0f, 0.0f, "ms", 0, 0.35f));
        P_(boolParam ("legato",  "Legato", false));
        P_(intParam  ("bend",    "Bend Range", 0, 24, 2, "st"));
        P_(choiceParam("spmode", "Spread By", { "Key", "Voice" }, 0));
        P_(choiceParam("assign", "Assign", { "Rotate", "Reset" }, 0));    // free cards: next in turn (OB / UB-Xa) or from card 1
        P_(choiceParam("steal",  "Steal", { "Chirp", "Clean" }, 0));      // a stolen loop sweeps to the new pitch, or fades first
        P_(boolParam ("keeplow", "Keep Low", true));                      // never steal the lowest held note
        P_(floatParam("sendch",  "Chorus Send", 0.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam("senddl",  "Delay Send", 0.0f, 100.0f, 0.0f, "%", 0));
        const std::vector<std::string> divs(excite::kLfoDivNames, excite::kLfoDivNames + excite::kNumLfoDivs);
        P_(choiceParam("l1mode", "LFO 1 Mode", { "Free", "Retrig", "Sync" }, 0));
        P_(choiceParam("l1div",  "LFO 1 Div", divs, 5));
        P_(choiceParam("l2shape", "LFO 2 Shape", { "Sine", "Triangle", "Ramp", "Square", "S&H" }, 1));
        P_(logParam  ("l2rate",  "LFO 2 Rate", 0.02f, 30.0f, 0.3f, "Hz", 2));
        P_(choiceParam("l2mode", "LFO 2 Mode", { "Free", "Retrig", "Sync" }, 0));
        P_(choiceParam("l2div",  "LFO 2 Div", divs, 8));
        for (int m = 0; m < excite::kModSlots; ++m)
        {
            const std::string n = std::to_string(m + 1);
            P_(choiceParam(("m" + n + "src").c_str(), ("Mod " + n + " Source").c_str(), std::vector<std::string>(excite::kModSrcNames, excite::kModSrcNames + excite::kNumModSrc), 0));
            P_(intParam  (("m" + n + "dst").c_str(), ("Mod " + n + " Target").c_str(), -1, excite::kMaxLaneParams - 1, -1));   // room for params appended later
            P_(floatParam(("m" + n + "dep").c_str(), ("Mod " + n + " Depth").c_str(), -100.0f, 100.0f, 0.0f, "%", 1));
        }
        // FILTER (Sixteen04's eight) and its envelope, per exciter. Defaults: wide open, so it is bypassed
        auto filterParams = [&](const std::string& i, const std::string& n) {
            P_(logParam  ((i + "cut").c_str(), ("Cutoff " + n).c_str(), 20.0f, 20000.0f, 20000.0f, "Hz", 0));
            P_(floatParam((i + "res").c_str(), ("Resonance " + n).c_str(), 0.0f, 100.0f, 0.0f, "%", 0));
            P_(floatParam((i + "env").c_str(), ("Env Amt " + n).c_str(), -100.0f, 100.0f, 0.0f, "%", 0));
            P_(floatParam((i + "key").c_str(), ("Key Trk " + n).c_str(), 0.0f, 100.0f, 0.0f, "%", 0));
            P_(floatParam((i + "vel").c_str(), ("Vel>Flt " + n).c_str(), 0.0f, 100.0f, 0.0f, "%", 0));
            P_(floatParam((i + "mode").c_str(), ("Flt Mode " + n).c_str(), 0.0f, 100.0f, 0.0f, "", 0));   // LP 0 .. BP 50 .. HP 100
            P_(floatParam((i + "drv").c_str(), ("Flt Drive " + n).c_str(), 0.0f, 100.0f, 0.0f, "%", 0));
            P_(floatParam((i + "acc").c_str(), ("Accent " + n).c_str(), 0.0f, 100.0f, 0.0f, "%", 0));
            P_(floatParam((i + "dly").c_str(), ("F Delay " + n).c_str(), 0.0f, 2000.0f, 0.0f, "ms", 0, 0.45f));
            P_(floatParam((i + "att").c_str(), ("F Attack " + n).c_str(), 0.03f, 5000.0f, 0.32f, "ms", 2, 0.28f));
            P_(floatParam((i + "dec").c_str(), ("F Decay " + n).c_str(), 1.0f, 8000.0f, 300.0f, "ms", 0, 0.333f));
            P_(floatParam((i + "sus").c_str(), ("F Sustain " + n).c_str(), 0.0f, 100.0f, 0.0f, "%", 0));
            P_(floatParam((i + "rel").c_str(), ("F Release " + n).c_str(), 1.0f, 8000.0f, 300.0f, "ms", 0, 0.333f));
        };
        filterParams("f1", "1");
        filterParams("f2", "2");
        P_(floatParam("heat",    "Heat", 0.0f, 100.0f, 0.0f, "%", 0));
        P_(logParam  ("color",   "Color", 200.0f, 5000.0f, 1000.0f, "Hz", 0));
        P_(floatParam("detune",  "Detune", 0.0f, 50.0f, 0.0f, "ct", 0));
        P_(logParam  ("atramp",  "Pressure Ramp", 5.0f, 3000.0f, 300.0f, "ms", 0));
        filterParams("of", "Out");                                      // the OUTPUT FILTER (after the resonator)
        const std::vector<std::string> models(kModelNames, kModelNames + kNumModelNames);
        P_(choiceParam("f1model", "Model 1", models, 0));
        P_(choiceParam("f2model", "Model 2", models, 0));
        P_(choiceParam("ofmodel", "Model Out", models, 0));
        // UNISON: cards stacked on one note. DYNAMIC shares the lane's cards between the held notes (one note: all of them)
        P_(choiceParam("unison", "Unison", { "Off", "Dynamic", "2", "4", "8" }, 0));
        P_(floatParam("unidet",  "Uni Detune", 0.0f, 100.0f, 40.0f, "ct", 0));
        P_(floatParam("uniwid",  "Uni Width", 0.0f, 200.0f, 150.0f, "%", 0));   // Sixteen04's SPREAD law: 100 % first pair out, 200 % all
        // (v0.7) the exciter oscillators: WARP (pulse width / phase distortion), SYNC (hard sync 1x .. 8x), FOLD (folder).
        // All 0 = the original oscillator exactly; any > 0 runs it 4x oversampled (voice.h MorphOsc)
        P_(floatParam("exwarp",  "Warp", 0.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam("exsync",  "Sync", 0.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam("exfold",  "Fold", 0.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam("x2warp",  "Warp 2", 0.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam("x2sync",  "Sync 2", 0.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam("x2fold",  "Fold 2", 0.0f, 100.0f, 0.0f, "%", 0));
        // OUTPUT AMP envelope: off by default (every existing sound unchanged); on, a VCA on the finished voice
        P_(choiceParam("ampon",  "Amp Env", { "Off", "On" }, 0));
        P_(floatParam("adly",    "Amp Delay", 0.0f, 2000.0f, 0.0f, "ms", 0, 0.45f));
        P_(floatParam("aatt",    "Amp Attack", 0.03f, 5000.0f, 0.16f, "ms", 2, 0.28f));
        P_(floatParam("adec",    "Amp Decay", 1.0f, 8000.0f, 600.0f, "ms", 0, 0.333f));
        P_(floatParam("asus",    "Amp Sustain", 0.0f, 100.0f, 100.0f, "%", 0));
        P_(floatParam("arel",    "Amp Release", 1.0f, 8000.0f, 300.0f, "ms", 0, 0.333f));
        P_(floatParam("avel",    "Amp Velocity", 0.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam("aamt",    "Amp Amount", 0.0f, 100.0f, 0.0f, "%", 0));   // (v0.9) the AMP ENV on switch is now this
        P_(floatParam("sendca",  "Cauldron Mix", 0.0f, 100.0f, 0.0f, "%", 0));   // (v0.9: an insert now, 100 % = only the cauldron)
        // (v0.9) EXCITER 1 GRAIN: Grainology-style grains on exciter 1's sound, before the resonator (mix 0 = off)
        P_(floatParam("grmix",   "Grain Mix", 0.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam("grpos",   "Grain Position", 0.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam("grscan",  "Grain Scan", -100.0f, 100.0f, 0.0f, "%/s", 0));
        P_(logParam  ("grsize",  "Grain Size", 5.0f, 400.0f, 60.0f, "ms", 0));
        P_(logParam  ("grdens",  "Grain Density", 1.0f, 200.0f, 30.0f, "/s", 0));
        P_(floatParam("grspread","Grain Spread", 0.0f, 100.0f, 20.0f, "%", 0));
        P_(floatParam("grpitch", "Grain Pitch", 0.0f, 12.0f, 0.0f, "st", 1));
        P_(choiceParam("grfrz",  "Grain Freeze", { "Off", "On" }, 1));
        // (v0.9) EXCITER 2 GRAIN: the same on exciter 2
        P_(floatParam("gr2mix",   "Grain 2 Mix", 0.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam("gr2pos",   "Grain 2 Position", 0.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam("gr2scan",  "Grain 2 Scan", -100.0f, 100.0f, 0.0f, "%/s", 0));
        P_(logParam  ("gr2size",  "Grain 2 Size", 5.0f, 400.0f, 60.0f, "ms", 0));
        P_(logParam  ("gr2dens",  "Grain 2 Density", 1.0f, 200.0f, 30.0f, "/s", 0));
        P_(floatParam("gr2spread","Grain 2 Spread", 0.0f, 100.0f, 20.0f, "%", 0));
        P_(floatParam("gr2pitch", "Grain 2 Pitch", 0.0f, 12.0f, 0.0f, "st", 1));
        P_(choiceParam("gr2frz",  "Grain 2 Freeze", { "Off", "On" }, 1));
        // (v1.0) BBD RESONATOR chip bench: chip model, NE570 compander, clock bleed
        const std::vector<std::string> chips(bbd::kChipNames, bbd::kChipNames + bbd::kNumChips);
        P_(choiceParam("bbdchip", "BBD Chip",    chips, 0));
        P_(floatParam ("bbdcomp", "Compander",   0.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam ("bbdbl",   "Clock Bleed", 0.0f, 100.0f, 0.0f, "%", 0));
        // (v1.0) quick-mute controls (append-only; defaults keep all existing presets bit-identical)
        P_(boolParam  ("ex1on",   "Exciter 1",   true));
        P_(boolParam  ("lmute",   "Lane Mute",   false));
        // (v1.0) per-lane cascaded tube preamp -> Baxandall 3-band EQ -> power amp / Edison bulb filament
        const std::vector<std::string> preTubes(excite::kPreTubeNames, excite::kPreTubeNames + excite::kNumPreTubes);
        const std::vector<std::string> ampTubes(excite::kAmpTubeNames, excite::kAmpTubeNames + excite::kNumAmpTubes);
        P_(choiceParam("pretube", "Pre Tube",    preTubes, 0));
        P_(floatParam ("predrv",  "Pre Drive",   0.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam ("tbass",   "Bass",       -12.0f, 12.0f, 0.0f, "dB", 1));
        P_(floatParam ("tmid",    "Mid",        -12.0f, 12.0f, 0.0f, "dB", 1));
        P_(floatParam ("ttreb",   "Treble",     -12.0f, 12.0f, 0.0f, "dB", 1));
        P_(choiceParam("amptube", "Amp Tube",    ampTubes, 0));
        P_(floatParam ("ampdrv",  "Amp Drive",   0.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam ("tpres",   "Presence",    0.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam ("tsag",    "Sag",         0.0f, 100.0f, 35.0f, "%", 0));
        // (v1.1, Eugene 2026-12-13: proper layout over v1.0 automation compatibility - states load by id)
        P_(floatParam ("stiff",   "Stiffness",   0.0f, 100.0f, 0.0f, "%", 0));   // 50 % = a piano's stretch, 100 % = 4x
        P_(floatParam ("bright",  "Brightness",  0.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam ("hammix",  "Hammer",      0.0f, 100.0f, 0.0f, "%", 0));   // 0 = exciter 1 as before, 100 = only the hammer
        P_(floatParam ("hamhard", "Hardness",    0.0f, 100.0f, 30.0f, "%", 0));  // felt .. wood .. steel
        P_(floatParam ("hammass", "Mass",        0.0f, 100.0f, 40.0f, "%", 0));  // mallet .. hammer .. press
        P_(floatParam ("hampos",  "Strike Pos",  2.0f, 50.0f, 12.5f, "%", 1));   // of the string from its end
        P_(floatParam ("hamthud", "Thud",        0.0f, 100.0f, 0.0f, "%", 0));
        P_(logParam   ("hamthz",  "Thud Pitch",  25.0f, 400.0f, 80.0f, "Hz", 0));
    }

    static int stagesOf(int choice) { return 64 << mpc::clamp(choice, 0, 6); }

    // the panel from plain parameter values (lane-local index): per block for the lane, and per control step for a
    // card whose routings modulate its own copy
    static void fillLane(excite::LaneSet& s, const float* p)
    {
        auto g = [p](int k) { return p[k]; };
        auto gi = [p](int k) { return (int)std::lround(p[k]); };
        auto exc = [&](excite::ExcSet& e, int shape, int tune, int fine, int noise, int nrate, int lvl, int dly, int vel) {
            e.shape = g(shape); e.tune = g(tune) + g(fine) * 0.01f; e.noise = g(noise) * 0.01f; e.nrate = g(nrate);
            e.level = g(lvl) * 0.01f; e.vel = g(vel) * 0.01f;
            e.dly = g(dly); e.att = g(dly + 1); e.dec = g(dly + 2); e.sus = g(dly + 3) * 0.01f; e.rel = g(dly + 4);
        };
        exc(s.ex[0], kExcShape, kExcTune, kExcFine, kExcNoise, kNoiseRate, kExcLevel, kEnvDelay, kEnvVel);
        exc(s.ex[1], kEx2Shape, kEx2Tune, kEx2Fine, kEx2Noise, kEx2NoiseRate, kEx2Level, kEnv2Delay, kEnv2Vel);
        s.amp.amt = gi(kAmpOn) != 0 ? 1.0f : mpc::clamp(g(kAmpAmt) * 0.01f, 0.0f, 1.0f);   // the old switch = 100 %
        for (int x = 0; x < 2; ++x)
        {   // EXCITER 1 / 2 GRAIN (the same 8 params, 8 apart)
            const int o = x * (kGr2Mix - kGrMix);
            excite::GrainSet& gr = s.gr[x];
            gr.mix = g(kGrMix + o) * 0.01f; gr.pos = g(kGrPos + o) * 0.01f; gr.scan = g(kGrScan + o) * 0.01f; gr.size = g(kGrSize + o);
            gr.dens = g(kGrDens + o); gr.spread = g(kGrSpread + o) * 0.01f; gr.pitch = g(kGrPitch + o); gr.freeze = gi(kGrFreeze + o) != 0;
        }
        s.amp.dly = g(kAmpDelay); s.amp.att = g(kAmpAttack); s.amp.dec = g(kAmpDecay);
        s.amp.sus = g(kAmpSustain) * 0.01f; s.amp.rel = g(kAmpRelease); s.amp.vel = g(kAmpVel) * 0.01f;
        for (int x = 0; x < 2; ++x)
        {
            const int w = x ? kEx2Warp : kExWarp;                               // warp, sync, fold in a row
            s.ex[x].warp = g(w) * 0.01f; s.ex[x].sync = g(w + 1) * 0.01f; s.ex[x].fold = g(w + 2) * 0.01f;
        }
        for (int x = 0; x < 3; ++x)
        {
            excite::FltSet& f = s.flt[x];
            using namespace excite;
            f.cut = g(fp(x, kFCut)); f.res = g(fp(x, kFRes)) * 0.01f; f.env = g(fp(x, kFEnv)) * 0.01f; f.key = g(fp(x, kFKey)) * 0.01f;
            f.vel = g(fp(x, kFVel)) * 0.01f; f.mode = g(fp(x, kFMode)) * 0.01f; f.drive = g(fp(x, kFDrive)) * 0.01f; f.acc = g(fp(x, kFAcc)) * 0.01f;
            f.dly = g(fp(x, kFDly)); f.att = g(fp(x, kFAtt)); f.dec = g(fp(x, kFDec)); f.sus = g(fp(x, kFSus)) * 0.01f; f.rel = g(fp(x, kFRel));
            f.model = gi(fm(x));
        }
        s.ex[0].on = gi(kEx1On) != 0;
        s.ex[1].on = gi(kEx2On) != 0;
        s.blend = (s.ex[0].on && s.ex[1].on) ? g(kBlend) * 0.01f : (s.ex[1].on ? 1.0f : 0.0f);       // single active exciter gets full weight
        s.ext = g(kExcExt) * 0.01f;
        s.inCut = g(kInCut); s.resTune = g(kResTune) + g(kResFine) * 0.01f;
        s.fb = excite::feedbackGain(g(kFeedback)); s.fbTrack = g(kFbTrack) * 0.01f; s.pol = gi(kPolarity);
        s.stages = stagesOf(gi(kStages)); s.bbdChip = gi(kBbdChip); s.bbdComp = g(kBbdComp) * 0.01f; s.bbdBleed = g(kBbdBleed) * 0.01f;
        s.stiff = g(kStiff) * 0.01f; s.bright = g(kBright) * 0.01f;
        s.ham.mix = g(kHamMix) * 0.01f; s.ham.hard = g(kHamHard) * 0.01f; s.ham.mass = g(kHamMass) * 0.01f;
        s.ham.pos = g(kHamPos) * 0.01f; s.ham.thud = g(kHamThud) * 0.01f; s.ham.thudHz = g(kHamThudHz);
        s.hiss = g(kHiss) * 0.01f; s.relDamp = g(kRelDamp) * 0.01f;
        s.fbCut = g(kFbCut); s.drive = g(kDrive) * 0.01f;
        s.mix = g(kMix) * 0.01f; s.pan = g(kPan) * 0.01f; s.level = mpc::dsp::dbToGain(g(kLevel));
        s.lfoShape = gi(kLfoShape); s.lfoRate = g(kLfoRate); s.lfoPitch = g(kLfoPitch); s.lfoFbCut = g(kLfoFbCut) * 0.01f;
        s.lfo2Shape = gi(kLfo2Shape); s.lfo2Rate = g(kLfo2Rate); s.lfoMode[0] = gi(kLfoMode); s.lfoMode[1] = gi(kLfo2Mode);
        s.envPitch = g(kEnvPitch);
        s.analog = g(kAnalog) * 0.01f; s.spread = g(kSpread) * 0.01f; s.spreadByVoice = gi(kSpreadMode) == 1; s.glideMs = g(kGlide); s.heat = g(kHeat) * 0.01f; s.color = g(kColor); s.detune = g(kDetune); s.atRamp = g(kAtRamp);
    }
    // can a routing target this lane parameter? continuous knobs that a card reads (not the sends: those are per lane)
    bool mappable(int k) const
    {
        if (k < 0 || k >= kLaneParams || (k >= kMod0 && k < kModEnd) || k == kSendCh || k == kSendDl || k == kSendCa) return false;
        // read only at note on or per lane, not from a card's modulated panel: a routing there would do nothing
        if (k == kEnvVel || k == kEnv2Vel || k == kUniDetune || k == kUniWidth || k == kAmpVel) return false;
        if (k == kExcTune || k == kEx2Tune || k == kResTune) return true;   // semitone steps: stepped / arpeggio-like moves
        return param(k).kind == mpc::Param::Kind::Float;
    }

    void readLane(int l)
    {
        Lane& ln = lanes_[l];
        // only what moved: one atomic load per parameter, and the panel is rebuilt (and the cards told) only when a value
        // changed - per host block this was 348 loads + toPlain (pow) + the whole LaneSet + every card's envelopes and place
        bool changed = !ln.valid;
        for (int k = 0; k < kLaneParams; ++k)
        {
            const float nv = getNormalised(laneIndex(l, k));
            if (nv != ln.norm[k] || !ln.valid) { ln.norm[k] = nv; ln.plain[k] = param(laneIndex(l, k)).toPlain(nv); changed = true; }
        }
        const bool hq = kHasModels && getInt(kQuality) == 1;
        const int xfLo = getInt(kSplit), xfN = getInt(kMode) == 1 ? getInt(kSplitFade) : 0;
        const float xyY = mpc::clamp(get(kXyY) * 0.01f, 0.0f, 1.0f);
        if (hq != ln.s.hq || xfLo != ln.s.xfLo || xfN != ln.s.xfN || xyY != ln.s.xyY) changed = true;
        if (!changed) return;
        ln.valid = true;
        auto gi = [&](int k) { return (int)std::lround(ln.plain[k]); };
        fillLane(ln.s, ln.plain);
        ln.s.hq = hq;
        ln.s.xfLo = xfLo; ln.s.xfN = xfN; ln.s.xfSide = l + 1;
        ln.s.xyY = xyY;
        // the routings in use
        ln.plan.n = 0;
        for (int m = 0; m < excite::kModSlots; ++m)
        {
            const int src = gi(modSrc(m)), k = gi(modDst(m));
            const float dep = ln.plain[modDep(m)] * 0.01f;
            if (src <= 0 || src >= excite::kNumModSrc || !mappable(k) || dep == 0.0f) continue;
            ln.plan.src[ln.plan.n] = src; ln.plan.k[ln.plan.n] = k; ln.plan.dep[ln.plan.n] = dep; ++ln.plan.n;
        }
        ln.unison = gi(kUnison); ln.uniDet = ln.plain[kUniDetune]; ln.uniWidth = ln.plain[kUniWidth] * 0.01f;
        ln.legato = gi(kLegato) != 0; ln.rotate = gi(kAssign) == 0; ln.clean = gi(kSteal) == 1; ln.keepLow = gi(kKeepLow) != 0; ln.bendRange = (float)gi(kBendRange);
        const int nv = mpc::clamp(gi(kVoices), 0, kVoicesPerLane);
        if (nv < ln.voices || nv == 0)                           // voices taken away: release what they play
            for (int v = nv; v < kVoicesPerLane; ++v) { ln.sustained[v] = false; if (ln.v[v].gate()) ln.v[v].noteOff(); }   // (a stale pedal hold would count as a held note later)
        if ((nv == 1) != (ln.voices == 1)) ln.nHeld = 0;          // mono <-> poly
        ln.voices = nv;
        for (int v = 0; v < kVoicesPerLane; ++v) if (ln.v[v].active()) ln.v[v].beginBlock(ln.s);
    }

    void renderVoices(int pos, int n)
    {
        for (auto& ln : lanes_)
        {
            const float bendSt = bend_ * ln.bendRange;
            const int l = (int)(&ln - lanes_);
            excite::ModCtx mc;
            mc.plan = &ln.plan; mc.nParams = kLaneParams; mc.plain = ln.plain; mc.norm = ln.norm; mc.params = ptab_;
            mc.fill = &ExciteBBD::fillLane; mc.wheel = wheel_; mc.aftertouch = aftertouch_;
            for (int k = 0; k < 2; ++k) { mc.syncPh[k] = ln.syncPh[k] + ln.syncInc[k] * (chunkPos_ + pos); mc.syncInc[k] = ln.syncInc[k]; }
            for (auto& v : ln.v)
                if (v.active()) v.render(ln.s, mc, bendSt, ext_ + pos, laneL_[l] + pos, laneR_[l] + pos, n);
            // meters for the editor: the hardest-hit card per lane, peak with a ~300 ms fall
            float blk[3] = { 0.0f, 0.0f, 0.0f };
            for (auto& v : ln.v) v.takeMeters(blk);
            const float fall = std::exp(-(float)n / (0.3f * (float)sr_));
            for (int j = 0; j < 3; ++j) meter_[l][j] = std::max(blk[j], meter_[l][j] * fall);
        }
    }

    // ---- MIDI -> lanes -----------------------------------------------------------------------------------------------
    bool laneGets(int l, int note, int ch) const
    {
        if (lanes_[l].voices == 0) return false;
        switch (mode_)
        {
            case 1: return l == 0 ? note < split_ + splitFade_ : note >= split_;   // the overlap: both (keyGain fades)
            case 2: return ch == 0 ? l == 0 : (ch == 1 ? l == 1 : false);          // strict Channel: Ch 1 = Lane A, Ch 2 = Lane B
            default: return true;
        }
    }
    void handleMidi(const mpc::MidiEvent& e)
    {
        if (e.isNoteOn())
        {
            ++age_;
            for (int l = 0; l < kLanes; ++l) if (laneGets(l, e.note(), e.channel())) noteOn(lanes_[l], e.note(), e.velocity());
        }
        else if (e.isNoteOff())
        {
            // whichever lane plays it; in CHANNEL mode strictly Ch 1 -> A, Ch 2 -> B
            for (int l = 0; l < kLanes; ++l)
                if (mode_ != 2 || e.channel() == l) noteOff(lanes_[l], e.note());
        }
        else if (e.isPitchBend()) bend_ = (float)e.pitchBend() / 8192.0f;
        else if (e.isController() && e.controller() == 1) wheel_ = (float)e.controllerValue() / 127.0f;
        else if (e.isAftertouch()) aftertouch_ = (float)e.data[1] / 127.0f;                     // channel pressure
        else if (e.status() == 0xA0)                                                              // polyphonic aftertouch
        {
            for (auto& ln : lanes_)
                for (auto& v : ln.v)
                    if (v.active() && v.note() == (int)e.data[1]) v.setPressure((float)e.data[2] / 127.0f);
        }
        else if (e.isController() && e.controller() == 64)
        {
            const bool down = e.controllerValue() >= 64;
            for (auto& ln : lanes_)
            {
                ln.sustain = down;
                if (!down)
                    for (int v = 0; v < kVoicesPerLane; ++v)
                        if (ln.sustained[v]) { ln.sustained[v] = false; ln.v[v].noteOff(); }
            }
        }
        else if (e.isController() && e.controller() == 121)                 // reset all controllers
        {
            bend_ = 0.0f; wheel_ = 0.0f; aftertouch_ = 0.0f;
            for (auto& ln : lanes_) for (auto& v : ln.v) v.setPressure(0.0f);
        }
        else if (e.isAllNotesOff())                                       // 123 all notes off: release; 120 all sound off: silence
        {
            const bool silence = e.controller() == 120;
            for (auto& ln : lanes_)
            {
                ln.nHeld = 0; ln.sustain = false;
                for (int v = 0; v < kVoicesPerLane; ++v) { ln.sustained[v] = false; if (silence) ln.v[v].reset(); else ln.v[v].noteOff(); }
            }
        }
    }
    void noteOn(Lane& ln, int note, int vel)
    {
        if (ln.voices == 1)
        {
            // mono: last-note priority, legato slides without a retrigger
            removeHeld(ln, note);
            if (ln.nHeld < 16) { ln.held[ln.nHeld] = note; ln.heldVel[ln.nHeld++] = vel; }
            excite::Voice& v = ln.v[0];
            ln.sustained[0] = false;
            const bool wasActive = v.active();
            v.setUnison(0, 1, 0.0f, 0.0f, !wasActive);             // (it may have been a stack member before)
            if (ln.legato && v.gate()) v.slideTo(note);
            else v.noteOn(note, vel, age_, ln.s, true);
            if (!wasActive) v.beginBlock(ln.s);
            return;
        }
        if (ln.unison > 0) { noteOnUnison(ln, note, vel); return; }
        // poly: the card already on this note, else a sleeping one (ROTATE: the next in turn, RESET: the lowest), else the
        // oldest released, else the oldest held (KEEP LOW: never the lowest held note, the bass under a chord)
        const int nv = ln.voices;
        int pick = -1;
        for (int i = 0; i < nv && pick < 0; ++i) if (ln.v[i].active() && ln.v[i].note() == note) pick = i;
        for (int j = 0; j < nv && pick < 0; ++j)
        {
            const int i = ln.rotate ? (ln.next + j) % nv : j;
            if (!ln.v[i].active()) pick = i;
        }
        uint32_t best = 0xFFFFFFFFu;
        if (pick < 0) for (int i = 0; i < nv; ++i) if (!ln.v[i].gate() && ln.v[i].age() < best) { best = ln.v[i].age(); pick = i; }
        if (pick < 0)
        {
            int low = -1;
            if (ln.keepLow && nv > 1)
                for (int i = 0; i < nv; ++i) if (low < 0 || ln.v[i].note() < ln.v[low].note()) low = i;
            for (int i = 0; i < nv; ++i) if (i != low && ln.v[i].age() < best) { best = ln.v[i].age(); pick = i; }
        }
        if (pick < 0) return;
        ln.next = (pick + 1) % std::max(nv, 1);
        ln.sustained[pick] = false;
        const bool wasActive = ln.v[pick].active();
        ln.v[pick].setUnison(0, 1, 0.0f, 0.0f, true);
        ln.v[pick].noteOn(note, vel, age_, ln.s, true, ln.clean);
        if (!wasActive) ln.v[pick].beginBlock(ln.s);
    }
    // UNISON (poly): the note takes a stack of cards. Fixed (2 / 4 / 8): that many (at most the lane's voices), stealing
    // whole stacks when short (the oldest; KEEP LOW spares the lowest note). DYNAMIC: the lane's cards shared between the
    // held notes, voices / notes each (at least 1): a new note takes free cards first, then cards from the biggest
    // stacks. A released note's cards are not handed back to the notes still held (that would start new attacks
    // inside a sounding note); the next note gets them.
    void noteOnUnison(Lane& ln, int note, int vel)
    {
        const int nv = ln.voices;
        bool mine[kVoicesPerLane] = {}, taken[kVoicesPerLane] = {};
        // the held notes (gated or held by the pedal) other than this one, and their stacks
        int notes[kVoicesPerLane], nNotes = 0;
        for (int i = 0; i < nv; ++i)
        {
            const excite::Voice& v = ln.v[i];
            if (v.note() == note && v.active()) { mine[i] = true; continue; }   // a repeated key: its own cards first
            if (!(v.gate() || ln.sustained[i])) continue;
            bool seen = false; for (int k = 0; k < nNotes; ++k) seen |= notes[k] == v.note();
            if (!seen) notes[nNotes++] = v.note();
        }
        const int fixed = ln.unison == 2 ? 2 : (ln.unison == 3 ? 4 : (ln.unison == 4 ? 8 : 0));
        const int want = std::max(1, std::min(nv, fixed > 0 ? fixed : nv / (nNotes + 1)));
        int got = 0, pick[kVoicesPerLane];
        auto take = [&](int i) { if (got < want && !taken[i]) { taken[i] = true; pick[got++] = i; } };
        for (int i = 0; i < nv; ++i) if (mine[i]) take(i);
        for (int j = 0; j < nv; ++j) { const int i = ln.rotate ? (ln.next + j) % nv : j; if (!ln.v[i].active()) take(i); }
        for (;;)                                                    // released cards, oldest first
        {
            int best = -1;
            for (int i = 0; i < nv; ++i)
                if (!taken[i] && ln.v[i].active() && !ln.v[i].gate() && !ln.sustained[i] && (best < 0 || ln.v[i].age() < ln.v[best].age())) best = i;
            if (best < 0 || got >= want) break;
            take(best);
        }
        auto stackOf = [&](int n, int* out) { int c = 0; for (int i = 0; i < nv; ++i) if (!taken[i] && (ln.v[i].gate() || ln.sustained[i]) && ln.v[i].note() == n) out[c++] = i; return c; };
        const int lowest = [&] { int lo = 128; for (int k = 0; k < nNotes; ++k) lo = std::min(lo, notes[k]); return lo; }();
        while (got < want)
        {
            // DYNAMIC: one card from the biggest stack still over its share; FIXED (or none over): a whole stack, the oldest
            int src = -1, srcSize = 0;
            if (fixed == 0)
                for (int k = 0; k < nNotes; ++k)
                {   // the biggest stack over its share; on a tie, KEEP LOW leaves the lowest note's stack for last
                    int tmp[kVoicesPerLane]; const int c = stackOf(notes[k], tmp);
                    const bool better = c > srcSize || (c == srcSize && ln.keepLow && src == lowest);
                    if (c > want && better) { src = notes[k]; srcSize = c; }
                }
            if (src >= 0)
            {
                int tmp[kVoicesPerLane]; const int c = stackOf(src, tmp);
                take(tmp[c - 1]);
                continue;
            }
            int oldest = -1; uint32_t age = 0xFFFFFFFFu;
            for (int k = 0; k < nNotes; ++k)
            {
                if (ln.keepLow && nNotes > 1 && notes[k] == lowest) continue;
                int tmp[kVoicesPerLane]; const int c = stackOf(notes[k], tmp);
                for (int t = 0; t < c; ++t) if (ln.v[tmp[t]].age() < age) { age = ln.v[tmp[t]].age(); oldest = notes[k]; }
            }
            if (oldest < 0) break;
            int tmp[kVoicesPerLane]; const int c = stackOf(oldest, tmp);
            for (int t = 0; t < c; ++t) take(tmp[t]);
        }
        got = std::min(got, kVoicesPerLane);
        if (got == 0) return;
        std::sort(pick, pick + got);
        for (int k = 0; k < got; ++k)
        {
            const int i = pick[k];
            excite::Voice& v = ln.v[i];
            ln.sustained[i] = false;
            const bool wasActive = v.active();
            v.setUnison(k, got, ln.uniDet, ln.uniWidth, !wasActive);
            v.noteOn(note, vel, age_, ln.s, true, ln.clean);
            if (!wasActive) v.beginBlock(ln.s);
        }
        ln.next = (pick[got - 1] + 1) % std::max(nv, 1);
        // the stacks that gave cards up: their members fan out again over the new count
        for (int k = 0; k < nNotes; ++k)
        {
            int tmp[kVoicesPerLane], c = 0;
            for (int i = 0; i < nv; ++i) if (!taken[i] && (ln.v[i].gate() || ln.sustained[i]) && ln.v[i].note() == notes[k]) tmp[c++] = i;
            for (int t = 0; t < c; ++t) ln.v[tmp[t]].setUnison(t, c, ln.uniDet, ln.uniWidth, false);
        }
    }
    void noteOff(Lane& ln, int note)
    {
        if (ln.voices == 1)
        {
            removeHeld(ln, note);
            excite::Voice& v = ln.v[0];
            if (v.note() != note || !v.gate()) return;
            if (ln.nHeld > 0)                                        // back to the last held note
            {
                const int back = ln.held[ln.nHeld - 1];
                if (ln.legato) v.slideTo(back); else v.noteOn(back, ln.heldVel[ln.nHeld - 1], age_, ln.s, true);   // as it was played
                return;
            }
            if (ln.sustain) { ln.sustained[0] = true; return; }
            v.noteOff();
            return;
        }
        for (int i = 0; i < kVoicesPerLane; ++i)
            if (ln.v[i].gate() && ln.v[i].note() == note)
            {
                if (ln.sustain) ln.sustained[i] = true; else ln.v[i].noteOff();
            }
    }
    static void removeHeld(Lane& ln, int note)
    {
        int k = 0;
        for (int j = 0; j < ln.nHeld; ++j) if (ln.held[j] != note) { ln.heldVel[k] = ln.heldVel[j]; ln.held[k++] = ln.held[j]; }
        ln.nHeld = k;
    }

    double sr_ = 48000.0;
    float bend_ = 0.0f;
    uint32_t age_ = 0;
    int mode_ = 0, split_ = 60, splitFade_ = 0;
    float ext_[kChunk] = {}, sumL_[kChunk] = {}, sumR_[kChunk] = {};
    float laneL_[kLanes][kChunk] = {}, laneR_[kLanes][kChunk] = {};
    float cL_[kChunk] = {}, cR_[kChunk] = {}, dL_[kChunk] = {}, dR_[kChunk] = {}, fxL_[kChunk] = {}, fxR_[kChunk] = {};
    // send knob -> gain: square-root taper (10 % ~ -10 dB, 25 % ~ -6 dB, 50 % ~ -3 dB): linear left the first half weak
    // SWELL knob -> attack: 0 off, then 15 ms .. 1.5 s (log)
    static float swellMs(float pct) { return pct < 0.5f ? 0.0f : 15.0f * std::pow(100.0f, mpc::clamp(pct, 0.0f, 100.0f) * 0.01f); }
    // SEND knob -> gain (v0.6, Eugene: "the later part does little"): the dB spread evenly over the knob, past unity like
    // a mixer's aux send: 10 % -11 dB, 25 % -6.6, ~53 % 0 dB, 75 % +3.8, 100 % +6 dB (the sqrt law it replaces put the
    // whole upper half into 3 dB and topped out at unity, the echoes 4 dB under the dry sound)
    static float sendGain(float pct)
    {
        const float x = mpc::clamp(pct, 0.0f, 100.0f) * 0.01f;
        if (x <= 0.0f) return 0.0f;
        return mpc::dsp::dbToGain(6.0f - 20.0f * std::pow(1.0f - x, 1.6f));
    }
    void fxFilter(int fx, float* L, float* R, int n, bool lo, bool hi)
    {
        float* ch[2] = { L, R };
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
            {
                float x = ch[c][i];
                if (lo) x = fxLo_[fx][c].process(x, mpc::dsp::SVF::Mode::Highpass);
                if (hi) x = fxHi_[fx][c].process(x, mpc::dsp::SVF::Mode::Lowpass);
                ch[c][i] = x;
            }
    }
    mpc::dsp::SVF fxLo_[2][2], fxHi_[2][2];
    excite::BbdChorus chorus_;
    const mpc::Param* ptab_[kLaneParams] = {};
    float wheel_ = 0.0f, aftertouch_ = 0.0f;
    float meter_[kLanes][3] = {}, laneOutMeter_[kLanes] = {}, inMeter_ = 0.0f, chMeter_ = 0.0f, dlMeter_ = 0.0f, caMeter_ = 0.0f, outMeter_ = 0.0f;
    int stateVer_ = 1;                                       // of the state being loaded (beginStateLoad / loadExtraState)
#ifndef EXCITEBBD_DESKTOP
    excite::CpuLog cpu_;                                     // MPC: excitebbd-cpu.txt next to the plugin
#endif
    // what the editor reads (publishLive, end of each process())
    struct Live
    {
        std::atomic<float> wheel{ 0.0f }, at{ 0.0f }, atRamped{ 0.0f }, in{ 0.0f }, ch{ 0.0f }, dl{ 0.0f }, ca{ 0.0f }, out{ 0.0f };
        std::atomic<float> meter[kLanes][3] = {}, laneOut[kLanes] = {}, preTube[kLanes] = {}, ampTube[kLanes] = {};
        std::atomic<int> voices{ 0 };
    } gui_;
    void publishLive()
    {
        float at = aftertouch_, atR = 0.0f; int nv = 0;
        for (auto& ln : lanes_)
            for (auto& v : ln.v)
            {
                nv += v.active();
                if (v.active()) at = std::max(at, v.pressure());
                if (v.gate()) atR = std::max(atR, v.atRamped());
            }
        const auto r = std::memory_order_relaxed;
        gui_.wheel.store(wheel_, r); gui_.at.store(at, r); gui_.atRamped.store(atR, r); gui_.in.store(inMeter_, r);
        gui_.ch.store(chMeter_, r); gui_.dl.store(dlMeter_, r); gui_.ca.store(caMeter_, r); gui_.out.store(outMeter_, r); gui_.voices.store(nv, r);
        for (int l = 0; l < kLanes; ++l)
        {
            gui_.laneOut[l].store(laneOutMeter_[l], r);
            gui_.preTube[l].store(tube_[l].preMeter(), r);
            gui_.ampTube[l].store(tube_[l].ampMeter(), r);
            for (int j = 0; j < 3; ++j) gui_.meter[l][j].store(meter_[l][j], r);
        }
    }
    excite::LaneTube tube_[kLanes];
    int chunkPos_ = 0;
    excite::BbdDelay delay_;
    int chTail_ = 0, dlTail_ = 0, caTail_ = 0;
    excite::Cauldron cauldron_;
    excite::MasterReverb reverb_;
    int rvTail_ = 0;
    float rvL_[kChunk] = {}, rvR_[kChunk] = {};
    float caL_[kChunk] = {}, caR_[kChunk] = {};
    float prevChL_[kChunk] = {}, prevChR_[kChunk] = {}, prevDlL_[kChunk] = {}, prevDlR_[kChunk] = {};   // the returns, one chunk late
    float xySm_[kLanes] = { 1.0f, 1.0f }, kXySm_ = 0.0026f;
    bool xyInit_ = false;

    // ---- presets --------------------------------------------------------------------------------------------------
    void addPrograms();
    int programsLoaded_ = 0;
    int numProgramsLoaded() const { return programsLoaded_; }
    void addProgram(const char* n, std::vector<float> v) { ++programsLoaded_; mpc::Plugin::addProgram(n, std::move(v)); }
};

// Factory presets: text files read at load time (preset_file.h: <plugin folder>/Content/Presets, else
// ~/.local/share/BBrigadier/Presets). Change them without a rebuild; reload the plugin to see them. No files: "Init".
inline void ExciteBBD::addPrograms()
{
    std::vector<float> def((size_t)kNumParams);
    for (int i = 0; i < kNumParams; ++i) def[(size_t)i] = param(i).def;
    const std::string dir = presetfile::findFolder(mpc::pluginFolder());
    std::vector<std::string> files;
    if (!dir.empty()) presetfile::listFiles(dir, files);
    for (const std::string& path : files)
    {
        presetfile::Entry e;
        if (!presetfile::parse(path, e)) continue;
        std::vector<float> v = def;
        for (const auto& kv : e.values)
            for (int i = 0; i < kNumParams; ++i)
                if (param(i).id == kv.first) { v[(size_t)i] = std::clamp(kv.second, param(i).min, param(i).max); break; }
        // Some factory patches use different filters on the desktop. An optional
        // trim overrides only the initial Master value, never recalled host state.
        if constexpr (kHasModels)
            for (const auto& kv : e.values)
                if (kv.first == "master_hq")
                    v[kMaster] = std::clamp(kv.second, param(kMaster).min, param(kMaster).max);
        addProgram(e.name.c_str(), std::move(v));
    }
    if (numProgramsLoaded() == 0) addProgram("Init", def);
}

#ifndef EXCITEBBD_DESKTOP
MPC_PLUGIN_ENTRY(ExciteBBD)
#endif
