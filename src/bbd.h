// bbd.h - bucket-brigade delay line with its input (anti-aliasing) and output (reconstruction) filters, after
// Holters & Parker, "A combined model for a bucket brigade device and its input and output filters" (DAFx-18).
//
// Port of Jean Pierre Cimalando's reference implementation (github.com/jpcima/bbd-delay-experimental,
// Boost Software License 1.0, see LICENSE-bbd.txt) changed for use INSIDE a feedback loop on the audio thread:
//   * per-sample tick() (the resonator needs the output of sample n before it can compute the input of n+1)
//   * the discretised filters are shared read-only tables (one per sample rate, built in prepare(), see Tables)
//   * memory sized once in prepare() (the caller's longest chain): setStages() never allocates
//   * the stored filter specs also give the analogue phase delay, used for pitch compensation by the caller
//
// The clock input is Fclk / Fs (ticks per audio sample, may be > 1). A BBD of N stages with clock Fclk delays by
// N / Fclk... in this model one "tick" is half a clock period (write on even ticks, read on odd ticks), so the
// delay is 2 N / fclkTicks.  delaySeconds = 2 * stages / (ratio * fs).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <complex>
#include <memory>
#include <cstring>
#include <mutex>
#include <vector>

namespace bbd {

using cd = std::complex<double>;
// the running filters' precision (tables are built in double, then stored in this). double = the reference sound;
// float measured -66..-87 dB from it on every factory preset (inaudible) and no faster on x86 (scalar): it is there
// for experiments (-DBBD_REAL=float); the MPC's cards use BBD_SIMD below
#ifndef BBD_REAL
#define BBD_REAL double
#endif
using real = BBD_REAL;
using cr = std::complex<real>;

// FOUR AT A TIME: the cards' lines (setFast) run the three terms of each filter side by side in float vectors. On in the MPC's DSP only;
// the desktop keeps the double reference. Same maths, float rounding
#ifndef BBD_SIMD
#if !defined(EXCITEBBD_DESKTOP) || defined(EXCITEBBD_MPC_DSP)
#define BBD_SIMD 1
#else
#define BBD_SIMD 0
#endif
#endif
typedef float V4 __attribute__((vector_size(16)));
inline V4 loadV(const float* p) { V4 v; std::memcpy(&v, p, 16); return v; }
inline void storeV(float* p, V4 v) { std::memcpy(p, &v, 16); }

struct FilterSpec
{
    bool input;              // input (anti-aliasing) or output (reconstruction) filter
    int M;                   // order (number of partial fractions)
    const cd* R;             // residues
    const cd* P;             // poles (rad/s)
    // analogue transfer H(j 2 pi f) = sum R / (s - P)
    cd transfer(double hz) const
    {
        const cd s(0.0, 2.0 * M_PI * hz);
        cd h = 0.0;
        for (int i = 0; i < M; ++i) h += R[i] / (s - P[i]);
        return h;
    }
};

// Juno-60 chorus BBD filters (values from the reference implementation), plus frequency-scaled chip x stage variants:
//  Chip multipliers:
//    0 Juno-60 (1.00x, ~9.5 kHz @ 1024): classic warm 5th-order default
//    1 MN3005  (0.62x, ~5.9 kHz @ 1024): darker, creamy analog delay character
//    2 SAD1024 (0.36x, ~3.4 kHz @ 1024): vintage gritty lo-fi early roll-off
//    3 Hi-Fi   (1.65x, ~15.7 kHz @ 1024): bright extended-bandwidth anti-alias/reconstruction
//  Resonator stage multipliers (64..4096, anchored at 1024 = 1.00x):
//    64 -> 0.24x (~2.3 kHz dark/gloomy), 128 -> 0.36x, 256 -> 0.52x, 512 -> 0.74x,
//    1024 -> 1.00x (~9.5 kHz), 2048 -> 1.38x (~13.1 kHz), 4096 -> 1.85x (~17.6 kHz bright morning!)
// Frequency scaling (R_i, P_i) -> (c R_i, c P_i) gives exact H(s / c): identical DC unity gain, monotonic <= 1.0
// passband, guaranteed pole stability below 0.43 * fs, exact analytical phase delay, and zero extra runtime CPU.
enum Chip { kChipJ60 = 0, kChipMn3005 = 1, kChipSad1024 = 2, kChipHiFi = 3, kNumChips = 4 };
inline const char* const kChipNames[kNumChips] = { "Juno-60", "MN3005", "SAD1024", "Hi-Fi" };
inline constexpr int kNumStageBins = 7;          // 64, 128, 256, 512, 1024, 2048, 4096
inline constexpr int kNeutralStageBin = 4;       // 1024 = 1.00x (also used by Chorus / Delay, which track clock directly)
inline constexpr double kChipScale[kNumChips]       = { 1.00, 0.68, 0.42, 1.35 };
inline constexpr double kStageScale[kNumStageBins]  = { 0.24, 0.36, 0.52, 0.74, 1.00, 1.38, 1.85 };
// Progressive resonance damping across stage lengths: tighter/more focused in lower modes (64..256),
// exact 1.00 at 1024 (reference Juno-60), progressively wider/smoother open response towards 4096.
inline constexpr double kStageDamp[kNumStageBins]   = { 0.88, 0.92, 0.96, 0.98, 1.00, 1.12, 1.26 };

inline int stageBinOf(int stages)
{
    int b = 0, s = 64;
    while (b + 1 < kNumStageBins && s * 2 <= stages) { s *= 2; ++b; }
    return b;
}

namespace j60 {
inline constexpr cd Rin[5]  = { { 251589, 0 }, { -130428, -4165 }, { -130428, 4165 }, { 4634, -22873 }, { 4634, 22873 } };
inline constexpr cd Pin[5]  = { { -46580, 0 }, { -55482, 25082 }, { -55482, -25082 }, { -26292, -59437 }, { -26292, 59437 } };
inline constexpr cd Rout[5] = { { 5092, 0 }, { 11256, -99566 }, { 11256, 99566 }, { -13802, -24606 }, { -13802, 24606 } };
inline constexpr cd Pout[5] = { { -176261, 0 }, { -51468, 21437 }, { -51468, -21437 }, { -26276, -59699 }, { -26276, 59699 } };
inline constexpr double kMaxPoleHz = 59699.0 / (2.0 * M_PI);   // ~9501 Hz (highest complex pole of Juno-60)
}
inline const FilterSpec kJ60In  { true,  5, j60::Rin,  j60::Pin };
inline const FilterSpec kJ60Out { false, 5, j60::Rout, j60::Pout };

// NE570-style 2:1 compressor (pre-BBD) + 1:2 expander (post-BBD): authentic analog BBD breathing, noise-floor
// gating, and soft pumping when driven. Steady-state round-trip gain stays <= 1.0 everywhere (feedback-loop safe);
// amt == 0 is a zero-cost bypass (bit-identical).
class Compander
{
public:
    void prepare(double sr)
    {
        att_ = 1.0f - (float)std::exp(-1.0 / (0.012 * sr));
        rel_ = 1.0f - (float)std::exp(-1.0 / (0.060 * sr));
        reset();
    }
    void reset() { envIn_ = 0.0f; envOut_ = 0.0f; }
    float compress(float x, float amt)
    {
        if (amt <= 0.0f) return x;
        const float a = std::fabs(x);
        envIn_ += (a > envIn_ ? att_ : rel_) * (a - envIn_);
        // 2:1 compression around reference R = 0.25 with floor F = 0.04
        const float g = std::clamp(std::sqrt(0.29f / (envIn_ + 0.04f)), 0.35f, 2.0f);
        return x * (1.0f + amt * (g - 1.0f));
    }
    float expand(float y, float amt)
    {
        if (amt <= 0.0f) return y;
        const float a = std::fabs(y);
        envOut_ += (a > envOut_ ? att_ : rel_) * (a - envOut_);
        // 1:2 expansion matching the compressor: unity at R = 0.25, gates down quiet noise floor, capped at 1.6x
        const float g = std::clamp((envOut_ + 0.04f) / 0.29f, 0.14f, 1.6f);
        return y * (1.0f + amt * (g - 1.0f));
    }
private:
    float att_ = 0.002f, rel_ = 0.0004f, envIn_ = 0.0f, envOut_ = 0.0f;
};

// The filters discretised for one sample rate, CONJUGATE-REDUCED: the Juno-60 filters are 1 real pole + 2 complex
// pairs, and with a real signal the state of a pole's conjugate is the conjugate of its state, so only the real pole
// and one pole of each pair are run (the pair's term counted twice, folded into its coefficients) and only the real
// part of each product is formed: 3 terms instead of 5, about a third of the work. Exact (same sum).
// Rows: N interpolation steps + 1 guard row; each term stores (g.re, g.im, dg.re, dg.im) with dg = next row - this
// row, so the interpolation is one multiply-add per component and needs no clamps.
struct FilterCoef
{
    static constexpr int kMaxM = 5;
    int M = 0, N = 0;                          // M: terms after the reduction
    std::vector<real> T;                       // (N + 1) rows x M terms x 4
    cr P[kMaxM];                               // the kept poles, in z
    std::vector<float> F;                      // T for the vectors (M = 3): per row re[4], im[4], dre[4], dim[4], the fourth lane 0
    float Pr[4] = {}, Pi[4] = {};
    real H = 0.0f;                            // output filter's hold term
    void compute(double fs, int steps, const FilterSpec& spec)
    {
        N = steps; M = 0;
        const double ts = 1.0 / fs;
        int keep[kMaxM]; double w[kMaxM];
        for (int m = 0; m < spec.M; ++m)
        {
            const cd p = spec.P[m];
            const bool real = std::fabs(p.imag()) <= 1e-9 * std::abs(p);
            bool partner = real;                                  // a complex pole is kept (x2) when its conjugate is there
            if (!real) for (int j = 0; j < spec.M; ++j) partner |= j != m && std::abs(spec.P[j] - std::conj(p)) <= 1e-9 * std::abs(p) && std::abs(spec.R[j] - std::conj(spec.R[m])) <= 1e-9 * (1.0 + std::abs(spec.R[m]));
            if (!partner) { keep[M] = m; w[M++] = 1.0; continue; }  // (no pair: a full term, as the reference has)
            if (real) { keep[M] = m; w[M++] = 1.0; }
            else if (p.imag() > 0.0) { keep[M] = m; w[M++] = 2.0; }
        }
        T.assign((size_t)((N + 1) * M * 4), 0.0);
        cd Pd[kMaxM];
        for (int k = 0; k < M; ++k) { Pd[k] = std::exp(ts * spec.P[keep[k]]); P[k] = cr((real)Pd[k].real(), (real)Pd[k].imag()); }
        std::vector<cd> g((size_t)((N + 1) * M));
        for (int step = 0; step < N; ++step)
        {
            const double d = (double)step / (N - 1);
            for (int k = 0; k < M; ++k)
            {
                const int m = keep[k];
                g[(size_t)(step * M + k)] = w[k] * (spec.input ? ts * spec.R[m] * std::pow(Pd[k], d) : (spec.R[m] / spec.P[m]) * std::pow(Pd[k], 1.0 - d));
            }
        }
        for (int k = 0; k < M; ++k) g[(size_t)(N * M + k)] = g[(size_t)((N - 1) * M + k)];   // guard row
        for (int r = 0; r <= N; ++r)
            for (int k = 0; k < M; ++k)
            {
                const cd a = g[(size_t)(r * M + k)], b = g[(size_t)(std::min(r + 1, N) * M + k)];
                real* t = &T[(size_t)((r * M + k) * 4)];
                t[0] = (real)a.real(); t[1] = (real)a.imag(); t[2] = (real)(b - a).real(); t[3] = (real)(b - a).imag();
            }
        F.clear();
        if (M == 3)
        {
            F.assign((size_t)((N + 1) * 16), 0.0f);
            for (int r = 0; r <= N; ++r)
                for (int k = 0; k < 3; ++k)
                    for (int c = 0; c < 4; ++c) F[(size_t)(r * 16 + c * 4 + k)] = (float)T[(size_t)((r * M + k) * 4 + c)];
            for (int k = 0; k < 3; ++k) { Pr[k] = (float)P[k].real(); Pi[k] = (float)P[k].imag(); }
        }
        cd h = 0.0;
        for (int m = 0; m < spec.M; ++m) h -= spec.R[m] / spec.P[m];
        H = (real)h.real();
    }
};

// Everything a line needs that does not change while it runs: the discretised filters for a sample rate and the
// analogue phase delay / gain tables. One copy per (sample rate, filter pair), shared by every line (there are 24 in
// an instance: 16 cards, the chorus, the delay, the shifters); built on first use in prepare(), never freed.
struct Tables
{
    double fs = 0.0;
    const FilterSpec* in = nullptr;
    const FilterSpec* out = nullptr;
    FilterCoef fin, fout;
    double norm = 1.0;
    static constexpr int kPdN = 2401;          // 0 .. 24 kHz
    static constexpr double kPdStep = 10.0;
    std::vector<double> pd, mag;
    void build(double fs_, const FilterSpec& i, const FilterSpec& o, int interp)
    {
        fs = fs_; in = &i; out = &o;
        fin.compute(fs, interp, i);
        fout.compute(fs, interp, o);
        // DC gain of input filter x output filter: normalise so that the line is unity at low frequencies
        // (signed: if the filter pair inverts, undo it)
        const double dc = (i.transfer(0.0) * o.transfer(0.0)).real();
        norm = std::fabs(dc) > 1e-9 ? 1.0 / dc : 1.0;
        pd.assign(kPdN, 0.0); mag.assign(kPdN, 0.0);
        double prev = 0.0, unwrap = 0.0;
        for (int k = 0; k < kPdN; ++k)
        {
            const double hz = std::max(1.0, k * kPdStep);
            const double ph = std::arg(i.transfer(hz) * o.transfer(hz));
            if (k > 0) { double d = ph - prev; while (d > M_PI) { d -= 2 * M_PI; unwrap -= 2 * M_PI; } while (d < -M_PI) { d += 2 * M_PI; unwrap += 2 * M_PI; } }
            prev = ph;
            if (k == 0) { const double ph0 = std::arg(i.transfer(0.0) * o.transfer(0.0)); unwrap = -ph0; }
            pd[(size_t)k] = -(ph + unwrap) / (2.0 * M_PI * hz);
            mag[(size_t)k] = std::abs(i.transfer(k * kPdStep) * o.transfer(k * kPdStep)) * std::fabs(norm);
        }
        // Strict feedback-loop safety invariant: |H_in(f) * H_out(f)| <= 1.000 everywhere below Nyquist
        // so no chip model or stage count can ever self-oscillate when Feedback < 100 %.
        double peakMag = 1.0;
        const int maxK = std::min(kPdN - 1, (int)(0.48 * fs / kPdStep));
        for (int k = 0; k <= maxK; ++k) peakMag = std::max(peakMag, mag[(size_t)k]);
        if (peakMag > 1.0)
        {
            norm /= peakMag;
            for (int k = 0; k < kPdN; ++k) mag[(size_t)k] /= peakMag;
        }
    }
    static const Tables& get(double fs, const FilterSpec& i, const FilterSpec& o, int interp)
    {
        static std::mutex mx;
        static std::vector<std::unique_ptr<Tables>> cache;
        std::lock_guard<std::mutex> l(mx);
        for (auto& t : cache) if (t->fs == fs && t->in == &i && t->out == &o && t->fin.N == interp && t->scaleKey == 0.0) return *t;
        cache.push_back(std::make_unique<Tables>());
        cache.back()->build(fs, i, o, interp);
        return *cache.back();
    }
    double scaleKey = 0.0;
    int stageKey = -1;
    static const Tables& getScaled(double fs, int chip, int stageBin, int interp)
    {
        const int c = std::clamp(chip, 0, kNumChips - 1);
        const int sb = std::clamp(stageBin, 0, kNumStageBins - 1);
        // Filter poles stay below the cap (below) so every chip x stage table is stable at 44.1 kHz+
        // Cap the filter poles at 0.37 fs (was 0.43: Hi-Fi at 4096 stages sat at ~0.43 fs, too close to Nyquist - the
        // loop's loss per pass then jumped from key to key at 48 kHz, decays -10 .. -65 dB at 2 s on neighbouring notes;
        // smooth at 96 kHz. Eugene 2026-12-13, Hammer Piano: "middle C dies faster than the octaves around it")
        const double maxScale = (0.37 * fs) / j60::kMaxPoleHz;
        const double k = std::clamp(kChipScale[c] * kStageScale[sb], 0.10, maxScale);
        static std::mutex mx;
        static std::vector<std::unique_ptr<Tables>> cache;
        std::lock_guard<std::mutex> l(mx);
        for (auto& t : cache) if (t->fs == fs && t->chipKey == c && t->stageKey == sb && t->fin.N == interp && std::fabs(t->scaleKey - k) < 1e-6) return *t;
        cd rin[5], pin[5], rout[5], pout[5];
        for (int m = 0; m < 5; ++m) { rin[m] = j60::Rin[m] * k; pin[m] = j60::Pin[m] * k; rout[m] = j60::Rout[m] * k; pout[m] = j60::Pout[m] * k; }
        // Residue-balanced pole damping: scales Re(P) smoothly while compensating R by |P_new|/|P_old| so DC and
        // passband balance stay smooth without creating wild resonant humps; Tables::build() enforces max |H(f)| <= 1.0.
        auto dampPair = [&](cd* R, cd* P, int idx1, int idx2, double realScale) {
            for (int idx : { idx1, idx2 })
            {
                const double oldMag = std::abs(P[idx]);
                P[idx] = cd(P[idx].real() * realScale, P[idx].imag());
                const double ratio = oldMag > 1e-9 ? std::abs(P[idx]) / oldMag : 1.0;
                R[idx] *= ratio;
            }
        };
        // Stage-dependent damping (tighter focus in 64..256, exact 1.00 at 1024, progressively wider/smoother up to 4096)
        // combined with per-chip silicon character (zero runaway peaks anywhere):
        //  0 Juno-60: exact Roland MN3009 balanced response (bit-identical at 1024)
        //  1 MN3005:  warm creamy over-damped upper rolloff (silky dark, zero spikiness)
        //  2 SAD1024: punchy Reticon mid-focused presence knee (strictly <= 1.0 peak)
        //  3 Hi-Fi:   open studio passband (the widest scale; no extra pole damping)
        double upperDamp = kStageDamp[sb];
        if (c == kChipMn3005)       upperDamp *= 1.24;
        else if (c == kChipSad1024) upperDamp *= 0.88;
        // (Hi-Fi: no extra damping - its x1.30 widened the top poles' roll-off into the band near Nyquist: the same
        //  key-to-key loss jumps, 2026-12-13)
        if (std::fabs(upperDamp - 1.0) > 1e-6)
        {
            dampPair(rin,  pin,  3, 4, upperDamp);
            dampPair(rout, pout, 3, 4, upperDamp);
        }
        const FilterSpec si{ true, 5, rin, pin }, so{ false, 5, rout, pout };
        cache.push_back(std::make_unique<Tables>());
        cache.back()->scaleKey = k;
        cache.back()->chipKey = c;
        cache.back()->stageKey = sb;
        cache.back()->build(fs, si, so, interp);
        cache.back()->in = nullptr; cache.back()->out = nullptr;
        return *cache.back();
    }
    int chipKey = -1;
};

class Line
{
public:
    static constexpr int kMaxStages = 8192;
    static constexpr int kInterp = 128;

    // maxStages: the longest chain this line will run (the memory is sized for it once, here)
    void prepare(double fs, int stages, const FilterSpec& in = kJ60In, const FilterSpec& out = kJ60Out, int maxStages = kMaxStages)
    {
        fs_ = fs;
        for (int c = 0; c < kNumChips; ++c)
            for (int sb = 0; sb < kNumStageBins; ++sb)
                chipStageTab_[c][sb] = &Tables::getScaled(fs, c, sb, kInterp);
        stageBin_ = kNeutralStageBin;
        chip_ = kChipJ60;
        tab_ = (&in == &kJ60In && &out == &kJ60Out) ? chipStageTab_[kChipJ60][kNeutralStageBin] : &Tables::get(fs, in, out, kInterp);
        cap_ = std::clamp(maxStages, 16, kMaxStages);
        mem_.assign((size_t)cap_, 0.0f);
        ns_ = 0;
        setStages(stages);
        clear();
    }
    // Lock-free, allocation-free chip (and optional resonator stage-fidelity) switch on the audio thread.
    void setChip(int chip) { setChipAndStageBin(chip, kNeutralStageBin); }
    void setChipAndStage(int chip, int stages) { setChipAndStageBin(chip, stageBinOf(stages)); }
    void setChipAndStageBin(int chip, int sb)
    {
        chip = std::clamp(chip, 0, kNumChips - 1);
        sb = std::clamp(sb, 0, kNumStageBins - 1);
        if (chip == chip_ && sb == stageBin_ && tab_ == chipStageTab_[chip][sb]) return;
        if (!chipStageTab_[chip][sb]) return;
        chip_ = chip;
        stageBin_ = sb;
        tab_ = chipStageTab_[chip][sb];
    }
    int chip() const { return chip_; }
    // Authentic BBD clock-whine bleed: 2-phase (phi1/phi2) clock feedthrough that tracks the live BBD clock smoothly.
    //  * At slow clocks (64/128/256 stages, long delays: fClk < 0.44 * fs): unmistakable direct clock whine at fClk
    //    plus subtle phi1/phi2 half-clock mismatch buzz.
    //  * At ultrasonic clocks (1024..8192 stages, fast chorus): sub-harmonic clock-divider rail feedthrough folded by
    //    powers of 2 into the upper presence band (tracks pitch / LFO smoothly, progressively quieter at higher stages).
    //  * Chip personality: SAD1024 grittiest (1.35x), MN3005 warm (1.05x), Juno-60 (1.00x), Hi-Fi cleanest (0.45x).
    float clockBleed(double clock, float amt, float gateScale = 1.0f) const
    {
        if (amt <= 0.0f || clock <= 0.0 || gateScale <= 0.0f) return 0.0f;
        const double fClk = 0.5 * clock * fs_;
        const double maxAud = 0.36 * fs_;
        int divShift = 0;
        double fAud = fClk;
        while (fAud > maxAud && divShift < 8) { fAud *= 0.5; ++divShift; }
        if (fAud < 80.0 || fAud >= 0.44 * fs_) return 0.0f;
        // Stage / clock attenuation: bold at direct slow clocks, progressively subtler as divider octave increases
        const float divGain = (divShift == 0) ? 1.0f : std::pow(0.70f, (float)divShift);
        const float chipGain = chip_ == kChipSad1024 ? 1.35f : chip_ == kChipMn3005 ? 1.05f : chip_ == kChipHiFi ? 0.45f : 1.00f;
        const float nyqTaper = (float)std::clamp((0.44 * fs_ - fAud) / (0.08 * fs_), 0.0, 1.0);
        // Smooth continuous phase from the BBD's own tick counter (ptick_ + pclk_), divided by 2^divShift
        const uint32_t mask = (2u << divShift) - 1u;
        const double ph = ((double)(ptick_ & mask) + pclk_) / (double)(2u << divShift);
        const float w1 = std::sin(6.2831853f * (float)ph);
        // Add subtle 2-phase (phi1/phi2) sub-clock component for authentic hardware BBD buzz
        const uint32_t mask2 = (4u << divShift) - 1u;
        const double ph2 = ((double)(ptick_ & mask2) + pclk_) / (double)(4u << divShift);
        const float w2 = 0.32f * std::sin(6.2831853f * (float)ph2);
        return amt * 0.14f * chipGain * divGain * nyqTaper * gateScale * (w1 + w2);
    }
    void setStages(int ns)
    {
        ns = std::clamp(ns, 16, cap_);
        if (ns == ns_) return;
        ns_ = ns;
        std::fill(mem_.begin(), mem_.end(), 0.0f);
        imem_ = 0;
    }
    // change the length WITHOUT losing what the chain holds (automatic stage switching, a retrigger back to the selected
    // length): the buckets are resampled so the same stretch of signal stays in the chain, in order - the caller moves
    // the clock by the same factor, so the delay (and the ringing note) carries on. Halving averages bucket pairs,
    // doubling holds each bucket twice (a BBD is a sample-and-hold). Power-of-2 ratios only; any other length clears.
    // (It used to cut the ring at the new length: a jump in the middle of the waveform, and growing back read a
    // half-chain of zeroed buckets: a dropout in the ringing note.)
    void resizeKeep(int ns)
    {
        ns = std::clamp(ns, 16, cap_);
        if (ns == ns_) return;
        const int big = std::max(ns, ns_), small = std::min(ns, ns_);
        if (big % small != 0 || (big / small & (big / small - 1)) != 0) { setStages(ns); return; }
        std::rotate(mem_.begin(), mem_.begin() + imem_, mem_.begin() + ns_);   // oldest first
        imem_ = 0;
        while (ns_ > ns) { const int h = ns_ / 2; for (int j = 0; j < h; ++j) mem_[(size_t)j] = 0.5f * (mem_[(size_t)(2 * j)] + mem_[(size_t)(2 * j + 1)]); ns_ = h; }
        while (ns_ < ns) { for (int j = ns_ - 1; j >= 0; --j) mem_[(size_t)(2 * j + 1)] = mem_[(size_t)(2 * j)] = mem_[(size_t)j]; ns_ *= 2; }
    }
    int stages() const { return ns_; }
    void clear()
    {
        std::fill(mem_.begin(), mem_.end(), 0.0f);
        imem_ = 0; pclk_ = 0.0; ptick_ = 0; yold_ = 0.0f;
        for (int m = 0; m < FilterCoef::kMaxM; ++m) { Xin_[m] = 0.0f; XoutMem_[m] = 0.0f; }
        for (int k = 0; k < kMaxTaps; ++k) { tapOld_[k] = 0.0f; for (auto& x : tapMem_[k]) x = 0.0f; }
        for (int m = 0; m < 4; ++m) inR_[m] = inI_[m] = outR_[m] = outI_[m] = 0.0f;
    }

    // the vector path (see BBD_SIMD), with filter states of its own: for lines that never use the taps. Before the first tick
    void setFast(bool on) { fast_ = on; }

    // one audio sample; clock = ticks per sample (Fclk / Fs, a tick = half a BBD clock period)
    float tick(float input, double clock)
    {
#if BBD_SIMD
        if (fast_ && tab_->fin.M == 3 && tab_->fout.M == 3) return runFast(input, clock);
#endif
        // The stock filters reduce to one real pole and two conjugate pairs.
        // Give the compiler fixed loop bounds inside the per-tick interpolation.
        if (tab_->fin.M == 3 && tab_->fout.M == 3) return run<false, 3>(input, clock, nullptr);
        return run<false>(input, clock, nullptr);
    }

    // TAPS along the chain (as the MN3011: outputs after 396, 662, ... of its 3328 stages): tap k reads the bucket k
    // stages from the input, through its own output (reconstruction) filter, as the chain's end has. Set once, read by
    // tickTaps(); tick() ignores them (and stays exactly as it was). A tap beyond the chain reads the chain's end.
    // 12: the delay's six pattern taps plus a lookahead tap a few ms before each (its SWELL detector)
    static constexpr int kMaxTaps = 12;
    void setTaps(const int* stages, int n)
    {
        nTaps_ = std::clamp(n, 0, kMaxTaps);
        for (int k = 0; k < nTaps_; ++k) tapSt_[k] = std::clamp(stages[k], 1, kMaxStages);
    }
    // one audio sample with the taps: returns the chain's end (the same value tick() gives), tapOut[k] = tap k
    float tickTaps(float input, double clock, float* tapOut) { return run<true>(input, clock, tapOut); }

    // |H| of the two filters at hz, normalised to 1 at DC (the loss per pass through the line)
    double filterGain(double hz) const
    {
        const double x = std::max(0.0, hz) / Tables::kPdStep;
        const int i = (int)x;
        if (i >= Tables::kPdN - 1) return tab_->mag[Tables::kPdN - 1];
        const double mu = x - i;
        return tab_->mag[(size_t)i] + mu * (tab_->mag[(size_t)i + 1] - tab_->mag[(size_t)i]);
    }
    // Phase delay (seconds) of the input and output filters together at hz: the part of the loop delay that is
    // not the bucket chain itself (pitch compensation). Phase unwrapped.
    double filterPhaseDelay(double hz) const
    {
        if (hz <= 0.0) return tab_->pd[0];
        const double x = hz / Tables::kPdStep;
        const int i = (int)x;
        if (i >= Tables::kPdN - 1) return tab_->pd[Tables::kPdN - 1];
        const double mu = x - i;
        return tab_->pd[(size_t)i] + mu * (tab_->pd[(size_t)i + 1] - tab_->pd[(size_t)i]);
    }

private:
#if BBD_SIMD
    // run<false, 3>() with the terms side by side: never edit one without the other
    float runFast(float input, double clock)
    {
        const FilterCoef& fi = tab_->fin;
        const FilterCoef& fo = tab_->fout;
        const V4 iR = loadV(inR_), iI = loadV(inI_);
        V4 aR = {}, aI = {};
        if (clock > 0.0)
        {
            const double pold = pclk_;
            pclk_ += clock;
            const int ticks = (int)pclk_;
            pclk_ -= ticks;
            const double inv = 1.0 / clock, rows = (double)(fi.N - 1);
            const double row0 = (1.0 - pold) * inv * rows, rowStep = inv * rows;
            const float* const Fi = fi.F.data(); const float* const Fo = fo.F.data();
            float* const mem = mem_.data();
            const int ns = ns_; int at = imem_; float old = (float)yold_;
            auto rowOf = [&](int t, float& mu)
            {
                double row = row0 + t * rowStep;
                if (row >= rows) row -= rows;
                const int r = (int)row;
                mu = (float)(row - r);
                return r;
            };
            auto write = [&](int t)
            {
                float mu; const float* g = Fi + 16 * rowOf(t, mu);
                const V4 s = (loadV(g) + mu * loadV(g + 8)) * iR - (loadV(g + 4) + mu * loadV(g + 12)) * iI;
                mem[at] = s[0] + s[1] + s[2];
                at = at + 1 < ns ? at + 1 : 0;
            };
            auto read = [&](int t)
            {
                float mu; const float* g = Fo + 16 * rowOf(t, mu);
                const float y = mem[at], delta = y - old;
                old = y;
                aR += (loadV(g) + mu * loadV(g + 8)) * delta; aI += (loadV(g + 4) + mu * loadV(g + 12)) * delta;
            };
            int t = 0;
            if (ticks > 0 && (ptick_ & 1u)) read(t++);
            for (; t + 1 < ticks; t += 2) { write(t); read(t + 1); }
            if (t < ticks) write(t++);
            ptick_ += (unsigned)ticks;
            imem_ = at; yold_ = (real)old;
        }
        const V4 pr = loadV(fi.Pr), pi = loadV(fi.Pi), qr = loadV(fo.Pr), qi = loadV(fo.Pi);
        storeV(inR_, pr * iR - pi * iI + input); storeV(inI_, pr * iI + pi * iR);
        const V4 oR = loadV(outR_), oI = loadV(outI_);
        const V4 nR = qr * oR - qi * oI + aR;
        storeV(outR_, nR); storeV(outI_, qr * oI + qi * oR + aI);
        return ((float)fo.H * (float)yold_ + nR[0] + nR[1] + nR[2]) * (float)tab_->norm;
    }
#endif

    // The hot loop. Per tick only the real part of each term is formed (the input filter's sum is real; the output
    // filter's states are complex but driven by a real step): see FilterCoef
    template <bool kTaps, int Terms = 0>
    float run(float input, double clock, float* tapOut)
    {
        const FilterCoef& fi = tab_->fin;
        const FilterCoef& fo = tab_->fout;
        const int Min = Terms ? Terms : fi.M, Mout = Terms ? Terms : fo.M;
        const int M4i = 4 * Min, M4o = 4 * Mout;
        real xr[FilterCoef::kMaxM] = {}, xi[FilterCoef::kMaxM] = {};          // this sample's output-filter input
        real tr[kTaps ? kMaxTaps : 1][FilterCoef::kMaxM] = {}, ti[kTaps ? kMaxTaps : 1][FilterCoef::kMaxM] = {};
        if (clock > 0.0)
        {
            const double pold = pclk_;
            pclk_ += clock;
            const int ticks = (int)pclk_;
            pclk_ -= ticks;
            const double inv = 1.0 / clock;
            const double rows = (double)(fi.N - 1);
            // the fraction of this sample at which tick t falls, as a table row (d is in (0, 1]: 1 wraps to 0)
            const double row0 = (1.0 - pold) * inv * rows, rowStep = inv * rows;
            auto rowOf = [&](int t, real& mu)
            {
                double row = row0 + t * rowStep;
                if (row >= rows) row -= rows;
                const int r = (int)row;
                mu = (real)(row - r);
                return r;
            };
            // write: the input filter's output, sampled into the bucket
            auto write = [&](int t)
            {
                real mu; const int r = rowOf(t, mu);
                const real* g = &fi.T[(size_t)(r * M4i)];
                real s = 0.0f;
                for (int m = 0; m < Min; ++m, g += 4)
                    s += (g[0] + mu * g[2]) * Xin_[m].real() - (g[1] + mu * g[3]) * Xin_[m].imag();
                mem_[(size_t)imem_] = (float)s;
                imem_ = imem_ + 1 < ns_ ? imem_ + 1 : 0;
            };
            // read: the oldest bucket, a step into the output filter
            auto read = [&](int t)
            {
                real mu; const int r = rowOf(t, mu);
                const real* g = &fo.T[(size_t)(r * M4o)];
                real gr[FilterCoef::kMaxM], gi[FilterCoef::kMaxM];
                for (int m = 0; m < Mout; ++m, g += 4) { gr[m] = g[0] + mu * g[2]; gi[m] = g[1] + mu * g[3]; }
                const real y = mem_[(size_t)imem_];
                const real delta = y - yold_;
                yold_ = y;
                for (int m = 0; m < Mout; ++m) { xr[m] += gr[m] * delta; xi[m] += gi[m] * delta; }
                if constexpr (kTaps)
                    for (int k = 0; k < nTaps_; ++k)
                    {   // imem_ is the oldest bucket (written ns_ writes ago); k stages = written k writes ago
                        int at = imem_ - std::min(tapSt_[k], ns_);
                        if (at < 0) at += ns_;
                        const real yt = mem_[(size_t)at];
                        const real dt = yt - tapOld_[k];
                        tapOld_[k] = yt;
                        for (int m = 0; m < Mout; ++m) { tr[k][m] += gr[m] * dt; ti[k][m] += gi[m] * dt; }
                    }
            };
            // ticks alternate write / read: in pairs, without a test per tick
            int t = 0;
            if (ticks > 0 && (ptick_ & 1u)) read(t++);
            for (; t + 1 < ticks; t += 2) { write(t); read(t + 1); }
            if (t < ticks) write(t++);
            ptick_ += (unsigned)ticks;
        }
        for (int m = 0; m < Min; ++m) Xin_[m] = fi.P[m] * Xin_[m] + cr(input);
        real y = fo.H * yold_;
        for (int m = 0; m < Mout; ++m) { XoutMem_[m] = fo.P[m] * XoutMem_[m] + cr(xr[m], xi[m]); y += XoutMem_[m].real(); }
        if constexpr (kTaps)
            for (int k = 0; k < nTaps_; ++k)
            {
                real yt = fo.H * tapOld_[k];
                for (int m = 0; m < Mout; ++m) { tapMem_[k][m] = fo.P[m] * tapMem_[k][m] + cr(tr[k][m], ti[k][m]); yt += tapMem_[k][m].real(); }
                tapOut[k] = (float)(yt * (real)tab_->norm);
            }
        return (float)(y * (real)tab_->norm);
    }

    const Tables* tab_ = nullptr;
    const Tables* chipStageTab_[kNumChips][kNumStageBins] = {};
    double fs_ = 48000.0;
    int chip_ = kChipJ60, stageBin_ = kNeutralStageBin;
    std::vector<float> mem_;
    int cap_ = kMaxStages, ns_ = 0, imem_ = 0;
    double pclk_ = 0.0;
    real yold_ = 0.0f;
    unsigned ptick_ = 0;
    cr Xin_[FilterCoef::kMaxM] = {}, XoutMem_[FilterCoef::kMaxM] = {};
    bool fast_ = false;
    float inR_[4] = {}, inI_[4] = {}, outR_[4] = {}, outI_[4] = {};      // (runFast's filter states)
    int nTaps_ = 0, tapSt_[kMaxTaps] = {};
    real tapOld_[kMaxTaps] = {};
    cr tapMem_[kMaxTaps][FilterCoef::kMaxM] = {};
};

} // namespace bbd
