// editor_bind.h - the editor's layout (sections in signal-flow order) and its binding to the engine. Shared by the CLAP
// wrapper and tools/editor_png (headless screenshots). Include after ExciteBBD.cpp.
#pragma once
#include "user_presets.h"
#include "editor.h"

namespace ebui {

// lane sections: lane-local ids (the editor shows the lane picked in its tabs)
inline std::vector<Section> excSections()
{
    using E = ExciteBBD;
    using namespace excite;
    auto exc = [](const char* t, Rgb c, std::vector<int> ids, int row, int en) { return Section{ t, c, std::move(ids), row, en }; };
    // FILTER x: page 0 the main four (with the MODEL), page 1 the rest (group 2x); the title names the model. The
    // filter envelope's amount sits with its envelope (ENVELOPE x, FILTER page)
    auto flt = [](int x, int pg, int en, int) {
        Section s{ x ? "FILTER 2 \u00b7 " : "FILTER 1 \u00b7 ", { 0.55, 0.82, 0.40 }, {}, x, en };
        s.ids = pg == 0 ? std::vector<int>{ E::fp(x, kFCut), E::fp(x, kFRes), E::fm(x), E::fp(x, kFMode) }
                        : std::vector<int>{ E::fp(x, kFKey), E::fp(x, kFVel), E::fp(x, kFDrive), E::fp(x, kFAcc) };
        s.group = 2 * x; s.gpage = pg; s.gtabs = "MAIN|MORE"; s.titleId = E::fm(x);
        return s;
    };
    // OUTPUT: level / pan / dry-wet, and the OUTPUT FILTER (after the resonator) on its pages (group 4)
    auto out = [](int pg) {
        Section s{ "OUTPUT", { 0.92, 0.42, 0.45 }, {}, 2 };
        static const int kOrder[] = { 3, 4, 1, 2, 0 };            // tabs in signal-flow order (Eugene): ENV, AMP, FILTER, MORE, MIX
        switch (kOrder[pg])
        {
            case 0: s.ids = { E::kMix, E::kPan, E::kLevel }; break;
            case 1: s.ids = { E::fp(2, kFCut), E::fp(2, kFRes), E::fm(2), E::fp(2, kFMode) }; break;
            case 2: s.ids = { E::fp(2, kFKey), E::fp(2, kFVel), E::fp(2, kFDrive), E::fp(2, kFAcc) }; break;
            case 3: s.ids = { E::fp(2, kFDly), E::fp(2, kFAtt), E::fp(2, kFDec), E::fp(2, kFSus), E::fp(2, kFRel), E::fp(2, kFEnv) }; s.faders = true; break;
            default: s.ids = { E::kAmpDelay, E::kAmpAttack, E::kAmpDecay, E::kAmpSustain, E::kAmpRelease, E::kAmpAmt }; s.faders = true; break;
        }
        s.group = 4; s.gpage = pg; s.gtabs = "ENV|AMP|FILTER|MORE|MIX";
        return s;
    };
    // ENVELOPE x as faders: page 0 the amp envelope (+ velocity), page 1 the filter envelope (+ its amount)
    auto env = [](int x, int pg, int en, int) {
        Section s{ x ? "ENVELOPE 2" : "ENVELOPE 1", { 0.92, 0.80, 0.30 }, {}, x, en };
        if (pg == 0) s.ids = x ? std::vector<int>{ E::kEnv2Delay, E::kEnv2Attack, E::kEnv2Decay, E::kEnv2Sustain, E::kEnv2Release, E::kEnv2Vel }
                               : std::vector<int>{ E::kEnvDelay, E::kEnvAttack, E::kEnvDecay, E::kEnvSustain, E::kEnvRelease, E::kEnvVel };
        else if (pg == 2) s.ids = x ? std::vector<int>{ E::kFm2Dly, E::kFm2Att, E::kFm2Dec, E::kFm2Sus, E::kFm2Rel, E::kFm2Amt }
                                    : std::vector<int>{ E::kFmDly, E::kFmAtt, E::kFmDec, E::kFmSus, E::kFmRel, E::kFmAmt };   // (v1.2: the depth of the FM, Eugene; ENVELOPE 1's moves HARMONICS too)
        else s.ids = { E::fp(x, kFDly), E::fp(x, kFAtt), E::fp(x, kFDec), E::fp(x, kFSus), E::fp(x, kFRel), E::fp(x, kFEnv) };
        s.faders = true; s.group = 2 * x + 1; s.gpage = pg; s.gtabs = "AMP|FILTER|FM";
        return s;
    };
    auto blender = [] {
        Section s{ "BLENDER", { 0.93, 0.62, 0.25 }, { E::kExcLevel, E::kEx2Level, E::kHeat, E::kColor }, 0 };
        s.faders = true; s.rowSpan = 2;
        return s;
    };
    auto bbdIn = [] {
        Section s{ "BBD IN", { 0.93, 0.62, 0.25 }, {}, 2 };
        s.meterOnly = 2; s.meterLabel = "IN"; s.minWidth = 88.0;
        return s;
    };
    // ASSIGN: how cards are given out (page 0), UNISON stacks (page 1); group 5
    auto assign = [](int pg) {
        Section s{ "ASSIGN", { 0.55, 0.60, 0.70 }, {}, 3 };
        s.ids = pg == 0 ? std::vector<int>{ E::kAssign, E::kSteal, E::kKeepLow } : std::vector<int>{ E::kUnison, E::kUniDetune, E::kUniWidth };
        s.group = 5; s.gpage = pg; s.gtabs = "CARDS|UNISON";
        return s;
    };
    // BBD DELAY (FX page, absolute ids; group 6): ECHO, MODE, VCA (duck/swell), CHIP (v1.0 chip bench)
    auto dly = [](int pg) {
        Section s{ "BBD DELAY", { 0.40, 0.55, 0.95 }, {}, 1, E::kDlOn, 1 };
        switch (pg)
        {
            case 0: s.ids = { E::kDlOn, E::kDlLow, E::kDlHigh, E::kDlSync, E::kDlTime, E::kDlDiv, E::kDlFb, E::kDlTone, E::kDlMod, E::kDlPing, E::kDlRet }; break;
            case 1: s.ids = { E::kDlMode, E::kDlTaps, E::kDlSpread, E::kDlRamp, E::kDlSlap }; break;
            case 2: s.ids = { E::kDlDuck, E::kDlDuckRel, E::kDlSwell }; break;
            default: s.ids = { E::kDlChip, E::kDlStages, E::kDlComp, E::kDlBleed }; break;
        }
        s.group = 6; s.gpage = pg; s.gtabs = "ECHO|MODE|VCA|CHIP";
        return s;
    };
    // BBD RESONATOR (lane page, group 10): MAIN = 8 core loop controls (Hiss moved to CHIP), CHIP = silicon bench,
    // LAB = what reshapes the overtones, TUBE = 9-control cascaded Preamp (with live VU gauge + 3-band EQ) & Power Amp / Edison Bulb stage!
    auto resPage = [](int pg) {
        Section s{ "BBD RESONATOR", { 0.25, 0.80, 0.78 }, {}, 2 };
        if (pg == 0)      s.ids = { E::kInCut, E::kResTune, E::kResFine, E::kFeedback, E::kFbTrack, E::kPolarity, E::kStages, E::kRelDamp };
        else if (pg == 1) s.ids = { E::kBbdChip, E::kStages, E::kBbdComp, E::kBbdBleed, E::kHiss };
        else if (pg == 2) s.ids = { E::kStiff, E::kSpill, E::kSpillLvl, E::kHarm, E::kHarmRatio };   // LAB (v1.2, Eugene's "chip lab"): what reshapes the overtones (Brightness is off the panel: still a param, 10 factory presets use it)
        else              s.ids = { E::kPreTube, E::kPreDrive, E::kTubeBass, E::kTubeMid, E::kTubeTreble, E::kAmpTube, E::kAmpDrive, E::kTubePres, E::kTubeSag };
        s.group = 10; s.gpage = pg; s.gtabs = "MAIN|CHIP|LAB|TUBE";
        return s;
    };
    // BBD CHORUS (FX page, group 11): MAIN = chorus controls, CHIP = v1.0 BBD chip bench
    auto chPage = [](int pg) {
        Section s{ "BBD CHORUS", { 0.30, 0.78, 0.85 }, {}, 0, E::kChOn, 1 };
        s.ids = pg == 0 ? std::vector<int>{ E::kChOn, E::kChLow, E::kChHigh, E::kChRate, E::kChDepth, E::kChTime, E::kChFb, E::kChRet }
                        : std::vector<int>{ E::kChChip, E::kChStages, E::kChComp, E::kChBleed };
        s.group = 11; s.gpage = pg; s.gtabs = "MAIN|CHIP";
        return s;
    };
    // CAULDRON (FX page, group 9): BOIL = the grains, MORE = pitch / spread / colour / return + its own sends,
    // HARMONY = the three BBD shifter voices
    auto caPage = [](int pg) {
        Section s{ "CAULDRON", { 0.32, 0.84, 0.78 }, {}, 2, E::kCaOn, 1 };
        s.ids = pg == 0 ? std::vector<int>{ E::kCaOn, E::kCaLid, E::kCaDepth, E::kCaSize, E::kCaRate, E::kCaSoft }
              : pg == 1 ? std::vector<int>{ E::kCaPitch, E::kCaSpread, E::kCaColour, E::kCaRet, E::kCaToCh, E::kCaToDl }
                        : std::vector<int>{ E::kCaHMode, E::kCaV1, E::kCaV2, E::kCaV3, E::kCaHarm, E::kCaMotion };
        s.group = 9; s.gpage = pg; s.gtabs = "BOIL|MORE|HARMONY";   // (6 cells each: the box keeps its width)
        return s;
    };
    // EXCITER x: OSC = on/off valve + oscillator & noise (page 0); WAVE = on/off + shape + WARP / SYNC / FOLD (page 1);
    // GRAIN = granular stage (page 2); EXCITER 1 also has EXT (page 3: Ext In gauge + room for future ext controls). Groups 7 / 8
    auto exPage = [&](int x, int pg) {
        Section s = x == 0 ? exc("EXCITER 1", { 0.93, 0.62, 0.25 }, {}, 0, E::kEx1On) : exc("EXCITER 2", { 0.95, 0.50, 0.30 }, {}, 1, E::kEx2On);
        if (x == 0) s.ids = pg == 0 ? std::vector<int>{ E::kEx1On, E::kExcShape, E::kExcTune, E::kExcFine, E::kExcNoise, E::kNoiseRate }
                          : pg == 1 ? std::vector<int>{ E::kEx1On, E::kExcShape, E::kExWarp, E::kExSync, E::kExFold }
                          : pg == 2 ? std::vector<int>{ E::kGrMix, E::kGrSize, E::kGrDens, E::kGrSpread, E::kGrPitch, E::kGrFreeze }
                          : pg == 3 ? std::vector<int>{ E::kExcExt }
                          : pg == 6 ? std::vector<int>{ E::kFmMix, E::kFmPunch, E::kFmDepth, E::kFmRatio }   // (v1.2 FM, its own depth / ratio: shared with the LAB's was weird, Eugene)
                          : pg == 5 ? std::vector<int>{ E::kSmpMix, E::kSmpFile, E::kSmpStart, E::kSmpLen, E::kSmpKey, E::kSmpTune }   // (SAMPLE, Eugene 2026-12-13)
                                    : std::vector<int>{ E::kHamMix, E::kHamHard, E::kHamMass, E::kHamPos, E::kHamThud, E::kHamThudHz };   // (v1.1 HAMMER, Eugene 2026-12-13)
        else s.ids = pg == 0 ? std::vector<int>{ E::kEx2On, E::kEx2Shape, E::kEx2Tune, E::kEx2Fine, E::kEx2Noise, E::kEx2NoiseRate }
                             : pg == 1 ? std::vector<int>{ E::kEx2On, E::kEx2Shape, E::kEx2Warp, E::kEx2Sync, E::kEx2Fold }
                             : pg == 5 ? std::vector<int>{ E::kFm2Mix, E::kFm2Punch, E::kFm2Depth, E::kFm2Ratio }
                             : pg == 3 ? std::vector<int>{ E::kHam2Mix, E::kHam2Hard, E::kHam2Mass, E::kHam2Pos, E::kHam2Thud, E::kHam2ThudHz }
                             : pg == 4 ? std::vector<int>{ E::kSmp2Mix, E::kSmp2File, E::kSmp2Start, E::kSmp2Len, E::kSmp2Key, E::kSmp2Tune }
                                       : std::vector<int>{ E::kGr2Mix, E::kGr2Size, E::kGr2Dens, E::kGr2Spread, E::kGr2Pitch, E::kGr2Freeze };   // (GRAIN 2, Eugene 2026-12-10)
        if (x == 0 && pg == 3) { s.meterRight = 3; s.meterLabel = "IN"; }   // the audio input arriving (before EXT IN), beside EXT IN
        s.group = 7 + x; s.gpage = pg; s.gtabs = x == 0 ? "OSC|WAVE|GRAIN|EXT|HAMMER|SAMPLE|FM" : "OSC|WAVE|GRAIN|HAMMER|SAMPLE|FM";
        return s;
    };
    std::vector<Section> v = {
        // each exciter: EXCITER -> ENVELOPE (AMP / FILTER) -> FILTER (2 pages) ... both rows lead into the BLENDER
        exPage(0, 0), exPage(0, 1), exPage(0, 2), exPage(0, 3), exPage(0, 4), exPage(0, 5), exPage(0, 6),
        env(0, 0, E::kEx1On, 2), env(0, 1, E::kEx1On, 3), env(0, 2, E::kEx1On, 3), flt(0, 0, E::kEx1On, 0), flt(0, 1, E::kEx1On, 1),
        exPage(1, 0), exPage(1, 1), exPage(1, 2), exPage(1, 3), exPage(1, 4), exPage(1, 5),
        env(1, 0, E::kEx2On, 6), env(1, 1, E::kEx2On, 7), env(1, 2, E::kEx2On, 7), flt(1, 0, E::kEx2On, 4), flt(1, 1, E::kEx2On, 5),
        blender(),
        bbdIn(),
        resPage(0), resPage(1), resPage(2), resPage(3),
        { "FEEDBACK",      { 0.35, 0.60, 0.95 }, { E::kFbCut, E::kDrive }, 2 },
        out(0), out(1), out(2), out(3), out(4),
        { "MODULATION",    { 0.70, 0.50, 0.95 }, { kSrcId(1), E::kLfoRate, kSrcId(2), E::kLfo2Rate, kSrcGrid }, 3 },
        { "VOICES",        { 0.65, 0.67, 0.72 }, { E::kVoices, E::kAnalog, E::kDetune, E::kSpread, E::kSpreadMode, E::kGlide, E::kLegato, E::kBendRange }, 3 },
        assign(0), assign(1),
        // FX page (absolute ids): the shared BBD chorus, BBD delay, and CAULDRON, plus each lane's sends. Box titles /
        // rows are what the Steamworks / Steampunk layout and pipes key on (editor.h): keep them. Signal flow since
        // 2026-12-09: lanes -> CAULDRON (an INSERT: "Cauldron Mix") -> its RETURN + its own sends -> chorus / delay;
        // chorus / delay returns can feed it back. Digital skin: drawFxRouting() draws exactly that.
        { "LANE A SENDS",  { 0.93, 0.62, 0.25 }, { E::laneIndex(0, E::kSendCh), E::laneIndex(0, E::kSendDl), E::laneIndex(0, E::kSendCa) }, 0, -1, 1 },
        chPage(0), chPage(1),
        { "CHORUS OUT",    { 0.55, 0.60, 0.70 }, { E::kChToDl, E::kChToCa }, 0, -1, 1 },
        { "LANE B SENDS",  { 0.93, 0.62, 0.25 }, { E::laneIndex(1, E::kSendCh), E::laneIndex(1, E::kSendDl), E::laneIndex(1, E::kSendCa) }, 1, -1, 1 },
        dly(0), dly(1), dly(2), dly(3),
        { "DELAY OUT",     { 0.95, 0.56, 0.22 }, { E::kDlToCa }, 1, -1, 1 },
        { "FLAME",         { 0.96, 0.50, 0.18 }, { E::kCaFlame }, 2, E::kCaOn, 1, -1, false, -1, 0, nullptr, 1, -1, -1, nullptr, false, 112.0, true },
        caPage(0), caPage(1), caPage(2),
    };
    // MASTER FX page (page 2, absolute ids): MASTER REVERB + XY MORPH pad
    {
        Section s{ "REVERB", { 0.48, 0.76, 0.92 }, { E::kRvOn, E::kRvEngine, E::kRvSize, E::kRvDecay, E::kRvTone, E::kRvPre, E::kRvAmt }, 0, E::kRvOn, 2 };
        s.minWidth = 640.0;
        v.push_back(s);
    }
    {
        Section s{ "XY", { 0.93, 0.62, 0.25 }, { E::kXyX, E::kXyY }, 1, -1, 2 };
        s.xyPad = true; s.minWidth = 460.0;
        v.push_back(s);
    }
    // MOD page (page 3, lane-local): the LFOs, then the routings - the patchbay as a list (source, depth; the target in the title)
    static const char* const kSlotTitle[] = { "1 > ", "2 > ", "3 > ", "4 > ", "5 > ", "6 > ", "7 > ", "8 > ",
                                              "9 > ", "10 > ", "11 > ", "12 > ", "13 > ", "14 > ", "15 > ", "16 > " };
    v.push_back({ "LFO 1", { 0.70, 0.50, 0.95 }, { E::kLfoShape, E::kLfoRate, E::kLfoMode, E::kLfoDiv, E::kLfoPitch, E::kLfoFbCut }, 0, -1, 3 });
    v.push_back({ "LFO 2", { 0.95, 0.45, 0.75 }, { E::kLfo2Shape, E::kLfo2Rate, E::kLfo2Mode, E::kLfo2Div }, 0, -1, 3 });
    { Section s{ "ENV 1",      { 0.92, 0.80, 0.30 }, { E::kEnvPitch }, 0, -1, 3 }; s.minWidth = 148.0; v.push_back(s); }
    { Section s{ "AFTERTOUCH", { 0.95, 0.40, 0.38 }, { E::kAtRamp },   0, -1, 3 }; s.minWidth = 186.0; v.push_back(s); }   // the Aftertouch / Pressure source
    for (int m = 0; m < excite::kModSlots; ++m)
    {
        Section s{ kSlotTitle[m], { 0.55, 0.60, 0.70 }, { E::modSrc(m), E::modDep(m) }, 1 + m / 6, -1, 3, E::modDst(m) };
        s.slot = true;
        v.push_back(s);
    }
    return v;
}
inline Frame excFrame()
{
    Frame f;
    f.lanes = ExciteBBD::kLanes; f.laneParams = ExciteBBD::kLaneParams; f.voicesId = ExciteBBD::kVoices; f.laneMuteId = ExciteBBD::kLaneMute;
    f.headerIds = { ExciteBBD::kMode, ExciteBBD::kSplit, ExciteBBD::kSplitFade, ExciteBBD::kMaster, ExciteBBD::kSkin, ExciteBBD::kQuality };
    f.modeId = ExciteBBD::kMode; f.splitId = ExciteBBD::kSplit; f.splitFadeId = ExciteBBD::kSplitFade;
    f.qualityId = ExciteBBD::kQuality; f.skinId = ExciteBBD::kSkin;
    f.feedbackId = ExciteBBD::kFeedback; f.stagesId = ExciteBBD::kStages;
    f.chStagesId = ExciteBBD::kChStages; f.dlStagesId = ExciteBBD::kDlStages;
    f.heatId = ExciteBBD::kHeat; f.colorId = ExciteBBD::kColor; f.extInId = ExciteBBD::kExcExt;
    f.preDriveId = ExciteBBD::kPreDrive; f.ampDriveId = ExciteBBD::kAmpDrive;
    f.caFlameId = ExciteBBD::kCaFlame; f.caDepthId = ExciteBBD::kCaDepth;
    f.caLidId = ExciteBBD::kCaLid; f.caOnId = ExciteBBD::kCaOn;
    {   // the delay MODE's own settings dim in the other modes (Echo 0, Multi-Tap 1, Pitch Ramp 2, Slap 3); SLAP has its
        // own time and no feedback, so Sync / Time / Div / Fb / Tone rest there
        using E = ExciteBBD; const unsigned notSlap = 0x7u;
        f.activeIn = { { E::kDlTaps, E::kDlMode, 0x2u }, { E::kDlSpread, E::kDlMode, 0x2u }, { E::kDlRamp, E::kDlMode, 0x4u },
                       { E::kDlSlap, E::kDlMode, 0x8u }, { E::kDlSync, E::kDlMode, notSlap }, { E::kDlTime, E::kDlMode, notSlap },
                       { E::kDlDiv, E::kDlMode, notSlap }, { E::kDlFb, E::kDlMode, notSlap }, { E::kDlTone, E::kDlMode, notSlap } };
    }
    f.pages = { { "LANE FX", false }, { "MASTER", false }, { "MOD", true } };
    // < DICE >: what a roll changes is the engine's (src/engine/dice.h, shared with the MPC skin)
    f.modFirst = ExciteBBD::kMod0; f.modEnd = ExciteBBD::kModEnd;
    f.swaps = { { ExciteBBD::kLfoRate, ExciteBBD::kLfoDiv, ExciteBBD::kLfoMode, 2 }, { ExciteBBD::kLfo2Rate, ExciteBBD::kLfo2Div, ExciteBBD::kLfo2Mode, 2 } };
    f.faderMeters = { { ExciteBBD::kExcLevel, 0 }, { ExciteBBD::kEx2Level, 1 } };
    f.srcModes = { { excite::kSrcLfo1, ExciteBBD::kLfoMode }, { excite::kSrcLfo2, ExciteBBD::kLfo2Mode } };
    f.gridSources = { excite::kSrcEnv1, excite::kSrcEnv2, excite::kSrcVel, excite::kSrcKey, excite::kSrcWheel, excite::kSrcAt, excite::kSrcRnd };
    return f;
}

// The engine's view for the editor. setNorm / gesture / setProgram are given by the caller (the CLAP wrapper reports
// them to the host; the PNG tool just writes the engine).
inline EditorHost bindEngine(ExciteBBD* e, std::function<void(int, float)> setNorm, std::function<void(int, bool)> gesture,
                             std::function<int()> program, std::function<void(int)> setProgram,
                             UserPresets* up = nullptr, std::function<void(UserPresets::Item)> loadUser = {})
{
    EditorHost h;
    h.numParams = [e] { return e->numParams(); };
    h.getNorm = [e](int i) { return e->getNormalised(i); };
    h.setNorm = setNorm;
    h.gesture = gesture;
    // routings: slot m of a lane holds (source, target, depth) as parameters, so the host records what the editor does
    using E = ExciteBBD;
    auto slotOf = [e](int lane, int src, int k) {
        for (int m = 0; m < excite::kModSlots; ++m)
            if ((int)std::lround(e->get(E::laneIndex(lane, E::modSrc(m)))) == src && (int)std::lround(e->get(E::laneIndex(lane, E::modDst(m)))) == k) return m;
        return -1;
    };
    h.mappable = [e](int k) { return e->canMap(k); };
    h.diceKeeps = [e](int i) { return e->diceKeeps(i); };
    h.diceRoll = [e](std::vector<float>& v, uint32_t& rng) { e->diceRoll(v, rng); };
    h.modDepth = [e, slotOf](int lane, int src, int k) {
        const int m = slotOf(lane, src, k);
        return m < 0 ? NAN : e->get(E::laneIndex(lane, E::modDep(m))) * 0.01f;
    };
    h.setModDepth = [e, slotOf, setNorm, gesture](int lane, int src, int k, float d, int phase) {
        int m = slotOf(lane, src, k);
        if (m < 0 && (phase == 0))
            for (int j = 0; j < excite::kModSlots && m < 0; ++j) if ((int)std::lround(e->get(E::laneIndex(lane, E::modSrc(j)))) == 0) m = j;
        if (m < 0) return;
        const int is = E::laneIndex(lane, E::modSrc(m)), it = E::laneIndex(lane, E::modDst(m)), id = E::laneIndex(lane, E::modDep(m));
        auto put = [e, &setNorm](int i, float plain) { setNorm(i, e->param(i).toNormalised(plain)); };
        if (phase == 0 || phase == 3) { gesture(is, true); gesture(it, true); gesture(id, true); }
        if (phase == 0) { put(is, (float)src); put(it, (float)k); }
        if (phase <= 1) put(id, d * 100.0f);
        if (phase == 3) { put(is, 0.0f); put(it, -1.0f); put(id, 0.0f); }
        if (phase >= 2) { gesture(is, false); gesture(it, false); gesture(id, false); }
    };
    h.meter = [e](int lane, int which) { return e->liveMeter(lane, which); };
    h.activeVoices = [e] { return e->activeVoices(); };
    h.srcLevel = [e](int src) {
        if (src == excite::kSrcWheel) return e->liveWheel();
        if (src == excite::kSrcAt) return std::max(e->liveAftertouchRamped(), e->activeVoices() ? 0.0f : e->liveAftertouch());   // what the routings get
        return (float)NAN;
    };
    h.modSrcName = [](int src) { return std::string(excite::kModSrcNames[std::clamp(src, 0, excite::kNumModSrc - 1)]); };
    h.text = [e](int i, float n) {
        const mpc::Param& q = e->param(i);
        const float plain = q.toPlain(n);
        std::string t;
        if (!e->formatValue(i, plain, t)) { t = q.display(plain); if (!q.unit.empty()) t += " " + q.unit; }
        return t;
    };
    h.name = [e](int i) { return e->param(i).name; };
    h.steps = [e](int i) {
        const mpc::Param& q = e->param(i);
        switch (q.kind)
        {
            case mpc::Param::Kind::Bool: return 2;
            case mpc::Param::Kind::Choice: return (int)q.choices.size();
            case mpc::Param::Kind::Int: return (int)(q.max - q.min) + 1;
            default: return 0;
        }
    };
    h.defNorm = [e](int i) { return e->param(i).toNormalised(e->param(i).def); };
    h.bipolar = [e](int i) { const mpc::Param& q = e->param(i); return q.min < 0.0f && q.max > 0.0f; };
    h.isPercent = [e](int i) {
        if (i == E::kDlSwell) return false;
        if (i < 2 * E::kLaneParams)
        {
            const int k = i % E::kLaneParams;
            if (k == E::kRelDamp) return false;
            if (k == E::kTubeBass || k == E::kTubeMid || k == E::kTubeTreble) return true; // red spoked valves for 3-band EQ
        }
        return e->param(i).unit == "%";
    };
    h.modSlotSrc = [e](int lane, int slot) {
        if (slot < 0 || slot >= excite::kModSlots) return 0;
        return (int)std::lround(e->get(E::laneIndex(lane, E::modSrc(slot))));
    };
    if (up)
    {   // factory presets, then the user's own (user_presets.h: the host's PRESET parameter knows only the factory ones)
        const int nf = e->numPrograms();
        up->scan();
        h.numPrograms = [up, nf] { return nf + up->count(); };
        h.programName = [e, up, nf](int k) { return k < nf ? std::string(e->programName(k)) : up->item(k - nf).name; };
        h.program = [up, nf, program] { const int u = up->currentIndex(); return u >= 0 ? nf + u : up->current().name.empty() ? program() : -1; };
        h.setProgram = [up, nf, setProgram, loadUser](int k) {
            if (k < nf) { up->clear(); setProgram(k); return; }
            const UserPresets::Item it = up->item(k - nf);
            if (!it.path.empty() && loadUser) loadUser(it);
        };
        h.isUserProgram = [nf](int k) { return k >= nf; };
        h.presetShown = [e, up, program] { const std::string u = up->current().name; return u.empty() ? std::string(e->programName(program())) : u; };
        h.presetModified = [e, up, program] { return up->modified(*e, program()); };
        h.rescanPresets = [up] { up->scan(); };
        h.suggestName = [e, up, program] { return up->suggest(e->programName(program())); };
        h.userFolder = [] { return UserPresets::folder(); };
        h.savePreset = [e, up](const std::string& n, bool replace) { return (int)up->save(*e, n, replace); };
    }
    else
    {
        h.numPrograms = [e] { return e->numPrograms(); };
        h.programName = [e](int k) { return std::string(e->programName(k)); };
        h.program = std::move(program);
        h.setProgram = std::move(setProgram);
    }
    return h;
}

} // namespace ebui
