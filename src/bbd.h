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
#include <complex>
#include <memory>
#include <mutex>
#include <vector>

namespace bbd {

using cd = std::complex<double>;
// the running filters' precision (tables are built in double, then stored in this). double = the reference sound;
// float measured -66..-87 dB from it on every factory preset (inaudible) and no faster on x86 (scalar): it is there
// for the ARM builds, where float SIMD may pay off - switch with -DBBD_REAL=float once measured on the MPC
#ifndef BBD_REAL
#define BBD_REAL double
#endif
using real = BBD_REAL;
using cr = std::complex<real>;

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

// Juno-60 chorus BBD filters (values from the reference implementation)
namespace j60 {
inline constexpr cd Rin[5] = { { 251589, 0 }, { -130428, -4165 }, { -130428, 4165 }, { 4634, -22873 }, { 4634, 22873 } };
inline constexpr cd Pin[5] = { { -46580, 0 }, { -55482, 25082 }, { -55482, -25082 }, { -26292, -59437 }, { -26292, 59437 } };
inline constexpr cd Rout[5] = { { 5092, 0 }, { 11256, -99566 }, { 11256, 99566 }, { -13802, -24606 }, { -13802, 24606 } };
inline constexpr cd Pout[5] = { { -176261, 0 }, { -51468, 21437 }, { -51468, -21437 }, { -26276, -59699 }, { -26276, 59699 } };
}
inline const FilterSpec kJ60In { true, 5, j60::Rin, j60::Pin };
inline const FilterSpec kJ60Out { false, 5, j60::Rout, j60::Pout };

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
    }
    static const Tables& get(double fs, const FilterSpec& i, const FilterSpec& o, int interp)
    {
        static std::mutex mx;
        static std::vector<std::unique_ptr<Tables>> cache;
        std::lock_guard<std::mutex> l(mx);
        for (auto& t : cache) if (t->fs == fs && t->in == &i && t->out == &o && t->fin.N == interp) return *t;
        cache.push_back(std::make_unique<Tables>());
        cache.back()->build(fs, i, o, interp);
        return *cache.back();
    }
};

class Line
{
public:
    static constexpr int kMaxStages = 4096;
    static constexpr int kInterp = 128;

    // maxStages: the longest chain this line will run (the memory is sized for it once, here)
    void prepare(double fs, int stages, const FilterSpec& in = kJ60In, const FilterSpec& out = kJ60Out, int maxStages = kMaxStages)
    {
        tab_ = &Tables::get(fs, in, out, kInterp);
        cap_ = std::clamp(maxStages, 16, kMaxStages);
        mem_.assign((size_t)cap_, 0.0f);
        ns_ = 0;
        setStages(stages);
        clear();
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
    }

    // one audio sample; clock = ticks per sample (Fclk / Fs, a tick = half a BBD clock period)
    float tick(float input, double clock) { return run<false>(input, clock, nullptr); }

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
    // The hot loop. Per tick only the real part of each term is formed (the input filter's sum is real; the output
    // filter's states are complex but driven by a real step): see FilterCoef
    template <bool kTaps>
    float run(float input, double clock, float* tapOut)
    {
        const FilterCoef& fi = tab_->fin;
        const FilterCoef& fo = tab_->fout;
        const int Min = fi.M, Mout = fo.M, M4i = 4 * Min, M4o = 4 * Mout;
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
    std::vector<float> mem_;
    int cap_ = kMaxStages, ns_ = 0, imem_ = 0;
    double pclk_ = 0.0;
    real yold_ = 0.0f;
    unsigned ptick_ = 0;
    cr Xin_[FilterCoef::kMaxM] = {}, XoutMem_[FilterCoef::kMaxM] = {};
    int nTaps_ = 0, tapSt_[kMaxTaps] = {};
    real tapOld_[kMaxTaps] = {};
    cr tapMem_[kMaxTaps][FilterCoef::kMaxM] = {};
};

} // namespace bbd
