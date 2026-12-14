// render/spectrum.h - the pre-v0.7 oscillator (OldMorphOsc), FFT / power spectra, harmonic measures
// (split out of render.cpp, 2026-12-13: verbatim; included by render.cpp, one translation unit)
#pragma once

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
