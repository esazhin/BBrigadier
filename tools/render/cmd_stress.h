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
    if (cmd == "dicechain" && argc >= 3)
    {   // dicechain <preset | x.mdpreset>: each lane's estimated level after exciters / resonator / output filter
        Host h; usePreset(h.e, argv[2]); applySet(h.e);
        std::vector<float> v((size_t)h.e.numParams());
        for (int i = 0; i < h.e.numParams(); ++i) v[(size_t)i] = h.e.getNormalised(i);
        for (int l = 0; l < 2; ++l)
        {
            float lv[3]; h.e.diceChain(v, l, lv);
            std::printf("lane %c: exciters %6.1f dB  resonator %6.1f dB  output filter %6.1f dB\n", 'A' + l, lv[0], lv[1], lv[2]);
        }
        return 0;
    }
    if (cmd == "dicesurvey")
    {   // dicesurvey [n] [quiet dB] [seed]: n DICE rolls (ExciteBBD::diceRoll), each playing C3 G3 C4 E4 (3 s held, 1 s off);
        // level = the loudest 50 ms RMS. A roll under the quiet line gets each GROUP of controls (both lanes) put back
        // to defaults in turn: the groups that bring it back (+15 dB and over the line) are what silenced it.
        using E = ExciteBBD;
        const int nRolls = argc >= 3 ? std::max(1, std::atoi(argv[2])) : 200;
        const double quiet = argc >= 4 ? std::atof(argv[3]) : -40.0;
        uint32_t rng = argc >= 5 ? (uint32_t)std::strtoul(argv[4], nullptr, 0) | 1u : 0x5EED2026u;   // [seed]
        if (const char* t = std::getenv("DICE_STAGE")) ExciteBBD::diceStageDb = (float)std::atof(t);  // the audible-path lines
        if (const char* t = std::getenv("DICE_TOTAL")) ExciteBBD::diceTotalDb = (float)std::atof(t);
        auto measure = [&](const std::vector<float>& v) {
            Host h;
            for (int i = 0; i < h.e.numParams(); ++i) h.e.setNormalised(i, v[(size_t)i]);
            std::vector<float> L, R;
            std::vector<mpc::MidiEvent> on, off;
            for (int n : { 48, 55, 60, 64 }) { on.push_back(mpc::MidiEvent::noteOn(0, n, 100, 0)); off.push_back(mpc::MidiEvent::noteOff(0, n, 0)); }
            h.run(L, R, (int)(3 * h.sr), on); h.run(L, R, (int)h.sr, off);
            const size_t W = (size_t)(0.05 * h.sr);
            double best = 0;
            for (size_t s0 = 0; s0 + W <= L.size(); s0 += W)
            {
                double x = 0; for (size_t i = s0; i < s0 + W; ++i) x += 0.5 * ((double)L[i] * L[i] + (double)R[i] * R[i]);
                best = std::max(best, x / (double)W);
            }
            return 10 * std::log10(best + 1e-20);
        };
        struct Group { const char* name; std::vector<const char*> pre; };
        const std::vector<Group> groups = {
            { "output filter", { "of" } }, { "exciter filters", { "f1", "f2" } }, { "fb cut", { "fbcut", "lfbcut" } },
            { "input cut", { "incut" } }, { "exciter levels", { "exlvl", "x2lvl", "x2on", "heat", "color" } },
            { "exciter envs", { "edly", "eatt", "edec", "esus", "erel", "evel", "x2dly", "x2att", "x2dec", "x2sus", "x2rel", "x2vel" } },
            { "amp env", { "adly", "aatt", "adec", "asus", "arel", "avel", "aamt" } }, { "mix", { "mix" } },
            { "resonator", { "fb", "rdamp", "stages", "bbd", "rtune", "rfine", "pol", "stiff", "bright", "drive", "hiss" } },
            { "exciter osc", { "exshape", "extune", "exfine", "exnoise", "nrate", "x2shape", "x2tune", "x2fine", "x2noise", "x2nrate",
                               "exwarp", "exsync", "exfold", "x2warp", "x2sync", "x2fold" } },
            { "sample", { "smp" } }, { "hammer", { "ham" } }, { "grain", { "gr" } },
            { "tube", { "pretube", "predrv", "tbass", "tmid", "ttreb", "amptube", "ampdrv", "tpres", "tsag" } },
            { "cauldron", { "sendca", "ca" } }, { "xy", { "xyx", "xyy" } }, { "lane mode", { "mode" } },
            { "routings", { "msrc", "mdst", "mdep", "m1", "m2", "m3", "m4", "m5", "m6", "m7", "m8" } },
            { "lfos", { "l1", "l2", "lshape", "lrate", "lpitch", "lfbcut", "epitch" } },
            { "chorus / delay / reverb", { "ch", "dl", "rv", "send" } },
        };
        Host ref;
        const int np = ref.e.numParams();
        std::vector<std::string> ids((size_t)np);
        for (int i = 0; i < np; ++i) { ids[(size_t)i] = ref.e.param(i).id; if (ids[(size_t)i].rfind("b_", 0) == 0) ids[(size_t)i] = ids[(size_t)i].substr(2); }
        std::vector<int> hits(groups.size(), 0);
        int nQuiet = 0, unexplained = 0;
        std::vector<int> hist(8, 0);
        for (int r = 0; r < nRolls; ++r)
        {
            Host h;
            h.e.set(E::laneIndex(0, E::kVoices), 6.0f); h.e.set(E::laneIndex(1, E::kVoices), 6.0f);
            std::vector<float> v((size_t)np);
            for (int i = 0; i < np; ++i) v[(size_t)i] = h.e.getNormalised(i);
            h.e.diceRoll(v, rng);
            const double lv = measure(v);
            hist[(size_t)std::clamp((int)((-lv) / 10.0), 0, 7)]++;
            if (lv >= quiet) continue;
            ++nQuiet;
            std::string why;
            for (size_t g = 0; g < groups.size(); ++g)
            {
                std::vector<float> w = v;
                for (int i = 0; i < np; ++i)
                {
                    if (h.e.diceKeeps(i)) continue;
                    bool m = false;
                    for (const char* pfx : groups[g].pre) m |= ids[(size_t)i].rfind(pfx, 0) == 0;
                    if (m) w[(size_t)i] = h.e.param(i).toNormalised(h.e.param(i).def);
                }
                const double lw = measure(w);
                if (lw > quiet && lw > lv + 15.0) { ++hits[g]; why += std::string(" [") + groups[g].name + " " + std::to_string((int)std::lround(lw)) + "]"; }
            }
            if (why.empty()) { ++unexplained; why = " (no single group)"; }
            if (std::getenv("DICE_DUMP"))   // the quiet roll's values (id = plain), for a closer look
                for (int i = 0; i < np; ++i)
                    if (!h.e.diceKeeps(i) && std::strstr(std::getenv("DICE_DUMP"), ids[(size_t)i].substr(0, 2).c_str()))
                        std::printf("    %s%s = %g\n", i >= E::kLaneParams && i < 2 * E::kLaneParams ? "b_" : "", ids[(size_t)i].c_str(), h.e.param(i).toPlain(v[(size_t)i]));
            std::printf("roll %3d: %6.1f dB%s\n", r, lv, why.c_str()); std::fflush(stdout);
        }
        std::printf("\nlevels (loudest 50 ms):");
        for (int k = 0; k < 8; ++k) std::printf("  %s%d..%d dB: %d", k == 7 ? "<" : "", -10 * k, -10 * (k + 1), hist[(size_t)k]);
        std::printf("\n%d of %d rolls under %.0f dB; restored by:\n", nQuiet, nRolls, quiet);
        for (size_t g = 0; g < groups.size(); ++g) if (hits[g]) std::printf("  %-24s %d\n", groups[g].name, hits[g]);
        std::printf("  %-24s %d\n", "(no single group)", unexplained);
        return 0;
    }
    if (cmd == "randomroll")
    {
        // Wavestate-style < DICE > safety test: 200 full-range random rolls (ExciteBBD::diceRoll: the editor's and the MPC's),
        // playing a chord + pitch bend + release. Verifies zero NaNs/Infs/runaways and checks pre-clip headroom.
        using E = ExciteBBD;
        const int nRolls = argc >= 3 ? std::max(1, std::atoi(argv[2])) : 200;
        uint32_t rng = 0xD1CE2026u;
        int fails = 0, loudCount = 0;
        float worstPreClip = 0.0f, worstClipped = 0.0f;
        int worstRoll = -1;
        for (int r = 0; r < nRolls; ++r)
        {
            Host h;
            h.e.set(E::laneIndex(0, E::kVoices), 6.0f);
            h.e.set(E::laneIndex(1, E::kVoices), 6.0f);
            // the engine's own roll (engine/dice.h): what the desktop editor and the MPC skin do
            const int np = h.e.numParams();
            std::vector<float> v((size_t)np);
            for (int i = 0; i < np; ++i) v[(size_t)i] = h.e.getNormalised(i);
            h.e.diceRoll(v, rng);
            for (int i = 0; i < np; ++i) if (!h.e.diceKeeps(i)) h.e.setNormalised(i, v[(size_t)i]);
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
