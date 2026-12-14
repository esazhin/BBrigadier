// render/cmd_fx.h - the shared FX, modulation, exciter filter, sends, heat
// (split out of render.cpp, 2026-12-13: verbatim; included by render.cpp, one translation unit)
#pragma once

static int cmdFx(const std::string& cmd, int argc, char** argv)
{
    if (cmd == "rvmeasure")
    {   // MASTER REVERB alone: a 10 ms noise burst in, per engine x size: T60 (Schroeder, -5..-35 dB) and wet energy (dB)
        const double sr = 48000.0; const int n = (int)(40 * sr);
        for (int eng = 0; eng < 3; ++eng)
        {
            std::printf("%-6s", eng == 0 ? "Cloud" : eng == 1 ? "Plate" : "Hall");
            for (int z = 0; z < excite::kNumRooms; ++z)
            {
                excite::MasterReverb rv; rv.prepare(sr); rv.set(eng, z, 0.5f, 0.5f, 0.0f);
                std::vector<float> iL(n, 0.0f), iR(n, 0.0f), oL(n, 0.0f), oR(n, 0.0f);
                if (std::getenv("RV_PLUCK"))
                {   // a plucked C major chord (saws, 0.3 s decay, one-pole 3 kHz): musical material for the LEVEL trims
                    float lp = 0.0f; const float g = 1.0f - std::exp(-2.0f * 3.14159265f * 3000.0f / (float)sr);
                    for (int i = 0; i < (int)(1.5 * sr); ++i)
                    {
                        const double t = i / sr; float v = 0.0f;
                        for (double f : { 130.81, 196.0, 261.63, 329.63 }) v += (float)(2.0 * std::fmod(f * t, 1.0) - 1.0);
                        lp += g * (0.15f * v * (float)std::exp(-t / 0.3) - lp); iL[(size_t)i] = iR[(size_t)i] = lp;
                    }
                }
                else
                {
                    uint32_t s = 12345; for (int i = 0; i < (int)(0.01 * sr); ++i) { s = s * 1664525u + 1013904223u; iL[(size_t)i] = iR[(size_t)i] = (float)((int32_t)s) / 2147483648.0f * 0.5f; }
                }
                for (int o = 0; o < n; o += 256) rv.process(iL.data() + o, iR.data() + o, oL.data() + o, oR.data() + o, std::min(256, n - o), 1.0f);
                std::vector<double> e(n); double tot = 0;
                for (int i = n - 1; i >= 0; --i) { tot += (double)oL[(size_t)i] * oL[(size_t)i] + (double)oR[(size_t)i] * oR[(size_t)i]; e[(size_t)i] = tot; }
                int i5 = -1, i35 = -1;
                for (int i = 0; i < n; ++i) { const double db = 10 * std::log10(e[(size_t)i] / tot + 1e-30); if (i5 < 0 && db < -5) i5 = i; if (i35 < 0 && db < -35) { i35 = i; break; } }
                const double t60 = i35 > i5 && i5 >= 0 ? (i35 - i5) / sr * 2.0 : -1;
                const double early = tot - e[(size_t)(std::getenv("RV_PLUCK") ? 3.0 : 1.5) * (size_t)sr];   // the first 1.5 s (pluck: 3 s): what is heard in a mix
                std::printf("  %s %5.2fs %5.1f/%5.1fdB", excite::MasterReverb::sizeName(z), t60, 10 * std::log10(tot + 1e-20), 10 * std::log10(early + 1e-20));
            }
            std::printf("\n");
        }
        return 0;
    }
    if (cmd == "rvswitch")
    {   // MASTER REVERB engine switched while playing: wet level per 1 s segment (a pluck every 250 ms; the wet = the
        // render minus the same render with the reverb off). usage: rvswitch [engine sequence, e.g. 0212]
        using E = ExciteBBD;
        const std::string seq = argc > 2 ? argv[2] : "0212";
        std::vector<float> wet[2];
        for (int on = 0; on < 2; ++on)
        {
            Host h; h.e.setProgram(findProgram(h.e, "Init Pluck")); h.e.reset();
            h.e.set(E::kRvOn, (float)on); h.e.set(E::kRvAmt, 60.0f);
            std::vector<float> L, R;
            for (size_t k = 0; k < seq.size(); ++k)
            {
                h.e.set(E::kRvEngine, (float)(seq[k] - '0'));
                for (int q = 0; q < 4; ++q)
                    h.run(L, R, 12000, { mpc::MidiEvent::noteOn(0, 60 + 7 * (q & 1), 100, 0), mpc::MidiEvent::noteOff(0, 60 + 7 * ((q + 1) & 1), 0) });
            }
            wet[on] = L;
        }
        for (size_t k = 0; k < seq.size(); ++k)
        {
            double a = 0, d = 0; const size_t o = k * 48000;
            for (size_t i = o + 12000; i < o + 48000; ++i) { const double w = wet[1][i] - wet[0][i]; a += w * w; d += (double)wet[0][i] * wet[0][i]; }
            std::printf("segment %zu engine %c: wet %6.1f dB vs dry %6.1f dB\n", k, seq[k], 10 * std::log10(a / 36000 + 1e-20), 10 * std::log10(d / 36000 + 1e-20));
        }
        return 0;
    }
    if (cmd == "fx")
    {   // the shared FX: echo spacing (sync 1/8D @ 120 = 375 ms, free 2 s), runaway feedback, chorus on a chord
        struct Case { const char* name; float sync, timeMs, fb, sendCh, sendDl; int mode = 0, pat = 0; };
        const Case cases[] = { { "delay sync 1/8D", 1, 0, 40, 0, 60 }, { "delay free 120ms", 0, 120, 40, 0, 60 },
                               { "delay free 2000ms", 0, 2000, 60, 0, 80 }, { "delay fb 110%", 0, 300, 110, 0, 80 },
                               { "chorus", 0, 0, 0, 100, 0 }, { "chorus>delay", 0, 250, 50, 100, 0 },
                               { "multi-tap MN3011", 0, 600, 40, 0, 60, 1, 0 }, { "multi-tap fb 110%", 0, 300, 110, 0, 80, 1, 1 },
                               { "pitch ramp +5", 0, 400, 60, 0, 60, 2, 0 }, { "pitch ramp fb 110%", 0, 300, 110, 0, 80, 2, 0 },
                               { "slap (fb 110% ignored)", 0, 300, 110, 0, 80, 3, 0 } };
        for (auto& c : cases)
        {
            Host h; h.e.setProgram(findProgram(h.e, "Init Pluck")); h.e.reset();
            h.e.set(ExciteBBD::kDlSync, c.sync); if (c.timeMs > 0) h.e.set(ExciteBBD::kDlTime, c.timeMs);
            h.e.set(ExciteBBD::kDlFb, c.fb); h.e.set(ExciteBBD::kSendCh, c.sendCh); h.e.set(ExciteBBD::kSendDl, c.sendDl);
            if (std::string(c.name) == "chorus>delay") h.e.set(ExciteBBD::kChToDl, 80.0f);
            h.e.set(ExciteBBD::kDlMode, (float)c.mode); h.e.set(ExciteBBD::kDlTaps, (float)c.pat);
            h.e.set(ExciteBBD::kEnvDecay, 30.0f);
            std::vector<float> L, R;
            h.run(L, R, 64, { mpc::MidiEvent::noteOn(0, 60, 100, 0) });
            h.run(L, R, 2000, { mpc::MidiEvent::noteOff(0, 60, 0) });
            h.run(L, R, (int)(8 * h.sr));
            // echo onsets: 10 ms RMS frames, local maxima above -40 dB after the dry note died
            const int fr = (int)(0.01 * h.sr);
            std::vector<double> e;
            for (size_t i = 0; i + fr < L.size(); i += fr) { double a = 0; for (int k = 0; k < fr; ++k) a += L[i + k] * L[i + k] + R[i + k] * R[i + k]; e.push_back(std::sqrt(a / fr)); }
            bool finite = true; float pk = 0, tail = 0;
            for (size_t i = 0; i < L.size(); ++i) { finite &= std::isfinite(L[i]) && std::isfinite(R[i]); pk = std::max({ pk, std::fabs(L[i]), std::fabs(R[i]) }); }
            for (size_t i = L.size() - (size_t)h.sr; i < L.size(); ++i) tail = std::max(tail, std::fabs(L[i]) + std::fabs(R[i]));
            std::printf("%-18s peak %.3f, last second %.4f, %s; echoes at (ms):", c.name, pk, tail, finite ? "finite" : "NOT FINITE");
            int shown = 0;
            for (size_t k = 30; k + 1 < e.size() && shown < 5; ++k)
                if (e[k] > e[k - 1] && e[k] >= e[k + 1] && e[k] > 0.01 && e[k] > 2.0 * e[k - 5]) { std::printf(" %zu", k * 10); ++shown; k += 5; }
            std::printf("\n");
            if (std::string(c.name) == "chorus") writeWav(outPath("chorus.wav").c_str(), L, R, (int)h.sr);
        }
        return 0;
    }
    if (cmd == "mod")
    {   // routings: LFO 2 -> LEVEL (its period shows in the loudness), then random routings for stability
        using E = ExciteBBD;
        auto period = [](const std::vector<float>& L, double sr) {
            const int fr = (int)(0.005 * sr); std::vector<double> e;
            for (size_t i = (size_t)sr; i + fr < L.size(); i += fr) { double a = 0; for (int k = 0; k < fr; ++k) a += L[i + k] * L[i + k]; e.push_back(std::sqrt(a / fr)); }
            double m = 0; for (double x : e) m += x; m /= e.size(); for (double& x : e) x -= m;
            int best = 0; double bv = -1e9;
            for (int lag = 20; lag < 200; ++lag) { double c = 0; for (size_t i = 0; i + lag < e.size(); ++i) c += e[i] * e[i + lag]; if (c > bv) { bv = c; best = lag; } }
            return best * 5;
        };
        struct Case { const char* name; int mode; float rate; };
        for (const Case c : { Case{ "LFO 2 sync 1/4 @120", 2, 0 }, Case{ "LFO 2 free 3 Hz", 0, 3.0f } })
        {
            Host h; h.e.setProgram(findProgram(h.e, "Bowed BBD")); h.e.reset();
            h.e.set(E::kAnalog, 0.0f); h.e.set(E::kLfo2Mode, (float)c.mode); h.e.set(E::kLfo2Div, 8.0f);   // 1/4
            if (c.rate > 0) h.e.set(E::kLfo2Rate, c.rate);
            h.e.set(E::modSrc(0), (float)excite::kSrcLfo2); h.e.set(E::modDst(0), (float)E::kLevel); h.e.set(E::modDep(0), 40.0f);
            std::vector<float> L, R;
            h.run(L, R, (int)(4 * h.sr), { mpc::MidiEvent::noteOn(0, 57, 100, 0) });
            std::printf("%-22s loudness period %d ms\n", c.name, period(L, h.sr));
        }
        // random routings on both lanes, notes, wheel, aftertouch: everything stays finite and bounded
        uint32_t r = 12345; auto rnd = [&r] { r = r * 1664525u + 1013904223u; return (r >> 8) / 16777216.0f; };
        int bad = 0; float pk = 0;
        for (int t = 0; t < 12; ++t)
        {
            Host h; h.e.setProgram((int)(rnd() * h.e.numPrograms()) % h.e.numPrograms()); h.e.reset();
            for (int l = 0; l < 2; ++l)
                for (int m = 0; m < excite::kModSlots; ++m)
                {
                    int k = (int)(rnd() * (float)E::kLaneParams); while (!h.e.canMap(k)) k = (int)(rnd() * (float)E::kLaneParams);   // any target, the filters too
                    h.e.set(E::laneIndex(l, E::modSrc(m)), (float)(1 + (int)(rnd() * 9)));
                    h.e.set(E::laneIndex(l, E::modDst(m)), (float)k);
                    h.e.set(E::laneIndex(l, E::modDep(m)), -100.0f + 200.0f * rnd());
                }
            for (int l = 0; l < 2; ++l) { h.e.set(E::laneIndex(l, E::kLfoMode), (float)(t % 3)); h.e.set(E::laneIndex(l, E::kLfo2Mode), (float)((t + 1) % 3)); }
            std::vector<float> L, R;
            std::vector<mpc::MidiEvent> on;
            for (int n : { 36, 48, 55, 60, 64, 72, 84 }) on.push_back(mpc::MidiEvent::noteOn(0, n, 30 + (int)(rnd() * 97), 0));
            on.push_back(mpc::MidiEvent::cc(0, 1, (int)(rnd() * 127), 0));
            h.run(L, R, (int)(1.5 * h.sr), on);
            std::vector<mpc::MidiEvent> off;
            for (int n : { 36, 48, 55, 60, 64, 72, 84 }) off.push_back(mpc::MidiEvent::noteOff(0, n, 0));
            h.run(L, R, h.sr, off);
            for (size_t i = 0; i < L.size(); ++i) { if (!std::isfinite(L[i]) || !std::isfinite(R[i])) { ++bad; break; } pk = std::max({ pk, std::fabs(L[i]), std::fabs(R[i]) }); }
        }
        std::printf("random routings: %d runs not finite, peak %.3f\n", bad, pk);
        return 0;
    }
    if (cmd == "modbench")
    {   // CPU of the routings: 16 voices, both exciters, 4 routings per lane vs none
        using E = ExciteBBD;
        for (int withMod = 0; withMod < 2; ++withMod)
        {
            Host h; h.e.setProgram(findProgram(h.e, "BBD Pad")); h.e.reset();
            if (withMod)
                for (int l = 0; l < 2; ++l)
                {
                    const int src[4] = { excite::kSrcLfo1, excite::kSrcLfo2, excite::kSrcEnv1, excite::kSrcVel };
                    const int dst[4] = { E::kFbCut, E::kLevel, E::kBlend, E::kDrive };
                    for (int m = 0; m < 4; ++m) { h.e.set(E::laneIndex(l, E::modSrc(m)), (float)src[m]); h.e.set(E::laneIndex(l, E::modDst(m)), (float)dst[m]); h.e.set(E::laneIndex(l, E::modDep(m)), 20.0f); }
                }
            std::vector<mpc::MidiEvent> chord;
            for (int k : { 0, 4, 7, 11, 12, 16, 19, 23 }) chord.push_back(mpc::MidiEvent::noteOn(0, 48 + k, 100, 0));
            std::vector<float> L, R;
            const auto t0 = std::chrono::steady_clock::now();
            h.run(L, R, (int)(5 * h.sr), chord);
            const double cpu = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            std::printf("BBD Pad chord, %s: %5.1f %% of one core (%d voices)\n", withMod ? "4 routings / lane" : "no routings     ", 100.0 * cpu / 5.0, h.e.activeVoices());
        }
        return 0;
    }
    if (cmd == "filter")
    {   // the exciter filter: spectral centroid of the output (brightness) for several settings, mix 100 % dry
        using E = ExciteBBD;
        auto centroid = [](const std::vector<float>& x, double sr) {
            // energy-weighted zero-crossing proxy: mean |dx| / mean |x| ~ 2 pi f_c / sr
            double a = 0, d = 0; for (size_t i = 1; i < x.size(); ++i) { a += std::fabs(x[i]); d += std::fabs(x[i] - x[i - 1]); }
            return a > 0 ? d / a * sr / (2.0 * M_PI) : 0.0;
        };
        struct Case { const char* name; float cut, res, env, mode, drive; };
        const Case cases[] = { { "open (bypassed)", 20000, 0, 0, 0, 0 }, { "LP 500 Hz", 500, 0, 0, 0, 0 }, { "LP 500 Hz res 80", 500, 80, 0, 0, 0 },
                               { "LP 200 Hz env +60", 200, 30, 60, 0, 0 }, { "BP 1 kHz", 1000, 40, 0, 50, 0 }, { "HP 2 kHz", 2000, 0, 0, 100, 0 },
                               { "LP 1 kHz drive 100", 1000, 0, 0, 0, 100 } };
        for (auto& c : cases)
        {
            Host h; h.e.setProgram(findProgram(h.e, "Init Pluck")); h.e.reset();
            h.e.set(E::kMix, 0.0f); h.e.set(E::kAnalog, 0.0f); h.e.set(E::kEnvSustain, 80.0f);
            h.e.set(E::fp(0, excite::kFCut), c.cut); h.e.set(E::fp(0, excite::kFRes), c.res); h.e.set(E::fp(0, excite::kFEnv), c.env);
            h.e.set(E::fp(0, excite::kFMode), c.mode); h.e.set(E::fp(0, excite::kFDrive), c.drive); h.e.set(E::fp(0, excite::kFDec), 150.0f);
            std::vector<float> L, R;
            h.run(L, R, (int)(0.05 * h.sr), { mpc::MidiEvent::noteOn(0, 48, 100, 0) });
            std::vector<float> a = L; L.clear(); R.clear();
            h.run(L, R, (int)(0.5 * h.sr));
            float pk = 0; bool fin = true; for (float v : L) { pk = std::max(pk, std::fabs(v)); fin &= std::isfinite(v); }
            std::printf("%-20s brightness first 50 ms %6.0f Hz, later %6.0f Hz, peak %.3f %s\n", c.name, centroid(a, h.sr), centroid(L, h.sr), pk, fin ? "" : "NOT FINITE");
        }
        return 0;
    }
    if (cmd == "sends")
    {   // how loud the FX come back: wet RMS relative to the dry lane, per send position (return 100 %)
        using E = ExciteBBD;
        auto run = [](int which, float send) {
            Host h; h.e.setProgram(findProgram(h.e, "Low Hum High Pluck")); h.e.reset();
            h.e.set(E::kChRet, 100.0f); h.e.set(E::kDlRet, 100.0f);
            h.e.set(which ? E::kSendDl : E::kSendCh, send);
            std::vector<float> L, R;
            std::vector<mpc::MidiEvent> on;
            for (int n : { 48, 60, 67, 76 }) on.push_back(mpc::MidiEvent::noteOn(0, n, 100, 0));
            h.run(L, R, (int)(3 * h.sr), on);
            return std::make_pair(L, R);
        };
        for (int which = 0; which < 2; ++which)
        {
            const auto dry = run(which, 0.0f);
            double ed = 0; for (size_t i = 0; i < dry.first.size(); ++i) ed += dry.first[i] * dry.first[i] + dry.second[i] * dry.second[i];
            std::printf("%s:", which ? "delay " : "chorus");
            for (float sd : { 10.0f, 25.0f, 50.0f, 75.0f, 100.0f })
            {
                const auto w = run(which, sd);
                double ew = 0; for (size_t i = 0; i < w.first.size(); ++i) { const double a = w.first[i] - dry.first[i], b = w.second[i] - dry.second[i]; ew += a * a + b * b; }
                std::printf("  %3.0f%% -> %+5.1f dB", sd, 10 * std::log10(ew / ed + 1e-12));
            }
            std::printf("   (wet vs dry)\n");
        }
        return 0;
    }
    if (cmd == "lfocut")
    {   // LFO 1 -> CUTOFF 1: brightness per 50 ms window should swing with the LFO (2 Hz)
        using E = ExciteBBD;
        for (float base : { 20000.0f, 1000.0f })
        {
            Host h; h.e.setProgram(findProgram(h.e, "Init Pluck")); h.e.reset();
            h.e.set(E::kMix, 0.0f); h.e.set(E::kEnvSustain, 80.0f); h.e.set(E::kLfoRate, 2.0f); h.e.set(E::kAnalog, 0.0f);
            h.e.set(E::fp(0, excite::kFCut), base); h.e.set(E::fp(0, excite::kFRes), 50.0f);
            h.e.set(E::modSrc(0), (float)excite::kSrcLfo1); h.e.set(E::modDst(0), (float)E::fp(0, excite::kFCut)); h.e.set(E::modDep(0), 40.0f);
            std::vector<float> L, R;
            h.run(L, R, 256, { mpc::MidiEvent::noteOn(0, 48, 100, 0) });
            std::printf("plan %d, fc:", h.e.debugPlan());
            for (int t = 0; t < 10; ++t) { h.run(L, R, (int)(0.05 * h.sr)); std::printf(" %.0f", h.e.debugFc()); }
            std::printf("\nbase %5.0f Hz, brightness per 50 ms:", base);
            const int w = (int)(0.05 * h.sr);
            for (size_t i = 0; i + w <= L.size(); i += w) { double a = 0, d = 0; for (int k = 1; k < w; ++k) { a += std::fabs(L[i + k]); d += std::fabs(L[i + k] - L[i + k - 1]); } std::printf(" %4.0f", d / (a + 1e-9) * h.sr / (2 * M_PI)); }
            std::printf("\n");
        }
        return 0;
    }
    if (cmd == "heat")
    {   // HEAT: level and brightness of the dry exciter path (mix 0) and the whole voice, by amount
        using E = ExciteBBD;
        for (float heat : { 0.0f, 25.0f, 50.0f, 100.0f })
        {
            double res[2];
            for (int mixOn = 0; mixOn < 2; ++mixOn)
            {
                Host h; h.e.setProgram(findProgram(h.e, "Cello")); h.e.reset();
                if (!mixOn) h.e.set(E::kMix, 0.0f);
                h.e.set(E::kHeat, heat);
                std::vector<float> L, R;
                h.run(L, R, (int)(1.5 * h.sr), { mpc::MidiEvent::noteOn(0, 45, 100, 0) });
                double a = 0, ab = 0, db = 0; for (size_t i = (size_t)h.sr / 2; i < L.size(); ++i) { a += L[i] * L[i]; ab += std::fabs(L[i]); db += std::fabs(L[i] - L[i - 1]); }
                res[mixOn] = 10 * std::log10(a / (L.size() - h.sr / 2) + 1e-12);
                if (mixOn) std::printf("   [brightness %4.0f Hz]", db / ab * h.sr / (2 * M_PI));
            }
            std::printf("heat %3.0f%%: exciter %+6.1f dB, voice %+6.1f dB\n", heat, res[0], res[1]);
        }
        return 0;
    }
    if (cmd == "lfovoice")
    {   // what an LFO routing does to the whole voice (normal Dry/Wet): level and brightness per 100 ms
        using E = ExciteBBD;
        struct Case { const char* name; int dst; float base, dep; };
        const Case cases[] = { { "LFO1 -> Cutoff 1 (open, +50%)", E::fp(0, excite::kFCut), 20000, 50 },
                               { "LFO1 -> Cutoff 1 (2 kHz, 50%)", E::fp(0, excite::kFCut), 2000, 50 },
                               { "LFO1 -> Fb Cut (7 kHz, 50%)", E::kFbCut, 7000, 50 } };
        for (auto& c : cases)
        {
            Host h; h.e.setProgram(findProgram(h.e, "Bowed BBD")); h.e.reset();
            h.e.set(E::kLfoRate, 1.0f); h.e.set(E::kLfoMode, 1.0f); h.e.set(c.dst, c.base);
            h.e.set(E::modSrc(0), (float)excite::kSrcLfo1); h.e.set(E::modDst(0), (float)c.dst); h.e.set(E::modDep(0), c.dep);
            std::vector<float> L, R;
            h.run(L, R, (int)(2.0 * h.sr), { mpc::MidiEvent::noteOn(0, 48, 100, 0) });
            std::printf("%-30s level dB / brightness Hz per 100 ms (2nd second):\n   ", c.name);
            const int w = (int)(0.1 * h.sr);
            for (size_t i = (size_t)h.sr; i + w <= L.size(); i += w)
            {
                double a = 0, ab = 0, d = 0; for (int k = 1; k < w; ++k) { a += L[i + k] * L[i + k]; ab += std::fabs(L[i + k]); d += std::fabs(L[i + k] - L[i + k - 1]); }
                std::printf(" %5.1f/%4.0f", 10 * std::log10(a / w + 1e-12), d / (ab + 1e-9) * h.sr / (2 * M_PI));
            }
            std::printf("\n");
        }
        return 0;
    }
    return kNotMine;
}
