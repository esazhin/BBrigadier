// render/cmd_regress.h - regress: the pass / fail suite
// (split out of render.cpp, 2026-12-13: verbatim; included by render.cpp, one translation unit)
#pragma once

static int cmdRegress(const std::string& cmd, int argc, char** argv)
{
    if (cmd == "regress")
    {   // pass / fail checks for bugs found in the v0.5 review (each line: ok or FAIL)
        using E = ExciteBBD;
        int fails = 0;
        auto check = [&](bool ok, const char* what, const std::string& detail) { fails += !ok; std::printf("%-4s %-52s %s\n", ok ? "ok" : "FAIL", what, detail.c_str()); };
        auto rms = [](const std::vector<float>& a, size_t s0, size_t e0) { double x = 0; for (size_t i = s0; i < e0 && i < a.size(); ++i) x += a[i] * a[i]; return std::sqrt(x / (double)std::max<size_t>(1, e0 - s0)); };
        char b[160];
        {   // the numbers hosts store in automation do not move (frozen from 1.2: frozen_params.h says what to do)
            Host h; const int n = (int)(sizeof kFrozenParams / sizeof *kFrozenParams);
            int moved = 0, first = -1;
            for (int i = 0; i < n; ++i)
                if (i >= h.e.numParams() || h.e.param(i).id != kFrozenParams[i]) { if (first < 0) first = i; ++moved; }
            if (moved) std::snprintf(b, sizeof b, "%d of %d moved, first %d: was %s, now %s", moved, n, first, kFrozenParams[first], first < h.e.numParams() ? h.e.param(first).id.c_str() : "gone");
            else std::snprintf(b, sizeof b, "%d parameters, %d added since", n, h.e.numParams() - n);
            check(moved == 0, "parameter numbers frozen at 1.2", b);
        }
        // Drive automation crosses both cascade thresholds. Processing the
        // same input with different block boundaries must keep ADAA history.
        {
            auto driveSweep = [](int block) {
                excite::LaneTube tube;
                tube.prepare(44100);
                std::vector<float> samples;
                for (float drive : {0.18f, 0.05f, 0.57f, 0.42f, 0.86f, 0.11f, 0.95f})
                {
                    tube.set(excite::kPreEF86, drive, -3.5f, 2.5f, 4.5f, excite::kAmp6L6, 0, 0, 0);
                    for (int offset = 0; offset < 4096; offset += block)
                    {
                        float l[128], r[128];
                        const int n = std::min(block, 4096 - offset);
                        for (int i = 0; i < n; ++i) {
                            l[i] = 0.17f * std::sin(0.016f * (offset+i));
                            r[i] = 0.45f * std::cos(0.14f * (offset+i));
                        }
                        tube.process(l, r, n);
                        for (int i = 0; i < n; ++i) { samples.push_back(l[i]); samples.push_back(r[i]); }
                    }
                }
                return samples;
            };
            auto ref = driveSweep(128);
            check(ref == driveSweep(37) && rms(ref, 0, ref.size()) > 0.01,
                  "tube drive crosses 12% and 42% without block dependence", "37 vs 128");
        }
        // A silent card stays allocated while held, then sleeps well before the
        // 70 ms noise/steal peak decays by 80 dB. A ringing bass note must survive.
        for (int B : { 37, 128, 1024 })
        {
            Host h;
            for (int i = 0; i < h.e.numParams(); ++i) h.e.set(i, h.e.param(i).def);
            h.e.set(E::kMix, 100); h.e.set(E::kHiss, 0); h.e.set(E::kRelDamp, 100);
            h.e.set(E::kEnvRelease, 5); h.e.set(E::kEnv2Release, 5);
            h.e.reset();
            std::vector<float> l, r;
            h.runB(l, r, 2880, B, { mpc::MidiEvent::noteOn(0, 60, 100, 0) });
            const bool held = h.e.activeVoices() == 1;
            h.runB(l, r, 19200, B, { mpc::MidiEvent::noteOff(0, 60, 0) });
            check(held && h.e.activeVoices() == 0 && rms(l, 0, 2880) > 1e-5,
                  "damped pluck retires promptly after release", std::to_string(B));
            h.e.set(E::kFeedback, 100); h.e.set(E::kRelDamp, 0); h.e.reset();
            l.clear(); r.clear();
            h.runB(l, r, 14400, B, { mpc::MidiEvent::noteOn(0, 36, 100, 0),
                                      mpc::MidiEvent::noteOff(0, 36, 2880) });
            check(h.e.activeVoices() == 1 && rms(l, 12000, 14400) > 1e-4,
                  "released bass resonator keeps ringing", std::to_string(B));
        }
        // 1. the host's block size must not change the sound, with routings to Level / Pan / an envelope time
        for (int withMod = 0; withMod < 2; ++withMod)
        {
            std::vector<float> ref; double worst = 0;
            for (int B : { 128, 16, 37, 1000, 4096 })
            {
                Host h; h.e.setProgram(0); h.e.reset(); h.e.set(E::kAnalog, 0.0f); h.e.set(E::kEnvSustain, 80.0f);
                if (withMod)
                {
                    h.e.set(E::modSrc(0), (float)excite::kSrcVel); h.e.set(E::modDst(0), (float)E::kLevel); h.e.set(E::modDep(0), -100.0f);
                    h.e.set(E::modSrc(1), (float)excite::kSrcVel); h.e.set(E::modDst(1), (float)E::kPan); h.e.set(E::modDep(1), 100.0f);
                    h.e.set(E::modSrc(2), (float)excite::kSrcLfo1); h.e.set(E::modDst(2), (float)E::kEnvDecay); h.e.set(E::modDep(2), 30.0f);
                }
                std::vector<float> L, R;
                h.runB(L, R, 48000, B, { mpc::MidiEvent::noteOn(0, 48, 127, 5), mpc::MidiEvent::noteOn(0, 55, 127, 700), mpc::MidiEvent::noteOff(0, 48, 30000) });
                if (ref.empty()) ref = L;
                for (size_t i = 0; i < L.size(); ++i) worst = std::max(worst, (double)std::fabs(L[i] - ref[i]));
            }
            std::snprintf(b, sizeof b, "max difference %.2g", worst);
            check(worst < 1e-5, withMod ? "block size: same sound (with routings)" : "block size: same sound (no routings)", b);
        }
        // 1a. SAMPLE exciter (needs Content/Samples): block size invariant, it sounds, and the edges are safe - a start at
        //     the very end, the shortest length, a note pitched far up (the read never passes the file) - all finite
        if (!excite::sampleBank().s.empty())
        {
            std::vector<float> ref; double worst = 0, energy = 0; bool finite = true;
            for (int B : { 128, 16, 37, 1000, 4096 })
            {
                Host h; h.e.setProgram(0); h.e.reset(); h.e.set(E::kAnalog, 0.0f); h.e.set(E::kEnvSustain, 80.0f);
                h.e.set(E::kSmpMix, 100.0f); h.e.set(E::kSmpLen, 2000.0f); h.e.set(E::kSmpKey, 50.0f); h.e.set(E::kSmpTune, 7.0f);
                h.e.set(E::kEx2On, 1.0f); h.e.set(E::kSmp2Mix, 70.0f); h.e.set(E::kSmp2Start, 30.0f); h.e.set(E::kSmp2Len, 40.0f);
                std::vector<float> L, R;
                h.runB(L, R, 48000, B, { mpc::MidiEvent::noteOn(0, 48, 127, 5), mpc::MidiEvent::noteOn(0, 55, 127, 700), mpc::MidiEvent::noteOff(0, 48, 30000) });
                if (ref.empty()) { ref = L; for (float v : L) energy += (double)v * v; }
                for (size_t i = 0; i < L.size(); ++i) worst = std::max(worst, (double)std::fabs(L[i] - ref[i]));
            }
            for (int edge = 0; edge < 3; ++edge)
            {
                Host h; h.e.setProgram(0); h.e.reset(); h.e.set(E::kSmpMix, 100.0f);
                if (edge == 0) h.e.set(E::kSmpStart, 100.0f);
                if (edge == 1) { h.e.set(E::kSmpStart, 99.9f); h.e.set(E::kSmpLen, 5.0f); }
                if (edge == 2) { h.e.set(E::kSmpLen, 2000.0f); h.e.set(E::kSmpTune, 24.0f); }
                std::vector<float> L, R;
                h.runB(L, R, 24000, 128, { mpc::MidiEvent::noteOn(0, 120, 127, 0), mpc::MidiEvent::noteOn(0, 24, 127, 0) });
                for (float v : L) finite = finite && std::isfinite(v);
            }
            std::snprintf(b, sizeof b, "max difference %.2g, energy %.3g, edges %s", worst, energy, finite ? "finite" : "NOT FINITE");
            check(worst < 1e-5 && energy > 1.0 && finite, "sample exciter: same at any block size, sounds, safe edges", b);
        }
        else std::printf("--   sample exciter: no samples found (Content/Samples)\n");
        // 1b. ... also when cards are STOLEN (chirp / clean), a Dynamic unison stack re-shares, mono legato slides: each moves
        //     a card to a new key (pan, overlap gain, stack gain), which used to wait for the next host block. L and R
        {
            struct Case { const char* name; int voices, steal, unison, legato; };
            const Case cases[] = { { "steal chirp", 2, 0, 0, 0 }, { "steal clean", 2, 1, 0, 0 }, { "dynamic unison", 8, 0, 1, 0 }, { "mono legato", 1, 0, 0, 1 }, { "mono retrigger", 1, 0, 0, 0 } };
            std::string det; double all = 0;
            for (const Case& cs : cases)
            {
                std::vector<float> refL, refR; double worst = 0;
                for (int B : { 128, 16, 37, 1000, 4096 })
                {
                    Host h; h.e.setProgram(0); h.e.reset(); h.e.set(E::kAnalog, 0.0f); h.e.set(E::kEnvSustain, 80.0f); h.e.set(E::kSpread, 100.0f);
                    h.e.set(E::kVoices, (float)cs.voices); h.e.set(E::kSteal, (float)cs.steal); h.e.set(E::kUnison, (float)cs.unison); h.e.set(E::kLegato, (float)cs.legato);
                    std::vector<float> L, R;
                    h.runB(L, R, 60000, B, { mpc::MidiEvent::noteOn(0, 36, 110, 5), mpc::MidiEvent::noteOn(0, 55, 90, 7001), mpc::MidiEvent::noteOn(0, 72, 127, 15003),
                                             mpc::MidiEvent::noteOff(0, 55, 21000), mpc::MidiEvent::noteOn(0, 84, 70, 26017), mpc::MidiEvent::noteOff(0, 84, 40000) });
                    if (refL.empty()) { refL = L; refR = R; }
                    for (size_t i = 0; i < L.size(); ++i) worst = std::max({ worst, (double)std::fabs(L[i] - refL[i]), (double)std::fabs(R[i] - refR[i]) });
                }
                char t[64]; std::snprintf(t, sizeof t, "%s%s %.2g", det.empty() ? "" : ", ", cs.name, worst); det += t;
                all = std::max(all, worst);
            }
            check(all < 1e-5, "block size: steals, unison, legato (L + R)", det);
        }
        // 2. a mono note after a unison stack: full level, centred
        {
            double lv[2], bal[2];
            for (int pre = 0; pre < 2; ++pre)
            {
                Host h; h.e.set(E::kAnalog, 0.0f); h.e.set(E::kSpread, 0.0f); h.e.set(E::kEnvSustain, 80.0f); h.e.set(E::kUnison, 3.0f);
                std::vector<float> L, R;
                if (pre) { h.run(L, R, 4800, { mpc::MidiEvent::noteOn(0, 60, 100, 0) }); h.run(L, R, 48000 * 3, { mpc::MidiEvent::noteOff(0, 60, 0) }); }
                h.e.set(E::kVoices, 1.0f);
                std::vector<float> a, c; h.run(a, c, 48000, { mpc::MidiEvent::noteOn(0, 60, 100, 0) });
                double el = 0, er = 0; for (size_t i = 24000; i < a.size(); ++i) { el += a[i] * a[i]; er += c[i] * c[i]; }
                lv[pre] = 10 * std::log10(el + er); bal[pre] = 10 * std::log10(er / el);
            }
            std::snprintf(b, sizeof b, "level %+.1f dB vs fresh, R-L %+.1f dB", lv[1] - lv[0], bal[1]);
            check(std::fabs(lv[1] - lv[0]) < 1.0 && std::fabs(bal[1]) < 1.0, "mono after unison: level and place", b);
        }
        // 3. CHANNEL mode: a note-off on channel 1 leaves lane B's note (channel 2) sounding
        {
            Host h; h.e.set(E::kMode, 2.0f); h.e.set(E::laneIndex(1, E::kVoices), 8.0f);
            h.e.set(E::kEnvSustain, 80.0f); h.e.set(E::laneIndex(1, E::kEnvSustain), 80.0f);
            std::vector<float> L, R;
            h.run(L, R, 4800, { mpc::MidiEvent::noteOn(0, 60, 100, 0), mpc::MidiEvent::noteOn(1, 60, 100, 1) });
            h.run(L, R, 128, { mpc::MidiEvent::noteOff(0, 60, 0) });
            std::vector<float> a, c; h.run(a, c, 48000);
            Host g; g.e.set(E::kMode, 2.0f); g.e.set(E::laneIndex(1, E::kVoices), 8.0f); g.e.set(E::laneIndex(1, E::kEnvSustain), 80.0f);
            std::vector<float> x, y; g.run(x, y, 4800 + 128, { mpc::MidiEvent::noteOn(1, 60, 100, 0) }); std::vector<float> x2, y2; g.run(x2, y2, 48000);
            const double got = rms(a, 24000, 48000), want = rms(x2, 24000, 48000);
            std::snprintf(b, sizeof b, "lane B rms %.4f, alone %.4f", got, want);
            check(got > 0.5 * want, "channel mode: note-off per channel", b);
        }
        // 4. the automatic stage halving undoes itself when the pitch comes back down
        {
            Host h; h.e.set(E::kStages, 5.0f); h.e.set(E::kEnvSustain, 80.0f); h.e.set(E::kBendRange, 24.0f);
            std::vector<float> L, R;
            h.run(L, R, 4800, { mpc::MidiEvent::noteOn(0, 86, 100, 0) });
            const int before = h.e.debugStages();
            mpc::MidiEvent pb; pb.size = 3; pb.data[0] = 0xE0; pb.data[1] = 0x7F; pb.data[2] = 0x7F; h.run(L, R, 9600, { pb });
            const int bent = h.e.debugStages();
            pb.data[1] = 0; pb.data[2] = 0x40; h.run(L, R, 9600, { pb });
            const int back = h.e.debugStages();
            bool fin = true; for (float v : L) fin = fin && std::isfinite(v);
            for (float v : R) fin = fin && std::isfinite(v);
            std::snprintf(b, sizeof b, "%d -> bent up %d -> back %d%s", before, bent, back, fin ? "" : ", NOT FINITE");
            check(back == before && bent < before && fin, "stages: halved up high, restored after", b);
            // ... and the ringing note carries on through each switch: no dropout. The lowest 2.5 ms window (hop 0.5 ms)
            // through the switch vs the quieter of the steady levels before and after (the old cut ring dipped to ~0.55)
            auto dip = [&](size_t at)
            {
                const double before = rms(L, at - 2400, at - 120), after = rms(L, at + 2400, at + 4800);
                double lo = 1e9; for (size_t i = at - 120; i < at + 2400; i += 24) lo = std::min(lo, rms(L, i, i + 120));
                return lo / std::max(1e-9, std::min(before, after));
            };
            const double up = dip(4800), down = dip(14400);
            std::snprintf(b, sizeof b, "lowest level through the switch vs steady: bend up %.2f, back %.2f", up, down);
            check(up > 0.7 && down > 0.7, "stages: no dropout when the chain switches", b);
        }
        // 5. a long delay: cutting the send keeps the repeats in flight; a send raised later replays nothing stale
        {
            double kept = 0, cutR = 0, stale = 0;
            for (int cut = 0; cut < 2; ++cut)
            {
                Host h; h.e.setProgram(0); h.e.reset();
                h.e.set(E::kDlSync, 0.0f); h.e.set(E::kDlTime, 1500.0f); h.e.set(E::kDlFb, 40.0f); h.e.set(E::kSendDl, 80.0f); h.e.set(E::kMix, 100.0f);
                h.e.set(E::kEnvDecay, 20.0f); h.e.set(E::kFeedback, 30.0f);
                std::vector<float> L, R;
                h.runB(L, R, 4800, 128, { mpc::MidiEvent::noteOn(0, 60, 100, 0), mpc::MidiEvent::noteOff(0, 60, 2000) });
                if (cut) h.e.set(E::kSendDl, 0.0f);
                h.run(L, R, 48000 * 8);
                (cut ? cutR : kept) = rms(L, (size_t)(1.45 * 48000), (size_t)(1.65 * 48000));
                if (cut) { std::vector<float> L2, R2; h.e.set(E::kSendDl, 80.0f); h.run(L2, R2, 48000 * 2); for (float v : L2) stale = std::max(stale, (double)std::fabs(v)); }
            }
            std::snprintf(b, sizeof b, "first repeat %.4f (send kept %.4f), stale peak %.5f", cutR, kept, stale);
            check(cutR > 0.5 * kept && stale < 1e-4, "delay: repeats survive a cut send, no stale replay", b);
        }
        // 6. ASSIGN: ROTATE moves on to the next card, RESET starts from card 1 (once the cards have gone to sleep)
        for (int mode = 0; mode < 2; ++mode)
        {
            Host h; h.e.setProgram(0); h.e.reset(); h.e.set(E::kAssign, (float)mode);
            std::string seq; bool okSeq = true;
            for (int k = 0; k < 5; ++k)
            {
                std::vector<float> L, R; h.run(L, R, 64, { mpc::MidiEvent::noteOn(0, 60, 90, 0) });
                const int card = h.e.debugCardOf(60);
                seq += std::to_string(card + 1) + " ";
                okSeq = okSeq && card == (mode == 0 ? k : 0);
                h.run(L, R, 48000 * 4, { mpc::MidiEvent::noteOff(0, 60, 0) });
            }
            check(okSeq, mode == 0 ? "assign ROTATE: cards in turn" : "assign RESET: card 1 each time", seq);
        }
        {   // SPLIT OVERLAP: split C3, overlap 12: below only A, C3..B3 both (A fading out, B in, equal power), C4 up only B
            auto lanes = [&](int note, double& a, double& b) {
                double lv[2];
                for (int l = 0; l < 2; ++l)
                {
                    Host h; h.e.setProgram(0); h.e.reset();
                    for (int k = 0; k < E::kLaneParams; ++k) h.e.set(E::laneIndex(1, k), h.e.get(E::laneIndex(0, k)));   // (both lanes the same patch, whatever preset 0 is)
                    h.e.set(E::kMode, 1.0f); h.e.set(E::kSplit, 48.0f); h.e.set(E::kSplitFade, 12.0f);
                    h.e.set(E::laneIndex(l, E::kVoices), 8.0f);
                    h.e.set(E::laneIndex(1 - l, E::kVoices), 0.0f);          // hear one lane (the fade is per lane)
                    std::vector<float> L, R; h.run(L, R, (int)(0.3 * h.sr), { mpc::MidiEvent::noteOn(0, note, 100, 0) });
                    double e = 0; for (size_t i = (size_t)(0.05 * h.sr); i < L.size(); ++i) e += L[i] * L[i] + R[i] * R[i];
                    lv[l] = e;
                }
                a = lv[0]; b = lv[1];
            };
            double a0, b0; lanes(46, a0, b0);
            double a1, b1; lanes(60, a1, b1);
            std::string d; { char t[96]; std::snprintf(t, sizeof t, "below %.1g/%.1g above %.1g/%.1g | ", a0, b0, a1, b1); d += t; }
            bool ok = b0 < 1e-6 * a0 && a1 < 1e-6 * b1, mono = true;
            double lastF = 1.0;
            for (int n = 48; n < 60; n += 2)
            {   // A's share of the power on a shared key (both lanes play the same patch): cos^2 of the way across
                double a, b; lanes(n, a, b);
                const double f = a / (a + b + 1e-30), want = std::pow(std::cos(0.5 * 3.14159265 * ((n - 48) + 0.5) / 12.0), 2.0);
                char t[64]; std::snprintf(t, sizeof t, "%d:%.2f ", n, f); d += t;
                ok = ok && std::fabs(f - want) < 0.08; mono = mono && f < lastF; lastF = f;
            }
            check(ok && mono, "split overlap: A fades out, B in across C3..B3", d);
        }
        {   // FX on / off: chorus and delay switched off get no input (a send to them is silent)
            for (int fx = 0; fx < 2; ++fx)
            {
                double wet[2];
                for (int on = 0; on < 2; ++on)
                {
                    Host h; h.e.setProgram(0); h.e.reset();
                    h.e.set(E::kLevel, 0.0f); h.e.set(fx ? E::kSendDl : E::kSendCh, 100.0f); h.e.set(fx ? E::kDlOn : E::kChOn, (float)on);
                    std::vector<float> L, R; h.run(L, R, (int)(1.0 * h.sr), { mpc::MidiEvent::noteOn(0, 60, 100, 0) });
                    std::vector<float> L0, R0;
                    Host g; g.e.setProgram(0); g.e.reset(); g.e.set(E::kLevel, 0.0f); g.e.set(fx ? E::kSendDl : E::kSendCh, 0.0f);
                    g.run(L0, R0, (int)(1.0 * g.sr), { mpc::MidiEvent::noteOn(0, 60, 100, 0) });
                    double e = 0; for (size_t i = 0; i < L.size(); ++i) e += (L[i] - L0[i]) * (L[i] - L0[i]);
                    wet[on] = e;
                }
                char t[96]; std::snprintf(t, sizeof t, "wet energy off %.2g, on %.2g", wet[0], wet[1]);
                check(wet[0] < 1e-12 && wet[1] > 1e-4, fx ? "delay off: no wet signal" : "chorus off: no wet signal", t);
            }
        }
        {   // MULTI-TAP: each tap where the pattern puts it on the chain, at its level / pan (every pattern, ping or not)
            double wt, wl; measureTaps(375.0, false, wt, wl);
            char t[96]; std::snprintf(t, sizeof t, "worst tap time %.2f ms, level %.2f dB", wt, wl);
            check(wt < 0.5 && wl < 0.5, "delay multi-tap: tap times and levels", t);
        }
        {   // PITCH RAMP: each repeat shifted by the ramp (pitch per pass), on the beat, no clicks at the ramp resets. A
            // two-line shifter has no sharper pitch than ~half its sideband spacing (1 / ramp period: 7 Hz = 37 ct at 330 Hz)
            double c1, ct, click, late; measureRamp({ 7.0f, 5.0f, 2.0f, -5.0f }, false, c1, ct, click, late);
            char t[120]; std::snprintf(t, sizeof t, "one pass %.1f ct, repeats %.1f ct/pass, %.1f ms off, click %.3f", c1, ct, late, click);
            check(c1 < 20.0 && ct < 20.0 && late < 10.0 && click < 0.05, "delay pitch ramp: pitch per repeat, timing, clicks", t);
        }
        {   // SLAP: one repeat on time, nothing after it, darker than ECHO at the same time
            double t, sec; bool dark; measureSlap(false, t, sec, dark);
            char tt[120]; std::snprintf(tt, sizeof tt, "%.2f ms off, next repeat %.0f dB, darker %s", t, sec, dark ? "yes" : "no");
            check(t < 3.0 && sec < -40.0 && dark, "delay slap: one repeat, on time, darker", tt);
        }
        {   // SWELL (240 ms): every repeat's / tap's front held back (the lookahead tap shuts the VCA in time), no clicks
            double f, c; measureSwell(240.0f, false, f, c);
            char tt[96]; std::snprintf(tt, sizeof tt, "fronts held back by >= %.1f dB, click index %.3f", -f, c);
            check(f < -30.0 && c < 0.08, "delay swell: each repeat fades in, no clicks", tt);
        }
        {   // mode switches while repeats ring: the return fades out, switches, fades in - no click
            Host h; h.e.setProgram(0); h.e.reset(); h.e.set(E::kAnalog, 0.0f);
            h.e.set(E::kSendDl, 80.0f); h.e.set(E::kDlSync, 0.0f); h.e.set(E::kDlTime, 150.0f); h.e.set(E::kDlFb, 80.0f); h.e.set(E::kEnvSustain, 60.0f);
            std::vector<float> L, R, L0, R0;
            h.run(L, R, 24000, { mpc::MidiEvent::noteOn(0, 60, 100, 0) });
            Host g; g.e.setProgram(0); g.e.reset(); g.e.set(E::kAnalog, 0.0f); g.e.set(E::kEnvSustain, 60.0f);   // the dry alone
            g.run(L0, R0, 24000, { mpc::MidiEvent::noteOn(0, 60, 100, 0) });
            double worst = 0, steady = 0;
            for (int m : { 1, 2, 3, 0, 2, 1, 0 })
            {
                h.e.set(E::kDlMode, (float)m);
                const size_t a = L.size();
                h.run(L, R, 9600); g.run(L0, R0, 9600);
                for (size_t i = a + 2; i < L.size(); ++i)
                {   // the wet part's second difference: around the switch (first 20 ms) vs after
                    const double w0 = L[i] - L0[i], w1 = L[i - 1] - L0[i - 1], w2 = L[i - 2] - L0[i - 2], d2 = std::fabs(w0 - 2 * w1 + w2);
                    if (i < a + 960) worst = std::max(worst, d2); else steady = std::max(steady, d2);
                }
            }
            char tt[96]; std::snprintf(tt, sizeof tt, "2nd difference at switches %.4f, while playing %.4f", worst, steady);
            check(worst <= 1.2 * steady, "delay mode switch: no click", tt);
        }
        {   // the delay modes: the host's block size must not change the sound (the mode set before the first block)
            struct DlCase { const char* name; int mode, pat; float duck; bool ping; float swell = 0.0f; };
            const DlCase cases[] = { { "echo + duck", 0, 0, 60, false }, { "multi-tap MN3011 ping", 1, 0, 0, true }, { "multi-tap even + duck", 1, 1, 80, false },
                                     { "pitch ramp ping", 2, 0, 0, true }, { "slap ping + duck", 3, 0, 50, true }, { "echo + swell", 0, 0, 0, false, 50 },
                                     { "multi-tap MN3011 + swell", 1, 0, 0, true, 70 } };
            double worst = 0; std::string names;
            for (const DlCase& c : cases)
            {
                std::vector<float> ref;
                for (int B : { 128, 16, 37, 1000, 4096 })
                {
                    Host h; h.e.setProgram(0); h.e.reset(); h.e.set(E::kAnalog, 0.0f);
                    h.e.set(E::kSendDl, 70.0f); h.e.set(E::kDlSync, 0.0f); h.e.set(E::kDlTime, 180.0f); h.e.set(E::kDlFb, 60.0f);
                    h.e.set(E::kDlMode, (float)c.mode); h.e.set(E::kDlTaps, (float)c.pat); h.e.set(E::kDlDuck, c.duck); h.e.set(E::kDlPing, c.ping ? 1.0f : 0.0f); h.e.set(E::kDlSwell, c.swell);
                    std::vector<float> L, R;
                    h.runB(L, R, 48000, B, { mpc::MidiEvent::noteOn(0, 48, 127, 5), mpc::MidiEvent::noteOn(0, 55, 127, 700), mpc::MidiEvent::noteOff(0, 48, 9000), mpc::MidiEvent::noteOff(0, 55, 9000) });
                    if (ref.empty()) ref = L;
                    for (size_t i = 0; i < L.size(); ++i) worst = std::max(worst, (double)std::fabs(L[i] - ref[i]));
                }
                names += std::string(names.empty() ? "" : ", ") + c.name;
            }
            char t[200]; std::snprintf(t, sizeof t, "max difference %.2g (%s)", worst, names.c_str());
            check(worst < 1e-5, "delay modes: same sound at any block size", t);
        }
        {   // DELAY DUCK 100 %: the repeats at least 24 dB down while the note plays, back within 1 dB after RELEASE
            const Stereo w0 = duckWet(0.0f, 400.0f), w = duckWet(100.0f, 400.0f);
            const double held = levelDb(w, 0.5, 2.0) - levelDb(w0, 0.5, 2.0), after = levelDb(w, 2.6, 3.2) - levelDb(w0, 2.6, 3.2);
            char t[96]; std::snprintf(t, sizeof t, "playing %+.1f dB, after the note %+.1f dB (vs duck 0)", held, after);
            check(held < -24.0 && std::fabs(after) < 1.0, "delay duck: held down while playing, blooms after", t);
        }
        // v0.7 WARP / SYNC / FOLD
        {   // amounts 0: the original oscillator, bit for bit (also once a warp excursion has ended)
            long diff = 0, total = 0;
            for (float shape : { 0.0f, 0.6f, 1.0f, 2.0f, 2.5f, 3.0f })
                for (double hz : { 41.2, 440.0, 2637.0, 15000.0 })
                {
                    excite::MorphOsc a; OldMorphOsc o; a.setSampleRate(48000.0); o.setSampleRate(48000.0); a.reset(0.71f); o.reset(0.71f);
                    for (int i = 0; i < 24000; ++i)
                    {
                        const float f = (float)(i < 12000 ? hz : hz * 0.77);
                        a.setFrequency(f); o.setFrequency(f);
                        const float ya = a.process(shape, 0.0f, i >= 300 && i < 900 ? 0.4f : 0.0f, 0.0f), yo = o.process(shape);
                        if (i < 300 || i > 900 + 4800 + 240 + 1) { ++total; diff += ya != yo; }
                    }
                }
            std::snprintf(b, sizeof b, "%ld of %ld samples differ", diff, total);
            check(diff == 0, "wave: amounts 0 = the original oscillator", b);
        }
        {   // SYNC keeps the note's pitch (a non-integer ratio), and WARP sets the square's duty cycle
            double worst = 0;
            for (double hz : { 110.0, 440.0, 880.0 })
            {
                const auto y = oscRun(hz, 2.0f, 0.0f, 0.9f, 0.0f, 48000 + 16384);
                worst = std::max(worst, std::fabs(1200 * std::log2(estimateF0(y.data() + 48000, 16384, 48000.0, 0.8 * hz, 1.25 * hz) / hz)));
            }
            const auto y = oscRun(100.0, 3.0f, 0.5f, 0.0f, 0.0f, 96000);
            long hi = 0; for (size_t i = 48000; i < y.size(); ++i) hi += y[i] > 0.0f;
            std::snprintf(b, sizeof b, "sync 90 %%: worst %.2f ct; warp 50 %% square duty %.2f %% (26)", worst, 100.0 * (double)hi / 48000.0);
            check(worst < 3.0 && std::fabs(100.0 * (double)hi / 48000.0 - 26.0) < 0.5, "wave: sync keeps the pitch, warp = pulse width", b);
        }
        {   // the paths switch without a click (an LFO through 0): 2nd difference at the switches vs steady
            excite::MorphOsc a; a.setSampleRate(48000.0); a.setFrequency(220.0f);
            std::vector<float> y;
            for (int i = 0; i < 48000; ++i) y.push_back(a.process(0.0f, i >= 4800 && i < 14400 ? 0.02f : 0.0f, 0.0f, 0.0f));
            auto d2 = [&](size_t i0, size_t i1) { double m = 0; for (size_t i = i0; i < i1; ++i) m = std::max(m, (double)std::fabs(y[i] - 2 * y[i - 1] + y[i - 2])); return m; };
            const double in = d2(4800, 6800) / d2(9000, 14000), out = d2(14400, 22000) / d2(9000, 14000);
            std::snprintf(b, sizeof b, "2nd difference in %.2f / out %.2f x steady", in, out);
            check(in < 1.5 && out < 1.5, "wave: the 4x path switches in / out cleanly", b);
        }
        {   // block size with routings sweeping the amounts (LFOs through 0, velocity, env), both exciters
            std::vector<float> ref; double worst = 0;
            for (int B : { 128, 16, 37, 1000, 4096 })
            {
                Host h; h.e.setProgram(0); h.e.reset(); h.e.set(E::kAnalog, 0.0f); h.e.set(E::kEnvSustain, 80.0f); h.e.set(E::kEx2On, 1.0f); h.e.set(E::kEnv2Sustain, 80.0f);
                h.e.set(E::kExSync, 20.0f); h.e.set(E::kEx2Warp, 10.0f); h.e.set(E::kLfoRate, 7.0f); h.e.set(E::kLfo2Rate, 3.0f);
                const int tg[] = { E::kExSync, E::kExFold, E::kExWarp, E::kEx2Warp, E::kEx2Sync, E::kEx2Fold };
                const int src[] = { excite::kSrcLfo1, excite::kSrcLfo2, excite::kSrcVel, excite::kSrcLfo1, excite::kSrcEnv1, excite::kSrcLfo2 };
                for (int m = 0; m < 6; ++m) { h.e.set(E::modSrc(m), (float)src[m]); h.e.set(E::modDst(m), (float)tg[m]); h.e.set(E::modDep(m), m & 1 ? -60.0f : 60.0f); }
                std::vector<float> L, R;
                h.runB(L, R, 48000, B, { mpc::MidiEvent::noteOn(0, 48, 127, 5), mpc::MidiEvent::noteOn(0, 67, 90, 700), mpc::MidiEvent::noteOff(0, 48, 30000) });
                if (ref.empty()) ref = L;
                for (size_t i = 0; i < L.size(); ++i) worst = std::max(worst, (double)std::fabs(L[i] - ref[i]));
            }
            std::snprintf(b, sizeof b, "max difference %.2g", worst);
            check(worst == 0.0, "wave: block size, routings sweeping warp/sync/fold", b);
        }
        {   // extremes: every amount swept full range by fast LFOs / S&H / velocity, across the keyboard, bends, glide
            bool bad = false; float peak = 0; double oscPk = 0;
            for (int shape = 0; shape <= 3; ++shape)
            {
                Host h; h.e.set(E::kMaster, -24.0f); h.e.set(E::kExcShape, (float)shape); h.e.set(E::kEx2On, 1.0f); h.e.set(E::kEx2Shape, 3.0f - (float)shape);
                h.e.set(E::kEnvSustain, 100.0f); h.e.set(E::kEnv2Sustain, 100.0f); h.e.set(E::kFeedback, 102.0f); h.e.set(E::kGlide, 200.0f); h.e.set(E::kBendRange, 24.0f);
                h.e.set(E::kLfoRate, 30.0f); h.e.set(E::kLfoShape, 4.0f); h.e.set(E::kLfo2Rate, 13.0f);
                for (int k : { E::kExWarp, E::kExSync, E::kExFold, E::kEx2Warp, E::kEx2Sync, E::kEx2Fold }) h.e.set(k, 50.0f);
                const int tg[] = { E::kExSync, E::kExFold, E::kExWarp, E::kEx2Warp, E::kEx2Sync, E::kEx2Fold, E::kExcShape };
                for (int m = 0; m < 7; ++m) { h.e.set(E::modSrc(m), (float)(m % 3 == 0 ? excite::kSrcLfo1 : m % 3 == 1 ? excite::kSrcLfo2 : excite::kSrcVel)); h.e.set(E::modDst(m), (float)tg[m]); h.e.set(E::modDep(m), m & 1 ? -100.0f : 100.0f); }
                std::vector<float> L, R;
                for (int n : { 0, 127, 24, 108, 60, 96 })
                {
                    mpc::MidiEvent pb; pb.size = 3; pb.data[0] = 0xE0; pb.data[1] = 0x7F; pb.data[2] = (uint8_t)(n & 1 ? 0x7F : 0x00);
                    h.run(L, R, (int)(0.3 * h.sr), { mpc::MidiEvent::noteOn(0, n, n & 2 ? 127 : 1, 0), pb });
                }
                h.run(L, R, (int)(0.3 * h.sr), { mpc::MidiEvent::noteOff(0, 60, 0) });
                for (size_t i = 0; i < L.size(); ++i) { if (!std::isfinite(L[i]) || !std::isfinite(R[i])) bad = true; peak = std::max({ peak, std::fabs(L[i]) * 15.85f, std::fabs(R[i]) * 15.85f }); }
            }
            // and the oscillator alone at random settings (its output stays near the original's +-1)
            mpc::dsp::Xorshift32 rr(77);
            excite::MorphOsc o; o.setSampleRate(48000.0); o.reset(0.0f);
            for (int i = 0; i < 480000; ++i)
            {
                if (i % 997 == 0) o.setFrequency(20.0f * std::exp2(10.0f * rr.nextFloat()));
                const float y = o.process(3.0f * (float)((i / 3001) % 4) / 3.0f, (i / 1777) % 3 == 0 ? 0.0f : rr.nextFloat(), (i / 2311) % 2 ? rr.nextFloat() : 0.0f, (i / 1301) % 2 ? 1.0f : 0.0f);
                if (!std::isfinite(y)) bad = true;
                oscPk = std::max(oscPk, (double)std::fabs(y));
            }
            std::snprintf(b, sizeof b, "engine peak %.3f, oscillator peak %.3f%s", peak, oscPk, bad ? " NON-FINITE" : "");
            check(!bad && peak < kLoudLimit && oscPk < 1.6, "wave: extremes swept by routings stay finite, bounded", b);
        // ALIASING of the 4x oscillator path at C6 (2093 Hz), the hardest cases: non-harmonic energy re the harmonics.
        // Measured -35.7 dB worst (sine, all 100 %); the decimators run in the wrong order once gave -28
        {
            struct AC { const char* name; float shape, warp, sync, fold; };
            const AC cases[] = { { "sine all 100", 0, 1, 1, 1 }, { "saw all 100", 2, 1, 1, 1 }, { "saw sync 100", 2, 0, 1, 0 }, { "tri warp 50 sync 70", 1, 0.5f, 0.7f, 0 } };
            double worst = -300; std::string who;
            for (const AC& c : cases)
            {
                excite::MorphOsc o; o.setSampleRate(48000.0); o.setFrequency(2093.0f);
                std::vector<float> y; y.reserve(48000 + 65536);
                for (int i = 0; i < 48000 + 65536; ++i) y.push_back(o.process(c.shape, c.warp, c.sync, c.fold));
                const double rel = nonHarmonicDb(powerSpec(y, 48000), 2093.0, 48000.0, 19000.0);
                if (rel > worst) { worst = rel; who = c.name; }
            }
            std::snprintf(b, sizeof b, "worst %.1f dB re harmonics (%s)", worst, who.c_str());
            check(worst < -32.0, "wave: aliasing at C6 stays down", b);
        }
        // ATTACK reaches full level AT the time shown (v0.8; it used to get there at 31.9 % of it)
        {
            excite::DADSR env; env.setSampleRate(48000.0); env.set(0.0f, 100.0f, 1000.0f, 1.0f, 100.0f); env.gateOn(true);
            int n = 0; while (n < 48000 && env.process() < 1.0f) ++n;
            std::snprintf(b, sizeof b, "100 ms attack: full at %.1f ms", n / 48.0);
            check(std::fabs(n / 48.0 - 100.0) < 1.0, "envelope: attack time = the time shown", b);
        }
        // RETRIGGERED from a level (mono into a ringing note): no faster than ~3 ms back up (a 0.16 ms Amp attack clicked)
        {
            excite::DADSR env; env.setSampleRate(48000.0); env.set(0.0f, 0.16f, 300.0f, 1.0f, 300.0f);
            env.gateOn(true); for (int i = 0; i < 4800; ++i) env.process();
            env.gateOff(); for (int i = 0; i < 4800; ++i) env.process();          // released: ~0.3 left
            env.gateOn(true); int n = 0; while (n < 48000 && env.process() < 1.0f) ++n;
            std::snprintf(b, sizeof b, "0.16 ms attack retriggered from a level: full after %.2f ms", n / 48.0);
            check(n / 48.0 > 1.5, "envelope: a retrigger from a level does not step up", b);
        }
        // a state from before v0.8 (no "EBX" marker) loads with its attack times converted (the same sound); a new
        // state loads as saved
        {
            Host h; h.e.set(E::kEnvAttack, 100.0f); h.e.set(E::laneIndex(1, E::kAmpAttack), 40.0f);
            std::vector<uint8_t> st = h.e.internalSaveState();
            // the same state as v0.7 wrote it: no extra state (its u32 length is the last 4 bytes)
            std::vector<uint8_t> ex; h.e.saveExtraState(ex);
            std::vector<uint8_t> old(st.begin(), st.end() - 4 - (std::ptrdiff_t)ex.size()); old.push_back(0); old.push_back(0); old.push_back(0); old.push_back(0);
            Host a, c;
            a.e.beginStateLoad(); const bool la = a.e.internalLoadState(st.data(), st.size()); a.e.endStateLoad();
            c.e.beginStateLoad(); const bool lc = c.e.internalLoadState(old.data(), old.size()); c.e.endStateLoad();
            const float an = a.e.get(E::kEnvAttack), on = c.e.get(E::kEnvAttack), ob = c.e.get(E::laneIndex(1, E::kAmpAttack));
            std::snprintf(b, sizeof b, "new state %.2f ms, old state 100 -> %.2f ms, lane B amp 40 -> %.2f ms", an, on, ob);
            check(la && lc && std::fabs(an - 100.0f) < 0.01f && std::fabs(on - 31.88f) < 0.01f && std::fabs(ob - 12.75f) < 0.01f, "state: older attack times converted on load", b);
        }
        // the old AMP ENV switch (hidden from hosts): a state with it On loads as AMP AMOUNT 100 %, one with it Off as
        // saved, on both lanes; nothing else moves, the sound is the same, and a second save / load changes nothing.
        // The conversion is permanent, and so are the shipped indices (hosts know a parameter by its index)
        {
            Host p;
            auto at = [&](int i, const char* id) { return p.e.param(i).id == id; };
            check(E::laneIndex(0, E::kAmpOn) == 167 && E::laneIndex(1, E::kAmpOn) == 427 && E::laneIndex(0, E::kAmpAmt) == 174 && E::laneIndex(1, E::kAmpAmt) == 434
                  && at(167, "ampon") && at(427, "b_ampon") && at(174, "aamt") && at(434, "b_aamt"), "params: Amp Env 167 / 427 and Amp Amount 174 / 434 keep their places", "");
            auto load = [](Host& h, const std::vector<uint8_t>& st) {
                h.e.beginStateLoad(); const bool ok = h.e.internalLoadState(st.data(), st.size()); h.e.endStateLoad();
                return ok;
            };
            auto play = [](Host& h) {
                h.e.reset();
                std::vector<float> l, r;
                h.runB(l, r, 24000, 128, { mpc::MidiEvent::noteOn(0, 45, 100, 0), mpc::MidiEvent::noteOn(0, 57, 90, 0), mpc::MidiEvent::noteOff(0, 45, 14400) });
                l.insert(l.end(), r.begin(), r.end());
                return l;
            };
            bool ok = true, hidden = true; int moved = 0, again = 0; std::vector<float> sound[2];
            for (int on = 0; on < 2; ++on)
            {
                Host a, c, d;
                a.e.set(E::kMode, 0.0f);
                for (int l = 0; l < E::kLanes; ++l)
                {
                    a.e.set(E::laneIndex(l, E::kVoices), 8.0f);
                    a.e.set(E::laneIndex(l, E::kAmpAttack), 60.0f); a.e.set(E::laneIndex(l, E::kAmpSustain), 20.0f); a.e.set(E::laneIndex(l, E::kAmpAmt), 30.0f);
                    a.e.set(E::laneIndex(l, E::kAmpOn), (float)on);
                    hidden &= !a.e.param(E::laneIndex(l, E::kAmpOn)).automatable && a.e.param(E::laneIndex(l, E::kAmpAmt)).automatable;
                }
                const std::vector<uint8_t> s1 = a.e.internalSaveState(); ok &= load(c, s1);
                const std::vector<uint8_t> s2 = c.e.internalSaveState(); ok &= load(d, s2);
                for (int i = 0; i < a.e.numParams(); ++i)
                {
                    const int k = i < E::kLanes * E::kLaneParams ? i % E::kLaneParams : -1;
                    const float want = on && k == E::kAmpOn ? 0.0f : on && k == E::kAmpAmt ? 100.0f : a.e.get(i);
                    moved += c.e.get(i) != want; again += d.e.get(i) != c.e.get(i);
                }
                ok &= d.e.internalSaveState() == s2;
                sound[on] = play(a);
                ok &= rms(sound[on], 0, sound[on].size()) > 1e-4 && play(c) == sound[on] && play(d) == sound[on];
            }
            std::snprintf(b, sizeof b, "%d wrong values, %d moved by a second load, sound %s, %s", moved, again, ok ? "bit-identical" : "CHANGED", hidden ? "hidden" : "LISTED");
            Host m, o; m.e.set(E::kAmpOn, 1.0f); m.e.set(E::kAmpAmt, 30.0f);   // the MPC's own load path: no begin / endStateLoad (issue 3)
            const std::vector<uint8_t> ms = m.e.internalSaveState();
            const bool mpcOk = o.e.internalLoadState(ms.data(), ms.size()) && o.e.get(E::kAmpOn) == 0.0f && o.e.get(E::kAmpAmt) == 100.0f;
            check(mpcOk, "state: the same through the MPC's load path", "");
            check(ok && hidden && moved == 0 && again == 0 && sound[0] != sound[1], "state: old Amp Env switch -> Amp Amount, same sound", b);
        }
        // REAL TIME: process() never allocates - notes, a Dynamic unison stack re-sharing, steals, routings, both effects
        // in every delay mode (with duck and swell), mode switches, filter models switched in, Ext In, both lanes
        {
            Host h; h.e.setProgram(findProgram(h.e, "BBD Pad")); h.e.reset();
            h.e.set(E::kMode, 0.0f); h.e.set(E::laneIndex(1, E::kVoices), 8.0f); h.e.set(E::kUnison, 1.0f);
            h.e.set(E::kSendCh, 60.0f); h.e.set(E::kSendDl, 60.0f); h.e.set(E::kDlDuck, 40.0f); h.e.set(E::kDlSwell, 0.3f);
            h.e.set(E::modSrc(0), (float)excite::kSrcLfo1); h.e.set(E::modDst(0), (float)E::kLevel); h.e.set(E::modDep(0), 30.0f);
            h.e.set(E::kExcExt, 60.0f);
            h.e.set(E::kSmpMix, 60.0f); h.e.set(E::kSmpLen, 2000.0f); h.e.set(E::kSmp2Mix, 40.0f);   // (SAMPLE: it allocates nothing either)
            h.e.set(E::kHamMix, 30.0f); h.e.set(E::kFmMix, 30.0f); h.e.set(E::kHam2Mix, 30.0f); h.e.set(E::kHam2Thud, 50.0f); h.e.set(E::kFm2Mix, 30.0f);
            const int B = 64;
            std::vector<float> bl(B), br(B), il(B), ir(B);
            float* outs[2] = { bl.data(), br.data() }; const float* ins[2] = { il.data(), ir.data() };
            mpc::MidiEvent ev[4];
            long allocs = 0; int blocks = 0;
            g_allocs = 0;
            for (int blk = 0; blk < 48000 * 6 / B; ++blk, ++blocks)
            {
                for (int i = 0; i < B; ++i) il[(size_t)i] = ir[(size_t)i] = 0.3f * std::sin(0.05f * (float)(blk * B + i));
                int ne = 0;
                const int k = blk % 40;
                if (k == 0) ev[ne++] = mpc::MidiEvent::noteOn(0, 36 + (blk / 40) % 30, 100, 3);
                if (k == 20) ev[ne++] = mpc::MidiEvent::noteOff(0, 36 + (blk / 40 + 27) % 30, 0);
                if (blk % 700 == 350) { h.e.set(E::kDlMode, (float)((blk / 700) % 4)); h.e.set(E::fm(2), (float)((blk / 700) % 5)); h.e.set(E::kQuality, (float)((blk / 700) & 1)); }
                mpc::ProcessContext c;
                c.inputs = ins; c.numInputs = 2; c.outputs = outs; c.numOutputs = 2; c.numFrames = B; c.sampleRate = h.sr;
                c.midi = ev; c.numMidiEvents = ne;
                g_countAllocs = true; h.e.process(c); g_countAllocs = false;
            }
            allocs = g_allocs;
#ifdef RENDER_COUNTS_ALLOCS
            g_allocs = 0; g_countAllocs = true; for (int q = 0; q < 2; ++q) { void* volatile probe = ::operator new(64); ::operator delete(probe); } g_countAllocs = false;   // (direct calls: a new-expression pair may be elided)
            const bool counts = g_allocs >= 2;                    // (the counter itself works)
            std::snprintf(b, sizeof b, "%ld allocations in %d blocks of %d%s", allocs, blocks, B, counts ? "" : " - COUNTER BROKEN");
            check(allocs == 0 && counts, "real time: process() never allocates", b);
#else
            (void)allocs; (void)blocks;
            std::printf("--   real time: process() never allocates (not counted under ASan)\n");
#endif
        }
        // IN-PLACE buffers (the MPC passes the same buffers in and out): Ext In must read the input before the output
        // is written; the same sound as with separate buffers
        {
            std::vector<float> res[2];
            for (int inPlace = 0; inPlace < 2; ++inPlace)
            {
                Host h; h.e.set(E::kExcExt, 100.0f); h.e.set(E::kEnvSustain, 100.0f);
                const int B = 256;
                std::vector<float> bl(B), br(B), il(B), ir(B);
                for (int blk = 0; blk < 100; ++blk)
                {
                    for (int i = 0; i < B; ++i) { const float x = 0.4f * (2.0f * std::fmod(110.0f * (float)(blk * B + i) / 48000.0f, 1.0f) - 1.0f); il[(size_t)i] = ir[(size_t)i] = x; }
                    if (inPlace) { bl = il; br = ir; }
                    float* outs[2] = { bl.data(), br.data() };
                    const float* ins[2] = { inPlace ? bl.data() : il.data(), inPlace ? br.data() : ir.data() };
                    mpc::MidiEvent on = mpc::MidiEvent::noteOn(0, 48, 100, 0);
                    mpc::ProcessContext c;
                    c.inputs = ins; c.numInputs = 2; c.outputs = outs; c.numOutputs = 2; c.numFrames = B; c.sampleRate = h.sr;
                    c.midi = &on; c.numMidiEvents = blk == 0 ? 1 : 0;
                    h.e.process(c);
                    res[inPlace].insert(res[inPlace].end(), bl.begin(), bl.end());
                }
            }
            double worst = 0; for (size_t i = 0; i < res[0].size(); ++i) worst = std::max(worst, (double)std::fabs(res[0][i] - res[1][i]));
            std::snprintf(b, sizeof b, "max difference %.2g (input heard: rms %.3f)", worst, rms(res[0], 0, res[0].size()));
            check(worst == 0.0 && rms(res[0], 0, res[0].size()) > 1e-3, "in-place buffers: same sound as separate ones", b);
        }
        // NULL channels: a host may pass channel arrays holding null pointers (VST2 instruments)
        {
            Host h; std::vector<float> bl(256);
            float* outs[2] = { bl.data(), nullptr }; const float* ins[2] = { nullptr, nullptr };
            mpc::MidiEvent on = mpc::MidiEvent::noteOn(0, 60, 100, 0);
            mpc::ProcessContext c;
            c.inputs = ins; c.numInputs = 2; c.outputs = outs; c.numOutputs = 2; c.numFrames = 256; c.sampleRate = h.sr; c.midi = &on; c.numMidiEvents = 1;
            for (int k = 0; k < 20; ++k) { h.e.process(c); c.numMidiEvents = 0; }
            float pk = 0; for (float v : bl) pk = std::max(pk, std::fabs(v));
            std::snprintf(b, sizeof b, "plays, left peak %.3f", pk);
            check(pk > 0.0f && std::isfinite(pk), "null channel pointers: no crash", b);
        }
        // ENVELOPE DELAY on a card's very first note (bugfix: setEnvTimes must run before gateOn in Voice::noteOn)
        {
            Host h;
            h.e.set(E::kAnalog, 0.0f); h.e.set(E::kHiss, 0.0f); h.e.set(E::kMix, 0.0f);
            h.e.set(E::kEnvDelay, 22.0f); h.e.set(E::kEnvAttack, 0.1f); h.e.set(E::kEnvSustain, 100.0f);
            std::vector<float> L, R;
            h.run(L, R, (int)(0.05 * h.sr), { mpc::MidiEvent::noteOn(0, 60, 127, 0) });
            const int n20 = (int)(0.020 * h.sr), n25 = (int)(0.025 * h.sr), n45 = (int)(0.045 * h.sr);
            float pkEarly = 0.0f, pkLate = 0.0f;
            for (int i = 0; i < n20; ++i) pkEarly = std::max(pkEarly, std::fabs(L[(size_t)i]));
            for (int i = n25; i < n45; ++i) pkLate = std::max(pkLate, std::fabs(L[(size_t)i]));
            std::snprintf(b, sizeof b, "0..20 ms peak %.2g, 25..45 ms peak %.3f", pkEarly, pkLate);
            check(pkEarly < 1e-6f && pkLate > 0.05f, "envelope: delay fires on a card's first note", b);
        }
        // XY MORPH: X crossfades lanes A <-> B before sends, Y crossfades exciter 1 <-> 2 on both lanes; 50/50 = unity
        {
            auto runXY = [&](float x, float y, bool onlyB, bool onlyEx2) {
                Host h;
                h.e.set(E::kAnalog, 0.0f); h.e.set(E::kHiss, 0.0f); h.e.set(E::kMix, 0.0f);
                h.e.set(E::laneIndex(0, E::kVoices), onlyB ? 0.0f : 4.0f);
                h.e.set(E::laneIndex(1, E::kVoices), onlyB ? 4.0f : 0.0f);
                const int l = onlyB ? 1 : 0;
                h.e.set(E::laneIndex(l, E::kEx2On), 1.0f);
                h.e.set(E::laneIndex(l, E::kExcLevel), onlyEx2 ? 0.0f : 100.0f);
                h.e.set(E::laneIndex(l, E::kEx2Level), onlyEx2 ? 100.0f : 0.0f);
                h.e.set(E::laneIndex(l, E::kEnvSustain), 100.0f); h.e.set(E::laneIndex(l, E::kEnv2Sustain), 100.0f);
                h.e.set(E::kXyX, x); h.e.set(E::kXyY, y);
                std::vector<float> L, R;
                h.run(L, R, (int)(0.06 * h.sr), { mpc::MidiEvent::noteOn(0, 60, 100, 0) });
                return rms(L, (size_t)(0.01 * h.sr), L.size());
            };
            const double aAt0 = runXY(0.0f, 50.0f, false, false), aAt100 = runXY(100.0f, 50.0f, false, false);
            const double bAt0 = runXY(0.0f, 50.0f, true, false),  bAt100 = runXY(100.0f, 50.0f, true, false);
            const double e1At100 = runXY(50.0f, 100.0f, false, false), e2At0 = runXY(50.0f, 0.0f, false, true);
            const double e2At100 = runXY(50.0f, 100.0f, false, true);
            std::snprintf(b, sizeof b, "A@0=%.3f A@100=%.2g | B@0=%.2g B@100=%.3f | E1@100=%.2g E2@0=%.2g E2@100=%.3f",
                          aAt0, aAt100, bAt0, bAt100, e1At100, e2At0, e2At100);
            check(aAt0 > 0.05 && aAt100 < 1e-6 && bAt0 < 1e-6 && bAt100 > 0.05 && e1At100 < 1e-6 && e2At0 < 1e-6 && e2At100 > 0.05,
                  "XY morph: X crossfades lanes, Y crossfades exciters", b);
        }
        // RESONATOR HIGH-NOTE STABILITY (Hollow Reed bugfix: clamped BBD chain & FB TRACK peak-EQ shoulder overshoot)
        {
            auto tailAt = [&](float sr, float fb, float fbCut, float relDamp, float resTune, int pol, int note, float waitSec, float* heldOut = nullptr) {
                Host h(sr);
                h.e.setProgram(findProgram(h.e, "Hollow Reed")); h.e.reset();
                h.e.set(E::kMaster, 0.0f); // Reference gain for the absolute self-oscillation and decay thresholds.
                h.e.set(E::kExcLevel, 70.0f); h.e.set(E::kLevel, -6.0f);   // (the reference the thresholds were set at: the preset's own balancing may move)
                if (fb >= 0.0f)      h.e.set(E::kFeedback, fb);
                if (fbCut >= 0.0f)   h.e.set(E::kFbCut, fbCut);
                if (relDamp >= 0.0f) h.e.set(E::kRelDamp, relDamp);
                if (resTune > -99.0f) h.e.set(E::kResTune, resTune);
                if (pol >= 0)        h.e.set(E::kPolarity, (float)pol);
                std::vector<float> L, R;
                h.run(L, R, (int)(0.35 * sr), { mpc::MidiEvent::noteOn(0, note, 110, 0) });
                if (heldOut)
                {
                    std::vector<float> hL, hR;
                    h.run(hL, hR, (int)(1.5 * sr));
                    float hp = 0.0f;
                    for (size_t i = hL.size() / 2; i < hL.size(); ++i)
                        hp = std::max({ hp, std::fabs(hL[i]), std::fabs(hR[i]) });
                    *heldOut = hp;
                }
                L.clear(); R.clear();
                h.run(L, R, (int)(waitSec * sr), { mpc::MidiEvent::noteOff(0, note, 0) });
                std::vector<float> tL, tR;
                h.run(tL, tR, (int)(0.4 * sr));
                float pk = 0.0f;
                for (size_t i = 0; i < tL.size(); ++i)
                    pk = std::max({ pk, std::fabs(tL[i]), std::fabs(tR[i]) });
                return pk;
            };
            float worst = 0.0f;
            bool decaying = true;
            for (float sr : { 44100.0f, 48000.0f })
            {
                // Stock Hollow Reed on clamped high notes (MIDI 94..103 = A#6..G7 in C4=60)
                for (int n : { 94, 98, 103 }) worst = std::max(worst, tailAt(sr, -1, -1, -1, -100, -1, n, 3.0f));
                // resTune +24 brings the clamped zone down to B4..G5
                for (int n : { 71, 75, 79 })  worst = std::max(worst, tailAt(sr, -1, -1, -1, 24.0f, -1, n, 3.0f));
                // High feedback + low fbCut + REL DAMP 30% across B4..C7
                for (int n : { 71, 84, 96 })  worst = std::max(worst, tailAt(sr, 99.5f, 1500.0f, 30.0f, 0.0f, 1, n, 3.0f));
                // Polarity + clamped top notes
                for (int n : { 107, 108 })    worst = std::max(worst, tailAt(sr, -1, -1, -1, 0.0f, 0, n, 3.0f));
                // REL DAMP 0% + fb 99.5%: strictly decays (never stuck) even on clamped MIDI 96
                const float pk3 = tailAt(sr, 99.5f, 1500.0f, 0.0f, 0.0f, 1, 96, 2.5f);
                const float pk6 = tailAt(sr, 99.5f, 1500.0f, 0.0f, 0.0f, 1, 96, 5.5f);
                if (pk6 > 0.002f && pk6 >= 0.7f * pk3) decaying = false;
            }
            float heldSelf = 0.0f;
            const float relSelf = tailAt(44100.0f, 105.0f, -1, 30.0f, 0.0f, 1, 60, 3.0f, &heldSelf);
            std::snprintf(b, sizeof b, "worst high-note tail %.2g, self-osc held %.3f -> rel %.2g", worst, heldSelf, relSelf);
            check(worst < 0.005f && decaying && heldSelf > 0.05f && relSelf < 0.002f,
                  "resonator: no stuck high-note resonance, self-osc still works and decays on release", b);
        }
        // v1.0: 16 VOICES PER LANE (32 voice cards total)
        {
            Host h;
            h.e.set(E::laneIndex(0, E::kVoices), 16.0f);
            h.e.set(E::laneIndex(1, E::kVoices), 16.0f);
            h.e.set(E::laneIndex(0, E::kEnvSustain), 80.0f);
            h.e.set(E::laneIndex(1, E::kEnvSustain), 80.0f);
            std::vector<mpc::MidiEvent> on, off;
            for (int k = 0; k < 16; ++k) { on.push_back(mpc::MidiEvent::noteOn(0, 48 + k, 100, 0)); off.push_back(mpc::MidiEvent::noteOff(0, 48 + k, 0)); }
            std::vector<float> L, R;
            h.run(L, R, (int)(0.1 * h.sr), on);
            const int active = h.e.activeVoices();
            bool fin = true; float pk = 0.0f;
            for (size_t i = 0; i < L.size(); ++i) { fin &= std::isfinite(L[i]) && std::isfinite(R[i]); pk = std::max({ pk, std::fabs(L[i]), std::fabs(R[i]) }); }
            h.run(L, R, (int)(3.0 * h.sr), off);
            const int after = h.e.activeVoices();
            std::snprintf(b, sizeof b, "held %d cards (want 32), peak %.3f, after release %d", active, pk, after);
            check(active == 32 && fin && pk > 0.05f && after == 0, "voices: 16 per lane (32 cards total) play and sleep cleanly", b);
        }
        // v1.0: BBD CHIP LAB (4 chip models, 64..4096 res / 64..1024 ch / 512..8192 dl, compander, clock bleed)
        {
            auto runChip = [&](int chip, int st, float comp, float bleed) {
                Host h; h.e.setProgram(0); h.e.reset();
                h.e.set(E::kBbdChip, (float)chip); h.e.set(E::kStages, (float)st);
                h.e.set(E::kBbdComp, comp); h.e.set(E::kBbdBleed, bleed);
                h.e.set(E::kSendCh, 50.0f); h.e.set(E::kSendDl, 50.0f);
                h.e.set(E::kChChip, (float)chip); h.e.set(E::kChStages, (float)std::min(st, 4));
                h.e.set(E::kChComp, comp); h.e.set(E::kChBleed, bleed);
                h.e.set(E::kDlChip, (float)chip); h.e.set(E::kDlStages, (float)std::min(st, 4));
                h.e.set(E::kDlComp, comp); h.e.set(E::kDlBleed, bleed);
                std::vector<float> L, R;
                h.run(L, R, (int)(0.4 * h.sr), { mpc::MidiEvent::noteOn(0, 48, 100, 0) });
                h.run(L, R, (int)(0.6 * h.sr), { mpc::MidiEvent::noteOff(0, 48, 0) });
                bool fin = true; float pk = 0.0f;
                for (size_t i = 0; i < L.size(); ++i) { fin &= std::isfinite(L[i]) && std::isfinite(R[i]); pk = std::max({ pk, std::fabs(L[i]), std::fabs(R[i]) }); }
                return std::make_pair(fin, pk);
            };
            bool ok = true; float maxPk = 0.0f;
            for (int c = 0; c < bbd::kNumChips; ++c)
                for (int st : { 0, 4, 6 })
                {
                    auto [f1, p1] = runChip(c, st, 0.0f, 0.0f);
                    auto [f2, p2] = runChip(c, st, 100.0f, 100.0f);
                    ok &= f1 && f2 && p1 > 1e-3f && p2 > 1e-3f && p1 <= 1.05f && p2 <= 1.05f;
                    maxPk = std::max({ maxPk, p1, p2 });
                }
            // Verify SAD1024 vs Hi-Fi produces distinct audio, and Compander / Bleed are audible
            auto renderSig = [&](int chip, int st, float comp, float bleed) {
                Host h; h.e.set(E::kAnalog, 0.0f); h.e.set(E::kHiss, 0.0f);
                h.e.set(E::kBbdChip, (float)chip); h.e.set(E::kStages, (float)st);
                h.e.set(E::kBbdComp, comp); h.e.set(E::kBbdBleed, bleed);
                std::vector<float> L, R;
                h.run(L, R, (int)(0.25 * h.sr), { mpc::MidiEvent::noteOn(0, 48, 100, 0) });
                return L;
            };
            auto diffRms = [](const std::vector<float>& a, const std::vector<float>& b) {
                double s = 0.0; for (size_t i = 0; i < a.size(); ++i) { double d = a[i] - b[i]; s += d * d; }
                return std::sqrt(s / a.size());
            };
            const auto base = renderSig(0, 0, 0.0f, 0.0f);
            const double dChip  = diffRms(base, renderSig(2, 0, 0.0f, 0.0f));
            const double dComp  = diffRms(base, renderSig(0, 0, 100.0f, 0.0f));
            const double dBleed = diffRms(base, renderSig(0, 0, 0.0f, 100.0f));
            std::snprintf(b, sizeof b, "all chips/stages/comp/bleed finite (maxPk %.3f), diff chip=%.4f comp=%.4f bleed=%.4f",
                          maxPk, dChip, dComp, dBleed);
            check(ok && dChip > 1e-3 && dComp > 1e-3 && dBleed > 1e-4,
                  "BBD chip lab: 4 chips, 64..8192 stages, compander, clock bleed", b);
        }
        // v1.1 review fixes (ultrareview 2026-12-14)
        // STIFFNESS on a loop with no room (inverted polarity, top notes): the allpass coefficient once left (-1, 0) - an
        // unstable loop, NaN, a card dead until reset. Then a middle note on the same card must still ring as usual
        {
            auto run = [&](bool high) {
                Host h; h.e.setProgram(0); h.e.reset();
                h.e.set(E::kVoices, 1.0f); h.e.set(E::kAnalog, 0.0f); h.e.set(E::kStiff, 100.0f); h.e.set(E::kPolarity, 1.0f);
                h.e.set(E::kFeedback, 95.0f); h.e.set(E::kEnvSustain, 60.0f);
                std::vector<float> L, R;
                if (high) for (int n : { 100, 106, 112, 118, 124 }) { h.run(L, R, 6000, { mpc::MidiEvent::noteOn(0, n, 120, 0) }); h.run(L, R, 3000, { mpc::MidiEvent::noteOff(0, n, 0) }); }
                bool fin = true; float pk = 0; for (size_t i = 0; i < L.size(); ++i) { fin &= std::isfinite(L[i]) && std::isfinite(R[i]); pk = std::max(pk, std::fabs(L[i])); }
                std::vector<float> m, mr;
                h.run(m, mr, 24000, { mpc::MidiEvent::noteOn(0, 60, 100, 0) });
                return std::make_tuple(fin, pk, rms(m, 12000, 24000));
            };
            auto [fin, pk, mid] = run(true);
            auto [f0, p0, ref] = run(false);
            (void)f0; (void)p0;
            std::snprintf(b, sizeof b, "high notes peak %.3f%s, middle note after them %.3g vs fresh %.3g", pk, fin ? "" : " NOT FINITE", mid, ref);
            check(fin && pk < 2.0f && mid > 0.5 * ref && ref > 1e-4, "stiffness: no room = off, never an unstable loop", b);
        }
        // REL DAMP on a CLAMPED note (Harpsichord's top notes): it rang on at the held level after note off (the flat gain was
        // divided by the loop filters' loss at f0, which a clamped loop's real mode does not have)
        {
            float worst = -200.0f; char det[160] = "";
            for (int n : { 103, 108 })
            {
                Host h; h.e.setProgram(findProgram(h.e, "Harpsichord")); h.e.reset(); h.e.set(E::kRelDamp, 50.0f);
                std::vector<float> L, R, T, TR;
                h.run(L, R, 48000, { mpc::MidiEvent::noteOn(0, n, 100, 0) });
                float held = 0; for (size_t i = 24000; i < L.size(); ++i) held = std::max({ held, std::fabs(L[i]), std::fabs(R[i]) });
                h.run(T, TR, 72000, { mpc::MidiEvent::noteOff(0, n, 0) });
                float tail = 0; for (size_t i = 48000; i < T.size(); ++i) tail = std::max({ tail, std::fabs(T[i]), std::fabs(TR[i]) });
                const float db = 20.0f * std::log10((tail + 1e-12f) / (held + 1e-12f));
                worst = std::max(worst, db);
                std::snprintf(det + std::strlen(det), sizeof det - std::strlen(det), "%snote %d: 1..1.5 s after off %.1f dB", n == 103 ? "" : ", ", n, db);
            }
            check(worst < -40.0f, "rel damp: clamped top notes decay after note off", det);
        }
        // HAMMER = exciter 1's source: silent with its valve shut, XY Y at exciter 2, or its LEVEL at 0 (thud included)
        {
            for (int x = 0; x < 2; ++x)
            {
            auto run = [&](int mode) {
                Host h; h.e.setProgram(0); h.e.reset();
                h.e.set(E::kHiss, 0.0f);
                if (x) { h.e.set(E::kEx1On, 0.0f); h.e.set(E::kEx2On, 1.0f); h.e.set(E::kHam2Mix, 100.0f); h.e.set(E::kHam2Thud, 80.0f); }
                else { h.e.set(E::kHamMix, 100.0f); h.e.set(E::kHamThud, 80.0f); }
                if (mode == 1) h.e.set(x ? E::kEx2On : E::kEx1On, 0.0f);
                if (mode == 2) h.e.set(E::kXyY, x ? 0.0f : 100.0f);
                if (mode == 3) h.e.set(x ? E::kEx2Level : E::kExcLevel, 0.0f);
                std::vector<float> L, R;
                h.run(L, R, 12000, { mpc::MidiEvent::noteOn(0, 48, 127, 0) });
                float pk = 0; for (float v : L) pk = std::max(pk, std::fabs(v));
                return pk;
            };
            const float on = run(0), valve = run(1), xy = run(2), lvl = run(3);
            std::snprintf(b, sizeof b, "on %.3f, valve shut %.2g, XY Y away %.2g, level 0 %.2g", on, valve, xy, lvl);
            check(on > 1e-3f && valve < 1e-6f && xy < 1e-6f && lvl < 1e-6f, x ? "hammer 2: follows exciter 2's valve, XY Y and level" : "hammer: follows exciter 1's valve, XY Y and level", b);
            }
        }
        // HARMONICS (v1.2): the FM reader after the loop. A pure ring (sine exciter), one card, no drift
        {
            auto setup = [](Host& h, float knob, int ratio) {
                for (int i = 0; i < h.e.numParams(); ++i) h.e.set(i, h.e.param(i).def);
                h.e.set(E::kExcShape, 0.0f); h.e.set(E::kEnvSustain, 100.0f); h.e.set(E::kHiss, 0.0f); h.e.set(E::kAnalog, 0.0f); h.e.set(E::kMix, 100.0f);
                h.e.set(E::kMaster, -18.0f);                              // (clear of the master's soft clip: it moved the note by 1 dB)
                h.e.set(E::kHarm, knob); h.e.set(E::kHarmRatio, (float)ratio); h.e.reset();
            };
            auto amp = [](const std::vector<float>& x, double hz, size_t s0, size_t n) {
                double re = 0, im = 0;
                for (size_t i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos(2 * M_PI * (double)i / (double)n), p = 2 * M_PI * hz * (double)i / 48000.0; re += w * x[s0 + i] * std::cos(p); im += w * x[s0 + i] * std::sin(p); }
                return 4.0 * std::hypot(re, im) / (double)n;
            };
            auto db = [](double x) { return 20.0 * std::log10(x + 1e-12); };
            const double f0 = 440.0 * std::exp2((48 - 69) / 12.0);
            auto held = [&](float knob, int ratio) { Host h; setup(h, knob, ratio); std::vector<float> L, R; h.run(L, R, 48000, { mpc::MidiEvent::noteOn(0, 48, 100, 0) }); return L; };
            const auto off = held(0.0f, 1);
            const double a1 = amp(off, f0, 24000, 24000);
            double worstF0 = 0, quietest = 99;
            for (int r = 0; r < excite::kNumHarmRatios; ++r)
                for (float k : { 30.0f, 60.0f, 100.0f })
                {
                    const auto x = held(k, r);
                    worstF0 = std::max(worstF0, std::fabs(db(amp(x, f0, 24000, 24000) / a1)));
                    if (k == 60.0f)
                    {   // the ratio's own first new tone: 0.5 -> 0.5 f0, 1 -> 2 f0, 2 -> 3 f0, 3 -> 2 f0, 5 -> 4 f0, 7 -> 6 f0, 1.41 -> 2.41 f0 ...
                        const double at[] = { 0.5, 2, 3, 2, 4, 6, 2.41, 1.76, 2.5 };
                        static_assert(std::size(at) == (size_t)excite::kNumHarmRatios);
                        quietest = std::min(quietest, db(amp(x, at[r] * f0, 24000, 24000) / a1));
                    }
                }
            std::snprintf(b, sizeof b, "the note moves by %.2f dB at most, weakest new tone at 60 %% %.0f dB", worstF0, quietest);
            check(a1 > 1e-3 && worstF0 < 0.5 && quietest > -40.0, "harmonics: every ratio adds tones, the note holds", b);
            // the same key again = the same tone (free-running oscillators; the operator follows the ring's phase)
            {
                Host h; setup(h, 70.0f, 1); double lo = 99, hi = -99;
                for (int n = 0; n < 6; ++n)
                {
                    std::vector<float> L, R, T, TR;
                    h.run(L, R, 36000, { mpc::MidiEvent::noteOn(0, 48, 100, 0) });
                    const double v = db(amp(L, 2 * f0, 18000, 18000) / amp(L, f0, 18000, 18000)); lo = std::min(lo, v); hi = std::max(hi, v);
                    h.run(T, TR, 48000, { mpc::MidiEvent::noteOff(0, 48, 0) });
                }
                std::snprintf(b, sizeof b, "2nd harmonic %.1f .. %.1f dB over 6 presses", lo, hi);
                check(hi - lo < 1.5, "harmonics: the same tone on every press", b);
            }
            // block size, a steal, a routing (velocity), a knob switched on and a ratio changed mid-note
            {
                auto run = [&](int B) {
                    Host h; setup(h, 0.0f, 1); h.e.set(E::kVoices, 2.0f); h.e.set(E::kExcShape, 2.0f); h.e.set(E::kAnalog, 60.0f); h.e.set(E::kMaster, 0.0f);
                    h.e.set(E::modSrc(0), (float)excite::kSrcVel); h.e.set(E::modDst(0), (float)E::kHarm); h.e.set(E::modDep(0), 80.0f);
                    std::vector<float> L, R;
                    h.runB(L, R, 24576, B, { mpc::MidiEvent::noteOn(0, 40, 120, 0), mpc::MidiEvent::noteOn(0, 64, 60, 5000), mpc::MidiEvent::noteOn(0, 52, 127, 11000), mpc::MidiEvent::noteOff(0, 64, 15000) });
                    h.e.set(E::kHarm, 50.0f); h.runB(L, R, 12288, B);
                    h.e.set(E::kHarmRatio, 4.0f); h.runB(L, R, 12288, B);
                    return L;
                };
                const auto r0 = run(128); double worst = 0; float pk = 0; bool fin = true;
                for (int B : { 16, 512, 4096 }) { const auto x = run(B); for (size_t i = 0; i < x.size(); ++i) worst = std::max(worst, (double)std::fabs(x[i] - r0[i])); }
                for (float v : r0) { fin &= std::isfinite(v); pk = std::max(pk, std::fabs(v)); }
                std::snprintf(b, sizeof b, "worst difference %.2g, peak %.3f", worst, pk);
                check(worst == 0.0 && fin && pk > 0.01f && pk < 1.001f, "harmonics: block size, steal, routing, live switches", b);
            }
            // ratio 1.41: its operator's phase runs on (a jump every 2 periods would put tones at 0.5 f0)
            {
                const auto x = held(60.0f, 6); const double v = db(amp(x, 0.5 * f0, 12000, 36000) / a1);
                std::snprintf(b, sizeof b, "0.5 f0 at %.0f dB", v);
                check(v < -50.0, "harmonics: no phase jumps at ratio 1.41", b);
            }
            // a saw at C6, everything up: tones off the (half-)harmonic grid = aliasing
            {
                double w = 0; std::string each;
                for (int r : { 0, 1, 2, 3, 4, 5, 8 })
                {
                Host h; setup(h, 100.0f, r); h.e.set(E::kExcShape, 2.0f);
                std::vector<float> L, R; h.run(L, R, 48000, { mpc::MidiEvent::noteOn(0, 84, 100, 0) });
                const double f = 440.0 * std::exp2((84 - 69) / 12.0), ref = amp(L, f, 24000, 24000); double wr = 0;
                for (double hz = 100.0; hz < 20000.0; hz += 20.0) { const double g = 2 * hz / f; if (std::fabs(g - std::round(g)) > 0.12) wr = std::max(wr, amp(L, hz, 24000, 24000) / ref); }
                w = std::max(w, wr); each += std::string(" ") + excite::kHarmRatioNames[r] + ":" + std::to_string((int)std::lround(db(wr)));
                }
                std::snprintf(b, sizeof b, "saw C6, 100 %%, worst dB re the note:%s", each.c_str());
                check(db(w) < -45.0, "harmonics: aliasing", b);
            }
        }
        {   // (2026-12-26, FM Chord Monster on the MPC) released voices stop once nobody can hear them, not at the very end of a
            // slow exciter release; and the reverb runs until ITS OUTPUT is gone (a fixed time cut CLOUD's tail at -53 dB)
            Host h(44100.0); h.e.setProgram(findProgram(h.e, "Init Pluck")); h.e.set(E::kEx2On, 1.0f); h.e.set(E::kEnv2Release, 1500.0f); h.e.set(E::kEnv2Sustain, 80.0f); h.e.set(E::kRelDamp, 50.0f);
            h.e.set(E::kRvOn, 1.0f); h.e.set(E::kRvEngine, 0.0f); h.e.set(E::kRvSize, 1.0f); h.e.set(E::kRvAmt, 100.0f); h.e.reset();
            std::vector<float> L, R; L.reserve(44100 * 25); R.reserve(44100 * 25);
            h.run(L, R, 44100, { mpc::MidiEvent::noteOn(0, 60, 127, 0) }); h.run(L, R, 128, { mpc::MidiEvent::noteOff(0, 60, 0) });
            double gone = 0.0; while (h.e.activeVoices() > 0 && gone < 6.0) { h.run(L, R, 441, {}); gone += 0.01; }
            h.run(L, R, 44100 * 15, {});
            size_t last = L.size(); while (last > 0 && std::fabs(L[last - 1]) + std::fabs(R[last - 1]) < 1e-9f) --last;
            float end = 0.0f, pk = 0.0f; for (size_t j = 0; j < last; ++j) { const float v = std::max(std::fabs(L[j]), std::fabs(R[j])); pk = std::max(pk, v); if (j + 882 >= last) end = std::max(end, v); }
            std::snprintf(b, sizeof b, "voices gone %.2f s after note off (release 1.5 s), the reverb ends %.1f s in at %.0f dB", gone, last / 44100.0, 20.0 * std::log10(end + 1e-12));
            check(pk > 0.01f && gone < 2.2 && last < L.size() && end < 6e-5f, "released voices stop; the reverb's tail is not cut", b);
        }
        // SPILL (v1.2): the second body behind the loop. The note in tune and as loud as without it, each body's tones where they
        // belong, nothing thinned, silent after note off
        {
            auto setup = [](Host& h, float spill, float lvl, int stages, int chip, float fb) {
                for (int i = 0; i < h.e.numParams(); ++i) h.e.set(i, h.e.param(i).def);
                h.e.set(E::kHiss, 0.0f); h.e.set(E::kAnalog, 0.0f); h.e.set(E::kMix, 100.0f); h.e.set(E::kMaster, -18.0f); h.e.set(E::kRelDamp, 0.0f);
                h.e.set(E::kSpill, spill); h.e.set(E::kSpillLvl, lvl); h.e.set(E::kStages, (float)stages); h.e.set(E::kBbdChip, (float)chip); h.e.set(E::kFeedback, fb); h.e.reset();
            };
            auto amp = [](const std::vector<float>& x, double hz, size_t s0, size_t n) {
                double re = 0, im = 0;
                for (size_t i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos(2 * M_PI * (double)i / (double)n), p = 2 * M_PI * hz * (double)i / 48000.0; re += w * x[s0 + i] * std::cos(p); im += w * x[s0 + i] * std::sin(p); }
                return std::hypot(re, im);
            };
            double worst = 0; int wn = 0, wst = 0;
            for (int note : { 36, 48, 60 }) for (int st : { 0, 4 }) for (float sp : { 30.0f, 100.0f })
            {
                Host h; setup(h, sp, 100.0f, st, 0, 90.0f); std::vector<float> L, R; h.run(L, R, 52800, { mpc::MidiEvent::noteOn(0, note, 100, 0) });
                const double f0 = 440.0 * std::exp2((note - 69) / 12.0); double best = 0, at = 0;
                for (double c = -30; c <= 30; c += 1.0) { const double a = amp(L, f0 * std::exp2(c / 1200), 4800, 48000); if (a > best) { best = a; at = c; } }
                if (std::fabs(at) > std::fabs(worst)) { worst = at; wn = note; wst = st; }
            }
            std::snprintf(b, sizeof b, "worst %+.0f ct (note %d, stages #%d)", worst, wn, wst);
            check(std::fabs(worst) <= 3.0, "spill: in tune (30 / 100 %, 64 / 1024 stages)", b);
            {   // C3 at the knob places where each body stands alone (24 odd, 52 bell, 77 gong, 100 bar), against the plain note
                auto get = [&](float sp, float lvl) { Host h; setup(h, sp, lvl, 4, 0, 90.0f); std::vector<float> L, R; h.run(L, R, 28800, { mpc::MidiEvent::noteOn(0, 48, 100, 0) }); return L; };
                auto dB = [](double v) { return 20.0 * std::log10(v + 1e-12); };
                const double f0 = 440.0 * std::exp2((48 - 69) / 12.0); const auto x0 = get(0.0f, 100.0f), xz = get(70.0f, 0.0f); const double n0 = dB(amp(x0, f0, 4800, 24000));
                double weak = 999, note = 0, thin = 0; const float at[4] = { 24.0f, 52.0f, 77.0f, 100.0f }; bool same = true;
                for (size_t i = 0; i < x0.size(); ++i) same &= x0[i] == xz[i];
                for (int body = 0; body < 4; ++body)
                {
                    const auto x = get(at[body], 100.0f);
                    for (int i = 0; i < 3; ++i) weak = std::min(weak, dB(amp(x, f0 * excite::Spill::ratio(body, i), 4800, 24000)) - n0);
                    note = std::max(note, std::fabs(dB(amp(x, f0, 4800, 24000)) - n0));
                    for (int k = 2; k <= 9; ++k) thin = std::min(thin, dB(amp(x, k * f0, 4800, 24000)) - dB(amp(x0, k * f0, 4800, 24000)));
                }
                std::snprintf(b, sizeof b, "weakest of the first 3 tones %.0f dB re the note, the note moves %.1f dB, a harmonic loses %.1f dB at most, LEVEL 0 = off: %s", weak, note, -thin, same ? "yes" : "NO");
                check(weak > -22.0 && note < 1.0 && thin > -3.5 && same, "spill: odd / bell / gong / bar added, nothing thinned", b);
            }
            {   // released at 105 % feedback, REL DAMP off: every note must fall
                double slow = -999; int sn = 0;
                for (int chip : { 0, 2, 3 }) for (int st : { 0, 4 }) for (int note : { 36, 60, 84 }) for (float sp : { 20.0f, 100.0f })
                {
                    Host h; setup(h, sp, 150.0f, st, chip, 105.0f); std::vector<float> L, R, T, TR;
                    h.run(L, R, 24000, { mpc::MidiEvent::noteOn(0, note, 100, 0) }); h.run(T, TR, 120000, { mpc::MidiEvent::noteOff(0, note, 0) });
                    double e0 = 0, e1 = 0; for (int i = 0; i < 9600; ++i) { e0 += (double)T[(size_t)(12000 + i)] * T[(size_t)(12000 + i)]; e1 += (double)T[(size_t)(110000 + i)] * T[(size_t)(110000 + i)]; }
                    const double d = 10.0 * std::log10((e1 + 1e-12) / (e0 + 1e-12)); if (e0 > 1e-6 && d > slow) { slow = d; sn = note; }
                }
                std::snprintf(b, sizeof b, "slowest: %.1f dB in 2 s (note %d)", slow, sn);
                check(slow < -2.0, "spill: no note rings on after its key", b);
            }
            {   // block size, a routing (LFO), a steal, switched on / off mid-note, automatic stage halving
                auto run = [&](int B) {
                    Host h; setup(h, 0.0f, 150.0f, 6, 3, 90.0f); h.e.set(E::kVoices, 2.0f); h.e.set(E::kAnalog, 60.0f); h.e.set(E::kMaster, 0.0f); h.e.set(E::kEnvSustain, 60.0f);
                    h.e.set(E::modSrc(0), (float)excite::kSrcLfo1); h.e.set(E::modDst(0), (float)E::kSpill); h.e.set(E::modDep(0), 60.0f);
                    std::vector<float> L, R;
                    h.runB(L, R, 24576, B, { mpc::MidiEvent::noteOn(0, 40, 120, 0), mpc::MidiEvent::noteOn(0, 88, 90, 5000), mpc::MidiEvent::noteOn(0, 52, 127, 11000), mpc::MidiEvent::noteOff(0, 88, 15000) });
                    h.e.set(E::kSpill, 90.0f); h.runB(L, R, 12288, B);
                    h.e.set(E::modDep(0), 0.0f); h.e.set(E::kSpill, 0.0f); h.runB(L, R, 12288, B);
                    return L;
                };
                const auto r0 = run(128); double wd = 0; float pk = 0; bool fin = true;
                for (int B : { 16, 512, 4096 }) { const auto x = run(B); for (size_t i = 0; i < x.size(); ++i) wd = std::max(wd, (double)std::fabs(x[i] - r0[i])); }
                for (float v : r0) { fin &= std::isfinite(v); pk = std::max(pk, std::fabs(v)); }
                std::snprintf(b, sizeof b, "worst difference %.2g, peak %.3f", wd, pk);
                check(wd == 0.0 && fin && pk > 0.01f && pk < 1.001f, "spill: block size, steal, routing, live switches", b);
            }
        }
        {   // SPILL alone: harmonics that fade through nothing and come back turned round, and a card retuned while it rings:
            // no click (nothing above 10 kHz; Eugene's FM Chord Monster clicked)
            double worst = -999;
            for (float k : { 0.13f, 0.24f, 0.52f, 1.0f }) for (int turn : { 0, 1 })
            {
                excite::Spill sp; sp.prepare(48000.0); std::vector<double> y; double ph = 0;
                for (int i = 0; i < 48000; ++i)
                {
                    const double f0 = turn && i >= 24000 ? 233.0 : 196.0, env = turn ? std::min(1.0, std::fabs(i - 24000) / 480.0) : 1.0;
                    if (turn && i == 24000) sp.jump();
                    if (i % 16 == 0) sp.control(k, 1.0f, f0);
                    ph += 2 * M_PI * f0 / 48000.0; double x = 0.5 * std::sin(ph);
                    for (int h : { 3, 5, 7, 9 }) x += (turn ? 0.1 : 0.1 * std::sin(2 * M_PI * i / 9600.0)) * std::sin(h * ph);
                    y.push_back(env * sp.tick((float)x));
                }
                for (int a = 9600; a + 512 < 48000; a += 128)
                {
                    double hf = 0;
                    for (int b10 = 107; b10 < 240; b10 += 6) { double re = 0, im = 0; for (int i = 0; i < 512; ++i) { const double w = 0.5 - 0.5 * std::cos(2 * M_PI * i / 512), p = 2 * M_PI * b10 * i / 512.0; re += w * y[(size_t)(a + i)] * std::cos(p); im += w * y[(size_t)(a + i)] * std::sin(p); } hf = std::max(hf, std::hypot(re, im) / 128.0); }
                    worst = std::max(worst, 20 * std::log10(hf + 1e-12));
                }
            }
            std::snprintf(b, sizeof b, "most above 10 kHz: %.0f dB", worst);
            check(worst < -75.0, "spill: no click (harmonic turning round, retuned card)", b);
            double tick = 0;                                                    // the tubes start silent
            for (int pre = 0; pre < 4; ++pre) for (int amp = 0; amp < 4; ++amp) for (float d : { 0.2f, 0.6f, 1.0f })
            {
                excite::LaneTube t; t.prepare(48000.0); t.set(pre, d, 0, 0, 0, amp, d, 0.2f, 0.3f); float l[256] = {}, r[256] = {}; t.process(l, r, 256);
                for (float v : l) tick = std::max(tick, (double)std::fabs(v));
            }
            std::snprintf(b, sizeof b, "peak on silence after a reset %.2g", tick);
            check(tick < 2e-3, "tube: no tick at the start", b);
        }
        // EXCITER 2 = EXCITER 1 (v1.2, Eugene: all but EXT IN): the same HAMMER / FM settings on either one sound the same
        {
            auto run = [&](int x, int what) {
                Host h; for (int i = 0; i < h.e.numParams(); ++i) h.e.set(i, h.e.param(i).def);
                h.e.set(E::kHiss, 0.0f); h.e.set(E::kAnalog, 0.0f); h.e.set(x ? E::kEx1On : E::kEx2On, 0.0f); h.e.set(x ? E::kEx2On : E::kEx1On, 1.0f);
                h.e.set(x ? E::kEx2Level : E::kExcLevel, 80.0f);
                const int en[5] = { E::kEnvDelay, E::kEnvAttack, E::kEnvDecay, E::kEnvSustain, E::kEnvRelease }, en2[5] = { E::kEnv2Delay, E::kEnv2Attack, E::kEnv2Decay, E::kEnv2Sustain, E::kEnv2Release };
                const float ev[5] = { 0.0f, 1.0f, 200.0f, 30.0f, 100.0f };
                for (int i = 0; i < 5; ++i) h.e.set(x ? en2[i] : en[i], ev[i]);
                h.e.set(x ? E::kEnv2Vel : E::kEnvVel, 50.0f);
                for (int i = 0; i < excite::kFltParams; ++i) h.e.set(E::fp(x, i), h.e.get(E::fp(0, i)));
                const float ham[6] = { 100.0f, 70.0f, 60.0f, 20.0f, 0.0f, 120.0f }, fm[10] = { 100.0f, 50.0f, 80.0f, 3.0f, 5.0f, 40.0f, 200.0f, 30.0f, 400.0f, 80.0f };
                if (what == 0) for (int i = 0; i < 6; ++i) h.e.set((x ? E::kHam2Mix : E::kHamMix) + i, ham[i]);
                else for (int i = 0; i < 10; ++i) h.e.set((x ? E::kFm2Mix : E::kFmMix) + i, fm[i]);
                h.e.reset(); std::vector<float> L, R;
                h.run(L, R, 24000, { mpc::MidiEvent::noteOn(0, 48, 100, 0), mpc::MidiEvent::noteOff(0, 48, 14400) }); return L;
            };
            double worst[2] = {}; float pk[2] = {};
            for (int w = 0; w < 2; ++w)
            {
                const auto p = run(0, w), q = run(1, w);
                for (size_t i = 0; i < p.size(); ++i) { worst[w] = std::max(worst[w], (double)std::fabs(p[i] - q[i])); pk[w] = std::max(pk[w], std::fabs(p[i])); }
            }
            std::snprintf(b, sizeof b, "difference: hammer %.2g (peak %.3f), FM %.2g (peak %.3f)", worst[0], pk[0], worst[1], pk[1]);
            check(worst[0] < 1e-5 && worst[1] < 1e-5 && pk[0] > 0.01f && pk[1] > 0.01f, "exciter 2 = exciter 1: HAMMER, FM", b);
        }
        // EXCITER 1 FM + ENVELOPE 1 > FM (v1.2): heard at once, no double strike, the FM stays / fades / is bypassed as set
        {
            auto run = [&](std::vector<std::pair<int, float>> set, int frames, int B = 128) {
                Host h; for (int i = 0; i < h.e.numParams(); ++i) h.e.set(i, h.e.param(i).def);
                h.e.set(E::kHiss, 0.0f); h.e.set(E::kAnalog, 0.0f); h.e.set(E::kMix, 100.0f); h.e.set(E::kMaster, -12.0f); h.e.set(E::kFeedback, 92.0f);
                h.e.set(E::kFmMix, 100.0f); h.e.set(E::kHarm, 77.0f); h.e.set(E::kFmDepth, 77.0f);
                for (auto& [k, v] : set) h.e.set(k, v);
                h.e.reset(); std::vector<float> L, R;
                h.runB(L, R, frames, B, { mpc::MidiEvent::noteOn(0, 48, 100, 0), mpc::MidiEvent::noteOn(0, 60, 90, frames / 2) }); return L;
            };
            const double P = 48000.0 / (440.0 * std::exp2((48 - 69) / 12.0));
            auto parts = [&](const std::vector<float>& x, double t, int periods, double& note, double& rest) {   // Hann-weighted
                const int a = (int)(t * 48000), n = (int)std::lround(periods * P); double re = 0, im = 0, all = 0;
                for (int i = 0; i < n; ++i) { const double w = periods > 1 ? 0.5 - 0.5 * std::cos(2 * M_PI * i / n) : 1.0, v = w * x[(size_t)(a + i)]; re += v * std::cos(2 * M_PI * i / P); im += v * std::sin(2 * M_PI * i / P); all += v * v; }
                const double g = periods > 1 ? 1.5 : 1.0; note = 2.0 * (re * re + im * im) / n / n * (periods > 1 ? 4.0 : 1.0); rest = std::max(1e-14, all / n * (periods > 1 ? g * 16.0 / 9.0 : 1.0) - note);
            };
            double dip = 0, late = 0; std::string who;
            for (int r : { 1, 2, 3, 4, 5, 8 }) for (float dec : { 40.0f, 230.0f })   // (0.5 and 1.41 beat with the note itself: not readable per period)
            {
                const auto x = run({ { E::kHarmRatio, (float)r }, { E::kFmRatio, (float)r }, { E::kEnvDecay, dec } }, 48000); std::vector<double> n;
                for (int k = 0; k * P < 0.3 * 48000; ++k) { double a, o; parts(x, k * P / 48000.0, 1, a, o); n.push_back(10 * std::log10(a + 1e-14)); }
                for (size_t q = 1; q + 1 < n.size(); ++q) { const double d = std::min(*std::max_element(n.begin(), n.begin() + (long)q), *std::max_element(n.begin() + (long)q + 1, n.end())) - n[q]; if (d > dip) { dip = d; who = excite::kHarmRatioNames[r]; } }
                float pk = 0; for (int i = 0; i < 9600; ++i) pk = std::max(pk, std::fabs(x[(size_t)i]));
                int on = 0; while (std::fabs(x[(size_t)on]) < 0.1f * pk) ++on;
                late = std::max(late, on / 48.0);
            }
            std::snprintf(b, sizeof b, "starts within %.1f ms, the note dips %.1f dB at most (ratio %s)", late, dip, who.c_str());
            check(late < 1.0 && dip < 2.0, "fm: heard at once, one strike", b);
            auto over = [&](std::vector<std::pair<int, float>> set) { set.push_back({ E::kHarmRatio, 8.0f }); set.push_back({ E::kFmRatio, 8.0f }); const auto x = run(set, 144000); double n, o; parts(x, 1.0, 40, n, o); return 10 * std::log10(o / n); };
            const double flat = over({}), sus0 = over({ { E::kFmSus, 0.0f } }), half = over({ { E::kFmAmt, 50.0f } }), none = over({ { E::kHarm, 0.0f } });
            std::snprintf(b, sizeof b, "overtones re the note after 1 s: held %.0f dB, SUS 0 %.0f, AMT 50 %.0f, no HARMONICS %.0f", flat, sus0, half, none);
            check(flat > -6.0 && sus0 < flat - 8.0 && half < flat - 3.0 && half > none + 3.0, "fm: ENVELOPE 1 > FM shapes the ring", b);
            const auto z0 = run({ { E::kFmAmt, 0.0f } }, 48000), z1 = run({ { E::kHarm, 0.0f }, { E::kFmDepth, 0.0f } }, 48000); double wz = 0;
            for (size_t i = 0; i < z0.size(); ++i) wz = std::max(wz, (double)std::fabs(z0[i] - z1[i]));
            const std::vector<std::pair<int, float>> m = { { E::kFmMix, 60.0f }, { E::kFmAtt, 200.0f }, { E::kFmSus, 40.0f }, { E::kFmRel, 300.0f }, { E::kFm2Mix, 50.0f }, { E::kFm2Sus, 30.0f }, { E::kHam2Mix, 40.0f }, { E::kHam2Thud, 60.0f }, { E::kSpill, 40.0f }, { E::kVoices, 1.0f }, { E::kMaster, 0.0f },
                { E::modSrc(0), (float)excite::kSrcLfo1 }, { E::modDst(0), (float)E::kFmMix }, { E::modDep(0), 70.0f }, { E::modSrc(1), (float)excite::kSrcVel }, { E::modDst(1), (float)E::kFmAmt }, { E::modDep(1), -50.0f } };
            const auto r0 = run(m, 48000); double wb = 0; float pk = 0; bool fin = true;
            for (int B : { 16, 512, 4096 }) { const auto x = run(m, 48000, B); for (size_t i = 0; i < x.size(); ++i) wb = std::max(wb, (double)std::fabs(x[i] - r0[i])); }
            for (float v : r0) { fin &= std::isfinite(v); pk = std::max(pk, std::fabs(v)); }
            std::snprintf(b, sizeof b, "AMT 0 %.2g, block sizes %.2g, peak %.3f", wz, wb, pk);
            check(wz == 0.0 && wb == 0.0 && fin && pk > 0.01f && pk < 1.001f, "fm: AMT 0 = no FM; block size, steal, routings", b);
        }
        // BRIGHTNESS: a held note whose BBD chip / stages change gets the shelf of the new filter (it kept the old one)
        {
            auto shelf = [&](bool sw) {
                Host h; h.e.setProgram(0); h.e.reset();
                h.e.set(E::kAnalog, 0.0f); h.e.set(E::kBright, 100.0f); h.e.set(E::kEnvSustain, 60.0f);
                h.e.set(E::kBbdChip, sw ? (float)bbd::kChipSad1024 : (float)bbd::kChipHiFi);
                std::vector<float> L, R;
                h.run(L, R, 4800, { mpc::MidiEvent::noteOn(0, 72, 100, 0) });
                const double before = h.e.debugShelfDb();
                if (sw) h.e.set(E::kBbdChip, (float)bbd::kChipHiFi);
                h.run(L, R, 4800);
                return std::make_pair(before, h.e.debugShelfDb());
            };
            const auto [dark, switched] = shelf(true);
            const auto [fresh0, fresh] = shelf(false);
            (void)fresh0;
            std::snprintf(b, sizeof b, "SAD1024 %.2f dB, switched to Hi-Fi %.2f dB, Hi-Fi from the start %.2f dB", dark, switched, fresh);
            check(std::fabs(switched - fresh) < 1e-9 && std::fabs(dark - fresh) > 0.1, "brightness: shelf follows a chip change mid-note", b);
        }
        // routings to HAMMER / SAMPLE (read at the note's start): velocity -> Hammer Mix / Sample Mix with the knob at 0,
        // velocity -> Sample Start: each the same as the knob set to the routed value
        {
            auto run = [&](int what, bool routed) {
                Host h; h.e.setProgram(0); h.e.reset(); h.e.set(E::kAnalog, 0.0f);
                const int k = what == 0 ? E::kHamMix : what == 1 ? E::kSmpMix : E::kSmpStart;
                if (what == 2) h.e.set(E::kSmpMix, 100.0f);
                if (routed) { h.e.set(E::modSrc(0), (float)excite::kSrcVel); h.e.set(E::modDst(0), (float)k); h.e.set(E::modDep(0), what == 2 ? 50.0f : 100.0f); }
                else h.e.set(k, what == 2 ? 50.0f : 100.0f);
                std::vector<float> L, R;
                h.run(L, R, 9600, { mpc::MidiEvent::noteOn(0, 48, 127, 0) });
                return L;
            };
            double worst = 0, energy = 1;
            for (int what = 0; what < (excite::sampleBank().s.empty() ? 1 : 3); ++what)
            {
                const auto a = run(what, true), c = run(what, false);
                double d = 0, e = 0; for (size_t i = 0; i < a.size(); ++i) { d += (double)(a[i] - c[i]) * (a[i] - c[i]); e += (double)c[i] * c[i]; }
                worst = std::max(worst, d / std::max(e, 1e-30)); energy = std::min(energy, e);
            }
            std::snprintf(b, sizeof b, "worst routed vs knob difference %.2g of the energy (min energy %.3g)", worst, energy);
            check(worst < 1e-6 && energy > 1e-3, "routings: hammer / sample params work from note on", b);
        }
        // SAMPLE FILE by name: a state whose index no longer points at its sample (a .wav added to the folder) finds it
        // by name; a preset line "<id>.name" keeps a '#'; the factory BBrandissiano's lane B plays Piano Hit C6
        if (excite::sampleBank().s.size() >= 4)
        {
            const int p = E::smpFileParam(3);                             // lane B, exciter 2
            Host a; a.e.set(p, 1.0f);
            std::vector<uint8_t> ex1; a.e.saveExtraState(ex1);
            a.e.set(p, 3.0f);
            const std::vector<uint8_t> st3 = a.e.internalSaveState();
            std::vector<uint8_t> ex3; a.e.saveExtraState(ex3);
            std::vector<uint8_t> z(st3.begin(), st3.end() - 4 - (std::ptrdiff_t)ex3.size());   // index 3, name of index 1
            for (int i = 0; i < 4; ++i) z.push_back((uint8_t)(ex1.size() >> (8 * i)));
            z.insert(z.end(), ex1.begin(), ex1.end());
            Host c; c.e.beginStateLoad(); const bool ok = c.e.internalLoadState(z.data(), z.size()); c.e.endStateLoad();
            const std::string want = E::sampleNameAt(1.0f), got = E::sampleNameAt(c.e.get(p));
            const char* dir = std::getenv("TMPDIR");
            const std::string path = std::string(dir && dir[0] ? dir : "/tmp") + "/bbrigadier-regress-name.preset";
            if (FILE* f = std::fopen(path.c_str(), "w")) { std::fputs("smpfile = 3  # an index\nsmpfile.name = Bell F#4\n", f); std::fclose(f); }
            presetfile::Entry pe; const bool parsed = presetfile::parse(path, pe); std::remove(path.c_str());
            const bool hash = parsed && pe.texts.size() == 1 && pe.texts[0].second == "Bell F#4" && pe.values.size() == 1 && pe.values[0].second == 3.0f;
            Host d; d.e.setProgram(findProgram(d.e, "BBrandissiano"));
            const std::string bb = E::sampleNameAt(d.e.get(E::laneIndex(1, E::kSmpFile))), ba = E::sampleNameAt(d.e.get(E::kSmpFile));
            std::snprintf(b, sizeof b, "state -> \"%s\" (want \"%s\"), preset '#' %s, BBrandissiano A \"%s\" B \"%s\"", got.c_str(), want.c_str(), hash ? "kept" : "LOST", ba.c_str(), bb.c_str());
            check(ok && got == want && hash && ba == "Piano Hit C2" && bb == "Piano Hit C6", "sample file: found by name in states and presets", b);
        }
        }
        // (v1.2) MPC skin PAGES are UI state: flipping every one of them while notes ring changes no sample, and they
        // stay out of the routings, the hosts' automation and DICE
        {
            auto play = [&](bool flip) {
                Host h; h.e.setProgram(findProgram(h.e, "Hollow Reed")); h.e.reset();
                std::vector<float> l, r;
                h.runB(l, r, 9600, 128, { mpc::MidiEvent::noteOn(0, 48, 100, 0), mpc::MidiEvent::noteOn(0, 60, 90, 0) });
                for (int k = 0; k < 8; ++k)
                {
                    if (flip) for (int i = 0; i < h.e.numParams(); ++i) if (E::isPageParam(i)) h.e.set(i, (float)((k + i) % (int)h.e.param(i).choices.size()));
                    h.runB(l, r, 2400, 128, k == 6 ? std::vector<mpc::MidiEvent>{ mpc::MidiEvent::noteOff(0, 48, 0) } : std::vector<mpc::MidiEvent>{});
                }
                l.insert(l.end(), r.begin(), r.end());
                return l;
            };
            Host h; int pages = 0; bool hidden = true;
            for (int i = 0; i < h.e.numParams(); ++i)
                if (E::isPageParam(i)) { ++pages; hidden &= !h.e.param(i).automatable && h.e.param(i).kind == mpc::Param::Kind::Choice && (i >= 2 * E::kLaneParams || !h.e.canMap(i % E::kLaneParams)); }
            const auto a0 = play(false), a1 = play(true);
            std::snprintf(b, sizeof b, "%d page params, %s", pages, a0 == a1 ? "bit-identical" : "SOUND CHANGED");
            check(a0 == a1 && hidden && pages == 2 * (E::kLaneParams - E::kPgExc) + (E::kNumParams - E::kPgFx) && rms(a0, 0, a0.size()) > 1e-4, "MPC skin pages: UI only (no sound, no automation)", b);
        }
        {   // "changed" (the editor's *): not right after loading any factory preset, nor after a project with it is reopened; yes
            // after one small move of any setting; no again when it is put back
            int fresh = 0, reopened = 0, missed = 0, stuck = 0; Host h, h2;
            for (int k = 0; k < h.e.numPrograms(); ++k)
            {
                h.e.setProgram(k); const std::vector<float> v = h.e.programValues(k);
                fresh += h.e.differsFrom(v);
                const std::vector<uint8_t> st = h.e.internalSaveState();
                h2.e.beginStateLoad(); h2.e.internalLoadState(st.data(), st.size()); h2.e.endStateLoad();
                reopened += h2.e.differsFrom(v);
            }
            h.e.setProgram(0); const std::vector<float> v = h.e.programValues(0); int n = 0;
            for (int i = 0; i < E::kNumParams; ++i)
            {
                if (E::isPageParam(i) || i == E::kQuality || i == E::kSkin || (i < E::kLanes * E::kLaneParams && i % E::kLaneParams == E::kAmpOn)) continue;
                const auto& q = h.e.param(i); const float a = h.e.getNormalised(i), step = q.kind == mpc::Param::Kind::Float ? 0.002f : 1.0f / std::max(1.0f, q.max - q.min);
                ++n; h.e.setNormalised(i, a > 0.5f ? a - step : a + step); missed += !h.e.differsFrom(v);
                h.e.setNormalised(i, a); stuck += h.e.differsFrom(v);
            }
            char b[160]; std::snprintf(b, sizeof b, "%d presets: %d changed at once, %d after reopening; %d settings: %d missed, %d stuck", h.e.numPrograms(), fresh, reopened, n, missed, stuck);
            check(!fresh && !reopened && !missed && !stuck, "changed-preset mark", b);
        }
        {   // a saved preset (the editor's SAVE) is the sound that was saved: every parameter at a random value, written, read back.
            // Under a comma locale too, if this system has one: hosts set those, and "0,5" / "0.5" once meant 0
            const std::string path = std::string(std::getenv("TMPDIR") ? std::getenv("TMPDIR") : "/tmp") + "/bbrigadier_regress_" + std::to_string((long)std::chrono::steady_clock::now().time_since_epoch().count()) + ".preset";
            const char* comma = nullptr;
            for (int pass = 0; pass < 2; ++pass)
            {
                if (pass) for (const char* l : { "de_DE.UTF-8", "fr_FR.UTF-8", "ru_RU.UTF-8", "de_DE.utf8", "ru_RU.utf8" }) if (!comma) comma = std::setlocale(LC_NUMERIC, l) ? l : nullptr;
                Host h, h2; uint32_t r = 77;
                for (int i = 0; i < E::kNumParams; ++i) { r = r * 1664525u + 1013904223u; if (!E::isPageParam(i) && i != E::kQuality && i != E::kSkin) h.e.setNormalised(i, (float)(r >> 8) / 16777216.0f); }
                const int n = h.e.writePreset(path.c_str(), "Round trip"); presetfile::Entry en; int bad = 0;
                const bool read = presetfile::parse(path, en); std::remove(path.c_str());
                if (read) h2.e.loadPresetValues(h2.e.presetValues(en));
                for (int i = 0; i < E::kNumParams; ++i) bad += std::fabs(h.e.get(i) - h2.e.get(i)) > 1e-5f * (h.e.param(i).max - h.e.param(i).min);
                std::setlocale(LC_NUMERIC, "C");
                char b[120]; std::snprintf(b, sizeof b, "%d values, %d differ%s%s", n, bad, pass ? ", locale " : "", pass ? (comma ? comma : "none here") : "");
                check(read && n > 400 && bad == 0 && en.name == "Round trip", pass ? "saved preset round trip, comma locale" : "saved preset round trip", b);
            }
        }
        {   // BBD BLEED ends with the note: it once held its own gate open (Eugene's Night Bees whined for ever; which keys
            // depends on the sample rate). Resonator / chorus / delay modes at bleed 100 %, 20 s after a short note: silence
            int stuck = 0, runs = 0; std::string first;
            for (double fs : { 44100.0, 48000.0 })
                for (int where = 0; where < 5; ++where)                    // 0 resonator, 1 chorus, 2.. delay echo / tap / slap
                    for (int stg = 0; stg < 7; stg += 2)
                        for (int note : { 31, 48, 67, 88 })
                        {
                            if (where > 0 && note != 48) continue;
                            Host h(fs);
                            h.e.set(E::kBbdChip, 2.0f); h.e.set(E::kFeedback, 50.0f); h.e.set(E::kMix, 100.0f);
                            h.e.set(E::kGrMix, 30.0f);                     // (grains keep a card on the plain peak rule, as Night Bees)
                            if (where == 0) { h.e.set(E::kStages, (float)stg); h.e.set(E::kBbdBleed, 100.0f); }
                            if (where == 1) { h.e.set(E::kSendCh, 100.0f); h.e.set(E::kChChip, 2.0f); h.e.set(E::kChStages, (float)std::min(stg, 4)); h.e.set(E::kChFb, 90.0f); h.e.set(E::kChBleed, 100.0f); }
                            if (where >= 2) { h.e.set(E::kSendDl, 100.0f); h.e.set(E::kDlMode, where == 4 ? 3.0f : (float)(where - 2)); h.e.set(E::kDlChip, 2.0f); h.e.set(E::kDlStages, (float)std::min(stg, 4)); h.e.set(E::kDlSync, 0.0f); h.e.set(E::kDlTime, 80.0f); h.e.set(E::kDlFb, 60.0f); h.e.set(E::kDlBleed, 100.0f); }
                            std::vector<float> L, R;
                            h.run(L, R, (int)(0.3 * fs), { mpc::MidiEvent::noteOn(0, note, 100, 0) });
                            h.run(L, R, (int)(20.0 * fs), { mpc::MidiEvent::noteOff(0, note, 0) });
                            const double tail = rms(L, L.size() - (size_t)fs, L.size());
                            ++runs;
                            if (tail > 1e-5) { if (!stuck++) { char t[96]; std::snprintf(t, sizeof t, ", first: where %d stages %d note %d at %.0f: %.1f dB", where, stg, note, fs, 20 * std::log10(tail)); first = t; } }
                        }
            std::snprintf(b, sizeof b, "%d of %d never end%s", stuck, runs, first.c_str());
            check(stuck == 0, "BBD bleed ends with the note", b);
        }
        {   // DICE audible-path rules (engine/dice.h): over 1000 rolls every lane passes the chain check, exciters are
            // 50..100 %, XY untouched, a cauldron in use is on (and dense enough when a lane is mostly cauldron)
            Host h;
            const int np = h.e.numParams();
            std::vector<float> base((size_t)np);
            for (int i = 0; i < np; ++i) base[(size_t)i] = h.e.getNormalised(i);
            uint32_t rng = 0xA0D1B1Eu;
            int bad = 0, worstRoll = -1; float worst = 1e9f;
            auto P = [&](const std::vector<float>& v, int i) { return h.e.param(i).toPlain(v[(size_t)i]); };
            for (int r = 0; r < 1000; ++r)
            {
                std::vector<float> v = base;
                h.e.diceRoll(v, rng);
                bool ok = v[(size_t)E::kXyX] == base[(size_t)E::kXyX] && v[(size_t)E::kXyY] == base[(size_t)E::kXyY];
                for (int l = 0; l < 2; ++l)
                {
                    float lv[3]; h.e.diceChain(v, l, lv);
                    if (lv[2] < worst) { worst = lv[2]; worstRoll = r; }
                    ok &= lv[2] >= ExciteBBD::diceTotalDb;
                    ok &= P(v, E::laneIndex(l, E::kExcLevel)) >= 50.0f && P(v, E::laneIndex(l, E::kEx2Level)) >= 50.0f;
                }
                const float caMix = std::max(P(v, E::laneIndex(0, E::kSendCa)), P(v, E::laneIndex(1, E::kSendCa)));
                ok &= caMix <= 0.0f || P(v, E::kCaOn) >= 0.5f;
                if (!ok && bad == 0)
                    for (int l = 0; l < 2; ++l)
                    {
                        float lv[3]; h.e.diceChain(v, l, lv);
                        std::printf("     roll %d lane %d: %.4f %.4f %.4f dB, levels %.5f %.5f, xy %d\n", r, l, lv[0], lv[1], lv[2],
                                    P(v, E::laneIndex(l, E::kExcLevel)), P(v, E::laneIndex(l, E::kEx2Level)),
                                    (int)(v[(size_t)E::kXyX] == base[(size_t)E::kXyX]));
                    }
                bad += !ok;
            }
            std::snprintf(b, sizeof b, "%d of 1000 rolls break a rule, quietest lane %.1f dB (roll %d)", bad, worst, worstRoll);
            check(bad == 0, "dice: audible-path rules", b);
        }
#ifdef EXCITEBBD_MPC_DSP
        {   // MPC skin DICE / BACK (engine/dice.h via uiTick): a roll moves the sound, the Dice param goes back to Ready,
            // kept params stay, no Hi-Fi / long chains on the MPC, BACK walks the history down to the original patch
            Host h;
            const int np = h.e.numParams();
            auto snap = [&] { std::vector<float> v((size_t)np); for (int i = 0; i < np; ++i) v[(size_t)i] = h.e.getNormalised(i); return v; };
            h.e.set(E::kMode, 2.0f);                                      // Channel: never rolled out of
            const std::vector<float> orig = snap();
            int moved = 0, keptMoved = 0, heavy = 0, notReady = 0, modeMoved = 0;
            for (int r = 0; r < 20; ++r)
            {
                h.e.set(E::kDice, 1.0f); h.e.diceTick();
                const std::vector<float> v = snap();
                notReady += h.e.getInt(E::kDice) != 0;
                for (int i = 0; i < np; ++i)
                {
                    if (v[(size_t)i] == orig[(size_t)i]) continue;
                    if (h.e.diceKeeps(i) && i != E::kDice) ++keptMoved; else ++moved;
                }
                for (int l = 0; l < 2; ++l) heavy += h.e.getInt(E::laneIndex(l, E::kBbdChip)) == 3 || h.e.getInt(E::laneIndex(l, E::kStages)) > 5;
                heavy += h.e.getInt(E::kChChip) == 3 || h.e.getInt(E::kDlChip) == 3 || h.e.getInt(E::kDlStages) > 3;
                modeMoved += h.e.getInt(E::kMode) != 2;
            }
            for (int r = 0; r < 40; ++r) { h.e.set(E::kDice, 2.0f); h.e.diceTick(); }
            const std::vector<float> back = snap();
            int diff = 0;
            for (int i = 0; i < np; ++i) diff += back[(size_t)i] != orig[(size_t)i];
            std::snprintf(b, sizeof b, "%d values moved, kept moved %d, heavy %d, not ready %d, mode %d, back diff %d",
                          moved, keptMoved, heavy, notReady, modeMoved, diff);
            check(moved > 20 * 100 && keptMoved == 0 && heavy == 0 && notReady == 0 && modeMoved == 0 && diff == 0,
                  "MPC dice: roll / back (engine/dice.h)", b);
        }
#endif
        std::printf("%d failures\n", fails);
        return fails ? 1 : 0;
    }
    return kNotMine;
}
