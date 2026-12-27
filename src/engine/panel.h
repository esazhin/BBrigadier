// engine/panel.h - ExciteBBD: the panel: plain parameter values -> excite::LaneSet, what a routing may target, reading a lane per block
// Included by ExciteBBD.cpp after the class (one translation unit: the MPC build compiles src/*.cpp only).
// SPDX-License-Identifier: MIT
#pragma once

// the panel from plain parameter values (lane-local index): per block for the lane, and per control step for a
// card whose routings modulate its own copy
inline void ExciteBBD::fillLane(excite::LaneSet& s, const float* p)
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
    s.stiff = g(kStiff) * 0.01f; s.bright = g(kBright) * 0.01f; s.harm = g(kHarm) * 0.01f; s.harmRatio = gi(kHarmRatio);
    s.spill = g(kSpill) * 0.01f; s.spillLvl = g(kSpillLvl) * 0.01f;
    for (int x = 0; x < 2; ++x)
    {   // FM and HAMMER: exciter 2's in exciter 1's order
        const int o = x * (kFm2Mix - kFmMix), h = x * (kHam2Mix - kHamMix);
        excite::FmSet& f = s.fm[x]; excite::HamSet& m = s.ham[x];
        f.mix = g(kFmMix + o) * 0.01f; f.punch = g(kFmPunch + o) * 0.03f; f.depth = g(kFmDepth + o) * 0.01f; f.ratio = gi(kFmRatio + o);
        f.dly = g(kFmDly + o); f.att = g(kFmAtt + o); f.dec = g(kFmDec + o); f.sus = g(kFmSus + o) * 0.01f; f.rel = g(kFmRel + o); f.amt = g(kFmAmt + o) * 0.01f;
        m.mix = g(kHamMix + h) * 0.01f; m.hard = g(kHamHard + h) * 0.01f; m.mass = g(kHamMass + h) * 0.01f;
        m.pos = g(kHamPos + h) * 0.01f; m.thud = g(kHamThud + h) * 0.01f; m.thudHz = g(kHamThudHz + h);
    }
    for (int x = 0; x < 2; ++x)
    {   // SAMPLE exciter: the file by its index in the bank (none: off)
        const int o = x * (kSmp2Mix - kSmpMix);
        excite::SmpSet& m = s.smp[x];
        const auto& bank = excite::sampleBank().s;
        const int fi = gi(kSmpFile + o);
        m.data = fi >= 0 && fi < (int)bank.size() ? &bank[(size_t)fi] : nullptr;
        m.mix = m.data ? g(kSmpMix + o) * 0.01f : 0.0f;
        m.start = g(kSmpStart + o) * 0.01f;
        m.len = g(kSmpLen + o) >= 1999.5f ? -1.0f : g(kSmpLen + o) * 0.001f;
        m.key = g(kSmpKey + o) * 0.01f; m.tune = g(kSmpTune + o);
    }
    s.hiss = g(kHiss) * 0.01f; s.relDamp = g(kRelDamp) * 0.01f;
    s.fbCut = g(kFbCut); s.drive = g(kDrive) * 0.01f;
    s.mix = g(kMix) * 0.01f; s.pan = g(kPan) * 0.01f; s.level = mpc::dsp::dbToGain(g(kLevel));
    s.lfoShape = gi(kLfoShape); s.lfoRate = g(kLfoRate); s.lfoPitch = g(kLfoPitch); s.lfoFbCut = g(kLfoFbCut) * 0.01f;
    s.lfo2Shape = gi(kLfo2Shape); s.lfo2Rate = g(kLfo2Rate); s.lfoMode[0] = gi(kLfoMode); s.lfoMode[1] = gi(kLfo2Mode);
    s.envPitch = g(kEnvPitch);
    s.analog = g(kAnalog) * 0.01f; s.spread = g(kSpread) * 0.01f; s.spreadByVoice = gi(kSpreadMode) == 1; s.glideMs = g(kGlide); s.heat = g(kHeat) * 0.01f; s.color = g(kColor); s.detune = g(kDetune); s.atRamp = g(kAtRamp);
}

// can a routing target this lane parameter? continuous knobs that a card reads (not the sends: those are per lane)
inline bool ExciteBBD::mappable(int k) const
{
    if (k < 0 || k >= kPgExc || (k >= kMod0 && k < kModEnd) || k == kSendCh || k == kSendDl || k == kSendCa) return false;
    // read only at note on or per lane, not from a card's modulated panel: a routing there would do nothing
    if (k == kEnvVel || k == kEnv2Vel || k == kUniDetune || k == kUniWidth || k == kAmpVel) return false;
    if (k == kExcTune || k == kEx2Tune || k == kResTune) return true;   // semitone steps: stepped / arpeggio-like moves
    return param(k).kind == mpc::Param::Kind::Float;
}

inline void ExciteBBD::readLane(int l)
{
    Lane& ln = lanes_[l];
    // only what moved: one atomic load per parameter, and the panel is rebuilt (and the cards told) only when a value
    // changed - per host block this was 348 loads + toPlain (pow) + the whole LaneSet + every card's envelopes and place
    bool changed = !ln.valid;
    for (int k = 0; k < kLaneParams; ++k)
    {
        const float nv = getNormalised(laneIndex(l, k));
        if (nv != ln.norm[k] || !ln.valid) { ln.norm[k] = nv; ln.plain[k] = param(laneIndex(l, k)).toPlain(nv); changed |= k < kPgExc; }   // (a skin page is UI only)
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
