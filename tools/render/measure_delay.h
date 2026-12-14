// render/measure_delay.h - measurements of the BBD delay modes (duck, taps, ramp, slap, swell)
// (split out of render.cpp, 2026-12-13: verbatim; included by render.cpp, one translation unit)
#pragma once

// DELAY DUCK runs: Init Pluck held 2 s into a 300 ms delay (send 60 %), then 2 s of silence; the wet part (the output
// minus the same run with no send, which is the dry) as a stereo pair
using Stereo = std::pair<std::vector<float>, std::vector<float>>;
Stereo duckRun(float duck, float rel, float send)
{
    using E = ExciteBBD;
    Host h; h.e.setProgram(findProgram(h.e, "Init Pluck")); h.e.reset();
    h.e.set(E::kEnvSustain, 80.0f); h.e.set(E::kEnvRelease, 10.0f); h.e.set(E::kRelDamp, 100.0f);
    h.e.set(E::kDlSync, 0.0f); h.e.set(E::kDlTime, 300.0f); h.e.set(E::kDlFb, 50.0f); h.e.set(E::kSendDl, send);
    h.e.set(E::kDlDuck, duck); h.e.set(E::kDlDuckRel, rel);
    std::vector<float> L, R;
    h.run(L, R, 64, { mpc::MidiEvent::noteOn(0, 60, 100, 0) });
    h.run(L, R, (int)(2.0 * h.sr) - 64);
    h.run(L, R, (int)(2.0 * h.sr), { mpc::MidiEvent::noteOff(0, 60, 0) });
    return { L, R };
}
Stereo duckWet(float duck, float rel)
{
    static const Stereo dry = duckRun(0.0f, 400.0f, 0.0f);
    Stereo w = duckRun(duck, rel, 60.0f);
    for (size_t i = 0; i < w.first.size(); ++i) { w.first[i] -= dry.first[i]; w.second[i] -= dry.second[i]; }
    return w;
}
double levelDb(const Stereo& w, double t0, double t1, double sr = 48000.0)
{
    double e = 0; const size_t a = (size_t)(t0 * sr), b = std::min((size_t)(t1 * sr), w.first.size());
    for (size_t i = a; i < b; ++i) e += w.first[i] * w.first[i] + w.second[i] * w.second[i];
    return 10 * std::log10(e / (double)std::max<size_t>(1, b - a) + 1e-20);
}

// The BBD delay on its own (no voices): a 3 ms Hann-windowed 1 kHz burst at 0.1 s into both inputs, `seconds` of the
// wet output (return 1). setup() configures it (set / setMode / ...) before the run
template <class F>
Stereo delayBurst(double seconds, F setup, double burstHz = 1000.0, double burstMs = 3.0, double sr = 48000.0)
{
    auto d = std::make_unique<excite::BbdDelay>();
    d->prepare(sr); setup(*d); d->reset(); setup(*d);
    const int n = (int)(seconds * sr), B = 128;
    std::vector<float> in((size_t)n, 0.0f);
    const int b0 = (int)(0.1 * sr), bn = (int)(burstMs * 0.001 * sr);
    for (int i = 0; i < bn; ++i) in[(size_t)(b0 + i)] = (float)(0.5 * (1 - std::cos(2 * M_PI * i / bn)) * std::sin(2 * M_PI * burstHz * i / sr));
    Stereo o{ std::vector<float>((size_t)n, 0.0f), std::vector<float>((size_t)n, 0.0f) };
    for (int i = 0; i < n; i += B)
    {
        const int m = std::min(B, n - i);
        d->process(in.data() + i, in.data() + i, o.first.data() + i, o.second.data() + i, m, 1.0f);
    }
    return o;
}
// the strongest 1 ms frame (L^2 + R^2) between t0 and t1 seconds: its time (frame centre) and the L / R levels in dB
struct Peak { double t, l, r; };
Peak findPeak(const Stereo& w, double t0, double t1, double sr = 48000.0)
{
    const int fr = (int)(0.001 * sr);
    Peak best{ -1, -200, -200 }; double bestE = -1;
    for (size_t a = (size_t)(t0 * sr); a + fr < w.first.size() && a < (size_t)(t1 * sr); a += (size_t)fr / 4)
    {
        double el = 0, er = 0;
        for (int k = 0; k < fr; ++k) { el += w.first[a + k] * w.first[a + k]; er += w.second[a + k] * w.second[a + k]; }
        if (el + er > bestE) { bestE = el + er; best = { (a + fr / 2) / sr, 10 * std::log10(el / fr + 1e-20), 10 * std::log10(er / fr + 1e-20) }; }
    }
    return best;
}

// MULTI-TAP measured: every pattern (with and without ping-pong), each tap's time and L / R level vs ECHO's repeat;
// worstT (ms) / worstL (dB): the largest error vs the pattern (time: the tap's place on the chain + the filters' delay)
void measureTaps(double T, bool print, double& worstT, double& worstL)
{
    auto cfg = [T](int mode, int pat, bool ping) { return [=](excite::BbdDelay& d) { d.set(T, 0.0f, 3000.0f, 0.0f, ping); d.setMode(mode, pat, 0.8f); }; };
    const Stereo ref = delayBurst(0.2 + T * 0.001 + 0.1, cfg(0, 0, false));
    const Peak pr = findPeak(ref, 0.1 + T * 0.001 - 0.01, 0.1 + T * 0.001 + 0.02);
    const double off = pr.t - (0.1 + T * 0.001);                    // the filters' delay (same for every tap)
    if (print) std::printf("echo %.0f ms: repeat at %.2f ms (filters +%.2f ms), L %.1f dB R %.1f dB = 0 dB below\n", T, (pr.t - 0.1) * 1000, off * 1000, pr.l, pr.r);
    worstT = worstL = 0;
    for (int pat = 0; pat < excite::kNumTapPatterns; ++pat)
        for (int ping = 0; ping < 2; ++ping)
        {
            const excite::TapPattern& p = excite::kTapPatterns[pat];
            const Stereo w = delayBurst(0.2 + T * 0.001 + 0.1, cfg(1, pat, ping != 0));
            if (print) std::printf("%-8s%s", p.name, ping ? " ping" : "     ");
            double wt = 0, wlv = 0;
            for (int k = 0; k < p.n; ++k)
            {
                const int st = std::max(1, (int)std::lround(p.pos[k] * p.stages));
                const double want = 0.1 + T * 0.001 * st / p.stages + off;
                const Peak pk = findPeak(w, want - 0.006, want + 0.006);
                const float pan = p.pan[k] * 0.8f;
                double wl = 20 * std::log10(p.level[k] * std::min(1.0f, 1.0f - pan)), wr = 20 * std::log10(p.level[k] * std::min(1.0f, 1.0f + pan));
                if (ping && k == p.n - 1) { wl = 20 * std::log10(p.level[k]); wr = -1e9; }        // the last tap: its own side
                if (print) std::printf(" | %6.1f ms L%+5.1f R%+5.1f", (pk.t - 0.1) * 1000, pk.l - pr.l, pk.r - pr.r);
                wt = std::max(wt, std::fabs(pk.t - want) * 1000);
                wlv = std::max(wlv, std::fabs(pk.l - pr.l - wl));
                if (wr > -1e8) wlv = std::max(wlv, std::fabs(pk.r - pr.r - wr)); else wlv = std::max(wlv, pk.r - pr.r > -60 ? 99.0 : 0.0);
            }
            if (print) std::printf("  (time off by <= %.2f ms, level <= %.2f dB)\n", wt, wlv);
            worstT = std::max(worstT, wt); worstL = std::max(worstL, wlv);
        }
}

// the BBD delay alone, any input: in(i) gives sample i (both inputs); `seconds` of the wet output (return 1)
template <class F, class G>
Stereo delayRun(double seconds, F setup, G in, double sr = 48000.0)
{
    auto d = std::make_unique<excite::BbdDelay>();
    d->prepare(sr); setup(*d); d->reset(); setup(*d);
    const int n = (int)(seconds * sr), B = 128;
    std::vector<float> x((size_t)n);
    for (int i = 0; i < n; ++i) x[(size_t)i] = in(i);
    Stereo o{ std::vector<float>((size_t)n, 0.0f), std::vector<float>((size_t)n, 0.0f) };
    for (int i = 0; i < n; i += B) d->process(x.data() + i, x.data() + i, o.first.data() + i, o.second.data() + i, std::min(B, n - i), 1.0f);
    return o;
}
// the strongest frequency between fLo and fHi in x[a .. a+n) (Hann window, scanned in 0.25 ct steps, parabolic
// refinement) and its purity: the tone's power over everything else in the window (dB)
double peakFreq(const std::vector<float>& x, size_t a, size_t n, double fLo, double fHi, double sr, double* purity = nullptr)
{
    std::vector<double> w(n); double tot = 0;
    for (size_t i = 0; i < n; ++i) { w[i] = 0.5 * (1 - std::cos(2 * M_PI * (i + 0.5) / n)) * x[a + i]; tot += (double)x[a + i] * x[a + i]; }
    auto mag = [&](double f) { const double wv = 2 * M_PI * f / sr, cw = 2 * std::cos(wv); double s1 = 0, s2 = 0;
                               for (size_t i = 0; i < n; ++i) { const double s0 = w[i] + cw * s1 - s2; s2 = s1; s1 = s0; }
                               return std::sqrt(std::max(0.0, s1 * s1 + s2 * s2 - cw * s1 * s2)); };
    const double step = std::pow(2.0, 0.25 / 1200.0);
    double bf = fLo, bm = -1, pm = 0, pf = fLo;
    std::vector<std::pair<double, double>> sc;
    for (double f = fLo; f <= fHi; f *= step) sc.push_back({ f, mag(f) });
    size_t bi = 0; for (size_t i = 0; i < sc.size(); ++i) if (sc[i].second > bm) { bm = sc[i].second; bi = i; }
    bf = sc[bi].first;
    if (bi > 0 && bi + 1 < sc.size())
    {
        const double y0 = sc[bi - 1].second, y1 = sc[bi].second, y2 = sc[bi + 1].second, d = 0.5 * (y0 - y2) / (y0 - 2 * y1 + y2);
        pf = bf * std::pow(step, d); pm = y1;
    }
    else { pf = bf; pm = bm; }
    if (purity) { const double amp = pm * 4.0 / n, pt = amp * amp / 2.0, mean = tot / n; *purity = 10 * std::log10(pt / std::max(1e-20, mean - pt)); }
    return pf;
}
// the pitch of a doppler-shifted tone: a periodic (ramp period P) system turns a sine into sidebands 1 / P apart under
// a window-shaped envelope centred (in Hz) on the shifted pitch - the strongest line can be a sideband. So: the
// power-weighted centroid of the Hann spectrum (uniform 0.25 Hz grid) within +-4 semitones of `want`
double centroidFreq(const std::vector<float>& x, size_t a, size_t n, double want, double sr)
{
    std::vector<double> w(n);
    for (size_t i = 0; i < n; ++i) w[i] = 0.5 * (1 - std::cos(2 * M_PI * (i + 0.5) / n)) * x[a + i];
    double sp = 0, sf = 0;
    for (double f = want * std::pow(2.0, -4.0 / 12.0); f <= want * std::pow(2.0, 4.0 / 12.0); f += 0.25)
    {
        const double wv = 2 * M_PI * f / sr, cw = 2 * std::cos(wv); double s1 = 0, s2 = 0;
        for (size_t i = 0; i < n; ++i) { const double s0 = w[i] + cw * s1 - s2; s2 = s1; s1 = s0; }
        const double p = std::max(0.0, s1 * s1 + s2 * s2 - cw * s1 * s2);
        sp += p; sf += p * f;
    }
    return sf / std::max(1e-30, sp);
}
// a stretch's centre of mass in time (seconds): where its energy sits on average
double energyCentre(const std::vector<float>& x, size_t a, size_t b, double sr)
{
    double e = 0, t = 0; for (size_t i = a; i < b && i < x.size(); ++i) { const double p = (double)x[i] * x[i]; e += p; t += p * i; }
    return t / std::max(1e-30, e) / sr;
}
// PITCH RAMP measured. (1) the shift per pass: a steady 440 Hz sine, no feedback - the shifted tone's pitch (1 s),
// loudness ripple (10 ms frames, max - min dB: the crossfade's comb) and purity (the tone vs the rest: the
// crossfades' sidebands). (2) repeats: a 300 ms 440 Hz burst into a 500 ms delay with feedback - each repeat's pitch
// vs 440 x 2^(k st / 12) (worstCt: per pass, repeats at 150 Hz and up). (3) a noise burst's repeats vs k x 500 ms.
// Click index over everything: the largest second difference / peak (a tone at these pitches stays under ~0.05, a
// step would be ~1). Worst values over the settings given; worst1 = the one-pass pitch error.
void measureRamp(const std::vector<float>& semis, bool print, double& worst1, double& worstCt, double& worstClick, double& worstLate)
{
    const double sr = 48000.0, T = 500.0;
    worst1 = worstCt = worstClick = worstLate = 0;
    auto clickIndex = [](const std::vector<float>& x, size_t from) {
        double pk = 0, c = 0; for (float v : x) pk = std::max(pk, (double)std::fabs(v));
        for (size_t i = from + 2; i < x.size(); ++i) c = std::max(c, (double)std::fabs(x[i] - 2 * x[i - 1] + x[i - 2]));
        return c / (pk + 1e-12); };
    for (float st : semis)
    {
        // (1) steady, one pass
        auto cfg0 = [st, T](excite::BbdDelay& d) { d.set(T, 0.0f, 6000.0f, 0.0f, false); d.setMode(excite::BbdDelay::kPitchRamp, 0, 0.8f, st); };
        const Stereo t = delayRun(2.2, cfg0, [&](int i) { return (float)(0.25 * std::sin(2 * M_PI * 440.0 * i / sr)); });
        const double want1 = 440.0 * std::pow(2.0, st / 12.0);
        double pur = 0;
        peakFreq(t.first, (size_t)(1.0 * sr), (size_t)(1.0 * sr), want1 / 1.2, want1 * 1.2, sr, &pur);
        const double f1 = centroidFreq(t.first, (size_t)(1.0 * sr), (size_t)(1.0 * sr), want1, sr);
        double lo = 1e9, hi = -1e9;
        for (size_t i = (size_t)(1.0 * sr); i + 480 < (size_t)(2.0 * sr); i += 480) { double e = 0; for (int k = 0; k < 480; ++k) e += t.first[i + k] * t.first[i + k]; const double db = 10 * std::log10(e / 480 + 1e-20); lo = std::min(lo, db); hi = std::max(hi, db); }
        const double ct1 = 1200.0 * std::log2(f1 / want1);
        double click = clickIndex(t.first, (size_t)(0.6 * sr));
        if (print) std::printf("ramp %+5.1f st: one pass %.2f Hz %+5.1f ct, ripple %.1f dB, purity %+.1f dB\n   repeats:", st, f1, ct1, hi - lo, pur);
        worst1 = std::max(worst1, std::fabs(ct1));
        // (2) repeats with feedback
        auto cfg = [st, T](excite::BbdDelay& d) { d.set(T, 0.8f, 8000.0f, 0.0f, false); d.setMode(excite::BbdDelay::kPitchRamp, 0, 0.8f, st); };
        const int b0 = (int)(0.1 * sr), bn = (int)(0.3 * sr);
        const Stereo w = delayRun(0.1 + 5.7 * T * 0.001, cfg, [&](int i) {
            if (i < b0 || i >= b0 + bn) return 0.0f;
            const double u = (i - b0) / (double)bn, env = std::min(1.0, std::min(u, 1.0 - u) * 20.0);
            return (float)(0.25 * env * std::sin(2 * M_PI * 440.0 * (i - b0) / sr)); });
        // (3) on the beat: a 4 ms noise burst (broadband: a pure tone's crossfade comb would move its energy around),
        // each repeat's centre of mass vs the burst's + k x T
        std::vector<double> clickLate;
        {
            uint32_t rs = 7;
            const int c0 = (int)(0.1 * sr), cn = (int)(0.004 * sr);
            const Stereo c = delayRun(0.1 + 5.7 * T * 0.001, cfg, [&](int i) {
                if (i < c0 || i >= c0 + cn) return 0.0f;
                rs = rs * 1664525u + 1013904223u;
                return (float)(0.5 * (1 - std::cos(2 * M_PI * (i - c0) / cn)) * ((double)(rs >> 8) / 8388608.0 - 1.0)); });
            const double c00 = 0.1 + 0.002;
            for (int k = 1; k <= 5; ++k)
            {
                const double at = energyCentre(c.first, (size_t)((c00 + k * T * 0.001 - 0.06) * sr), (size_t)((c00 + k * T * 0.001 + 0.06) * sr), sr);
                clickLate.push_back((at - c00 - k * T * 0.001) * 1000.0);
            }
        }
        for (int k = 1; k <= 5; ++k)
        {
            const double want = 440.0 * std::pow(2.0, k * st / 12.0);
            const size_t a = (size_t)((0.1 + k * T * 0.001 + 0.03) * sr), n = (size_t)(0.24 * sr);
            if (want > 6000.0 || want < 50.0 || a + n > w.first.size()) break;
            (void)a;
            const double f = centroidFreq(w.first, a, n, want, sr);
            const double ct = 1200.0 * std::log2(f / want);
            const double late = clickLate[(size_t)k - 1];
            if (print) std::printf("  #%d %6.1f Hz %+5.1f ct %+5.1f ms", k, f, ct, late);
            if (want >= 150.0) worstCt = std::max(worstCt, std::fabs(ct) / k);    // lower: sidebands ~1 st apart, no clear pitch
            worstLate = std::max(worstLate, std::fabs(late));
        }
        click = std::max(click, clickIndex(w.first, (size_t)(0.1 * sr)));
        worstClick = std::max(worstClick, click);
        if (print) std::printf("\n   click index %.3f\n", click);
    }
}

// SLAP measured (the delay alone, a 40 ms noise burst at 0.1 s, feedback knob 80 % - which SLAP must ignore): per
// time, the repeat's time (energy centre vs the burst's), its level vs ECHO's repeat at the same time, what follows
// it (a second repeat, dB vs the first) and the -6 dB high corner of the repeat / input spectrum (third octaves),
// SLAP vs ECHO. worstT (ms off), second (dB, highest), darker: SLAP's corner below ECHO's at every time
void measureSlap(bool print, double& worstT, double& second, bool& darker)
{
    const double sr = 48000.0;
    worstT = 0; second = -200; darker = true;
    for (double T : { 40.0, 90.0, 180.0 })
    {
        double corner[2] = { 0, 0 }, lvl[2] = { 0, 0 }, off[2] = { 0, 0 };
        for (int slap = 0; slap < 2; ++slap)
        {
            auto cfg = [T, slap](excite::BbdDelay& d) { d.set(T, 0.8f, 3000.0f, 0.0f, false); d.setMode(slap ? excite::BbdDelay::kSlap : 0, 0, 0.8f, 0.0f, T); };
            uint32_t rs = 3;
            const int c0 = (int)(0.1 * sr), cn = (int)(0.02 * sr);
            std::vector<float> in((size_t)(0.8 * sr), 0.0f);
            for (int i = c0; i < c0 + cn; ++i) { rs = rs * 1664525u + 1013904223u; in[(size_t)i] = (float)(0.3 * ((double)(rs >> 8) / 8388608.0 - 1.0)); }
            const Stereo w = delayRun(0.8, cfg, [&](int i) { return in[(size_t)i]; });
            const double c00 = 0.11, a = c00 + T * 0.001;
            const double at = energyCentre(w.first, (size_t)((a - 0.019) * sr), (size_t)((a + 0.019) * sr), sr);
            lvl[slap] = levelDb(w, a - 0.012, a + 0.012);
            off[slap] = (at - a) * 1000.0;
            if (slap) { worstT = std::max(worstT, std::fabs((at - a) * 1000.0)); second = std::max(second, levelDb(w, a + T * 0.001 - 0.012, a + T * 0.001 + 0.012) - lvl[1]); }
            // spectrum ratio repeat / input in third octaves from 250 Hz; the corner: 6 dB under the low bands' level
            auto band = [&](const std::vector<float>& x, size_t s0, double f) {
                const double wv = 2 * M_PI * f / sr, cw = 2 * std::cos(wv); double p = 0;
                for (double df : { 0.94, 0.97, 1.0, 1.03, 1.06 })
                {
                    const double c2 = 2 * std::cos(wv * df); double s1 = 0, s2 = 0;
                    for (size_t i = s0; i < s0 + (size_t)cn; ++i) { const double s0v = x[i] + c2 * s1 - s2; s2 = s1; s1 = s0v; }
                    p += s1 * s1 + s2 * s2 - c2 * s1 * s2;
                }
                (void)cw; return 10 * std::log10(p + 1e-20); };
            double ref = 0; corner[slap] = 0;
            for (int k = 0; k < 20 && corner[slap] == 0; ++k)
            {
                const double f = 250.0 * std::pow(2.0, k / 3.0);
                if (f > 0.45 * sr) break;
                const double r = band(w.first, (size_t)(at * sr) - (size_t)cn / 2, f) - band(in, (size_t)c0, f);
                if (k < 3) ref += r / 3.0; else if (r < ref - 6.0) corner[slap] = f;
            }
            if (corner[slap] == 0) corner[slap] = 0.45 * sr;
            if (print && slap) std::printf("slap %3.0f ms: repeat at %+.2f ms (echo %+.2f), %+.1f dB vs echo, next repeat %.0f dB; high corner %5.0f Hz (echo %5.0f Hz)\n",
                                           T, off[1], off[0], lvl[1] - lvl[0], levelDb(w, a + T * 0.001 - 0.012, a + T * 0.001 + 0.012) - lvl[1], corner[1], corner[0]);
        }
        darker = darker && corner[1] < corner[0];
    }
}

// SWELL measured: a 1 kHz pluck (1 ms attack, 60 ms decay) at 0.1 s into the delay alone, per mode, swell off vs on
// (attack ms). Each repeat (each tap in MULTI-TAP): its onset found in the swell-off run (the steepest 1 ms rise near
// where it is due: a tap 150 ms after the last still has its tail), then in the swell run the front (first 10 ms) vs the same front without swell (dB: how far the attack is
// held back) and the time from the onset to the repeat's peak. worstFront: the least held-back front (dB, negative =
// held back); click: second difference / peak over the swell runs
void measureSwell(float attackMs, bool print, double& worstFront, double& worstClick)
{
    const double sr = 48000.0;
    worstFront = -200; worstClick = 0;
    struct Case { const char* name; int mode, pat; double T; float fb; };
    const Case cases[] = { { "echo", 0, 0, 400, 0.6f }, { "multi-tap even", 1, 1, 600, 0.0f }, { "pitch ramp +5", 2, 0, 400, 0.6f }, { "slap", 3, 0, 150, 0.0f } };
    for (const Case& c : cases)
    {
        Stereo w[2];
        for (int on = 0; on < 2; ++on)
        {
            auto cfg = [&](excite::BbdDelay& d) { d.set(c.T, c.fb, 6000.0f, 0.0f, false); d.setMode(c.mode, c.pat, 0.8f, 5.0f, c.T); d.setSwell(on ? attackMs : 0.0f); };
            const int b0 = (int)(0.1 * sr);
            w[on] = delayRun(0.1 + 3.4 * c.T * 0.001 + 0.3, cfg, [&](int i) {
                if (i < b0) return 0.0f;
                const double t = (i - b0) / sr;
                return (float)(0.3 * (1 - std::exp(-t / 0.001)) * std::exp(-t / 0.06) * std::sin(2 * M_PI * 1000.0 * t)); });
        }
        std::vector<double> at;
        if (c.mode == 1) { const excite::TapPattern& p = excite::kTapPatterns[c.pat]; for (int k = 0; k < p.n; ++k) at.push_back(0.1 + p.pos[k] * c.T * 0.001); }
        else for (int k = 1; k <= (c.mode == 3 ? 1 : 3); ++k) at.push_back(0.1 + k * c.T * 0.001);
        if (print) std::printf("%-15s swell %4.0f ms:", c.name, attackMs);
        for (double a : at)
        {
            auto fr = [&](const Stereo& x, double t) { return levelDb(x, t, t + 0.001); };
            double tpk = a, on = a, rise = -1e9;          // the onset: the steepest 1 ms rise near where it is due
            for (double t = a - 0.005; t < a + 0.01; t += 0.0005) { const double d = fr(w[0], t + 0.001) - fr(w[0], t); if (d > rise) { rise = d; on = t; } }
            const double front = levelDb(w[1], on, on + 0.01) - levelDb(w[0], on, on + 0.01);
            double pk1 = -300;
            for (double t = on; t < on + std::min(0.6, 0.9 * (c.mode == 1 ? 0.25 : 1.0) * c.T * 0.001); t += 0.002) if (levelDb(w[1], t, t + 0.002) > pk1) { pk1 = levelDb(w[1], t, t + 0.002); tpk = t; }
            if (print) std::printf("  %6.1f ms: front %+5.1f dB, peak after %3.0f ms", (on - 0.1) * 1000.0, front, (tpk - on) * 1000.0);
            worstFront = std::max(worstFront, front);
        }
        double pk = 0, cl = 0;
        for (float v : w[1].first) pk = std::max(pk, (double)std::fabs(v));
        for (size_t i = 2; i < w[1].first.size(); ++i) cl = std::max(cl, (double)std::fabs(w[1].first[i] - 2 * w[1].first[i - 1] + w[1].first[i - 2]));
        worstClick = std::max(worstClick, cl / (pk + 1e-12));
        if (print) std::printf("  click %.3f\n", cl / (pk + 1e-12));
    }
}
