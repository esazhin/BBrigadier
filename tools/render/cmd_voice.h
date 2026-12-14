// render/cmd_voice.h - the voice measured: BBD artifacts, beating, partials, loop loss, release, aftertouch, FB TRACK
// (split out of render.cpp, 2026-12-13: verbatim; included by render.cpp, one translation unit)
#pragma once

static int cmdVoice(const std::string& cmd, int argc, char** argv)
{
    if (cmd == "artifacts")
    {   // (1) beating: loudness wobble of Bowed BBD (single note and a chord) - depth in dB and its main rate;
        // (2) the delay: spectrum of the repeats (band energies) vs the dry note
        using E = ExciteBBD;
        auto wobble = [](const std::vector<float>& L, double sr, double& rate) {
            const int fr = (int)(0.01 * sr); std::vector<double> e;
            for (size_t i = (size_t)(1.5 * sr); i + fr < L.size(); i += fr) { double a = 0; for (int k = 0; k < fr; ++k) a += L[i + k] * L[i + k]; e.push_back(10 * std::log10(a / fr + 1e-12)); }
            double m = 0; for (double x : e) m += x; m /= e.size();
            double v = 0; for (double& x : e) { x -= m; v += x * x; }
            double best = 0; rate = 0;
            for (double f = 0.5; f <= 20.0; f += 0.25) { double c = 0, sn = 0; for (size_t i = 0; i < e.size(); ++i) { c += e[i] * std::cos(2 * M_PI * f * i * 0.01); sn += e[i] * std::sin(2 * M_PI * f * i * 0.01); } const double p = c * c + sn * sn; if (p > best) { best = p; rate = f; } }
            return std::sqrt(v / e.size());
        };
        struct Case { const char* name; float lfoPitch, analog, noise; float chorus; };
        const Case cases[] = { { "as is", 6, 40, 70, 0 }, { "as is + chorus", 6, 40, 70, 60 }, { "no vibrato", 0, 40, 70, 0 },
                               { "no vibrato + chorus", 0, 40, 70, 60 }, { "no vibrato, analog 0", 0, 0, 70, 0 }, { "vibrato, noise 100", 6, 40, 100, 0 } };
        for (int chord = 0; chord < 2; ++chord)
            for (auto& c : cases)
            {
                Host h; h.e.setProgram(findProgram(h.e, "Bowed BBD")); h.e.reset();
                h.e.set(E::kLfoPitch, c.lfoPitch); h.e.set(E::kAnalog, c.analog); h.e.set(E::kExcNoise, c.noise); h.e.set(E::kSendCh, c.chorus);
                std::vector<mpc::MidiEvent> on;
                for (int n : chord ? std::vector<int>{ 48, 52, 55, 60 } : std::vector<int>{ 48 }) on.push_back(mpc::MidiEvent::noteOn(0, n, 100, 0));
                std::vector<float> L, R;
                h.run(L, R, (int)(4.0 * h.sr), on);
                double rate; const double w = wobble(L, h.sr, rate);
                std::printf("%s %-22s loudness wobble %.2f dB rms, strongest at %.2f Hz\n", chord ? "chord" : "note ", c.name, w, rate);
            }
        // by interval (Analog 0, no vibrato, no chorus): equal-tempered near-coincident harmonics beat
        for (auto iv : { std::make_pair("octave", 12), std::make_pair("fifth", 7), std::make_pair("major third", 4), std::make_pair("minor third", 3) })
        {
            Host h; h.e.setProgram(findProgram(h.e, "Bowed BBD")); h.e.reset();
            h.e.set(E::kLfoPitch, 0.0f); h.e.set(E::kAnalog, 0.0f);
            std::vector<float> L, R;
            h.run(L, R, (int)(4.0 * h.sr), { mpc::MidiEvent::noteOn(0, 48, 100, 0), mpc::MidiEvent::noteOn(0, 48 + iv.second, 100, 0) });
            double rate; const double w = wobble(L, h.sr, rate);
            std::printf("interval %-12s loudness wobble %.2f dB rms, strongest at %.2f Hz\n", iv.first, w, rate);
        }
        // delay: a short pluck, then the band energies (dB) of the dry note's first 300 ms vs the repeats 1..3 s later
        auto bands = [](const std::vector<float>& x, size_t a, size_t b, double sr) {
            const double fs[] = { 250, 1000, 3000, 6000, 9000, 12000, 15000, 18000 };
            std::printf("   ");
            for (double f : fs)
            {   // Goertzel power around f (averaged over 5 nearby bins)
                double p = 0;
                for (int d = -2; d <= 2; ++d)
                {
                    const double w = 2 * M_PI * (f * (1 + 0.02 * d)) / sr, cw = 2 * std::cos(w); double s1 = 0, s2 = 0;
                    for (size_t i = a; i < b; ++i) { const double s0 = x[i] + cw * s1 - s2; s2 = s1; s1 = s0; }
                    p += s1 * s1 + s2 * s2 - cw * s1 * s2;
                }
                std::printf(" %5.0fHz %6.1f", f, 10 * std::log10(p / (double)(b - a) + 1e-15));
            }
            std::printf("\n");
        };
        for (float t : { 375.0f, 120.0f, 800.0f })
        {
            Host h; h.e.setProgram(findProgram(h.e, "Init Pluck")); h.e.reset();
            h.e.set(E::kSendDl, 70.0f); h.e.set(E::kDlSync, 0.0f); h.e.set(E::kDlTime, t); h.e.set(E::kDlFb, 40.0f); h.e.set(E::kEnvDecay, 30.0f);
            std::vector<float> L, R;
            h.run(L, R, 64, { mpc::MidiEvent::noteOn(0, 60, 100, 0) });
            h.run(L, R, 3000, { mpc::MidiEvent::noteOff(0, 60, 0) });
            h.run(L, R, (int)(3.5 * h.sr));
            std::printf("delay %4.0f ms: dry note (0-0.3 s):\n", t); bands(L, 0, (size_t)(0.3 * h.sr), h.sr);
            std::printf("  repeats (1-3 s):\n"); bands(L, (size_t)(1.0 * h.sr), (size_t)(3.0 * h.sr), h.sr);
        }
        return 0;
    }
    if (cmd == "amchord")
    {
        // Am second inversion, low (E2 A2 C3): our wobble vs three ideal saws (a plain synth) at the same pitches
        using E = ExciteBBD;
        auto wobble = [](const std::vector<float>& L, double sr, double& rate) {
            const int fr = (int)(0.01 * sr); std::vector<double> e;
            for (size_t i = (size_t)(1.5 * sr); i + fr < L.size(); i += fr) { double a = 0; for (int k = 0; k < fr; ++k) a += L[i + k] * L[i + k]; e.push_back(10 * std::log10(a / fr + 1e-12)); }
            double m = 0; for (double x : e) m += x; m /= e.size();
            double v = 0; for (double& x : e) { x -= m; v += x * x; }
            double best = 0; rate = 0;
            for (double f = 0.5; f <= 30.0; f += 0.25) { double c = 0, sn = 0; for (size_t i = 0; i < e.size(); ++i) { c += e[i] * std::cos(2 * M_PI * f * i * 0.01); sn += e[i] * std::sin(2 * M_PI * f * i * 0.01); } const double p = c * c + sn * sn; if (p > best) { best = p; rate = f; } }
            return std::sqrt(v / e.size());
        };
        const int notes[3] = { 40, 45, 48 };
        {   // reference: ideal saws (naive, 4 kHz one-pole low-pass like a dark synth)
            const double sr = 48000; std::vector<float> L((size_t)(4 * sr));
            double ph[3] = { 0, 0.3, 0.7 }, lp = 0; const double a = 1 - std::exp(-2 * M_PI * 4000 / sr);
            for (size_t i = 0; i < L.size(); ++i)
            {
                double x = 0;
                for (int k = 0; k < 3; ++k) { ph[k] += 440.0 * std::pow(2.0, (notes[k] - 69 + 12) / 12.0) / sr; ph[k] -= std::floor(ph[k]); x += 2 * ph[k] - 1; }
                lp += a * (x - lp); L[i] = (float)(0.1 * lp);
            }
            double rate; const double w = wobble(L, sr, rate);
            std::printf("%-40s wobble %.2f dB rms at %.2f Hz\n", "reference: 3 ideal saws (E2 A2 C3)", w, rate);
            // the same, bright: no low-pass, and with every harmonic at equal level (what a resonant comb does)
            std::vector<float> B(L.size()), C(L.size());
            double ph2[3] = { 0, 0.3, 0.7 };
            for (size_t i = 0; i < B.size(); ++i)
            {
                double x = 0, y = 0;
                for (int k = 0; k < 3; ++k)
                {
                    const double f = 440.0 * std::pow(2.0, (notes[k] - 69 + 12) / 12.0);
                    ph2[k] += f / sr; ph2[k] -= std::floor(ph2[k]); x += 2 * ph2[k] - 1;
                    for (int n = 1; n * f < 4000; ++n) y += 0.3 * std::sin(2 * M_PI * n * ph2[k]) / std::sqrt((double)n);
                }
                B[i] = (float)(0.1 * x); C[i] = (float)(0.05 * y);
            }
            double r2; double w2 = wobble(B, sr, r2);
            std::printf("%-40s wobble %.2f dB rms at %.2f Hz\n", "reference: saws, no low-pass", w2, r2);
            w2 = wobble(C, sr, r2);
            std::printf("%-40s wobble %.2f dB rms at %.2f Hz\n", "reference: harmonics 1/sqrt(n) to 4 kHz", w2, r2);
        }
        struct Case { const char* name; float analog, lfo, master, noise, fbCut = 4000, fbTrack = 100, mix = 90, fb = -1; };
        for (const Case c : { Case{ "Bowed BBD as is", 40, 6, 0, 70 }, Case{ "Bowed BBD analog 0, no vibrato", 0, 0, 0, 70 },
                              Case{ "  ... master -18 dB (no soft clip)", 0, 0, -18, 70 }, Case{ "  ... noise 0 (saw bow)", 0, 0, -18, 0 },
                              Case{ "  ... noise 100", 0, 0, -18, 100 }, Case{ "  ... Fb Cut 20k (no stretch)", 0, 0, -18, 70, 20000 },
                              Case{ "  ... Fb Track 0", 0, 0, -18, 70, 4000, 0 }, Case{ "  ... dry only (mix 0)", 0, 0, -18, 70, 4000, 100, 0 },
                              Case{ "  ... feedback 90 %", 0, 0, -18, 70, 4000, 100, 90, 90 } })
        {
            Host h; h.e.setProgram(findProgram(h.e, "Bowed BBD")); h.e.reset();
            h.e.set(E::kAnalog, c.analog); h.e.set(E::kLfoPitch, c.lfo); h.e.set(E::kMaster, c.master); h.e.set(E::kExcNoise, c.noise);
            h.e.set(E::kFbCut, c.fbCut); h.e.set(E::kFbTrack, c.fbTrack); h.e.set(E::kMix, c.mix); if (c.fb > 0) h.e.set(E::kFeedback, c.fb);
            std::vector<mpc::MidiEvent> on; for (int n : notes) on.push_back(mpc::MidiEvent::noteOn(0, n, 100, 0));
            std::vector<float> L, R; h.run(L, R, (int)(4 * h.sr), on);
            float pk = 0; for (float v : L) pk = std::max(pk, std::fabs(v));
            double rate; const double w = wobble(L, h.sr, rate);
            // slow beating only: loudness in 100 ms frames (the fast roughness averages out), its rms swing
            const int fr = (int)(0.1 * h.sr); std::vector<double> e;
            for (size_t i = (size_t)(1.5 * h.sr); i + fr < L.size(); i += fr) { double a = 0; for (int k = 0; k < fr; ++k) a += L[i + k] * L[i + k]; e.push_back(10 * std::log10(a / fr + 1e-12)); }
            double m = 0; for (double x : e) m += x; m /= e.size(); double v = 0; for (double x : e) v += (x - m) * (x - m);
            std::printf("%-40s wobble %.2f dB rms at %.2f Hz (peak %.2f), SLOW (0.1-5 Hz) %.2f dB\n", c.name, w, rate, pk, std::sqrt(v / e.size()));
            if (c.master == 0 && c.analog == 0) writeWav(outPath("am.wav").c_str(), L, R, (int)h.sr);
        }
        {   // spectrum: each note's harmonics 1..6 in dB relative to its fundamental (ours vs an ideal saw = -6, -9.5, -12 ...)
            auto amp = [](const std::vector<float>& x, size_t a, size_t b, double sr, double f) {
                const double w = 2 * M_PI * f / sr; double c = 0, s = 0;
                for (size_t i = a; i < b; ++i) { const double win = 0.5 - 0.5 * std::cos(2 * M_PI * (i - a) / (b - a)); c += x[i] * win * std::cos(w * i); s += x[i] * win * std::sin(w * i); }
                return 10 * std::log10(c * c + s * s + 1e-20);
            };
          for (float fc : { 4000.0f, 20000.0f })
          {
            Host h; h.e.setProgram(findProgram(h.e, "Bowed BBD")); h.e.reset(); h.e.set(E::kAnalog, 0.0f); h.e.set(E::kLfoPitch, 0.0f);
            h.e.set(E::kFbCut, fc); std::printf("Fb Cut %.0f:\n", fc);
            std::vector<mpc::MidiEvent> on; for (int n : notes) on.push_back(mpc::MidiEvent::noteOn(0, n, 100, 0));
            std::vector<float> L, R; h.run(L, R, (int)(4 * h.sr), on);
            for (int n : notes)
            {
                const double f = 440.0 * std::pow(2.0, (n - 69) / 12.0), a1 = amp(L, (size_t)(1.5 * h.sr), (size_t)(3.5 * h.sr), h.sr, f);
                std::printf("note %d harmonics 2..6 vs fundamental (saw: -6 -9.5 -12 -14 -15.6):", n);
                for (int k = 2; k <= 6; ++k) std::printf(" %+6.1f", amp(L, (size_t)(1.5 * h.sr), (size_t)(3.5 * h.sr), h.sr, k * f) - a1);
                std::printf("\n");
            }
          }
        }
        // one note alone: does a single voice wobble?
        for (int n : notes)
        {
            Host h; h.e.setProgram(findProgram(h.e, "Bowed BBD")); h.e.reset(); h.e.set(E::kAnalog, 0.0f); h.e.set(E::kLfoPitch, 0.0f);
            std::vector<float> L, R; h.run(L, R, (int)(4 * h.sr), { mpc::MidiEvent::noteOn(0, n, 100, 0) });
            double rate; const double w = wobble(L, h.sr, rate);
            std::printf("single note %d                            wobble %.2f dB rms at %.2f Hz\n", n, w, rate);
        }
        return 0;
    }
    if (cmd == "partials")
    {   // the loop's own overtones (free ring after a noise burst): cents off n x f0, for n = 1..12
        using E = ExciteBBD;
        auto peakHz = [](const std::vector<float>& x, size_t a, size_t b, double sr, double f) {
            double best = 0, bf = f;
            for (double t = f * 0.97; t <= f * 1.03; t += f * 0.0002)
            {
                const double w = 2 * M_PI * t / sr; double c = 0, s = 0;
                for (size_t i = a; i < b; ++i) { const double win = 0.5 - 0.5 * std::cos(2 * M_PI * (i - a) / (b - a)); c += x[i] * win * std::cos(w * i); s += x[i] * win * std::sin(w * i); }
                if (c * c + s * s > best) { best = c * c + s * s; bf = t; }
            }
            return bf;
        };
        struct Case { const char* name; float fbTrack, fbCut; };
        for (int note : { 40, 52 })
            for (const Case c : { Case{ "as is (Fb Track 100, Fb Cut 4k)", 100, 4000 }, Case{ "Fb Track 0", 0, 4000 }, Case{ "Fb Track 0, Fb Cut 20k", 0, 20000 } })
            {
                Host h; h.e.setProgram(findProgram(h.e, "Bowed BBD")); h.e.reset();
                h.e.set(E::kAnalog, 0.0f); h.e.set(E::kLfoPitch, 0.0f); h.e.set(E::kExcNoise, 100.0f); h.e.set(E::kMix, 100.0f);
                h.e.set(E::kEnvAttack, 0.5f); h.e.set(E::kEnvDecay, 20.0f); h.e.set(E::kEnvSustain, 0.0f); h.e.set(E::kInCut, 12000.0f);
                h.e.set(E::kFbTrack, c.fbTrack); h.e.set(E::kFbCut, c.fbCut);
                std::vector<float> L, R; h.run(L, R, (int)(2.5 * h.sr), { mpc::MidiEvent::noteOn(0, note, 100, 0) });
                const double f0 = 440.0 * std::pow(2.0, (note - 69) / 12.0);
                std::printf("note %d %-32s cents off n*f0:", note, c.name);
                for (int n = 1; n <= 12; ++n)
                {
                    const double f = peakHz(L, (size_t)(0.5 * h.sr), (size_t)(2.5 * h.sr), h.sr, n * f0);
                    std::printf(" %+5.1f", 1200 * std::log2(f / (n * f0)));
                }
                std::printf("\n");
            }
        return 0;
    }
    if (cmd == "loss")
    {   // the loop's per-pass gain at harmonics 1..8 of a held E2 (Bowed BBD): who takes the overtones' energy
        using E = ExciteBBD;
        Host h; h.e.setProgram(findProgram(h.e, "Bowed BBD")); h.e.reset(); h.e.set(E::kAnalog, 0.0f); h.e.set(E::kLfoPitch, 0.0f);
        std::vector<float> L, R; h.run(L, R, (int)(1.0 * h.sr), { mpc::MidiEvent::noteOn(0, 40, 100, 0) });
        const excite::Voice* v = h.e.debugVoice();
        for (int n = 1; n <= 8; ++n)
        {
            double b, l, q; v->debugLoss(n, b, l, q);
            std::printf("harmonic %d: BBD filters %.5f  feedback LP %.5f  Fb Track EQ %.5f  -> product %.5f\n", n, b, l, q, b * l * q);
        }
        return 0;
    }
    if (cmd == "spec")
    {
        // one held E2 on Bowed BBD: harmonics 2..8 vs the fundamental, varying one thing at a time
        using E = ExciteBBD;
        auto amp = [](const std::vector<float>& x, size_t a, size_t b, double sr, double f) {
            const double w = 2 * M_PI * f / sr; double c = 0, s = 0;
            for (size_t i = a; i < b; ++i) { const double win = 0.5 - 0.5 * std::cos(2 * M_PI * (i - a) / (b - a)); c += x[i] * win * std::cos(w * i); s += x[i] * win * std::sin(w * i); }
            return 10 * std::log10(c * c + s * s + 1e-20);
        };
        struct Case { const char* name; std::vector<std::pair<int, float>> set; };
        const Case cases[] = {
            { "as is", {} },
            { "Input Cut 20k", { { E::kInCut, 20000 } } },
            { "noise 0 (saw)", { { E::kExcNoise, 0 } } },
            { "noise 0, Input Cut 20k", { { E::kExcNoise, 0 }, { E::kInCut, 20000 } } },
            { "feedback 90", { { E::kFeedback, 90 } } },
            { "feedback 70", { { E::kFeedback, 70 } } },
            { "Fb Track 0", { { E::kFbTrack, 0 } } },
            { "mix 100 (wet only)", { { E::kMix, 100 } } },
            { "Drive 0", { { E::kDrive, 0 } } },
            { "filter 1 open", { { E::fp(0, excite::kFCut), 20000 } } },
            { "exciter -24 dB, Drive 0", { { E::kExcLevel, 4 }, { E::kDrive, 0 } } },
            { "fb 90, exciter -24, Drive 0", { { E::kExcLevel, 4 }, { E::kDrive, 0 }, { E::kFeedback, 90 } } },
            { "fb 50, exciter -24, Drive 0", { { E::kExcLevel, 4 }, { E::kDrive, 0 }, { E::kFeedback, 50 } } },
            { "stages 4096", { { E::kStages, 3 } } },
            { "stages 256", { { E::kStages, 1 } } },
        };
        for (auto& c : cases)
        {
            Host h; h.e.setProgram(findProgram(h.e, "Bowed BBD")); h.e.reset(); h.e.set(E::kAnalog, 0.0f); h.e.set(E::kLfoPitch, 0.0f);
            for (auto& kv : c.set) h.e.set(kv.first, kv.second);
            std::vector<float> L, R; h.run(L, R, (int)(3.5 * h.sr), { mpc::MidiEvent::noteOn(0, 40, 100, 0) });
            const double f = 440.0 * std::pow(2.0, (40 - 69) / 12.0), a1 = amp(L, (size_t)(1.5 * h.sr), (size_t)(3.5 * h.sr), h.sr, f);
            std::printf("%-26s h1 %6.1f dB | h2..8:", c.name, a1 - 100);
            for (int k = 2; k <= 8; ++k) std::printf(" %+6.1f", amp(L, (size_t)(1.5 * h.sr), (size_t)(3.5 * h.sr), h.sr, k * f) - a1);
            std::printf("\n");
        }
        std::printf("ideal saw:                              h2..8:   -6.0   -9.5  -12.0  -14.0  -15.6  -16.9  -18.1\n");
        return 0;
    }
    if (cmd == "reldamp")
    {   // time from note off until the output is 40 / 60 dB down, against REL DAMP (held C3, then released)
        using E = ExciteBBD;
        for (const char* prog : { "Bowed BBD", "Init Pluck" })
            for (float rel : { -1.0f, 5.0f })   // exciter release: as the preset / 5 ms
            {
                std::printf("%s, exciter release %s:\n", prog, rel < 0 ? "as preset" : "5 ms");
                for (float d : { 0.0f, 30.0f, 50.0f, 70.0f, 85.0f, 100.0f })
                {
                    Host h; h.e.setProgram(findProgram(h.e, prog)); h.e.reset(); h.e.set(E::kRelDamp, d); h.e.set(E::kFeedback, 99.0f);
                    if (rel > 0) h.e.set(E::kEnvRelease, rel);
                    std::vector<float> L, R;
                    h.run(L, R, (int)(1.0 * h.sr), { mpc::MidiEvent::noteOn(0, 48, 100, 0) });
                    const size_t off = L.size();
                    h.run(L, R, (int)(6.0 * h.sr), { mpc::MidiEvent::noteOff(0, 48, 0) });
                    const int w = (int)(0.01 * h.sr);
                    auto rms = [&](size_t i) { double a = 0; for (int k = 0; k < w; ++k) a += L[i + k] * L[i + k]; return 10 * std::log10(a / w + 1e-14); };
                    const double ref = rms(off - w);
                    double t40 = -1, t60 = -1;
                    for (size_t i = off; i + w < L.size(); i += w / 2)
                    {
                        const double db = rms(i) - ref;
                        if (t40 < 0 && db < -40) t40 = (i - off) / h.sr;
                        if (t60 < 0 && db < -60) { t60 = (i - off) / h.sr; break; }
                    }
                    std::printf("  rel damp %3.0f%%: -40 dB after %5.0f ms, -60 dB after %5.0f ms\n", d, t40 * 1000, t60 * 1000);
                }
            }
        return 0;
    }
    if (cmd == "relcurve")
    {   // REL DAMP decay CURVE: level after note off (dB vs the last 50 ms held) at fixed times, vs the knob's T60 claim
        // (a true T60 is a straight line in dB: -60 x t / T60). usage: relcurve [preset] [note] [fb]
        using E = ExciteBBD;
        const char* prog = argc > 2 ? argv[2] : "Init Pluck";
        const int note = argc > 3 ? std::atoi(argv[3]) : 48;
        const float fb = argc > 4 ? (float)std::atof(argv[4]) : -1.0f;
        const double ts[] = { 0.05, 0.1, 0.2, 0.4, 0.8, 1.6, 3.2, 5.0 };
        std::printf("%s note %d%s: dB after note off at", prog, note, fb >= 0 ? " (fb set)" : "");
        for (double t : ts) std::printf(" %6.0fms", t * 1000);
        std::printf("\n");
        for (float d : { 0.0f, 1.0f, 5.0f, 10.0f, 20.0f, 30.0f, 50.0f, 70.0f })
        {
            Host h; h.e.setProgram(findProgram(h.e, prog)); h.e.reset(); h.e.set(E::kRelDamp, d);
            if (fb >= 0) h.e.set(E::kFeedback, fb);
            std::vector<float> L, R;
            h.run(L, R, (int)(1.0 * h.sr), { mpc::MidiEvent::noteOn(0, (uint8_t)note, 100, 0) });
            const size_t off = L.size();
            h.run(L, R, (int)(5.2 * h.sr), { mpc::MidiEvent::noteOff(0, (uint8_t)note, 0) });
            const int w = (int)(0.05 * h.sr);
            if (std::getenv("F0ONLY"))
            {   // only the fundamental (RBJ band-pass, Q 8, both channels): the harmonics die faster than f0 by nature
                const double f0 = 440.0 * std::pow(2.0, (note - 69) / 12.0), wc = 2 * 3.14159265358979 * f0 / h.sr, al = std::sin(wc) / 16;
                const double b0 = al / (1 + al), a1 = -2 * std::cos(wc) / (1 + al), a2 = (1 - al) / (1 + al);
                for (auto* v : { &L, &R }) { double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
                    for (auto& x : *v) { const double y = b0 * x - b0 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = x; y2 = y1; y1 = y; x = (float)y; } }
            }
            auto pw = [&](size_t i) { double a = 0; for (int k = 0; k < w; ++k) a += L[i + k] * L[i + k] + R[i + k] * R[i + k]; return 10 * std::log10(a / w + 1e-20); };
            const double ref = pw(off - w);
            std::printf("  rel damp %3.0f%% (T60 %5.0f ms):", d, d > 0 ? 4000.0 * std::pow(0.01, d / 100.0) : 0.0);
            for (double t : ts) std::printf(" %8.1f", pw(off + (size_t)(t * h.sr) - w / 2) - ref);
            size_t cut = off; double last = 0;   // where the tail stops dead (the card sleeps), and its level just before
            for (size_t i = off; i + w < L.size(); i += w / 5) { const double db = pw(i) - ref; if (db < -140) { cut = i; break; } last = db; }
            std::printf("   | held %5.1f dBFS, stops at %5.0f ms from %6.1f dB\n", ref, cut > off ? (cut - off) * 1000.0 / h.sr : -1.0, last);
        }
        return 0;
    }
    if (cmd == "aftertouch")
    {   // AFTERTOUCH -> CUTOFF 1 (base 500 Hz, depth 50 %): channel pressure and polyphonic aftertouch must both move it
        using E = ExciteBBD;
        for (int poly = 0; poly < 2; ++poly)
        {
            Host h; h.e.setProgram(findProgram(h.e, "Init Pluck")); h.e.reset(); h.e.set(E::kAnalog, 0.0f);
            h.e.set(E::fp(0, excite::kFCut), 500.0f);
            h.e.set(E::modSrc(0), (float)excite::kSrcAt); h.e.set(E::modDst(0), (float)E::fp(0, excite::kFCut)); h.e.set(E::modDep(0), 50.0f);
            std::vector<float> L, R;
            h.run(L, R, 256, { mpc::MidiEvent::noteOn(0, 48, 100, 0) });
            std::printf("%s pressure 0..127, cutoff 1:", poly ? "poly   " : "channel");
            for (int p = 0; p <= 127; p += 32)
            {
                mpc::MidiEvent m; m.size = poly ? 3 : 2;
                m.data[0] = (uint8_t)(poly ? 0xA0 : 0xD0); m.data[1] = (uint8_t)(poly ? 48 : p); m.data[2] = (uint8_t)(poly ? p : 0);
                h.run(L, R, 128, { m });
                const float early = h.e.debugFc();
                h.run(L, R, (int)(0.3 * h.sr));
                std::printf(" %d->%.0f Hz (%.0f after 3 ms)", p, h.e.debugFc(), early);
            }
            std::printf("\n");
        }
        return 0;
    }
    if (cmd == "fbtrack")
    {   // FB TRACK: ring time (to -20 dB, held key, exciter decayed) per note, Fb Track 0 vs 100, feedback 90
        using E = ExciteBBD;
        for (float tr : { 0.0f, 50.0f, 100.0f })
        {
            std::printf("Fb Track %3.0f%%, -20 dB after (s):", tr);
            for (int n : { 28, 40, 52, 64, 76, 88 })
            {
                Host h; h.e.setProgram(findProgram(h.e, "Init Pluck")); h.e.reset();
                h.e.set(E::kFbTrack, tr); h.e.set(E::kFeedback, 90.0f); h.e.set(E::kAnalog, 0.0f); h.e.set(E::kMix, 100.0f);
                h.e.set(E::kEnvDecay, 5.0f); h.e.set(E::kEnvSustain, 0.0f);
                std::vector<float> L, R; h.run(L, R, (int)(12 * h.sr), { mpc::MidiEvent::noteOn(0, n, 100, 0) });
                const int w = (int)(0.02 * h.sr);
                auto rms = [&](size_t i) { double a = 0; for (int k = 0; k < w; ++k) a += L[i + k] * L[i + k]; return 10 * std::log10(a / w + 1e-14); };
                double pk = -200; size_t at = 0;
                for (size_t i = 0; i + w < (size_t)(0.3 * h.sr); i += w) if (rms(i) > pk) { pk = rms(i); at = i; }
                double t = -1;
                for (size_t i = at; i + w < L.size(); i += w) if (rms(i) < pk - 20) { t = (i - at) / h.sr; break; }
                std::printf("  %s%d %5.2f", "E", (n / 12) - 1, t);
                if (std::getenv("FBT_DEBUG") && n <= 40) { std::printf(" ["); for (int sec = 0; sec < 12; ++sec) std::printf("%.0f ", rms((size_t)(sec * h.sr)) - pk); std::printf("]"); }
            }
            std::printf("\n");
        }
        return 0;
    }
    if (cmd == "athit")
    {   // Cello, E2, AFTERTOUCH -> CUTOFF 1 (base 800 Hz, +40 %): pressure ramps 0 -> 127 over 150 ms at 0.8 s.
        // Level (dB) per 20 ms around the ramp: a "second hit" shows as a bump above where the level settles
        using E = ExciteBBD;
        const char* prog = argc > 2 ? argv[2] : "Cello";
        for (int ramp = 0; ramp < 2; ++ramp)
        {
            Host h; h.e.setProgram(findProgram(h.e, prog)); h.e.reset(); h.e.set(E::kAnalog, 0.0f);
            h.e.set(E::fp(0, excite::kFCut), 800.0f);
            h.e.set(E::modSrc(0), (float)excite::kSrcAt); h.e.set(E::modDst(0), (float)E::fp(0, excite::kFCut)); h.e.set(E::modDep(0), 40.0f);
            std::vector<float> L, R;
            h.run(L, R, (int)(0.8 * h.sr), { mpc::MidiEvent::noteOn(0, 40, 100, 0) });
            const int steps = 30, per = (int)(0.15 * h.sr / steps);
            for (int k = 1; k <= steps; ++k)
            {
                mpc::MidiEvent m; m.size = 2; m.data[0] = 0xD0; m.data[1] = (uint8_t)(ramp ? k * 127 / steps : 0);
                h.run(L, R, per, { m });
            }
            h.run(L, R, (int)(1.0 * h.sr));
            if (ramp) writeWav(outPath("athit.wav").c_str(), L, R, (int)h.sr);
            std::printf("%s level dB per 20 ms from 0.70 s:", ramp ? "pressure ramp" : "no pressure  ");
            const int w = (int)(0.02 * h.sr);
            for (size_t i = (size_t)(0.7 * h.sr); i + w < (size_t)(1.6 * h.sr); i += w)
            { double a = 0; for (int k = 0; k < w; ++k) a += L[i + k] * L[i + k]; std::printf(" %.1f", 10 * std::log10(a / w + 1e-14)); }
            std::printf("\n");
        }
        return 0;
    }
    if (cmd == "athit2")
    {   // the same, over presets / cutoff bases / ramp speeds / AT levels: bump = loudest 20 ms within 0.5 s of the
        // pressure minus the level 0.6..1.0 s later; also before vs after
        using E = ExciteBBD;
        const bool fb = std::getenv("AT_FB") != nullptr;
        const int dst = fb ? (int)E::kFbCut : (int)E::fp(0, excite::kFCut);
        for (const char* prog : { "Cello", "Cello Expressive" })
            for (float base : fb ? std::vector<float>{ 1000.0f, 3000.0f, 7000.0f } : std::vector<float>{ 200.0f, 800.0f, 3000.0f })
                for (int rampMs : { 0, 150 })
                    for (int note : { 28, 40 })
                    {
                        Host h; h.e.setProgram(findProgram(h.e, prog)); h.e.reset();
                        h.e.set(dst, base);
                        h.e.set(E::modSrc(0), (float)excite::kSrcAt); h.e.set(E::modDst(0), (float)dst); h.e.set(E::modDep(0), 40.0f);
                        std::vector<float> L, R;
                        h.run(L, R, (int)(0.8 * h.sr), { mpc::MidiEvent::noteOn(0, note, 100, 0) });
                        const int steps = 30, per = std::max(1, (int)(rampMs * 0.001 * h.sr / steps));
                        for (int k = 1; k <= steps; ++k) { mpc::MidiEvent m; m.size = 2; m.data[0] = 0xD0; m.data[1] = (uint8_t)(k * 100 / steps); h.run(L, R, per, { m }); }
                        h.run(L, R, (int)(1.6 * h.sr));
                        const int w = (int)(0.02 * h.sr);
                        auto rms = [&](size_t i) { double a = 0; for (int k = 0; k < w; ++k) a += L[i + k] * L[i + k]; return 10 * std::log10(a / w + 1e-14); };
                        double before = rms((size_t)(0.75 * h.sr)), mx = -200, after = 0; int n = 0;
                        for (size_t i = (size_t)(0.8 * h.sr); i < (size_t)(1.3 * h.sr); i += w) mx = std::max(mx, rms(i));
                        for (size_t i = (size_t)(1.9 * h.sr); i < (size_t)(2.3 * h.sr); i += w) { after += rms(i); ++n; }
                        after /= n;
                        std::printf("%-16s base %5.0f ramp %3d ms note %d: before %6.1f  peak %6.1f  after %6.1f  bump %+5.1f dB\n", prog, base, rampMs, note, before, mx, after, mx - after);
                        if (std::getenv("AT_BRIGHT"))
                        {   // brightness (Hz) per 20 ms from 0.7 s, and the largest sample step (a click shows here)
                            std::printf("    brightness:");
                            for (size_t i = (size_t)(0.7 * h.sr); i + w < (size_t)(1.5 * h.sr); i += w)
                            { double a = 0, d = 0; for (int k = 1; k < w; ++k) { a += std::fabs(L[i + k]); d += std::fabs(L[i + k] - L[i + k - 1]); } std::printf(" %.0f", d / (a + 1e-9) * h.sr / (2 * M_PI)); }
                            double st = 0, st0 = 0;
                            for (size_t i = (size_t)(0.8 * h.sr); i < (size_t)(0.85 * h.sr); ++i) st = std::max(st, (double)std::fabs(L[i] - L[i - 1]));
                            for (size_t i = (size_t)(0.6 * h.sr); i < (size_t)(0.78 * h.sr); ++i) st0 = std::max(st0, (double)std::fabs(L[i] - L[i - 1]));
                            std::printf("\n    largest sample step: before %.4f, at the pressure %.4f\n", st0, st);
                        }
                    }
        return 0;
    }
    return kNotMine;
}
