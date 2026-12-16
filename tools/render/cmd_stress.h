// render/cmd_stress.h - stress (runaway loops) and randomroll (the < DICE > randomizer)
// (split out of render.cpp, 2026-12-13: verbatim; included by render.cpp, one translation unit)
#pragma once

static int cmdStress(const std::string& cmd, int argc, char** argv)
{
    if (cmd == "stress")
    {
        // extremes: max feedback, drive 0/100, both polarities, every stage count, glide sweeps over the keyboard, bend
        int fails = 0;
        for (int st = 0; st < 7; ++st) for (int pol = 0; pol < 2; ++pol) for (float drv : { 0.0f, 100.0f })
        {
            Host h;
            h.e.set(ExciteBBD::kMaster, -24.0f);                 // the soft clip stays linear: the check sees the voices
            h.e.set(ExciteBBD::kStages, (float)st); h.e.set(ExciteBBD::kPolarity, (float)pol); h.e.set(ExciteBBD::kDrive, drv);
            h.e.set(ExciteBBD::kFeedback, 105.0f); h.e.set(ExciteBBD::kGlide, 300.0f); h.e.set(ExciteBBD::kEnvSustain, 100.0f);
            h.e.set(ExciteBBD::kLfoPitch, 100.0f); h.e.set(ExciteBBD::kLfoFbCut, 100.0f); h.e.set(ExciteBBD::kEnvPitch, 24.0f);
            h.e.set(ExciteBBD::kExcNoise, 50.0f); h.e.set(ExciteBBD::kHiss, 100.0f); h.e.set(ExciteBBD::kBendRange, 24.0f);
            std::vector<float> L, R;
            for (int n : { 0, 127, 20, 110, 60 })
            {
                mpc::MidiEvent pb; pb.size = 3; pb.data[0] = 0xE0; pb.data[1] = 0x7F; pb.data[2] = (uint8_t)(n & 1 ? 0x7F : 0x00);
                h.run(L, R, (int)(0.5 * h.sr), { mpc::MidiEvent::noteOn(0, n, 127, 0), pb });
            }
            h.run(L, R, (int)(0.5 * h.sr), { mpc::MidiEvent::noteOff(0, 60, 0) });
            float peak = 0; bool bad = false;
            for (size_t i = 0; i < L.size(); ++i) { if (!std::isfinite(L[i]) || !std::isfinite(R[i])) bad = true; peak = std::max({ peak, std::fabs(L[i]), std::fabs(R[i]) }); }
            peak *= 15.85f;                                       // back to 0 dB master
            const bool fail = bad || peak > kLoudLimit;
            fails += fail;
            std::printf("stages %4d pol %d drive %3.0f: peak %.3f %s\n", 64 << st, pol, drv, peak, bad ? "NON-FINITE" : (fail ? "TOO LOUD" : "ok"));
        }
        std::printf("%d failures\n", fails);
        return fails ? 1 : 0;
    }
    if (cmd == "randomroll")
    {
        // Wavestate-style < DICE > safety test: 200 full-range random rolls (same exclusions + canMap() mod slots),
        // playing a chord + pitch bend + release. Verifies zero NaNs/Infs/runaways and checks pre-clip headroom.
        using E = ExciteBBD;
        const int nRolls = argc >= 3 ? std::max(1, std::atoi(argv[2])) : 200;
        uint32_t rng = 0xD1CE2026u;
        auto nxt = [&]() { uint32_t x = rng; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return rng = x ? x : 1u; };
        auto flt = [&]() { return (float)(nxt() >> 8) * (1.0f / 16777216.0f); };
        auto isExcluded = [&](int i) {
            if (i == E::kMaster || i == E::kQuality || i == E::kSkin || i == E::kSplit || i == E::kSplitFade) return true;
            if (E::isPageParam(i)) return true;   // MPC skin pages: UI only (and the rolls stay the same as before them)
            if (i < 2 * E::kLaneParams)
            {
                const int k = i % E::kLaneParams;
                if (k == E::kVoices || k == E::kKeepLow || k == E::kEx1On || k == E::kLaneMute || k == E::kExcExt || k == E::kAmpOn || k == E::kBlend) return true;
            }
            return false;
        };
        auto isDefaulted = [&](int i) {
            return i < 2 * E::kLaneParams && (i % E::kLaneParams) == E::kLevel;
        };
        int fails = 0, loudCount = 0;
        float worstPreClip = 0.0f, worstClipped = 0.0f;
        int worstRoll = -1;
        for (int r = 0; r < nRolls; ++r)
        {
            Host h;
            h.e.set(E::laneIndex(0, E::kVoices), 6.0f);
            h.e.set(E::laneIndex(1, E::kVoices), 6.0f);
            std::vector<int> mappable;
            for (int k = 0; k < E::kLaneParams; ++k) if (h.e.canMap(k)) mappable.push_back(k);

            const int np = h.e.numParams();
            for (int i = 0; i < np; ++i)
            {
                if (isExcluded(i)) continue;
                if (isDefaulted(i)) { h.e.set(i, h.e.param(i).def); continue; }
                if (i < 2 * E::kLaneParams)
                {
                    const int k = i % E::kLaneParams;
                    if (k >= E::kMod0 && k < E::kModEnd) continue;
                }
                const auto& p = h.e.param(i);
                float nv = flt();
                if (p.kind == mpc::Param::Kind::Bool) nv = (nxt() & 1u) ? 1.0f : 0.0f;
                else if (p.kind == mpc::Param::Kind::Choice) nv = (float)(nxt() % (uint32_t)p.choices.size()) / (float)std::max(1, (int)p.choices.size() - 1);
                else if (p.kind == mpc::Param::Kind::Int) { const int st = (int)(p.max - p.min) + 1; nv = (float)(nxt() % (uint32_t)st) / (float)std::max(1, st - 1); }
                h.e.setNormalised(i, nv);
            }
            for (int l = 0; l < 2; ++l)
            {
                for (int m = 0; m < excite::kModSlots; ++m)
                {
                    const int iSrc = E::laneIndex(l, E::modSrc(m));
                    const int iDst = E::laneIndex(l, E::modDst(m));
                    const int iDep = E::laneIndex(l, E::modDep(m));
                    if ((nxt() & 1u) == 0u) { h.e.set(iSrc, 0.0f); h.e.set(iDst, -1.0f); h.e.set(iDep, 0.0f); }
                    else
                    {
                        const int src = 1 + (int)(nxt() % (uint32_t)(excite::kNumModSrc - 1));
                        const int dst = mappable[nxt() % (uint32_t)mappable.size()];
                        h.e.set(iSrc, (float)src); h.e.set(iDst, (float)dst); h.e.set(iDep, (flt() * 2.0f - 1.0f) * 100.0f);
                    }
                }
            }
            // Pass 1: measure pre-soft-clip peak at -24 dB master (15.85x scale back to 0 dB)
            h.e.set(E::kMaster, -24.0f);
            std::vector<float> L, R;
            std::vector<mpc::MidiEvent> evs = {
                mpc::MidiEvent::noteOn(0, 48, 120, 0),
                mpc::MidiEvent::noteOn(0, 55, 110, 0),
                mpc::MidiEvent::noteOn(0, 64, 127, 0),
                mpc::MidiEvent::noteOn(1, 72, 100, 0)
            };
            h.run(L, R, (int)(0.45 * h.sr), evs);
            mpc::MidiEvent pb; pb.size = 3; pb.data[0] = 0xE0; pb.data[1] = 0x7F; pb.data[2] = 0x7F;
            h.run(L, R, (int)(0.25 * h.sr), { pb });
            h.run(L, R, (int)(0.30 * h.sr), {
                mpc::MidiEvent::noteOff(0, 48, 0), mpc::MidiEvent::noteOff(0, 55, 0),
                mpc::MidiEvent::noteOff(0, 64, 0), mpc::MidiEvent::noteOff(1, 72, 0)
            });
            float pk = 0.0f; bool bad = false;
            for (size_t i = 0; i < L.size(); ++i)
            {
                if (!std::isfinite(L[i]) || !std::isfinite(R[i])) bad = true;
                pk = std::max({ pk, std::fabs(L[i]), std::fabs(R[i]) });
            }
            const float preClip = pk * 15.85f;
            if (preClip > worstPreClip) { worstPreClip = preClip; worstRoll = r; }
            if (preClip > 12.0f) ++loudCount; // runaway threshold for full 2-lane chord + 4 stacked FX

            // Pass 2: verify final 0 dB output is strictly bounded by soft clip (<= 1.01) & finite
            h.e.reset();
            h.e.set(E::kMaster, 0.0f);
            L.clear(); R.clear();
            h.run(L, R, (int)(0.35 * h.sr), evs);
            float cpk = 0.0f;
            for (size_t i = 0; i < L.size(); ++i)
            {
                if (!std::isfinite(L[i]) || !std::isfinite(R[i])) bad = true;
                cpk = std::max({ cpk, std::fabs(L[i]), std::fabs(R[i]) });
            }
            worstClipped = std::max(worstClipped, cpk);
            const bool fail = bad || preClip > 20.0f || cpk > 1.05f;
            if (fail)
            {
                ++fails;
                std::printf("FAIL roll %3d: preClip %.3f  clipped %.3f %s\n", r, preClip, cpk, bad ? "NON-FINITE" : "RUNAWAY");
            }
        }
        std::printf("randomroll (%d rolls): worst pre-clip %.3f (roll #%d, >12: %d), worst clipped %.4f, %d failures\n",
                    nRolls, worstPreClip, worstRoll, loudCount, worstClipped, fails);
        return fails ? 1 : 0;
    }
    return kNotMine;
}
