// render/cmd_filter_unison.h - output filter / filter stress, unison stacks and width, unison stress
// (split out of render.cpp, 2026-12-13: verbatim; included by render.cpp, one translation unit)
#pragma once

static int cmdFilterUnison(const std::string& cmd, int argc, char** argv)
{
    if (cmd == "outfilter")
    {   // OUTPUT FILTER (after the resonator): per model at LP 800 Hz res 40 on a held C3 (Bowed BBD): level and
        // brightness vs open; LFO 1 -> Out Cutoff must sweep brightness, not just level; CPU with every filter on
        using E = ExciteBBD;
        auto stats = [](const std::vector<float>& x, size_t a, size_t b, double sr, double& db, double& br) {
            double e = 0, ab = 0, d = 0; for (size_t i = a + 1; i < b; ++i) { e += x[i] * x[i]; ab += std::fabs(x[i]); d += std::fabs(x[i] - x[i - 1]); }
            db = 10 * std::log10(e / (double)(b - a) + 1e-14); br = d / (ab + 1e-9) * sr / (2 * M_PI);
        };
        for (int m = -1; m < kNumModelNames; ++m)
        {
            Host h; h.e.setProgram(findProgram(h.e, "Bowed BBD")); h.e.reset(); h.e.set(E::kAnalog, 0.0f);
            if (m >= 0) { h.e.set(E::fp(2, excite::kFCut), 800.0f); h.e.set(E::fp(2, excite::kFRes), std::getenv("OF_RES") ? (float)std::atof(std::getenv("OF_RES")) : 40.0f); h.e.set(E::fm(2), (float)m); }
            std::vector<float> L, R; h.run(L, R, (int)(2.0 * h.sr), { mpc::MidiEvent::noteOn(0, 48, 100, 0) });
            double db, br; stats(L, (size_t)h.sr, L.size(), h.sr, db, br);
            bool fin = true; for (float v : L) fin = fin && std::isfinite(v);
            std::printf("%-8s level %6.1f dB, brightness %5.0f Hz%s\n", m < 0 ? "open" : kModelNames[m], db, br, fin ? "" : "  NOT FINITE");
        }
        for (int m : { 0, 3 })
        {   // LFO 1 (2 Hz) -> Out Cutoff, 40 %, base 1 kHz: per 50 ms
            Host h; h.e.setProgram(findProgram(h.e, "Bowed BBD")); h.e.reset(); h.e.set(E::kAnalog, 0.0f); h.e.set(E::kLfoPitch, 0.0f);
            h.e.set(E::fp(2, excite::kFCut), 1000.0f); h.e.set(E::fp(2, excite::kFRes), 30.0f); h.e.set(E::fm(2), (float)m);
            h.e.set(E::kLfoRate, 2.0f);
            h.e.set(E::modSrc(0), (float)excite::kSrcLfo1); h.e.set(E::modDst(0), (float)E::fp(2, excite::kFCut)); h.e.set(E::modDep(0), 40.0f);
            std::vector<float> L, R; h.run(L, R, (int)(1.5 * h.sr), { mpc::MidiEvent::noteOn(0, 48, 100, 0) });
            std::printf("LFO -> Out Cutoff (%s): dB/brightness per 50 ms:", kModelNames[m]);
            const size_t w = (size_t)(0.05 * h.sr);
            for (size_t i = (size_t)(1.0 * h.sr); i + w <= L.size(); i += w) { double db, br; stats(L, i, i + w, h.sr, db, br); std::printf(" %.0f/%.0f", db, br); }
            std::printf("\n");
        }
        for (int m : { 0, 2, 3, 7 })
        {   // CPU: 16 voices, all three filters on, this model
            Host h; h.e.setProgram(findProgram(h.e, "BBD Pad")); h.e.reset();
            for (int l = 0; l < 2; ++l) for (int x = 0; x < 3; ++x)
            { h.e.set(E::laneIndex(l, E::fp(x, excite::kFCut)), 2000.0f); h.e.set(E::laneIndex(l, E::fp(x, excite::kFRes)), 30.0f); h.e.set(E::laneIndex(l, E::fm(x)), (float)m); }
            std::vector<mpc::MidiEvent> chord;
            for (int k : { 0, 4, 7, 11, 12, 16, 19, 23 }) chord.push_back(mpc::MidiEvent::noteOn(0, 48 + k, 100, 0));
            std::vector<float> L, R;
            const auto t0 = std::chrono::steady_clock::now();
            h.run(L, R, (int)(5 * h.sr), chord);
            const double cpu = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            std::printf("CPU, 3 filters x %d voices, %-6s: %5.1f %% of one core\n", h.e.activeVoices(), kModelNames[m], 100.0 * cpu / 5.0);
        }
        return 0;
    }
    if (cmd == "fltstress")
    {   // the three voice filters at random extremes, every model, model / QUALITY switched mid-note, three rates:
        // the output must stay finite and bounded (the master soft clip holds it under ~1)
        using E = ExciteBBD;
        uint32_t seed = 12345; auto rnd = [&] { seed = seed * 1664525u + 1013904223u; return (float)(seed >> 8) / 16777216.0f; };
        int fails = 0;
        for (double sr : { 44100.0, 48000.0, 96000.0 })
            for (int run = 0; run < 12; ++run)
            {
                Host h(sr); h.e.setProgram(run % h.e.numPrograms()); h.e.reset(); h.e.set(E::kMaster, -24.0f);
                auto randomise = [&] {
                    for (int x = 0; x < 3; ++x)
                    {
                        h.e.set(E::fp(x, excite::kFCut), 20.0f * std::pow(1000.0f, rnd()));
                        h.e.set(E::fp(x, excite::kFRes), rnd() < 0.3f ? 100.0f : 100.0f * rnd());
                        h.e.set(E::fp(x, excite::kFEnv), 200.0f * rnd() - 100.0f);
                        h.e.set(E::fp(x, excite::kFKey), 100.0f * rnd());
                        h.e.set(E::fp(x, excite::kFMode), 100.0f * rnd());
                        h.e.set(E::fp(x, excite::kFDrive), rnd() < 0.3f ? 100.0f : 100.0f * rnd());
                        h.e.set(E::fp(x, excite::kFAcc), 100.0f * rnd());
                        h.e.set(E::fp(x, excite::kFAtt), 0.1f); h.e.set(E::fp(x, excite::kFDec), 5.0f + 500.0f * rnd());
                        h.e.set(E::fm(x), (float)(int)(rnd() * kNumModelNames));
                    }
                    h.e.set(E::kQuality, rnd() < 0.8f ? 1.0f : 0.0f);
                    if (const char* nx = std::getenv("FS_NEUTRAL"))   // debugging: one filter back to wide open
                    { const int x = std::atoi(nx); h.e.set(E::fp(x, excite::kFCut), 20000.0f); h.e.set(E::fp(x, excite::kFRes), 0.0f); h.e.set(E::fp(x, excite::kFMode), 0.0f); h.e.set(E::fp(x, excite::kFDrive), 0.0f); h.e.set(E::fp(x, excite::kFEnv), 0.0f); }
                };
                randomise();
                std::vector<float> L, R;
                std::vector<mpc::MidiEvent> on;
                for (int n : { 0, 24, 60, 96, 127 }) on.push_back(mpc::MidiEvent::noteOn(0, n, (int)(1 + rnd() * 126), 0));
                h.run(L, R, (int)(0.4 * sr), on);
                randomise();                                        // models / quality switched while the notes sound
                h.run(L, R, (int)(0.4 * sr));
                float peak = 0; bool bad = false;
                for (size_t i = 0; i < L.size(); ++i) { if (!std::isfinite(L[i]) || !std::isfinite(R[i])) bad = true; peak = std::max({ peak, std::fabs(L[i]), std::fabs(R[i]) }); }
                peak *= 15.85f;                                   // back to 0 dB master (the clip stayed linear)
                const bool fail = bad || peak > kLoudLimit;
                fails += fail;
                if (std::getenv("FS_DEBUG") && sr == 48000.0 && run == 5)
                {
                    float p1 = 0, p2 = 0; const size_t half = (size_t)(0.4 * sr);
                    for (size_t i = 0; i < L.size(); ++i) (i < half ? p1 : p2) = std::max(i < half ? p1 : p2, std::fabs(L[i]));
                    std::printf("run 5: peak first half %.3f, second %.3f; settings now:", p1 * 15.85f, p2 * 15.85f);
                    for (int x = 0; x < 3; ++x) std::printf(" [f%d cut %.0f res %.0f env %.0f mode %.0f drv %.0f model %d]", x, h.e.get(E::fp(x, excite::kFCut)), h.e.get(E::fp(x, excite::kFRes)), h.e.get(E::fp(x, excite::kFEnv)), h.e.get(E::fp(x, excite::kFMode)), h.e.get(E::fp(x, excite::kFDrive)), (int)h.e.get(E::fm(x)));
                    std::printf(" quality %d\n", (int)h.e.get(E::kQuality));
                }
                if (fail) std::printf("sr %.0f run %d (%s): peak %.3f %s\n", sr, run, h.e.programName(run % h.e.numPrograms()), peak, bad ? "NON-FINITE" : "TOO LOUD");
            }
        std::printf("filter stress: %d failures in 36 runs\n", fails);
        return fails ? 1 : 0;
    }
    if (cmd == "unison")
    {   // UNISON: stack sizes as notes arrive (8 voices), and the level of one note vs Off
        using E = ExciteBBD;
        const char* names[] = { "Off", "Dynamic", "2", "4", "8" };
        for (int u = 0; u < 5; ++u)
        {
            Host h; h.e.setProgram(findProgram(h.e, "BBD Pad")); h.e.reset(); h.e.set(E::kUnison, (float)u);
            const int keys[] = { 36, 48, 55, 64, 67, 72, 76, 79, 84 };
            std::vector<float> L, R;
            std::printf("%-8s stacks as notes arrive:", names[u]);
            for (int n = 0; n < 9; ++n)
            {
                h.run(L, R, (int)(0.05 * h.sr), { mpc::MidiEvent::noteOn(0, keys[n], 100, 0) });
                std::printf(" [");
                for (int k = 0; k <= n; ++k) std::printf("%d%s", h.e.debugStack(keys[k]), k < n ? " " : "");
                std::printf("]");
            }
            bool fin = true; for (float v : L) fin = fin && std::isfinite(v);
            std::printf("%s\n", fin ? "" : " NOT FINITE");
        }
        for (int u : { 0, 1, 4 })
        {   // one held note: level (dB rms, 1..2 s) and L/R correlation (width)
            Host h; h.e.setProgram(findProgram(h.e, "BBD Pad")); h.e.reset(); h.e.set(E::kUnison, (float)u);
            std::vector<float> L, R; h.run(L, R, (int)(2.0 * h.sr), { mpc::MidiEvent::noteOn(0, 48, 100, 0) });
            double e = 0, lr = 0, ll = 0, rr = 0;
            for (size_t i = (size_t)h.sr; i < L.size(); ++i) { e += 0.5 * (L[i] * L[i] + R[i] * R[i]); lr += L[i] * R[i]; ll += L[i] * L[i]; rr += R[i] * R[i]; }
            std::printf("one note, unison %-7s: level %6.1f dB, L/R correlation %.2f\n", names[u], 10 * std::log10(e / (L.size() - h.sr) + 1e-14), lr / std::sqrt(ll * rr + 1e-20));
        }
        return 0;
    }
    if (cmd == "uniwidth")
    {   // UNISON width / thickness: one held note per mode at the given width / detune. Prints L/R correlation (1 = mono)
        // and the loudness wobble (std of 20 ms rms / mean, the audible beating of the stack)
        using E = ExciteBBD;
        const char* names[] = { "Off", "Dynamic", "2", "4", "8" };
        const char* pre = argc > 2 ? argv[2] : "BBD Pad";
        const float wid = argc > 3 ? (float)std::atof(argv[3]) : 100.0f, det = argc > 4 ? (float)std::atof(argv[4]) : 15.0f;
        const int key = argc > 5 ? std::atoi(argv[5]) : 48;
        for (int u = 0; u < 5; ++u)
        {
            Host h; usePreset(h.e, pre); h.e.reset(); h.e.set(E::kUnison, (float)u);
            h.e.set(E::kUniWidth, wid); h.e.set(E::kUniDetune, det);
            std::vector<float> L, R; h.run(L, R, (int)(4.0 * h.sr), { mpc::MidiEvent::noteOn(0, key, 100, 0) });
            double e = 0, lr = 0, ll = 0, rr = 0, ss = 0, mm = 0;
            const size_t a = (size_t)h.sr;
            for (size_t i = a; i < L.size(); ++i) { e += 0.5 * (L[i] * L[i] + R[i] * R[i]); lr += L[i] * R[i]; ll += L[i] * L[i]; rr += R[i] * R[i];
                const double m = 0.5 * (L[i] + R[i]), s = 0.5 * (L[i] - R[i]); mm += m * m; ss += s * s; }
            const int w = (int)(0.02 * h.sr); std::vector<double> rm;
            for (size_t i = a; i + w <= L.size(); i += w) { double q = 0; for (int k = 0; k < w; ++k) q += L[i + k] * L[i + k] + R[i + k] * R[i + k]; rm.push_back(std::sqrt(q / (2 * w))); }
            double mu = 0, sd = 0; for (double v : rm) mu += v; mu /= rm.size(); for (double v : rm) sd += (v - mu) * (v - mu); sd = std::sqrt(sd / rm.size());
            std::printf("%-8s level %6.1f dB, L/R corr %5.2f, side/mid %6.1f dB, wobble %4.1f %%\n", names[u], 10 * std::log10(e / (L.size() - a) + 1e-14),
                        lr / std::sqrt(ll * rr + 1e-20), 10 * std::log10(ss / (mm + 1e-20) + 1e-14), 100 * sd / (mu + 1e-20));
            if (const char* o = std::getenv("UNI_WAV")) { char fn[512]; std::snprintf(fn, sizeof fn, "%s_%s.wav", o, names[u]); writeWav(fn, L, R, (int)h.sr); }
        }
        return 0;
    }
    if (cmd == "unistress")
    {   // random playing with UNISON: notes on / off, the pedal, mode and voice count changed while playing. Checks:
        // finite, bounded, and every key sounds on at least one card the moment it is pressed
        using E = ExciteBBD;
        uint32_t seed = 777; auto rnd = [&] { seed = seed * 1664525u + 1013904223u; return (float)(seed >> 8) / 16777216.0f; };
        Host h; h.e.setProgram(findProgram(h.e, "BBD Pad")); h.e.reset(); h.e.set(E::kMaster, -24.0f);
        std::vector<int> held; bool pedal = false; int lost = 0, checks = 0; float peak = 0; bool bad = false;
        for (int step = 0; step < 3000; ++step)
        {
            std::vector<mpc::MidiEvent> ev;
            const float r = rnd();
            if (r < 0.45f && held.size() < 10) { const int n = 30 + (int)(rnd() * 60); ev.push_back(mpc::MidiEvent::noteOn(0, n, 1 + (int)(rnd() * 126), 0)); held.push_back(n); }
            else if (r < 0.85f && !held.empty()) { const size_t k = (size_t)(rnd() * held.size()) % held.size(); const int n = held[k]; held.erase(held.begin() + (long)k);
                                                   bool still = false; for (int x : held) still |= x == n; if (!still) ev.push_back(mpc::MidiEvent::noteOff(0, n, 0)); }
            else if (r < 0.90f) { pedal = !pedal; mpc::MidiEvent m; m.size = 3; m.data[0] = 0xB0; m.data[1] = 64; m.data[2] = pedal ? 127 : 0; ev.push_back(m); }
            else if (r < 0.95f) h.e.set(E::kUnison, (float)(int)(rnd() * 5));
            else if (!std::getenv("US_NOVOICES")) h.e.set(E::kVoices, (float)(1 + (int)(rnd() * 8)));
            std::vector<float> L, R; h.run(L, R, 64 + (int)(rnd() * 400), ev);
            for (size_t i = 0; i < L.size(); ++i) { if (!std::isfinite(L[i]) || !std::isfinite(R[i])) bad = true; peak = std::max({ peak, std::fabs(L[i]), std::fabs(R[i]) }); }
            // the most recent held key must sound (older ones may be stolen when the cards run out)
            // a key just pressed must sound (older ones may have been stolen by later keys and stay silent: as in poly)
            const bool pressed = !ev.empty() && ev[0].isNoteOn();
            if (pressed && h.e.get(E::kVoices) > 1)
            {
                ++checks;
                if (h.e.debugStack(held.back()) == 0)
                {
                    ++lost;
                    if (std::getenv("US_DEBUG") && lost < 6)
                    {
                        std::printf("  step %d: newest %d silent; unison %d voices %d pedal %d, held:", step, held.back(), (int)h.e.get(E::kUnison), (int)h.e.get(E::kVoices), pedal);
                        for (int x : held) std::printf(" %d(%d)", x, h.e.debugStack(x));
                        std::printf(" | events:"); for (auto& m : ev) std::printf(" %02x/%d", m.data[0], m.data[1]);
                        std::printf("\n");
                    }
                }
            }
        }
        peak *= 15.85f;                                           // back to 0 dB master
        std::printf("unison stress: %s, peak %.3f, a key just pressed silent in %d of %d presses\n", bad ? "NON-FINITE" : "finite", peak, lost, checks);
        return (bad || peak > kLoudLimit || lost > 0) ? 1 : 0;
    }
    return kNotMine;
}
