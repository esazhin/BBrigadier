// engine/process.h - ExciteBBD: the audio path: prepare / reset, process (lanes -> cauldron -> chorus -> delay -> reverb -> master), the voices, FX filters, live values for the editor
// Included by ExciteBBD.cpp after the class (one translation unit: the MPC build compiles src/*.cpp only).
// SPDX-License-Identifier: MIT
#pragma once

inline void ExciteBBD::prepare(double sr, int)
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
    cpu_.start([this] { return std::string(programName(currentProgram())); },   // excitebbd-cpu.txt (cpu_log.h)
               [this](int peakPm) { uiTick(peakPm); });
#endif
}

inline void ExciteBBD::reset()
{
    for (auto& ln : lanes_) { for (auto& v : ln.v) v.reset(); ln.nHeld = 0; ln.sustain = false; for (bool& s : ln.sustained) s = false; }
    for (int l = 0; l < kLanes; ++l) tube_[l].reset();
    bend_ = 0.0f; age_ = 0;
    chorus_.reset(); delay_.reset(); cauldron_.reset(); caTail_ = 0; reverb_.reset(); rvTail_ = 0;
    xyInit_ = false; xySm_[0] = xySm_[1] = 1.0f;
    for (auto& a : fxLo_) for (auto& f : a) f.reset();
    for (auto& a : fxHi_) for (auto& f : a) f.reset();
}

inline void ExciteBBD::process(mpc::ProcessContext& ctx)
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
        // a send that is up but carries silence does not keep an effect running (it rings out, then idles)
        {
            float cPk = 0.0f, dPk = 0.0f, aPk = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                cPk = std::max(cPk, std::fabs(cL_[i]) + std::fabs(cR_[i]));
                dPk = std::max(dPk, std::fabs(dL_[i]) + std::fabs(dR_[i]));
                aPk = std::max(aPk, std::fabs(caL_[i]) + std::fabs(caR_[i]));
            }
            chOn &= cPk > 1e-8f; dlOn &= dPk > 1e-8f;
            if (!(caFb || (caEnabled && cauldron_.lid()))) caOn &= aPk > 1e-8f;
        }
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
        bool rvIn = false;
        if (rvOn && rvTail_ == 0)
            for (int i = 0; i < n && !rvIn; ++i) rvIn = std::fabs(sumL_[i]) + std::fabs(sumR_[i]) > 1e-8f;
        if (rvIn || rvTail_ > 0)
        {
            if (!rvOn) { std::fill(rvL_, rvL_ + n, 0.0f); std::fill(rvR_, rvR_ + n, 0.0f); }
            else { std::copy(sumL_, sumL_ + n, rvL_); std::copy(sumR_, sumR_ + n, rvR_); }
            float rPk = 0.0f;
            for (int i = 0; i < n; ++i) rPk = std::max(rPk, std::fabs(rvL_[i]) + std::fabs(rvR_[i]));
            reverb_.process(rvL_, rvR_, sumL_, sumR_, n, rvAmt);
            // with a signal, or while its own output is above -94 dB: it runs on. Then it idles. (It used to stop a fixed time
            // after the input, worked out from the size: CLOUD rings longer, so its tail was cut off at -53 .. -69 dB)
            rvTail_ = (rvOn && rPk > 1e-8f) || reverb_.peak() > 2e-5f ? (int)(reverb_.gapSeconds() * sr_) : std::max(0, rvTail_ - n);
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

inline void ExciteBBD::renderVoices(int pos, int n)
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

inline void ExciteBBD::fxFilter(int fx, float* L, float* R, int n, bool lo, bool hi)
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

inline void ExciteBBD::publishLive()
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

#ifndef EXCITEBBD_DESKTOP
// The MPC skin's live UI state, on cpu_log's worker every 100 ms (not the audio thread). Only a change is sent to the
// MPC (notifyHostParameterChanged), as Sixteen01's playhead does.
inline void ExciteBBD::uiTick(int peakPm)
{
    // PRESSURE TUBE: the worst block of the last 100 ms, falling 7 points per tick (full to empty in ~1.4 s)
    loadShown_ = std::max(0.1f * (float)peakPm, loadShown_ - 7.0f);
    const int step = mpc::clamp((int)std::lround(loadShown_ / 5.0f), 0, 20);
    if (step != getInt(kCpuLoad)) { set(kCpuLoad, (float)step); notifyHostParameterChanged(kCpuLoad); }
    // CPU NOTICE: Shown until "Got it" (Dismissed); then notice-seen.txt in the plugin folder keeps it Hidden on this
    // MPC for good (a preset or project putting another value back is corrected here)
    const std::string flag = mpc::pluginFolder() + "/notice-seen.txt";
    if (noticeSeen_ < 0)
    {
        FILE* f = std::fopen(flag.c_str(), "r");
        noticeSeen_ = f ? 1 : 0;
        if (f) std::fclose(f);
    }
    if (noticeSeen_ == 0 && getInt(kNotice) == 2)
        if (FILE* f = std::fopen(flag.c_str(), "w"))
        {
            std::fputs("BBrigadier: the CPU notice was dismissed. Delete this file to see it again.\n", f);
            std::fclose(f);
            noticeSeen_ = 1;
        }
    const int want = noticeSeen_ == 1 ? 0 : 1;
    if (getInt(kNotice) != want) { set(kNotice, (float)want); notifyHostParameterChanged(kNotice); }
    diceTick();
}
#endif
