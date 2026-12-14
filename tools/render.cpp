// render.cpp - offline tests for the ExciteBBD engine (no host):
//   render  <program> <out.wav> [notes...]   play each note 1.2 s (gate 0.6 s) and write a WAV (48 kHz stereo)
//   pitch   [stages 0-3] [pol 0-1]            tuning error in cents across the keyboard (resonator only, long feedback)
//   bench                                     CPU: seconds of audio per second of CPU, per stage count, at several notes
#define EXCITEBBD_DESKTOP 1
#include "ExciteBBD.cpp"

#include <atomic>
#include <chrono>
#include <thread>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <memory>
#include <new>

// counts heap allocations while g_countAllocs is set (regress: process() must never allocate). Not under ASan,
// which brings its own operator new
static bool g_countAllocs = false;
static long g_allocs = 0;
#if !defined(__SANITIZE_ADDRESS__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"
void* operator new(std::size_t n) { if (g_countAllocs) ++g_allocs; if (void* p = std::malloc(n ? n : 1)) return p; throw std::bad_alloc(); }
void* operator new[](std::size_t n) { if (g_countAllocs) ++g_allocs; if (void* p = std::malloc(n ? n : 1)) return p; throw std::bad_alloc(); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }
#pragma GCC diagnostic pop
#define RENDER_COUNTS_ALLOCS 1
#endif

namespace {

struct Host
{
    std::unique_ptr<ExciteBBD> ep = std::make_unique<ExciteBBD>();   // big (BBD lines): on the heap, like the plugin
    ExciteBBD& e = *ep;
    double sr;
    explicit Host(double sr_ = 48000.0) : sr(sr_) { e.prepare(sr, 4096); e.reset(); }
    // render n frames with the given MIDI events (offsets inside the first block only)
    // render n frames in blocks of B, the MIDI events at absolute frame positions (sampleOffset from the start)
    void runB(std::vector<float>& L, std::vector<float>& R, int frames, int B, const std::vector<mpc::MidiEvent>& midi = {})
    {
        std::vector<float> bl((size_t)B), br((size_t)B), z((size_t)B, 0.0f);
        for (int done = 0; done < frames; done += B)
        {
            const int n = std::min(B, frames - done);
            std::fill(bl.begin(), bl.end(), 0.0f); std::fill(br.begin(), br.end(), 0.0f);
            float* outs[2] = { bl.data(), br.data() }; const float* ins[2] = { z.data(), z.data() };
            std::vector<mpc::MidiEvent> m;
            for (auto ev : midi) { const int t = ev.sampleOffset - done; if (t >= 0 && t < n) { ev.sampleOffset = t; m.push_back(ev); } }
            mpc::ProcessContext c;
            c.inputs = ins; c.numInputs = 2; c.outputs = outs; c.numOutputs = 2; c.numFrames = n; c.sampleRate = sr;
            c.midi = m.data(); c.numMidiEvents = (int)m.size();
            e.process(c);
            L.insert(L.end(), bl.begin(), bl.begin() + n); R.insert(R.end(), br.begin(), br.begin() + n);
        }
    }
    void run(std::vector<float>& L, std::vector<float>& R, int frames, std::vector<mpc::MidiEvent> midi = {})
    {
        const int B = 128;
        std::vector<float> bl(B), br(B), z(B, 0.0f);
        // EXTWAV=<raw float32 mono file at the render rate>: fed into the audio input from frame 0 (the sample-exciter test)
        static std::vector<float> ext;
        if (const char* f = std::getenv("EXTWAV"); f && ext.empty())
            if (FILE* fp = std::fopen(f, "rb")) { float v; while (std::fread(&v, 4, 1, fp) == 1) ext.push_back(v); std::fclose(fp); }
        std::vector<float> xin(B, 0.0f);
        for (int done = 0; done < frames; done += B)
        {
            const int n = std::min(B, frames - done);
            std::fill(bl.begin(), bl.end(), 0.0f); std::fill(br.begin(), br.end(), 0.0f);
            float* outs[2] = { bl.data(), br.data() };
            for (int i = 0; i < n; ++i) xin[(size_t)i] = (size_t)(done + i) < ext.size() ? ext[(size_t)(done + i)] : 0.0f;
            const float* ins[2] = { ext.empty() ? z.data() : xin.data(), ext.empty() ? z.data() : xin.data() };
            mpc::ProcessContext c;
            c.inputs = ins; c.numInputs = 2; c.outputs = outs; c.numOutputs = 2; c.numFrames = n; c.sampleRate = sr;
            std::vector<mpc::MidiEvent> m;
            if (done == 0) m = midi;
            c.midi = m.data(); c.numMidiEvents = (int)m.size();
            e.process(c);
            L.insert(L.end(), bl.begin(), bl.begin() + n); R.insert(R.end(), br.begin(), br.begin() + n);
        }
    }
};

// the loudness checks (stress tests, measured with the master soft clip kept linear): the summed voices at 0 dB master
// may peak this high before the clip (it then bends them under 1); more means a voice ran away
constexpr float kLoudLimit = 4.0f;
// where test renders go: $RENDER_OUT, else $TMPDIR, else /tmp
std::string outPath(const char* name)
{
    const char* d = std::getenv("RENDER_OUT"); if (!d) d = std::getenv("TMPDIR"); if (!d) d = "/tmp";
    return std::string(d) + "/" + name;
}
void writeWav(const char* path, const std::vector<float>& L, const std::vector<float>& R, int sr)
{
    FILE* f = std::fopen(path, "wb");
    if (!f) { std::perror(path); return; }                 // a test's numbers still count without its file
    const uint32_t n = (uint32_t)L.size(), bytes = n * 4;
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f);
    u32(16); u16(1); u16(2); u32((uint32_t)sr); u32((uint32_t)sr * 4); u16(4); u16(16);
    std::fwrite("data", 1, 4, f); u32(bytes);
    for (uint32_t i = 0; i < n; ++i)
    {
        const int16_t a = (int16_t)std::lround(mpc::clamp(L[i], -1.0f, 1.0f) * 32767.0f);
        const int16_t b = (int16_t)std::lround(mpc::clamp(R[i], -1.0f, 1.0f) * 32767.0f);
        std::fwrite(&a, 2, 1, f); std::fwrite(&b, 2, 1, f);
    }
    std::fclose(f);
}

// f0 by normalised autocorrelation (first peak above 0.8 of the best), parabolic interpolation
double estimateF0(const float* x, int n, double sr, double fmin = 25.0, double fmax = 8000.0)
{
    const int lagMin = (int)(sr / fmax), lagMax = std::min(n / 2, (int)(sr / fmin));
    std::vector<double> r((size_t)lagMax + 2, 0.0);
    for (int lag = lagMin - 1; lag <= lagMax + 1 && lag < (int)r.size(); ++lag)
    {
        double s = 0, e1 = 0, e2 = 0;
        for (int i = 0; i + lag < n; ++i) { s += x[i] * x[i + lag]; e1 += x[i] * x[i]; e2 += x[i + lag] * x[i + lag]; }
        r[(size_t)lag] = s / std::sqrt(e1 * e2 + 1e-20);
    }
    double best = 0; for (int lag = lagMin; lag <= lagMax; ++lag) best = std::max(best, r[(size_t)lag]);
    for (int lag = lagMin; lag <= lagMax; ++lag)
        if (r[(size_t)lag] > 0.85 * best && r[(size_t)lag] >= r[(size_t)lag - 1] && r[(size_t)lag] >= r[(size_t)lag + 1])
        {
            const double a = r[(size_t)lag - 1], b = r[(size_t)lag], c = r[(size_t)lag + 1];
            const double d = 0.5 * (a - c) / (a - 2 * b + c);
            return sr / (lag + d);
        }
    return 0.0;
}

// a MorningDAW preset file (JSON; "data" = base64 of the CLAP state: the MPCP chunk + 1 byte preset index)
static bool loadMdPreset(ExciteBBD& e, const std::string& path)
{
    FILE* f = std::fopen(path.c_str(), "rb"); if (!f) return false;
    std::string js; char b[4096]; size_t r; while ((r = std::fread(b, 1, sizeof b, f)) > 0) js.append(b, r); std::fclose(f);
    size_t k = js.find("\"data\""); if (k == std::string::npos) return false;
    k = js.find('"', js.find(':', k) + 1) + 1; const size_t end = js.find('"', k);
    std::vector<uint8_t> d; uint32_t acc = 0; int bits = 0;
    for (size_t i = k; i < end; ++i)
    {
        const char c = js[i]; int v;
        if (c >= 'A' && c <= 'Z') v = c - 'A'; else if (c >= 'a' && c <= 'z') v = c - 'a' + 26; else if (c >= '0' && c <= '9') v = c - '0' + 52;
        else if (c == '+') v = 62; else if (c == '/') v = 63; else continue;
        acc = acc << 6 | (uint32_t)v; bits += 6; if (bits >= 8) { bits -= 8; d.push_back((uint8_t)(acc >> bits)); }
    }
    if (d.size() < 2) return false;
    for (int i = 0; i < e.numParams(); ++i) e.set(i, e.param(i).def);
    e.beginStateLoad();
    const bool ok = e.internalLoadState(d.data(), d.size() - 1);
    if (ok) e.endStateLoad();
    return ok;
}
int findProgram(ExciteBBD& e, const std::string& name)
{
    for (int k = 0; k < e.numPrograms(); ++k) if (name == e.programName(k)) return k;
    for (int k = 0; k < e.numPrograms(); ++k)   // "Cello" also finds "Cello - Go Low!" (presets get renamed)
        if (std::string(e.programName(k)).rfind(name + " ", 0) == 0) return k;
    return std::atoi(name.c_str());
}
// a factory preset by name / number, or a MorningDAW preset file (….mdpreset)
static void usePreset(ExciteBBD& e, const std::string& name)
{
    if (name.find(".mdpreset") != std::string::npos) { if (!loadMdPreset(e, name)) std::fprintf(stderr, "cannot load %s\n", name.c_str()); }
    else e.setProgram(findProgram(e, name));
}

} // namespace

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


// ---- WARP / SYNC / FOLD (v0.7) ---------------------------------------------------------------------------------------
// the exciter oscillator as it was before v0.7 (verbatim): the amounts at 0 must give exactly this
struct OldMorphOsc
{
    void setSampleRate(double sr) { sr_ = (float)sr; }
    void setFrequency(float hz) { inc_ = mpc::clamp(hz / sr_, 0.0f, 0.45f); }
    void reset(float ph = 0.0f) { ph_ = ph - std::floor(ph); }
    float process(float morph)
    {
        const float t = ph_, dt = inc_;
        const int seg = mpc::clamp((int)morph, 0, 2);
        const float f = mpc::clamp(morph - (float)seg, 0.0f, 1.0f);
        auto wave = [&](int w) -> float {
            switch (w)
            {
                case 0: return std::sin(2.0f * excite::kPi * t);
                case 1: return t < 0.5f ? 4.0f * t - 1.0f : 3.0f - 4.0f * t;
                case 2: return 2.0f * t - 1.0f - excite::blep(t, dt);
                default:
                {
                    float y = t < 0.5f ? 1.0f : -1.0f;
                    y += excite::blep(t, dt);
                    float t2 = t + 0.5f; if (t2 >= 1.0f) t2 -= 1.0f;
                    y -= excite::blep(t2, dt);
                    return y;
                }
            }
        };
        const float y = f <= 0.0f ? wave(seg) : (1.0f - f) * wave(seg) + f * wave(seg + 1);
        ph_ += dt; if (ph_ >= 1.0f) ph_ -= 1.0f;
        return y;
    }
    float sr_ = 48000.0f, ph_ = 0.0f, inc_ = 0.0f;
};
// one exciter oscillator alone: n samples at hz, constant amounts (0..1), from phase 0
static std::vector<float> oscRun(double hz, float shape, float warp, float sync, float fold, int n, double sr = 48000.0)
{
    excite::MorphOsc o; o.setSampleRate(sr); o.setFrequency((float)hz); o.reset(0.0f);
    std::vector<float> y((size_t)n);
    for (int i = 0; i < n; ++i) y[(size_t)i] = o.process(shape, warp, sync, fold);
    return y;
}
// in-place radix-2 FFT (n a power of 2)
static void fft(std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap(a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const std::complex<double> wl = std::polar(1.0, -2.0 * M_PI / (double)len);
        for (size_t i = 0; i < n; i += len) { std::complex<double> w = 1; for (size_t k = 0; k < len / 2; ++k) { const auto u = a[i + k], v = a[i + k + len / 2] * w; a[i + k] = u + v; a[i + k + len / 2] = u - v; w *= wl; } }
    }
}
// power spectrum (Blackman-Harris window) of 65536 samples from x[off]
static std::vector<double> powerSpec(const std::vector<float>& x, size_t off, size_t N = 65536)
{
    std::vector<std::complex<double>> a(N);
    for (size_t i = 0; i < N; ++i)
    {
        const double t = 2.0 * M_PI * (double)i / (double)(N - 1);
        const double w = 0.35875 - 0.48829 * std::cos(t) + 0.14128 * std::cos(2 * t) - 0.01168 * std::cos(3 * t);
        a[i] = w * (double)x[off + i];
    }
    fft(a);
    std::vector<double> p(N / 2);
    for (size_t i = 0; i < N / 2; ++i) p[i] = std::norm(a[i]);
    return p;
}
// non-harmonic energy vs harmonic (dB): bins within +-6 of a multiple of f0 are harmonic (Blackman-Harris main lobe
// +-4), the rest (above 20 Hz) is aliasing; up to maxHz (19 kHz: the decimators' passband; their transition band folds
// onto 19..24 kHz). abs (optional): the same non-harmonic energy in dB re a full-scale sine
static double nonHarmonicDb(const std::vector<double>& p, double f0, double sr = 48000.0, double maxHz = 19000.0, double* abs = nullptr)
{
    const double bin = sr / (2.0 * (double)p.size());
    double h = 0, nh = 0;
    for (size_t i = 0; i < p.size(); ++i)
    {
        const double f = (double)i * bin;
        if (f < 20.0 || f > maxHz) continue;
        const double k = std::round(f / f0);
        if (k >= 1 && std::fabs(f - k * f0) <= 6.0 * bin) h += p[i]; else nh += p[i];
    }
    if (abs)
    {   // a full-scale sine through the same window: sum of the window squared / 2
        const size_t N = 2 * p.size(); double w2 = 0;
        for (size_t i = 0; i < N; ++i) { const double t = 2.0 * M_PI * (double)i / (double)(N - 1); const double w = 0.35875 - 0.48829 * std::cos(t) + 0.14128 * std::cos(2 * t) - 0.01168 * std::cos(3 * t); w2 += w * w; }
        *abs = 10.0 * std::log10(nh / (0.5 * w2 * (double)N) + 1e-30);
    }
    return 10.0 * std::log10(nh / (h + 1e-30) + 1e-30);
}
// level of harmonic k (dB re the fundamental): the peak bin near k f0
static double harmonicDb(const std::vector<double>& p, double f0, int k, double sr = 48000.0)
{
    const double bin = sr / (2.0 * (double)p.size());
    auto pk = [&](double f) { double m = 0; const long c = std::lround(f / bin); for (long i = c - 6; i <= c + 6; ++i) if (i > 0 && i < (long)p.size()) m = std::max(m, p[(size_t)i]); return m; };
    return 10.0 * std::log10(pk(k * f0) / (pk(f0) + 1e-30) + 1e-30);
}
// harmonic weight: the power-weighted mean harmonic number (a brightness measure)
static double meanHarmonic(const std::vector<double>& p, double f0, double sr = 48000.0)
{
    double s = 0, sk = 0;
    for (int k = 1; k * f0 < 20000.0; ++k) { const double a = std::pow(10.0, harmonicDb(p, f0, k, sr) / 10.0); s += a; sk += a * k; }
    return sk / s;
}

int main(int argc, char** argv)
{
    const std::string cmd = argc > 1 ? argv[1] : "";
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
        const std::string name = argc >= 5 ? argv[4] : presetfile::nameFromFile(argv[3]);
        FILE* f = std::fopen(argv[3], "w"); if (!f) { std::perror(argv[3]); return 1; }
        std::fprintf(f, "# BBrigadier preset: \"id = value\" (plain values); anything not listed = default\nname = %s\n", name.c_str());
        int n = 0;
        for (int i = 0; i < h.e.numParams(); ++i)
        {
            const auto& p = h.e.param(i); const float v = h.e.get(i);
            if (std::fabs(v - p.def) > 1e-6f * (p.max - p.min)) { presetfile::write(f, p.id, v); ++n; }
        }
        std::fclose(f); std::printf("%s: %s, %d values\n", argv[3], name.c_str(), n);
        presetfile::Entry back; Host h2; float worst = 0; int wi = -1;   // read it back as the plugin would
        if (presetfile::parse(argv[3], back))
            for (const auto& kv : back.values) for (int i = 0; i < h2.e.numParams(); ++i) if (h2.e.param(i).id == kv.first) h2.e.set(i, kv.second);
        for (int i = 0; i < h.e.numParams(); ++i) { const float d = std::fabs(h.e.get(i) - h2.e.get(i)); if (d > worst) { worst = d; wi = i; } }
        std::printf("read back: worst difference %g%s%s\n", worst, wi >= 0 ? " at " : "", wi >= 0 ? h.e.param(wi).id.c_str() : "");
        return 0;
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
        h.e.setProgram(findProgram(h.e, argv[2])); h.e.reset();
        std::vector<mpc::MidiEvent> on, off;
        const int vel = std::getenv("VEL") ? std::atoi(std::getenv("VEL")) : 100;   // VEL=1..127 (default 100)
        for (int k = 4; k < argc; ++k) { on.push_back(mpc::MidiEvent::noteOn(0, std::atoi(argv[k]), vel, 0)); off.push_back(mpc::MidiEvent::noteOff(0, std::atoi(argv[k]), 0)); }
        std::vector<float> L, R;
        const double hold = std::getenv("HOLD") ? std::atof(std::getenv("HOLD")) : 4.0;   // HOLD=seconds (default 4)
        h.run(L, R, (int)(hold * h.sr), on); h.run(L, R, (int)(2 * h.sr), off);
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
    if (cmd == "regress")
    {   // pass / fail checks for bugs found in the v0.5 review (each line: ok or FAIL)
        using E = ExciteBBD;
        int fails = 0;
        auto check = [&](bool ok, const char* what, const std::string& detail) { fails += !ok; std::printf("%-4s %-52s %s\n", ok ? "ok" : "FAIL", what, detail.c_str()); };
        auto rms = [](const std::vector<float>& a, size_t s0, size_t e0) { double x = 0; for (size_t i = s0; i < e0 && i < a.size(); ++i) x += a[i] * a[i]; return std::sqrt(x / (double)std::max<size_t>(1, e0 - s0)); };
        char b[160];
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
            std::vector<uint8_t> old(st.begin(), st.end() - 8); old.push_back(0); old.push_back(0); old.push_back(0); old.push_back(0);
            Host a, c;
            a.e.beginStateLoad(); const bool la = a.e.internalLoadState(st.data(), st.size()); a.e.endStateLoad();
            c.e.beginStateLoad(); const bool lc = c.e.internalLoadState(old.data(), old.size()); c.e.endStateLoad();
            const float an = a.e.get(E::kEnvAttack), on = c.e.get(E::kEnvAttack), ob = c.e.get(E::laneIndex(1, E::kAmpAttack));
            std::snprintf(b, sizeof b, "new state %.2f ms, old state 100 -> %.2f ms, lane B amp 40 -> %.2f ms", an, on, ob);
            check(la && lc && std::fabs(an - 100.0f) < 0.01f && std::fabs(on - 31.88f) < 0.01f && std::fabs(ob - 12.75f) < 0.01f, "state: older attack times converted on load", b);
        }
        // REAL TIME: process() never allocates - notes, a Dynamic unison stack re-sharing, steals, routings, both effects
        // in every delay mode (with duck and swell), mode switches, filter models switched in, Ext In, both lanes
        {
            Host h; h.e.setProgram(findProgram(h.e, "BBD Pad")); h.e.reset();
            h.e.set(E::kMode, 0.0f); h.e.set(E::laneIndex(1, E::kVoices), 8.0f); h.e.set(E::kUnison, 1.0f);
            h.e.set(E::kSendCh, 60.0f); h.e.set(E::kSendDl, 60.0f); h.e.set(E::kDlDuck, 40.0f); h.e.set(E::kDlSwell, 0.3f);
            h.e.set(E::modSrc(0), (float)excite::kSrcLfo1); h.e.set(E::modDst(0), (float)E::kLevel); h.e.set(E::modDep(0), 30.0f);
            h.e.set(E::kExcExt, 60.0f);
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
            g_allocs = 0; g_countAllocs = true; { auto probe = std::make_unique<std::vector<int>>(16); (void)probe; } g_countAllocs = false;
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
        }
        std::printf("%d failures\n", fails);
        return fails ? 1 : 0;
    }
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
    std::fprintf(stderr, "usage: render render <program> <out.wav> [notes] | pitch [stages] [pol] | bench | randomroll [n]\n");
    return 1;
}
