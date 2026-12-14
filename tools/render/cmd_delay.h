// render/cmd_delay.h - BBD delay modes: duck, taps, CPU, ramp, slap, swell
// (split out of render.cpp, 2026-12-13: verbatim; included by render.cpp, one translation unit)
#pragma once

static int cmdDelay(const std::string& cmd, int argc, char** argv)
{
    if (cmd == "duck")
    {   // DELAY DUCK: a held note (2 s) into the delay, then silence. Wet level per 200 ms for duck 0 / 25 / 50 / 100 %,
        // the playing vs after-the-note level (dB vs duck 0), and how soon the repeats are back after the note
        const Stereo w0 = duckWet(0.0f, 400.0f);
        for (float duck : { 0.0f, 25.0f, 50.0f, 100.0f })
        {
            const Stereo w = duckWet(duck, 400.0f);
            std::printf("duck %3.0f%% wet dB per 200 ms (note off at 2.0 s):", duck);
            for (int k = 0; k < 20; ++k) std::printf(" %5.1f", levelDb(w, 0.2 * k, 0.2 * k + 0.2));
            std::printf("\n   playing (0.5-2.0 s) %+.1f dB vs duck 0, after (2.6-3.2 s) %+.1f dB\n", levelDb(w, 0.5, 2.0) - levelDb(w0, 0.5, 2.0), levelDb(w, 2.6, 3.2) - levelDb(w0, 2.6, 3.2));
        }
        for (float rel : { 100.0f, 400.0f, 1500.0f })
        {   // recovery: the first 10 ms frame after the note where the ducked wet is within 1 dB of the unducked one
            const Stereo w = duckWet(100.0f, rel);
            double t = -1;
            for (double s0 = 2.0; s0 < 3.9 && t < 0; s0 += 0.01) if (levelDb(w, s0, s0 + 0.01) > levelDb(w0, s0, s0 + 0.01) - 1.0) t = s0 - 2.0;
            std::printf("release %4.0f ms: within 1 dB of unducked %.0f ms after the note off\n", rel, t * 1000.0);
        }
        return 0;
    }
    if (cmd == "taps")
    {   // MULTI-TAP: per pattern, every tap's time (vs the pattern's place on the chain), level and L / R (vs the pattern
        // x SPREAD), measured with a burst through the delay alone (no feedback). Reference: ECHO's single repeat.
        double wt, wl;
        measureTaps(argc > 2 ? std::atof(argv[2]) : 375.0, true, wt, wl);
        return 0;
    }
    if (cmd == "dlbench")
    {   // CPU of the BBD delay alone (stereo, white noise in, feedback 50 %) per mode and time: % of one core at 48 kHz
        struct Case { const char* name; int mode, pat; double ms; float duck; bool ping; float ramp = 0.0f; float swell = 0.0f; };
        const Case cases[] = { { "echo", 0, 0, 375, 0, false }, { "echo", 0, 0, 120, 0, false }, { "echo + duck", 0, 0, 375, 60, false },
                               { "multi-tap MN3011", 1, 0, 375, 0, false }, { "multi-tap MN3011", 1, 0, 120, 0, false }, { "multi-tap even", 1, 1, 375, 0, true },
                               { "pitch ramp +7", 2, 0, 375, 0, false, 7 }, { "pitch ramp +0.5", 2, 0, 375, 0, false, 0.5f }, { "pitch ramp -12", 2, 0, 375, 0, false, -12 },
                               { "slap", 3, 0, 90, 0, false }, { "slap", 3, 0, 40, 0, false },
                               { "echo + swell", 0, 0, 375, 0, false, 0, 240 }, { "multi-tap MN3011 + swell", 1, 0, 375, 0, false, 0, 240 } };
        for (const Case& c : cases)
        {
            auto d = std::make_unique<excite::BbdDelay>();
            d->prepare(48000.0);
            auto cfg = [&] { d->set(c.ms, 0.5f, 3000.0f, 0.2f, c.ping); d->setMode(c.mode, c.pat, 0.8f, c.ramp, c.ms); d->setDuck(c.duck * 0.01f, 400.0f); d->setSwell(c.swell); };
            cfg(); d->reset(); cfg();
            const int B = 256, n = 48000 * 10;
            std::vector<float> in((size_t)B), oL((size_t)B), oR((size_t)B);
            uint32_t r = 1;
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < n; i += B)
            {
                for (float& x : in) { r = r * 1664525u + 1013904223u; x = 0.2f * ((float)(r >> 8) / 8388608.0f - 1.0f); }
                d->process(in.data(), in.data(), oL.data(), oR.data(), B, 1.0f);
            }
            const double cpu = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            std::printf("%-18s %5.0f ms: %5.2f %% of one core\n", c.name, c.ms, 100.0 * cpu / 10.0);
        }
        return 0;
    }
    if (cmd == "ramp")
    {   // PITCH RAMP: the pitch of successive repeats, their timing, clicks; a steady tone's ripple and purity
        std::vector<float> st;
        for (int i = 2; i < argc; ++i) st.push_back((float)std::atof(argv[i]));
        if (st.empty()) st = { 7.0f, 5.0f, 2.0f, 0.5f, -0.5f, -5.0f, -12.0f };
        double c1, ct, click, late; measureRamp(st, true, c1, ct, click, late);
        std::printf("worst: one pass %.1f ct, repeats %.1f ct per pass (at >= 150 Hz), %.1f ms off the beat, click index %.3f\n", c1, ct, late, click);
        return 0;
    }
    if (cmd == "slap")
    {   // SLAP: one short, darker repeat
        double t, sec; bool dark; measureSlap(true, t, sec, dark);
        std::printf("worst: %.2f ms off, next repeat %.0f dB, darker than echo: %s\n", t, sec, dark ? "yes" : "NO");
        return 0;
    }
    if (cmd == "swell")
    {   // SWELL: each repeat's front held back, then the repeat swells in (per mode)
        for (float a : { 60.0f, 240.0f, 800.0f })
        {
            double f, c; measureSwell(a, true, f, c);
            std::printf("  -> attack %.0f ms: fronts held back by at least %.1f dB, click index %.3f\n", a, -f, c);
        }
        return 0;
    }
    return kNotMine;
}
