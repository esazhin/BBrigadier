// render/cmd_play.h - playing and listening: renders, chords, pitch / CPU, allocation, GUI race, presets
// (split out of render.cpp, 2026-12-13: verbatim; included by render.cpp, one translation unit)
#pragma once

// SET=id=value,id=value: plain values by parameter id (b_ = lane B); COPYAB=1 first copies lane A's params to lane B
static void applySet(ExciteBBD& e)
{
    if (std::getenv("COPYAB"))
        for (int k = 0; k < ExciteBBD::kLaneParams; ++k) e.set(ExciteBBD::laneIndex(1, k), e.get(ExciteBBD::laneIndex(0, k)));
    const char* set = std::getenv("SET");
    if (!set) return;
    std::string all = set; size_t p0 = 0;
    while (p0 < all.size())
    {
        size_t c = all.find(',', p0); if (c == std::string::npos) c = all.size();
        const std::string kv = all.substr(p0, c - p0); const size_t eq = kv.find('=');
        bool found = false;
        if (eq != std::string::npos)
            for (int i = 0; i < e.numParams(); ++i)
                if (e.param(i).id == kv.substr(0, eq)) { e.set(i, (float)std::atof(kv.c_str() + eq + 1)); found = true; break; }
        if (!found) std::fprintf(stderr, "SET: no parameter %s\n", kv.c_str());
        p0 = c + 1;
    }
}

// a factory preset file from the engine's state (non-defaults), then read back as the plugin would
static int writePresetFile(ExciteBBD& e, const char* path, const std::string& name)
{
    FILE* f = std::fopen(path, "w"); if (!f) { std::perror(path); return 1; }
    std::fprintf(f, "# BBrigadier preset: \"id = value\" (plain values); anything not listed = default\nname = %s\n", name.c_str());
    int n = 0;
    for (int i = 0; i < e.numParams(); ++i)
    {
        const auto& p = e.param(i); const float v = e.get(i);
        if (ExciteBBD::isPageParam(i) || i == ExciteBBD::kQuality || i == ExciteBBD::kSkin) continue;   // the screen's / the install's, not the sound's
        if (std::fabs(v - p.def) > 1e-6f * (p.max - p.min)) { presetfile::write(f, p.id, v); ++n; }
    }
    for (int j = 0; j < ExciteBBD::kNumSmpFileParams; ++j)       // the SAMPLE FILE by name too, when one is in use
    {
        const int pf = ExciteBBD::smpFileParam(j), pm = pf - (ExciteBBD::kSmpFile - ExciteBBD::kSmpMix);
        const std::string nm = ExciteBBD::sampleNameAt(e.get(pf));
        if (!nm.empty() && (e.get(pm) > 0.0f || e.get(pf) != e.param(pf).def)) std::fprintf(f, "%s.name = %s\n", e.param(pf).id.c_str(), nm.c_str());
    }
    std::fclose(f); std::printf("%s: %s, %d values\n", path, name.c_str(), n);
    presetfile::Entry back; Host h2; float worst = 0; int wi = -1;
    if (presetfile::parse(path, back))
        for (const auto& kv : back.values) for (int i = 0; i < h2.e.numParams(); ++i) if (h2.e.param(i).id == kv.first) h2.e.set(i, kv.second);
    for (int i = 0; i < e.numParams(); ++i) { const float d = std::fabs(e.get(i) - h2.e.get(i)); if (d > worst) { worst = d; wi = i; } }
    std::printf("read back: worst difference %g%s%s\n", worst, wi >= 0 ? " at " : "", wi >= 0 ? e.param(wi).id.c_str() : "");
    return 0;
}

static int cmdPlay(const std::string& cmd, int argc, char** argv)
{
    if (cmd == "guirace")
    {   // the editor's reads (live meters / controllers / voice count, parameter values) on another thread while the
        // audio thread plays: build with -fsanitize=thread (tools/build/render_tsan) and it must report no race
        Host h; h.e.setProgram(findProgram(h.e, "BBD Pad")); h.e.reset();
        std::atomic<bool> stop{ false };
        std::atomic<long> reads{ 0 };
        std::thread gui([&] {
            float acc = 0.0f;
            while (!stop.load())
            {
                for (int l = 0; l < 2; ++l) for (int j = 0; j < 4; ++j) acc += h.e.liveMeter(l, j);
                acc += h.e.liveWheel() + h.e.liveAftertouch() + h.e.liveAftertouchRamped() + (float)h.e.activeVoices();
                for (int k = 0; k < 64; ++k) acc += h.e.getNormalised(k);
                h.e.setNormalised(ExciteBBD::kLevel, 0.5f + 0.1f * (float)(reads.load() & 1));   // a knob turned in the editor
                reads.fetch_add(1);
            }
            if (acc < -1.0f) std::printf("?\n");
        });
        std::vector<float> L, R;
        for (int k = 0; k < 40; ++k)
        {
            mpc::MidiEvent pb; pb.size = 3; pb.data[0] = 0xB0; pb.data[1] = 1; pb.data[2] = (uint8_t)(k * 3);
            h.run(L, R, 2400, { mpc::MidiEvent::noteOn(0, 48 + k % 12, 100, 0), pb, mpc::MidiEvent::noteOff(0, 48 + (k + 6) % 12, 10) });
        }
        stop.store(true); gui.join();
        std::printf("guirace: %ld editor reads while playing, done\n", reads.load());
        return 0;
    }
    if (cmd == "stagedip")
    {   // the level (1 ms windows) through an automatic stage switch: note 86, 2048 stages, bend +24 st and back
        //  [stages=1 (= no switching: same bends, the chain kept at 2048 / 512)]
        using E = ExciteBBD;
        const int st = argc > 2 ? std::atoi(argv[2]) : 3;
        Host h; h.e.set(E::kStages, (float)st); h.e.set(E::kEnvSustain, 80.0f); h.e.set(E::kBendRange, 24.0f);
        std::vector<float> L, R;
        h.run(L, R, 4800, { mpc::MidiEvent::noteOn(0, 86, 100, 0) });
        mpc::MidiEvent pb; pb.size = 3; pb.data[0] = 0xE0; pb.data[1] = 0x7F; pb.data[2] = 0x7F; h.run(L, R, 9600, { pb });
        pb.data[1] = 0; pb.data[2] = 0x40; h.run(L, R, 9600, { pb });
        for (int at : { 4800, 14400 })
        {
            std::printf("around %d:", at);
            for (int i = at - 480; i < at + 4800; i += 48) { double x = 0; for (int j = i; j < i + 48; ++j) x += L[(size_t)j] * L[(size_t)j]; std::printf(" %.3f", std::sqrt(x / 48)); }
            std::printf("\n");
        }
        return 0;
    }
    if (cmd == "mdpreset" && argc >= 4)   // a MorningDAW preset -> a factory preset file: mdpreset <in.mdpreset> <out.preset> [name]
    {
        Host h;
        if (!loadMdPreset(h.e, argv[2])) { std::fprintf(stderr, "cannot load %s\n", argv[2]); return 1; }
        return writePresetFile(h.e, argv[3], argc >= 5 ? argv[4] : presetfile::nameFromFile(argv[3]));
    }
    if (cmd == "mkpreset" && argc >= 5)   // mkpreset <program> <out.preset> <name>: a program + COPYAB / SET -> a preset file
    {
        Host h; h.e.setProgram(findProgram(h.e, argv[2])); h.e.reset();
        applySet(h.e);
        return writePresetFile(h.e, argv[3], argv[4]);
    }
    if (cmd == "render" && argc >= 4)
    {
        Host h;
        h.e.setProgram(findProgram(h.e, argv[2])); h.e.reset();
        std::vector<int> notes;
        for (int k = 4; k < argc; ++k) notes.push_back(std::atoi(argv[k]));
        if (notes.empty()) notes = { 36, 43, 48, 55, 60, 67, 72, 79 };
        std::vector<float> L, R;
        const int sr = (int)h.sr, gate = (int)(0.6 * sr), len = (int)(1.2 * sr);
        for (int n : notes)
        {
            h.run(L, R, gate, { mpc::MidiEvent::noteOn(0, n, 100, 0) });
            h.run(L, R, len - gate, { mpc::MidiEvent::noteOff(0, n, 0) });
        }
        float peak = 0; for (float v : L) peak = std::max(peak, std::fabs(v));
        writeWav(argv[3], L, R, sr);
        std::printf("%s: %zu frames, peak %.3f (%.1f dBFS)\n", argv[3], L.size(), peak, 20 * std::log10(peak + 1e-9));
        return 0;
    }
    if (cmd == "chord" && argc >= 5)
    {   // chord <program> <out.wav> <notes...>: held 4 s (HOLD=s, VEL=velocity) together, then 2 s release
        Host h(std::getenv("SR") ? std::atof(std::getenv("SR")) : 48000.0);   // SR=sample rate (default 48000)
        usePreset(h.e, argv[2]); h.e.reset();                               // a name, a number or an .mdpreset
        applySet(h.e);
        std::vector<mpc::MidiEvent> on, off;
        const int vel = std::getenv("VEL") ? std::atoi(std::getenv("VEL")) : 100;   // VEL=1..127 (default 100)
        for (int k = 4; k < argc; ++k) { on.push_back(mpc::MidiEvent::noteOn(0, std::atoi(argv[k]), vel, 0)); off.push_back(mpc::MidiEvent::noteOff(0, std::atoi(argv[k]), 0)); }
        std::vector<float> L, R;
        const double hold = std::getenv("HOLD") ? std::atof(std::getenv("HOLD")) : 4.0;   // HOLD=seconds (default 4)
        const double rel = std::getenv("REL") ? std::atof(std::getenv("REL")) : 2.0;       // REL=seconds after note off (default 2)
        h.run(L, R, (int)(hold * h.sr), on); h.run(L, R, (int)(rel * h.sr), off);
        float peak = 0; for (float v : L) peak = std::max(peak, std::fabs(v));
        writeWav(argv[3], L, R, (int)h.sr);
        std::printf("%s: peak %.1f dBFS\n", argv[3], 20 * std::log10(peak + 1e-9));
        return 0;
    }
    if (cmd == "pitch")
    {
        // [sample rate]; exits 1 when a note is off by more than 2 ct (INVERTED: up to note 94 - it cannot reach ~E7+,
        // the BBD filters' own delay is longer than half a period)
        const int stages = argc > 2 ? std::atoi(argv[2]) : 4, pol = argc > 3 ? std::atoi(argv[3]) : 0;
        const double rate = argc > 4 ? std::atof(argv[4]) : 48000.0;
        double sumAbs = 0, worst = 0; int count = 0; bool bad = false;
        for (int note = 28; note <= 100; note += 6)
        {
            Host h(rate);
            h.e.set(ExciteBBD::kStages, (float)stages); h.e.set(ExciteBBD::kPolarity, (float)pol);
            h.e.set(ExciteBBD::kFeedback, 99.0f); h.e.set(ExciteBBD::kMix, 100.0f); h.e.set(ExciteBBD::kHiss, 0.0f);
            h.e.set(ExciteBBD::kFbCut, 12000.0f); h.e.set(ExciteBBD::kDrive, 0.0f); h.e.set(ExciteBBD::kExcNoise, 100.0f);
            h.e.set(ExciteBBD::kEnvDecay, 5.0f); h.e.set(ExciteBBD::kAnalog, 0.0f);
            std::vector<float> L, R;
            h.run(L, R, (int)(0.8 * h.sr), { mpc::MidiEvent::noteOn(0, note, 100, 0) });
            const int a = (int)(0.08 * h.sr), n = (int)(0.25 * h.sr);
            const double f = estimateF0(L.data() + a, n, h.sr);
            double rms = 0; for (int i = 0; i < n; ++i) rms += L[(size_t)(a + i)] * L[(size_t)(a + i)];
            rms = std::sqrt(rms / n);
            const double want = 440.0 * std::pow(2.0, (note - 69) / 12.0);
            const double cents = f > 0 ? 1200.0 * std::log2(f / want) : 9999;
            std::printf("note %3d  want %8.2f Hz  got %8.2f Hz  %+7.2f ct  clock %5.2f ticks/sample  rms %.4f\n", note, want, f, cents, h.e.debugClock(), rms);
            sumAbs += std::fabs(cents); worst = std::max(worst, std::fabs(cents)); ++count;
            if (std::fabs(cents) > 2.0 && (pol == 0 || note <= 94)) bad = true;
        }
        std::printf("stages %d pol %d at %.0f Hz: mean |err| %.2f ct, worst %.2f ct  %s\n", 64 << stages, pol, rate, sumAbs / count, worst, bad ? "FAIL" : "ok");
        return bad ? 1 : 0;
    }
    if (cmd == "bench")
    {
        for (int st = 0; st < 4; ++st)
            for (int note : { 36, 60, 84 })
            {
                Host h; h.e.set(ExciteBBD::kStages, (float)st);
                std::vector<float> L, R; L.reserve(480000); R.reserve(480000);
                const auto t0 = std::chrono::steady_clock::now();
                h.run(L, R, (int)(5 * h.sr), { mpc::MidiEvent::noteOn(0, note, 100, 0) });
                const double cpu = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                std::printf("stages %4d note %3d: %.1fx realtime (%.2f %% of one core)\n", 256 << st, note, 5.0 / cpu, 100.0 * cpu / 5.0);
            }
        return 0;
    }
    if (cmd == "cpucase" && argc >= 3)
    {   // CPU of a preset as played: idle, a 3-note chord, a second chord 0.3 s later (held 1 s), then the tails
        // (Eugene 2026-12-15: Belle's Keys idled at 21 % on the MPC and crackled on quick chords). SET= applies.
        Host h(44100.0);
        h.e.setProgram(findProgram(h.e, argv[2])); applySet(h.e); h.e.reset();
        const int sr = (int)h.sr;
        std::vector<float> L, R; L.reserve(40 * sr); R.reserve(40 * sr);
        auto timed = [&](const char* what, int frames, std::vector<mpc::MidiEvent> ev) {
            const auto t0 = std::chrono::steady_clock::now();
            h.run(L, R, frames, std::move(ev));
            const double cpu = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            std::printf("  %-22s %6.2f %% of one core   cards %2d\n", what, 100.0 * cpu * sr / frames, h.e.activeVoices());
        };
        auto chord = [](std::initializer_list<int> ns, bool on) { std::vector<mpc::MidiEvent> v;
            for (int n : ns) v.push_back(on ? mpc::MidiEvent::noteOn(0, n, 100, 0) : mpc::MidiEvent::noteOff(0, n, 0)); return v; };
        timed("idle (fresh)", 2 * sr, {});
        timed("chord 1", sr * 3 / 10, chord({ 60, 64, 67 }, true));
        auto c2 = chord({ 60, 64, 67 }, false); for (auto& m : chord({ 62, 65, 69 }, true)) c2.push_back(m);
        timed("chord 2 (chord 1 off)", sr, c2);
        timed("released, 0..2 s", 2 * sr, chord({ 62, 65, 69 }, false));
        timed("released, 2..6 s", 4 * sr, {});
        timed("released, 6..16 s", 10 * sr, {});
        timed("idle after", 2 * sr, {});
        return 0;
    }
    if (cmd == "poly")
    {
        // CPU with every card busy: lanes A and B, 8 voices each, both exciters, an 8-note chord held (LAYER)
        for (int st : { 1, 2, 3 })
            for (int base : { 36, 60 })
            {
                Host h;
                for (int l = 0; l < 2; ++l)
                {
                    h.e.set(ExciteBBD::laneIndex(l, ExciteBBD::kVoices), 8.0f); h.e.set(ExciteBBD::laneIndex(l, ExciteBBD::kEx2On), 1.0f);
                    h.e.set(ExciteBBD::laneIndex(l, ExciteBBD::kStages), (float)st); h.e.set(ExciteBBD::laneIndex(l, ExciteBBD::kEnvSustain), 80.0f);
                }
                std::vector<mpc::MidiEvent> chord;
                for (int k : { 0, 4, 7, 11, 12, 16, 19, 23 }) chord.push_back(mpc::MidiEvent::noteOn(0, base + k, 100, 0));
                std::vector<float> L, R; L.reserve(480000); R.reserve(480000);
                const auto t0 = std::chrono::steady_clock::now();
                h.run(L, R, (int)(5 * h.sr), chord);
                const double cpu = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                std::printf("16 voices, stages %4d, chord from %d: %5.1f %% of one core (%d voices active)\n", 256 << st, base, 100.0 * cpu / 5.0, h.e.activeVoices());
            }
        return 0;
    }
    if (cmd == "chord" && argc >= 4)
    {
        Host h;
        h.e.setProgram(findProgram(h.e, argv[2])); h.e.reset();
        std::vector<float> L, R;
        const int sr = (int)h.sr;
        const int chords[3][4] = { { 48, 55, 60, 64 }, { 45, 52, 57, 60 }, { 41, 48, 53, 57 } };
        for (auto& c : chords)
        {
            std::vector<mpc::MidiEvent> on, off;
            for (int n : c) { on.push_back(mpc::MidiEvent::noteOn(0, n, 90, 0)); off.push_back(mpc::MidiEvent::noteOff(0, n, 0)); }
            h.run(L, R, 3 * sr, on);
            h.run(L, R, sr, off);
        }
        h.run(L, R, 2 * sr);
        float peak = 0; for (float v : L) peak = std::max(peak, std::fabs(v));
        writeWav(argv[3], L, R, sr);
        std::printf("%s: chords, peak %.3f, %d voices still active at the end\n", argv[3], peak, h.e.activeVoices());
        return 0;
    }
    if (cmd == "panlog" && argc >= 3)
    {   // single notes one after another: where does each land? (L/R energy balance in dB, + = right)
        Host h;
        h.e.setProgram(findProgram(h.e, argv[2])); h.e.reset();
        if (argc > 3 && std::string(argv[3]) == "voice")                // Spread By = Voice on both lanes
            for (int l = 0; l < 2; ++l) h.e.set(ExciteBBD::laneIndex(l, ExciteBBD::kSpreadMode), 1.0f);
        const int sr = (int)h.sr;
        const int notes[] = { 36, 36, 36, 36, 40, 43, 36, 31, 33, 36, 36, 48, 48, 48 };
        for (int n : notes)
        {
            std::vector<float> L, R;
            h.run(L, R, 2 * sr, { mpc::MidiEvent::noteOn(0, n, 90, 0) });
            h.run(L, R, sr / 2, { mpc::MidiEvent::noteOff(0, n, 0) });
            double el = 1e-12, er = 1e-12;
            for (size_t i = sr / 2; i < L.size(); ++i) { el += L[i] * L[i]; er += R[i] * R[i]; }
            std::printf("note %3d  R-L %+6.1f dB   (%d voices active)\n", n, 10 * std::log10(er / el), h.e.activeVoices());
        }
        return 0;
    }
    if (cmd == "alloc")
    {   // ROTATE vs RESET on one repeated key; KEEP LOW and CLEAN / CHIRP steals with 8 cards held
        for (int mode = 0; mode < 2; ++mode)
        {
            Host h; h.e.setProgram(findProgram(h.e, "Init Pluck")); h.e.reset();
            h.e.set(ExciteBBD::kAssign, (float)mode);
            std::printf("%s: C3 x8 ->", mode == 0 ? "rotate" : "reset ");
            for (int k = 0; k < 8; ++k)
            {
                std::vector<float> L, R;
                h.run(L, R, 64, { mpc::MidiEvent::noteOn(0, 60, 90, 0) });
                std::printf(" %d", h.e.debugCardOf(60) + 1);
                h.run(L, R, h.sr, { mpc::MidiEvent::noteOff(0, 60, 0) });   // long enough to fall asleep
            }
            std::printf("\n");
        }
        for (int keep = 0; keep < 2; ++keep)
            for (int clean = 0; clean < 2; ++clean)
            {
                Host h; h.e.setProgram(findProgram(h.e, "Bowed BBD")); h.e.reset();
                h.e.set(ExciteBBD::kKeepLow, (float)keep); h.e.set(ExciteBBD::kSteal, (float)clean);
                h.e.set(ExciteBBD::kVoices, 8.0f);
                std::vector<float> L, R;
                std::vector<mpc::MidiEvent> on;
                for (int n : { 36, 60, 64, 67, 71, 72, 76, 79 }) on.push_back(mpc::MidiEvent::noteOn(0, n, 90, 0));
                h.run(L, R, h.sr, on);
                h.run(L, R, h.sr, { mpc::MidiEvent::noteOn(0, 84, 90, 0) });
                h.run(L, R, h.sr / 2, { mpc::MidiEvent::noteOn(0, 86, 90, 0) });
                bool finite = true; float pk = 0;
                for (size_t i = 0; i < L.size(); ++i) { finite &= std::isfinite(L[i]) && std::isfinite(R[i]); pk = std::max({ pk, std::fabs(L[i]), std::fabs(R[i]) }); }
                std::printf("keepLow %d %s: bass C1 %s, 84 on card %d, 86 on card %d, %s, peak %.3f\n", keep, clean ? "clean" : "chirp",
                            h.e.debugCardOf(36) >= 0 ? "kept  " : "stolen", h.e.debugCardOf(84) + 1, h.e.debugCardOf(86) + 1,
                            finite ? "finite" : "NOT FINITE", pk);
            }
        return 0;
    }
    return kNotMine;
}
