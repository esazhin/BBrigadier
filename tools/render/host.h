// render/host.h - the test host (Host: the engine on the heap, run()), WAV out, f0 estimate, preset lookup (factory / MorningDAW files), the allocation counter
// (split out of render.cpp, 2026-12-13: verbatim; included by render.cpp, one translation unit)
#pragma once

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
