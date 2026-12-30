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
        kSmpMix, kSmpFile, kSmpStart, kSmpLen, kSmpKey, kSmpTune,      // (v1.1) EXCITER 1 SAMPLE (voice/sample_player.h)
        kSmp2Mix, kSmp2File, kSmp2Start, kSmp2Len, kSmp2Key, kSmp2Tune, // (v1.1) EXCITER 2 SAMPLE
        kHarm, kHarmRatio,                                             // (v1.2) RESONATOR HARMONICS: FM reader after the loop (voice/harmonics.h)
        kSpill, kSpillLvl,                                             // (v1.2) RESONATOR SPILL: a second body behind the loop (voice/spill.h)
        kFmMix, kFmPunch, kFmDepth, kFmRatio,                                              // (v1.2) EXCITER 1 FM: a two-operator source (voice/fm_strike.h)
        kFmDly, kFmAtt, kFmDec, kFmSus, kFmRel, kFmAmt,                // (v1.2) ENVELOPE 1 > FM: moves HARMONICS and FM DEPTH
        kHam2Mix, kHam2Hard, kHam2Mass, kHam2Pos, kHam2Thud, kHam2ThudHz,   // (v1.2) EXCITER 2 = exciter 1 (Eugene 2026-12-26: all but EXT IN):
        kFm2Mix, kFm2Punch, kFm2Depth, kFm2Ratio,                      // HAMMER, FM and ENVELOPE 2 > FM, in exciter 1's order
        kFm2Dly, kFm2Att, kFm2Dec, kFm2Sus, kFm2Rel, kFm2Amt,
        // (v1.2) MPC skin PAGES: which page a MORE tab shows on the MPC screen (the skin reads them through
        // IndexedEnabling). UI state only: not automatable, hidden from hosts, never read by the sound (isPageParam)
        kPgExc, kPgOut, kPgMod, kPgRes,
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
        kPgFx,                                                         // (v1.2) MPC skin FX MORE page (UI only, see kPgExc)
        kNotice, kCpuLoad,                                             // (v1.2) MPC: first-load notice, live CPU load (UI only, set by the plugin)
        kDice,                                                         // (v1.2) MPC skin DICE / BACK pills: Ready / Roll / Back (UI only)
        kNumParams
    };
    static constexpr int kLanes = 2, kVoicesPerLane = 16;
    static int laneIndex(int lane, int k) { return lane * kLaneParams + k; }
    // preset files beyond the program list (engine/presets.h; the desktop editor's user presets)
    std::vector<float> presetValues(const presetfile::Entry& e) const;
    int writePreset(const char* path, const std::string& name) const;
    void loadPresetValues(const std::vector<float>& v);
    std::vector<float> programValues(int k) const { return k >= 0 && k < (int)programs_.size() ? programs_[(size_t)k].plainValues : std::vector<float>(); }
    bool differsFrom(const std::vector<float>& preset) const;
    // an MPC skin page parameter (UI state: no sound reads it; DICE, routings and hosts leave it alone)
    static constexpr bool isPageParam(int index)
    {
        return index >= kPgFx ? index < kNumParams : index >= 0 && index < 2 * kLaneParams && index % kLaneParams >= kPgExc;
    }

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

    ExciteBBD();

    // ---- lifecycle ------------------------------------------------------------------------------------------------
    void prepare(double sr, int) override;
    void reset() override;

    bool formatValue(int index, float v, std::string& out) override;
    static std::string noteName(int n);

    // ---- state version ----------------------------------------------------------------------------------------------
    // The extra state carries "EBX" + a version. 1 (v0.8): attack times are the real time to full level. A state
    // without it is older: its envelope ATTACK values were written for the old law (full level at 31.9 % of the time
    // shown) and are converted on load - multiplied by kOldAttack - so an old project / preset sounds exactly as it did.
    // The wrapper calls beginStateLoad() before internalLoadState() and endStateLoad() after it (the SDK's own VST2
    // chunk path does not: the MPC has no states from before v0.8)
    static constexpr float kOldAttack = 0.3187689f;          // ln(1.3 / 0.3) / 4.6
    // 2 (v1.1): + the SAMPLE FILE names (the FILE param is an index into the sorted sample folder: a .wav added there
    // shifts it, so a state resolves the name first, the index only when the name is not in the bank)
    void saveExtraState(std::vector<uint8_t>& out) override;
    void loadExtraState(const uint8_t* d, size_t n) override;
    // the SAMPLE FILE parameters (lane A / B x exciter 1 / 2), the bank name an index stands for, and a name's index
    static constexpr int kNumSmpFileParams = 4;
    static int smpFileParam(int j) { return laneIndex(j / 2, j % 2 ? kSmp2File : kSmpFile); }
    static std::string sampleNameAt(float index);
    static int sampleIndexOf(const std::string& name, float current);
    void beginStateLoad() { stateVer_ = 0; }
    void endStateLoad();
    void convertAmpSwitch();                                 // (also from loadExtraState: the MPC needs it)

    // ---- audio ----------------------------------------------------------------------------------------------------
    void process(mpc::ProcessContext& ctx) override;

    // test / tooling access: lane A, card 0
    double debugClock() const { return lanes_[0].v[0].debugClock(); }
    float debugFc() const { for (auto& v : lanes_[0].v) if (v.active()) return v.debugFc(0); return -1; }
    int debugPlan() const { return lanes_[0].plan.n; }
    double debugShelfDb() const { for (auto& v : lanes_[0].v) if (v.active()) return v.debugShelfDb(); return -2.0; }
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
    // < DICE > (engine/dice.h), shared by the desktop editor and the MPC skin
    bool diceKeeps(int id) const;                          // never rolled, never restored by Back
    void diceRoll(std::vector<float>& norm, uint32_t& rng) const;   // every param's normalised value in, the roll out
    void diceAudible(std::vector<float>& norm, uint32_t& rng) const;    // (diceRoll) the audible-path rules
    struct DiceSpec { double p[3][32]; };                  // a note's harmonics (C3 / C4 / C5) through the lane
    static double diceF0(int n);
    static DiceSpec diceSaw();
    static float diceLevelDb(const DiceSpec& s);           // A-weighted, against the bare saw
    template <class F> static void diceBand(DiceSpec& s, const F& loHi);
    static void diceFilter(DiceSpec& s, const excite::FltSet& f);
    void diceChain(const std::vector<float>& norm, int lane, float lv[3]) const;   // the lane's level after each stage
    void diceChainAt(const std::vector<float>& norm, int lane, const float* off, float lv[3]) const;   // (routing offsets)
    static constexpr int kDiceTries = 8;
    static inline float diceStageDb = -15.0f, diceTotalDb = -25.0f;   // (tuned with render dicesurvey: DICE_STAGE= DICE_TOTAL=)
    // a roll history: [0] = the patch before the first roll, then each roll; Back walks down, a roll after Back
    // drops the rolls above it
    struct DiceHistory
    {
        static constexpr size_t kMax = 32;
        std::vector<std::vector<float>> rolls;
        int pos = -1;
        uint32_t rng = 0x51A7E29Du;
    };
#if !defined(EXCITEBBD_DESKTOP) || defined(EXCITEBBD_MPC_DSP)      // the MPC, and render_mpc's tests of it
    void diceTick();                                       // (cpu_log's worker, uiTick) the skin's DICE / BACK pills
    DiceHistory diceHist_;                                 // (worker only)
#endif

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
    void addLaneParams(int l);
    static mpc::Param pageParam(const char* id, const char* name, std::initializer_list<const char*> pages);

    static int stagesOf(int choice) { return 64 << mpc::clamp(choice, 0, 6); }

    // the panel from plain parameter values (lane-local index): per block for the lane, and per control step for a
    // card whose routings modulate its own copy
    static void fillLane(excite::LaneSet& s, const float* p);
    // can a routing target this lane parameter? continuous knobs that a card reads (not the sends: those are per lane)
    bool mappable(int k) const;

    void readLane(int l);

    void renderVoices(int pos, int n);

    // ---- MIDI -> lanes -----------------------------------------------------------------------------------------------
    bool laneGets(int l, int note, int ch) const;
    void handleMidi(const mpc::MidiEvent& e);
    void noteOn(Lane& ln, int note, int vel);
    // UNISON (poly): the note takes a stack of cards. Fixed (2 / 4 / 8): that many (at most the lane's voices), stealing
    // whole stacks when short (the oldest; KEEP LOW spares the lowest note). DYNAMIC: the lane's cards shared between the
    // held notes, voices / notes each (at least 1): a new note takes free cards first, then cards from the biggest
    // stacks. A released note's cards are not handed back to the notes still held (that would start new attacks
    // inside a sounding note); the next note gets them.
    void noteOnUnison(Lane& ln, int note, int vel);
    void noteOff(Lane& ln, int note);
    static void removeHeld(Lane& ln, int note);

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
    void fxFilter(int fx, float* L, float* R, int n, bool lo, bool hi);
    mpc::dsp::SVF fxLo_[2][2], fxHi_[2][2];
    excite::BbdChorus chorus_;
    const mpc::Param* ptab_[kLaneParams] = {};
    float wheel_ = 0.0f, aftertouch_ = 0.0f;
    float meter_[kLanes][3] = {}, laneOutMeter_[kLanes] = {}, inMeter_ = 0.0f, chMeter_ = 0.0f, dlMeter_ = 0.0f, caMeter_ = 0.0f, outMeter_ = 0.0f;
    int stateVer_ = 1;                                       // of the state being loaded (beginStateLoad / loadExtraState)
#ifndef EXCITEBBD_DESKTOP
    excite::CpuLog cpu_;                                     // MPC: excitebbd-cpu.txt next to the plugin
    void uiTick(int peakPm);                                 // its worker, every 100 ms: kCpuLoad, kNotice
    float loadShown_ = 0.0f;                                 // (worker only)
    int noticeSeen_ = -1;                                    // the flag file: -1 not looked yet, 0 absent, 1 there
#endif
    // what the editor reads (publishLive, end of each process())
    struct Live
    {
        std::atomic<float> wheel{ 0.0f }, at{ 0.0f }, atRamped{ 0.0f }, in{ 0.0f }, ch{ 0.0f }, dl{ 0.0f }, ca{ 0.0f }, out{ 0.0f };
        std::atomic<float> meter[kLanes][3] = {}, laneOut[kLanes] = {}, preTube[kLanes] = {}, ampTube[kLanes] = {};
        std::atomic<int> voices{ 0 };
    } gui_;
    void publishLive();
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

// the class's long member functions, one file per area
#include "engine/params.h"
#include "engine/format.h"
#include "engine/state.h"
#include "engine/presets.h"
#include "engine/panel.h"
#include "engine/notes.h"
#include "engine/process.h"
#include "engine/dice.h"

#ifndef EXCITEBBD_DESKTOP
MPC_PLUGIN_ENTRY(ExciteBBD)
#endif
