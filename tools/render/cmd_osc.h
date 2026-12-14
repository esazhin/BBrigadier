// render/cmd_osc.h - the exciter oscillator: WARP / SYNC / FOLD aliasing and CPU
// (split out of render.cpp, 2026-12-13: verbatim; included by render.cpp, one translation unit)
#pragma once

static int cmdOsc(const std::string& cmd, int argc, char** argv)
{
    if (cmd == "wave")
    {   // v0.7 WARP / SYNC / FOLD, measured on the oscillator alone (48 kHz)
        const double sr = 48000.0;
        // 1. amounts 0: the original oscillator, bit for bit (shapes, notes, a pitch change, and after a warp excursion)
        {
            long diff = 0, total = 0;
            for (float shape : { 0.0f, 0.5f, 1.0f, 1.7f, 2.0f, 2.4f, 3.0f })
                for (double hz : { 55.0, 440.0, 3000.0, 12000.0 })
                {
                    excite::MorphOsc a; OldMorphOsc o; a.setSampleRate(sr); o.setSampleRate(sr); a.reset(0.3f); o.reset(0.3f);
                    for (int i = 0; i < 48000; ++i)
                    {
                        const float f = (float)(i < 24000 ? hz : hz * 1.37);
                        a.setFrequency(f); o.setFrequency(f);
                        // 10..30 ms: warp 30 % (oversampled), then 0: 100 ms hold + 5 ms crossfade, then the exact path again
                        const float w = i >= 480 && i < 1440 ? 0.3f : 0.0f;
                        const float ya = a.process(shape, w, 0.0f, 0.0f), yo = o.process(shape);
                        if (i < 480 || i > 1440 + 4800 + 240 + 1) { ++total; diff += ya != yo; }
                    }
                }
            std::printf("amounts 0 = the original oscillator: %ld of %ld samples differ (incl. after a warp excursion)\n", diff, total);
        }
        // 2. the two paths line up (the oversampled one at amounts ~0): the difference left is the band limit
        for (float shape : { 0.0f, 1.0f, 2.0f })
        {
            excite::MorphOsc a; OldMorphOsc o; a.setSampleRate(sr); o.setSampleRate(sr); a.setFrequency(440.0f); o.setFrequency(440.0f);
            double e = 0, s2 = 0;
            for (int i = 0; i < 9600; ++i) { const float ya = a.process(shape, 1e-6f, 0.0f, 0.0f), yo = o.process(shape); if (i > 4800) { e += (ya - yo) * (ya - yo); s2 += yo * yo; } }
            std::printf("oversampled path at ~0 vs original, %s 440 Hz: difference %.1f dB\n", shape == 0 ? "sine" : shape == 1 ? "tri " : "saw ", 10 * std::log10(e / s2));
        }
        // 3. SYNC keeps the note's pitch (non-integer ratios: at an integer ratio the synced wave IS that harmonic)
        for (double hz : { 110.0, 440.0, 880.0, 2093.0 })
            for (float sy : { 0.5f, 0.9f })
            {
                const auto y = oscRun(hz, 2.0f, 0.0f, sy, 0.0f, 48000 + 65536);
                const double f = estimateF0(y.data() + 48000, 16384, sr, 0.8 * hz, 1.25 * hz);
                const auto p = powerSpec(y, 48000);
                double strongest = -300; for (int k = 1; k * hz < 20000; ++k) strongest = std::max(strongest, harmonicDb(p, hz, k));
                std::printf("sync %3.0f %% (x%.2f) saw at %6.1f Hz: period %+.2f ct, fundamental %+.1f dB re the strongest partial\n",
                            sy * 100, std::exp2(3.0 * sy), hz, 1200 * std::log2(f / hz), -strongest);
            }
        // 4. WARP on the square = pulse width: the share of the cycle that is high (expected 50 - 48 x warp %)
        for (float w : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
        {
            const auto y = oscRun(100.0, 3.0f, w, 0.0f, 0.0f, 96000);
            long hi = 0; for (size_t i = 48000; i < y.size(); ++i) hi += y[i] > 0.0f;
            std::printf("warp %3.0f %% square: duty %.2f %% (expected %.2f %%)\n", w * 100, 100.0 * (double)hi / 48000.0, 50.0 - 48.0 * w);
        }
        // 5. FOLD raises the harmonics (sine 200 Hz): mean harmonic number, 3rd / 5th harmonic
        for (float fo : { 0.0f, 0.1f, 0.25f, 0.5f, 1.0f })
        {
            const auto y = oscRun(200.0, 0.0f, 0.0f, 0.0f, fo, 48000 + 65536);
            const auto p = powerSpec(y, 48000);
            std::printf("fold %3.0f %% sine 200 Hz: mean harmonic %5.2f, h3 %+6.1f dB, h5 %+6.1f dB, h9 %+6.1f dB\n", fo * 100,
                        meanHarmonic(p, 200.0), harmonicDb(p, 200.0, 3), harmonicDb(p, 200.0, 5), harmonicDb(p, 200.0, 9));
        }
        // 6. aliasing at high notes: non-harmonic energy 20 Hz .. 19 kHz, re the harmonics and re full scale (the original saw for scale)
        struct AC { const char* name; float shape, warp, sync, fold; };
        const AC cases[] = { { "saw (original path)", -1, 0, 0, 0 }, { "saw (4x path, ~0)", 2, 1e-6f, 0, 0 }, { "sine sync 90", 0, 0, 0.9f, 0 },{ "saw sync 100", 2, 0, 1, 0 }, { "saw sync 90", 2, 0, 0.9f, 0 },
                             { "saw fold 100", 2, 0, 0, 1 }, { "sine fold 100", 0, 0, 0, 1 }, { "saw sync 100 fold 100", 2, 0, 1, 1 },
                             { "square warp 100", 3, 1, 0, 0 }, { "saw warp 100", 2, 1, 0, 0 }, { "sine warp 100", 0, 1, 0, 0 }, { "saw warp 100 fold 100", 2, 1, 0, 1 }, { "saw warp 50 fold 50", 2, 0.5f, 0, 0.5f }, { "saw warp 100 sync 100", 2, 1, 1, 0 }, { "saw sync 70 fold 30", 2, 0, 0.7f, 0.3f }, { "sine all 100", 0, 1, 1, 1 }, { "square all 100", 3, 1, 1, 1 }, { "tri warp 50 sync 70", 1, 0.5f, 0.7f, 0 }, { "saw all 100", 2, 1, 1, 1 } };
        for (double hz : { 880.0, 1396.9, 2093.0 })
            for (const AC& c : cases)
            {
                std::vector<float> y;
                if (c.shape < 0) { OldMorphOsc o; o.setSampleRate(sr); o.setFrequency((float)hz); for (int i = 0; i < 48000 + 65536; ++i) y.push_back(o.process(2.0f)); }
                else y = oscRun(hz, c.shape, c.warp, c.sync, c.fold, 48000 + 65536);
                double ab = 0, lv = 0; const double rel = nonHarmonicDb(powerSpec(y, 48000), hz, sr, 19000.0, &ab);
                for (size_t i = 48000; i < y.size(); ++i) lv += (double)y[i] * y[i];
                std::printf("aliasing %6.1f Hz %-24s %6.1f dB re harmonics, %6.1f dBFS (output %5.1f dBFS rms)\n", hz, c.name, rel, ab, 10 * std::log10(2.0 * lv / (double)(y.size() - 48000)));
            }
        // 7. switching paths mid-note (an LFO through 0): the largest second difference vs a steady oversampled sine
        {
            excite::MorphOsc a; a.setSampleRate(sr); a.setFrequency(220.0f);
            std::vector<float> y;
            for (int i = 0; i < 96000; ++i)
            {   // 0..0.2 s off, 0.2..0.5 s warp 2 % (switches in), then 0 (out after 100 ms)
                const float w = i >= 9600 && i < 24000 ? 0.02f : 0.0f;
                y.push_back(a.process(0.0f, w, 0.0f, 0.0f));
            }
            auto d2 = [&](size_t i0, size_t i1) { double m = 0; for (size_t i = i0; i < i1; ++i) m = std::max(m, (double)std::fabs(y[i] - 2 * y[i - 1] + y[i - 2])); return m; };
            std::printf("path switch, sine 220 Hz warp 0 > 2 %% > 0: 2nd difference in / out %.2f / %.2f x steady\n",
                        d2(9600, 9600 + 2000) / d2(14000, 20000), d2(24000, 24000 + 7000) / d2(14000, 20000));
        }
        return 0;
    }
    if (cmd == "wavebench")
    {   // CPU: 16 cards busy (both lanes, 8 voices each, both exciters, an 8-note chord), amounts 0 vs > 0
        // held: both exciters' envelopes open (sustain 80 %); plucked: Init Pluck's 40 ms exciter (idle exciters cost nothing)
        for (int pluck = 0; pluck < 2; ++pluck)
        for (int base : { 36, 60 })
            for (float amt : { 0.0f, 30.0f })
            {
                Host h;
                for (int l = 0; l < 2; ++l)
                {
                    h.e.set(ExciteBBD::laneIndex(l, ExciteBBD::kVoices), 8.0f); h.e.set(ExciteBBD::laneIndex(l, ExciteBBD::kEx2On), 1.0f);
                    if (!pluck) { h.e.set(ExciteBBD::laneIndex(l, ExciteBBD::kEnvSustain), 80.0f); h.e.set(ExciteBBD::laneIndex(l, ExciteBBD::kEnv2Sustain), 80.0f); }
                    for (int k : { ExciteBBD::kExWarp, ExciteBBD::kExSync, ExciteBBD::kExFold, ExciteBBD::kEx2Warp, ExciteBBD::kEx2Sync, ExciteBBD::kEx2Fold })
                        h.e.set(ExciteBBD::laneIndex(l, k), amt);
                }
                std::vector<mpc::MidiEvent> chord;
                for (int k : { 0, 4, 7, 11, 12, 16, 19, 23 }) chord.push_back(mpc::MidiEvent::noteOn(0, base + k, 100, 0));
                std::vector<float> L, R; L.reserve(480000); R.reserve(480000);
                const auto t0 = std::chrono::steady_clock::now();
                h.run(L, R, (int)(5 * h.sr), chord);
                const double cpu = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                std::printf("16 voices x 2 exciters, %s, chord from %d, warp/sync/fold %2.0f %%: %5.1f %% of one core\n", pluck ? "plucked" : "held   ", base, amt, 100.0 * cpu / 5.0);
            }
        // the oscillator alone, per call
        for (int mode = 0; mode < 2; ++mode)
        {
            excite::MorphOsc a; a.setSampleRate(48000.0); a.setFrequency(440.0f);
            const int n = 4800000; float acc = 0;
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < n; ++i) acc += a.process(2.0f, mode ? 0.3f : 0.0f, mode ? 0.3f : 0.0f, mode ? 0.3f : 0.0f);
            const double cpu = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            std::printf("one oscillator, %s: %.1f ns per sample (%.3f %% of a core at 48 kHz)%s\n", mode ? "oversampled (all 30 %)" : "original path", 1e9 * cpu / n, 100.0 * cpu / (n / 48000.0), acc == 12345.0f ? " " : "");
        }
        return 0;
    }
    return kNotMine;
}
