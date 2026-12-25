// engine/dice.h - < DICE >: the randomizer, ONE algorithm for the desktop editor and the MPC skin (2026-12-18)
// The desktop editor keeps its roll history in the Ui and sends every change to the host as a gesture; the MPC skin
// taps the Dice param (Roll / Back) and cpu_log's worker rolls here (uiTick), sending each change to the MPC.
// SPDX-License-Identifier: MIT
#pragma once

// Never rolled and never restored by Back: the player's setup, not the sound (Master, Quality, Skin, the split point,
// voices / keep low, mutes, the input, hidden legacy switches, the XY pad) and every UI-only param (MPC pages, notice,
// load, dice).
inline bool ExciteBBD::diceKeeps(int id) const
{
    if (id >= kPgFx) return true;
    if (id == kMaster || id == kQuality || id == kSkin || id == kSplit || id == kSplitFade) return true;
    if (id == kXyX || id == kXyY) return true;          // (Eugene 2026-12-18) the XY pad is played, not a patch setting
    if (id < kLanes * kLaneParams)
    {
        const int k = id % kLaneParams;
        if (k >= kPgExc) return true;
        if (k == kVoices || k == kKeepLow || k == kEx1On || k == kLaneMute || k == kExcExt || k == kAmpOn || k == kBlend) return true;
    }
    return false;
}

// norm: every param's normalised value in, the rolled patch out (kept params untouched). Full range, with:
//  * Level Out at its default (-6 dB) on both lanes;
//  * LANE MODE: Layer or Split (Eugene 2026-12-18: a split roll is a feature); Channel is never rolled in or out
//    (one MIDI channel would leave lane B silent);
//  * routing slots: each one on by a coin toss (a random source and target, any depth), else cleared;
//  * MPC build: no Hi-Fi chip and at most 2048 resonator / 4096 delay stages (the heavy corners crackle there);
//  * then the AUDIBLE PATH rules (diceAudible, Eugene 2026-12-18: a roll must make sound): checked stage by stage in
//    signal-flow order; a stage that closes the path is rolled again (up to kDiceTries), then put to its defaults.
inline void ExciteBBD::diceRoll(std::vector<float>& norm, uint32_t& rng) const
{
    auto next = [&rng] { uint32_t x = rng; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return rng = x ? x : 1u; };
    auto unit = [&next] { return (float)(next() >> 8) * (1.0f / 16777216.0f); };
    auto steps = [this](int i) {
        const mpc::Param& q = param(i);
        switch (q.kind)
        {
            case mpc::Param::Kind::Bool: return 2;
            case mpc::Param::Kind::Choice: return (int)q.choices.size();
            case mpc::Param::Kind::Int: return (int)(q.max - q.min) + 1;
            default: return 0;
        }
    };
    auto pick = [&](int i, int lo, int hi) {   // a step lo..hi of param i
        const int st = steps(i);
        norm[(size_t)i] = (float)(lo + (int)(next() % (uint32_t)(hi - lo + 1))) / (float)(st - 1);
    };
    const int n = std::min(numParams(), (int)norm.size());
    for (int i = 0; i < n; ++i)
    {
        if (diceKeeps(i)) continue;
        if (i < kLanes * kLaneParams)
        {
            const int k = i % kLaneParams;
            if (k >= kMod0 && k < kModEnd) continue;                       // the routing slots: below
            if (k == kLevel || k == kBright) {   // (BRIGHTNESS is off the panel since v1.2: rolls leave it at 0)
                norm[(size_t)i] = param(i).toNormalised(param(i).def); continue; }
        }
        if (i == kMode)
        {
            if ((int)std::lround(param(i).toPlain(norm[(size_t)i])) != 2) pick(i, 0, 1);
            continue;
        }
        const int st = steps(i);
        if (st > 1) norm[(size_t)i] = (float)(next() % (uint32_t)st) / (float)(st - 1);
        else norm[(size_t)i] = unit();
    }
#if !defined(EXCITEBBD_DESKTOP) || defined(EXCITEBBD_MPC_DSP)
    for (int l = 0; l < kLanes; ++l)
    {
        pick(laneIndex(l, kBbdChip), 0, bbd::kNumChips - 2);
        pick(laneIndex(l, kStages), 0, 5);                                   // 64 .. 2048
    }
    pick(kChChip, 0, bbd::kNumChips - 2);
    pick(kDlChip, 0, bbd::kNumChips - 2);
    pick(kDlStages, 0, 3);                                                   // 512 .. 4096
#endif
    std::vector<int> targets;
    for (int k = 0; k < kLaneParams; ++k) if (canMap(k) && k != kBright) targets.push_back(k);
    if (targets.empty()) return;
    for (int l = 0; l < kLanes; ++l)
        for (int m = 0; m < excite::kModSlots; ++m)
        {
            const int iSrc = laneIndex(l, modSrc(m)), iDst = laneIndex(l, modDst(m)), iDep = laneIndex(l, modDep(m));
            const int stSrc = std::max(2, steps(iSrc)), stDst = std::max(2, steps(iDst));
            if ((next() & 1u) == 0u) { norm[(size_t)iSrc] = 0.0f; norm[(size_t)iDst] = 0.0f; norm[(size_t)iDep] = 0.5f; continue; }
            const int src = 1 + (int)(next() % (uint32_t)(stSrc - 1));
            const int dst = targets[next() % (uint32_t)targets.size()];
            norm[(size_t)iSrc] = (float)src / (float)(stSrc - 1);
            norm[(size_t)iDst] = std::clamp((float)(dst + 1) / (float)(stDst - 1), 0.0f, 1.0f);
            norm[(size_t)iDep] = unit();
        }
    diceAudible(norm, rng);
}

// THE NOTE'S SPECTRUM through the lane, stage by stage (Eugene 2026-12-18: his "to check" roll had exciter filters
// that left nothing below ~400 Hz, then an output low-pass at 34 Hz: each filter passed something, the chain nothing).
// A saw's 32 harmonics at C3 / C4 / C5 (power 1/k^2) are multiplied by each stage's |H|^2; dice level = A-weighted
// (as heard) power against the bare saw, dB, the mean of the three notes.
inline double ExciteBBD::diceF0(int n) { return 440.0 * std::exp2((48 + 12 * n - 69) / 12.0); }
inline ExciteBBD::DiceSpec ExciteBBD::diceSaw()
{
    DiceSpec s;
    for (int n = 0; n < 3; ++n) for (int k = 0; k < 32; ++k) s.p[n][k] = 1.0 / ((k + 1.0) * (k + 1.0));
    return s;
}
inline float ExciteBBD::diceLevelDb(const DiceSpec& s)
{
    auto a2 = [](double hz) {   // A-weighting, power
        const double q = hz * hz;
        const double ra = (12194.0 * 12194.0 * q * q) / ((q + 20.6 * 20.6) * std::sqrt((q + 107.7 * 107.7) * (q + 737.9 * 737.9)) * (q + 12194.0 * 12194.0));
        return ra * ra;
    };
    const DiceSpec saw = diceSaw();
    double sum = 0.0;
    for (int n = 0; n < 3; ++n)
    {
        double num = 0.0, den = 0.0;
        for (int k = 0; k < 32; ++k) { const double w = a2((k + 1) * diceF0(n)); num += w * s.p[n][k]; den += w * saw.p[n][k]; }
        sum += 10.0 * std::log10(num / den + 1e-30);
    }
    return (float)(sum / 3.0);
}
// a 2-pole low-pass (hi) x high-pass (lo) on the spectrum; fc per note from fcOf(note index)
template <class F> inline void ExciteBBD::diceBand(DiceSpec& s, const F& loHi)
{
    for (int n = 0; n < 3; ++n)
    {
        double lo, hi; loHi(n, lo, hi);
        for (int k = 0; k < 32; ++k)
        {
            const double hz = (k + 1) * diceF0(n), rl = (hz / hi) * (hz / hi), rh = (lo / hz) * (lo / hz);
            s.p[n][k] *= 1.0 / (1.0 + rl * rl) / (1.0 + rh * rh);
        }
    }
}
// a voice filter at its typical envelope level (sustain, plus half the way up while a long decay lasts), with key /
// velocity / accent tracking at velocity 0.8: VoiceFilter::update's cutoff law and LP-BP-HP morph
inline void ExciteBBD::diceFilter(DiceSpec& s, const excite::FltSet& f)
{
    const double v = 0.8, lvl = f.sus + (1.0 - f.sus) * std::min(1.0, f.dec / 1000.0) * 0.5;
    const double acc = f.acc * std::max(0.0, (v - 0.6) / 0.4);
    diceBand(s, [&](int n, double& lo, double& hi) {
        const double oct = f.env * 5.0 * lvl + acc * 2.5 * lvl + f.key * (12 * n - 12) / 12.0 + f.vel * 2.0 * (v - 0.6);
        const double fc = std::min(std::max(f.cut * std::exp2(oct), 20.0), 18000.0), m = f.mode;
        lo = m < 0.5 ? std::pow(10.0, 1.0 - 2.0 * m) * std::pow(fc, 2.0 * m) : fc;
        hi = m > 0.5 ? std::pow(fc, 2.0 - 2.0 * m) * std::pow(20000.0, 2.0 * m - 1.0) : fc;
    });
}

// One lane's note through the chain (DiceSpec): lv[0] after the exciters and their filters, lv[1] after the resonator
// (input cut and FB CUT on the wet part, Dry/Wet), lv[2] after the output filter; dB against a bare saw at 75 %
inline void ExciteBBD::diceChain(const std::vector<float>& norm, int l, float lv[3]) const
{
    // ROUTINGS count (Hammer Piano's velocity opens an output filter that rests at 77 Hz): the lane is heard if it is
    // in one of three plays - a hard hit (velocity and both envelopes at 1, LFOs / Random at +1), the same with LFOs /
    // Random at -1, or no routings at all. Mod wheel / aftertouch at 0: needing a push to be heard does not count.
    const float plays[3][excite::kNumModSrc] = { { 0, 1, 1, 1, 1, 1, 0, 0, 0, 1 }, { 0, -1, -1, 1, 1, 1, 0, 0, 0, -1 }, {} };
    float best[3] = { -1e9f, -1e9f, -1e9f };
    for (const auto& sv : plays)
    {
        float off[kLaneParams] = {};
        for (int m = 0; m < excite::kModSlots; ++m)
        {
            const int src = (int)std::lround(param(laneIndex(l, modSrc(m))).toPlain(norm[(size_t)laneIndex(l, modSrc(m))]));
            const int k = (int)std::lround(param(laneIndex(l, modDst(m))).toPlain(norm[(size_t)laneIndex(l, modDst(m))]));
            const float dep = param(laneIndex(l, modDep(m))).toPlain(norm[(size_t)laneIndex(l, modDep(m))]) * 0.01f;
            if (src <= 0 || src >= excite::kNumModSrc || k < 0 || k >= kLaneParams || !mappable(k)) continue;
            off[k] += dep * sv[src];
        }
        float t[3];
        diceChainAt(norm, l, off, t);
        if (t[2] > best[2]) { best[0] = t[0]; best[1] = t[1]; best[2] = t[2]; }
    }
    lv[0] = best[0]; lv[1] = best[1]; lv[2] = best[2];
}
inline void ExciteBBD::diceChainAt(const std::vector<float>& norm, int l, const float* off, float lv[3]) const
{
    auto plain = [&](int k) { const int i = laneIndex(l, k); return param(i).toPlain(std::clamp(norm[(size_t)i] + off[k], 0.0f, 1.0f)); };
    auto flt = [&](int x) {
        excite::FltSet f;
        f.cut = plain(fp(x, excite::kFCut)); f.env = plain(fp(x, excite::kFEnv)) * 0.01f;
        f.key = plain(fp(x, excite::kFKey)) * 0.01f; f.vel = plain(fp(x, excite::kFVel)) * 0.01f;
        f.mode = plain(fp(x, excite::kFMode)) * 0.01f; f.acc = plain(fp(x, excite::kFAcc)) * 0.01f;
        f.dec = plain(fp(x, excite::kFDec)); f.sus = plain(fp(x, excite::kFSus)) * 0.01f;
        return f;
    };
    const bool on[2] = { plain(kEx1On) >= 0.5f, plain(kEx2On) >= 0.5f };
    DiceSpec s{};
    for (int x = 0; x < 2; ++x)
    {
        if (!on[x]) continue;
        DiceSpec e = diceSaw(); diceFilter(e, flt(x));
        const double g = plain(x ? kEx2Level : kExcLevel) * 0.01;
        for (int n = 0; n < 3; ++n) for (int k = 0; k < 32; ++k) s.p[n][k] += g * g * e.p[n][k];
    }
    const float ref = diceLevelDb(diceSaw()) + 20.0f * std::log10(0.75f);
    lv[0] = diceLevelDb(s) - ref;
    DiceSpec wet = s;
    const double ic = plain(kInCut), fc = plain(kFbCut), mix = plain(kMix) * 0.01;
    diceBand(wet, [&](int, double& lo, double& hi) { lo = 1.0; hi = ic; });
    diceBand(wet, [&](int, double& lo, double& hi) { lo = 1.0; hi = fc; });
    for (int n = 0; n < 3; ++n) for (int k = 0; k < 32; ++k) s.p[n][k] = (1 - mix) * (1 - mix) * s.p[n][k] + mix * mix * wet.p[n][k];
    lv[1] = diceLevelDb(s) - ref;
    diceFilter(s, flt(2));
    lv[2] = diceLevelDb(s) - ref;
}

// The audible-path rules (Eugene 2026-12-18), per lane in signal-flow order, then the globals:
//  1. EXCITERS: levels 50..100 %; at least one exciter on; an exciter's envelope starts within 2.5 s (delay + attack)
//  2..4. THE NOTE through EXCITER FILTERS -> RESONATOR (input cut, FB CUT, Dry/Wet) -> OUTPUT FILTER (DiceSpec): no
//     stage may cost more than diceStageDb, the chain no more than diceTotalDb
//  5. AMP: when the amp envelope is in use (amount > 50 %), it starts within 2.5 s
//  6. CAULDRON: on whenever either lane's Cauldron Mix is above 0 (an insert that is off is silence); a lane mostly
//     through it needs bubbles at least 2 % of the time
inline void ExciteBBD::diceAudible(std::vector<float>& norm, uint32_t& rng) const
{
    auto next = [&rng] { uint32_t x = rng; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return rng = x ? x : 1u; };
    auto unit = [&next] { return (float)(next() >> 8) * (1.0f / 16777216.0f); };
    auto roll = [&](int i) {
        const mpc::Param& q = param(i);
        const int st = q.kind == mpc::Param::Kind::Bool ? 2 : q.kind == mpc::Param::Kind::Choice ? (int)q.choices.size()
                     : q.kind == mpc::Param::Kind::Int ? (int)(q.max - q.min) + 1 : 0;
        norm[(size_t)i] = st > 1 ? (float)(next() % (uint32_t)st) / (float)(st - 1) : unit();
    };
    auto plain = [&](int i) { return param(i).toPlain(norm[(size_t)i]); };
    auto setPlain = [&](int i, float v) { norm[(size_t)i] = param(i).toNormalised(v); };
    auto toDefault = [&](int i) { norm[(size_t)i] = param(i).toNormalised(param(i).def); };
    // a stage: its params (global indices) and its check; rolled again until the check passes, else defaults
    auto stage = [&](const std::vector<int>& ids, const auto& ok) {
        for (int t = 0; t < kDiceTries && !ok(); ++t) for (int i : ids) roll(i);
        if (!ok()) for (int i : ids) toDefault(i);
    };
    for (int l = 0; l < kLanes; ++l)
    {
        auto L = [l](int k) { return laneIndex(l, k); };
        // 1. exciters
        for (int k : { kExcLevel, kEx2Level }) setPlain(L(k), 50.0f + 50.0f * unit());
        const bool on1 = plain(L(kEx1On)) >= 0.5f;
        if (!on1) setPlain(L(kEx2On), 1.0f);
        const bool on[2] = { on1, plain(L(kEx2On)) >= 0.5f };
        for (int x = 0; x < 2; ++x)
        {
            if (!on[x]) continue;
            const int d = x ? kEnv2Delay : kEnvDelay;
            stage({ L(d), L(d + 1) }, [&] { return plain(L(d)) + plain(L(d + 1)) <= 2500.0f; });
        }
        // the note's spectrum, stage by stage: 2. the exciter filters (the on exciters' mix), 3. the resonator (input cut
        // and FB CUT on the wet part, Dry/Wet), 4. the output filter. A stage may cost at most diceStageDb, the whole
        // chain at most diceTotalDb; the stage that breaks either is rolled again
        auto fltIds = [&](int x, std::vector<int>& ids) { for (int k = 0; k < excite::kFltParams; ++k) ids.push_back(L(fp(x, k))); ids.push_back(L(fm(x))); };
        float lv[3];
        std::vector<int> ids;
        for (int x = 0; x < 2; ++x) if (on[x]) fltIds(x, ids);
        stage(ids, [&] { diceChain(norm, l, lv); return lv[0] >= diceStageDb; });
        // (1 dB left for the output filter: even at its defaults it costs a little - it stops at 18 kHz)
        stage({ L(kInCut), L(kFbCut), L(kMix) }, [&] { diceChain(norm, l, lv); return lv[1] - lv[0] >= diceStageDb && lv[1] >= diceTotalDb + 1.0f; });
        ids.clear(); fltIds(2, ids);
        stage(ids, [&] { diceChain(norm, l, lv); return lv[2] - lv[1] >= diceStageDb && lv[2] >= diceTotalDb; });
        // 5. amp envelope
        stage({ L(kAmpDelay), L(kAmpAttack) }, [&] { return plain(L(kAmpAmt)) <= 50.0f || plain(L(kAmpDelay)) + plain(L(kAmpAttack)) <= 2500.0f; });
    }
    // 6. the cauldron: on whenever a lane goes through it; and when a lane is mostly cauldron (mix over 50 %) its
    // bubbles must fill at least 2 % of the time (Intensity x Bubble Size, both scaled by FLAME as cauldron.h does):
    // a roll at Flame 23 %, 2.5 ms bubbles, 10/s left 0.4 % - the lanes all but silent. 2 % = Flame 20 % at the
    // default size / rate, Eugene's sparsest measured setting (-7 dB)
    const float caMix = std::max(plain(laneIndex(0, kSendCa)), plain(laneIndex(1, kSendCa)));
    if (caMix > 0.0f) setPlain(kCaOn, 1.0f);
    if (caMix > 50.0f)
        stage({ kCaFlame, kCaSize, kCaRate }, [&] {
            const double f = plain(kCaFlame) * 0.01 - 0.5;
            return plain(kCaRate) * std::pow(200.0, f) * plain(kCaSize) * 0.001 * std::pow(6.0, f) >= 0.02;
        });
}

#if !defined(EXCITEBBD_DESKTOP) || defined(EXCITEBBD_MPC_DSP)
// The MPC skin's DICE / BACK header pills set the Dice param (Roll / Back); the worker does it here and puts it back
// to Ready. Every changed value goes to the MPC (notifyHostParameterChanged), as the skin's own edits would.
inline void ExciteBBD::diceTick()
{
    const int cmd = getInt(kDice);
    if (cmd == 0) return;
    auto& h = diceHist_;
    const int n = numParams();
    auto capture = [&] { std::vector<float> v((size_t)n); for (int i = 0; i < n; ++i) v[(size_t)i] = getNormalised(i); return v; };
    auto apply = [&](const std::vector<float>& v) {
        for (int i = 0; i < n && i < (int)v.size(); ++i)
            if (!diceKeeps(i) && getNormalised(i) != v[(size_t)i]) { setNormalised(i, v[(size_t)i]); notifyHostParameterChanged(i); }
    };
    if (cmd == 1)
    {
        if (h.rng == 0x51A7E29Du) h.rng = (uint32_t)std::chrono::steady_clock::now().time_since_epoch().count() | 1u;
        if (h.rolls.empty()) { h.rolls.push_back(capture()); h.pos = 0; }
        else if (h.pos + 1 < (int)h.rolls.size()) h.rolls.resize((size_t)(h.pos + 1));
        std::vector<float> v = capture();
        diceRoll(v, h.rng);
        h.rolls.push_back(v);
        if (h.rolls.size() > DiceHistory::kMax) h.rolls.erase(h.rolls.begin());
        h.pos = (int)h.rolls.size() - 1;
        apply(v);
    }
    else if (h.pos > 0 && h.pos < (int)h.rolls.size()) apply(h.rolls[(size_t)--h.pos]);
    set(kDice, 0.0f); notifyHostParameterChanged(kDice);
}
#endif
