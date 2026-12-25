// voice/spill.h - SPILL: the resonator's bucket chain folded on itself like a hairpin; at three places the charge going
// down spills into the charge coming back, and the other way round (bbd::Line::setSpill does the exchange, one lossless
// rotation per place and BBD clock). The echoes inside the chain push the overtones off the harmonic series towards a
// struck bar's (Eugene 2026-12-24, his name). This file: its TUNING and SPILL LEVEL.
//  * All-pass: |H| = 1 at every frequency, so the loop's gain is untouched (no new way to run away). Its phase lag has a
//    closed, unwrapped form that rises monotonically: one root = the LOWEST resonance = the note. (A first version that
//    took the principal value locked onto other modes: tones below the note.)
//  * SPILL LEVEL lifts what lies above the note (a notch at f0 leaves the note alone), after the loop.
// SPDX-License-Identifier: MIT
#pragma once
#include "bbd.h"
#include <algorithm>
#include <cmath>

namespace excite {

struct SpillTune
{
    static constexpr double kTop = 0.84;                     // rad per place at 100 % (above ~0.85 the clock has to run away)
    // the chain's phase lag at wc (rad per BBD clock) and its slope (= the group delay, in clocks)
    static double lag(const bbd::Line& l, double wc, double& slope)
    {
        const int J = bbd::Line::kSeams;
        const int* p = l.seams();
        double x = wc * (l.stages() - 1 - 2 * p[J - 1]), d = l.stages() - 1 - 2 * p[J - 1];
        for (int j = J - 1; j >= 0; --j)
        {
            const double s = l.seamSin(j), c = std::cos(x), n = std::sin(x);
            d *= (1.0 - s * s) / (1.0 + 2.0 * s * c + s * s);
            x -= 2.0 * std::atan2(s * n, 1.0 + s * c);
            const int q = 2 * (p[j] - (j ? p[j - 1] : 0));
            x += wc * q; d += q;
        }
        slope = d + 1.0;
        return x + wc;
    }
    // the BBD clock (rad per clock) at which the chain lags by `target` rad; also its group delay there (clocks)
    static double solve(const bbd::Line& l, double target, double& gd)
    {
        double lo = 0.0, hi = M_PI, w = std::min(target / l.stages(), 3.0);
        for (int it = 0; it < 40; ++it)
        {
            const double f = lag(l, w, gd) - target;
            (f < 0.0 ? lo : hi) = w;
            double nw = w - f / gd;
            if (!(nw > lo && nw < hi)) nw = 0.5 * (lo + hi);
            const bool done = std::fabs(nw - w) < 1e-9 * w;
            w = nw;
            if (done) break;
        }
        return w;
    }
};

class SpillLevel
{
public:
    void reset() { s1_ = s2_ = g_ = gT_ = 0.0f; fresh_ = true; }
    void control(float gain, double f0, double sr)           // gain: what is added of everything above the note (0 = off)
    {
        gT_ = gain; if (fresh_) { g_ = gain; fresh_ = false; }    // (a new note: at once)
        k_ = (float)(1.0 / (0.005 * sr));
        const double w = 2.0 * M_PI * std::min(f0, 0.45 * sr) / sr, al = std::sin(w) / 3.0;        // notch, Q 1.5
        n0_ = (float)(1.0 / (1.0 + al)); n1_ = (float)(-2.0 * std::cos(w) / (1.0 + al)); n2_ = (float)((1.0 - al) / (1.0 + al));
    }
    float tick(float x)
    {
        g_ += k_ * (gT_ - g_);
        const float o = n0_ * x + s1_; s1_ = n1_ * (x - o) + s2_; s2_ = n0_ * x - n2_ * o;
        return g_ * o;
    }
private:
    float n0_ = 1, n1_ = 0, n2_ = 0, s1_ = 0, s2_ = 0, g_ = 0, gT_ = 0, k_ = 0.004f;
    bool fresh_ = true;
};

} // namespace excite
