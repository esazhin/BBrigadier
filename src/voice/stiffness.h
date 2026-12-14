// stiffness.h - STIFFNESS: the in-loop allpass coefficient table (piano-like stretched partials)
// (split out of voice.h, 2026-12-13: verbatim)
// SPDX-License-Identifier: MIT
#pragma once
#include "settings.h"
#include <complex>
#include <memory>
#include <mutex>

namespace excite {


// STIFFNESS (2026-12-13): the in-loop allpass coefficient per resonator note and knob position, so the partials stretch
// like a piano's: inharmonicity B (f_n = n f0 sqrt(1 + B n^2)) = kStiffMax s^2 x Bpiano(note), i.e. 50 % = a piano
// (Eugene's reference recording: B ~8e-5 at C2, 1e-4 C3, 2.3e-4 C4, 1e-3 C5, 2e-3 C6), 100 % = 4x (bells / metal).
// Built once per sample rate (shared, never freed) by solving the loop's phase for partials 1..8 and bisecting the
// coefficient; the runtime only interpolates.
struct StiffTable
{
    static constexpr int kSteps = 16, kN = 4;                    // knob grid, allpass sections
    static constexpr double kStiffMax = 4.0;
    double fs = 0.0;
    float a[128][kSteps + 1] = {};
    static double bPiano(double note) { return std::pow(10.0, -4.1 + 1.4 * std::clamp((note - 36.0) / 48.0, 0.0, 1.25)); }
    // the loop's B for coefficient a at f0: total phase w D0 + kN phi(w) = 2 pi n, D0 chosen so n = 1 lands on f0
    static double bOf(double a, double f0, double fs)
    {
        auto phi = [a](double w) { const std::complex<double> z = std::exp(std::complex<double>(0.0, -w)); return -std::arg((a + z) / (1.0 + a * z)); };
        const double w0 = 2.0 * M_PI * f0 / fs, D0 = (2.0 * M_PI - kN * phi(w0)) / w0;
        if (D0 <= 0.0) return 1.0;
        double sx = 0, sy = 0, sxx = 0, sxy = 0; int cnt = 0;
        for (int n = 2; n <= 8; ++n)
        {
            double lo = 0.0, hi = M_PI;
            if (hi * D0 + kN * phi(hi - 1e-9) < 2.0 * M_PI * n) break;
            for (int it = 0; it < 40; ++it) { const double m = 0.5 * (lo + hi); (m * D0 + kN * phi(m) < 2.0 * M_PI * n ? lo : hi) = m; }
            const double r = 0.5 * (lo + hi) / (n * w0), y = r * r - 1.0, x = (double)n * n;
            sx += x; sy += y; sxx += x * x; sxy += x * y; ++cnt;
        }
        if (cnt < 2) return 0.0;
        return (cnt * sxy - sx * sy) / (cnt * sxx - sx * sx);
    }
    void build(double rate)
    {
        fs = rate;
        for (int note = 0; note < 128; ++note)
        {
            const double f0 = 440.0 * std::pow(2.0, (note - 69) / 12.0);
            for (int k = 0; k <= kSteps; ++k)
            {
                const double sk = (double)k / kSteps, want = kStiffMax * sk * sk * bPiano(note);
                if (k == 0) { a[note][k] = 0.0f; continue; }
                double lo = -0.995, hi = 0.0;                         // more negative = more stretch
                if (bOf(lo, f0, fs) < want) { a[note][k] = (float)lo; continue; }
                for (int it = 0; it < 30; ++it) { const double m = 0.5 * (lo + hi); (bOf(m, f0, fs) < want ? hi : lo) = m; }
                a[note][k] = (float)(0.5 * (lo + hi));
            }
        }
    }
    static const StiffTable& get(double rate)
    {
        static std::mutex mx;
        static std::vector<std::unique_ptr<StiffTable>> cache;
        std::lock_guard<std::mutex> l(mx);
        for (auto& t : cache) if (t->fs == rate) return *t;
        cache.push_back(std::make_unique<StiffTable>());
        cache.back()->build(rate);
        return *cache.back();
    }
    double coef(double note, double s) const
    {
        const double n = std::clamp(note, 0.0, 127.0), k = std::clamp(s, 0.0, 1.0) * kSteps;
        const int n0 = std::min((int)n, 126), k0 = std::min((int)k, kSteps - 1);
        const double fn = n - n0, fk = k - k0;
        const double a0 = a[n0][k0] + fk * (a[n0][k0 + 1] - a[n0][k0]), a1 = a[n0 + 1][k0] + fk * (a[n0 + 1][k0 + 1] - a[n0 + 1][k0]);
        return a0 + fn * (a1 - a0);
    }
};

} // namespace excite
