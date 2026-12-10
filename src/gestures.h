// gestures.h - CAULDRON mode GESTURES: each mode is a time table (a "wavetable" read as a timeline) whose channels
// drive the grain generator (bubble density, size, stereo width), a brightness filter and the level. Two tables per
// mode, GENTLE and HEAVY; FLAME blends them. MOTION stretches time.
//
// Taken from real recordings (analysis: 50 ms frames, mid loudness, spectral centroid, side / mid width; each wave
// arrival found on its loudness rise and the arrivals averaged on their onset; tools in the 2026-12-09 session):
//  TIDE gentle: "On a pebble beach", earthcalling, Wikimedia Commons, public domain. 10 arrivals ~3.5 s apart: a soft
//    rise (+6 dB at 0.7 s), then the BACKWASH rattling the pebbles is the loudest (+9.5 dB at 2 s, many small bright
//    impacts), wide throughout (0.6 .. 0.8).
//  TIDE heavy: "Oceanwavescrushing", Luftrum, Wikimedia Commons, CC BY 3.0 (credit in releases). 26 arrivals every
//    ~3.8 s (2.8 .. 5.1): a 0.4 s build, the crest at 1.0 s (+8 dB, a bit darker, NARROW 0.61 -> 0.42), a slow wash that
//    widens (0.55) and brightens, a second smaller surge ~3.5 s.
// Sizes / brightness are scaled for the effect (the recordings give their direction, the amounts are musical).
#pragma once
#include <algorithm>
#include <cmath>

namespace excite {

struct GesturePt { float t, levelDb, dens, size, bright, width; };   // seconds; dB; x rate; x size; octaves; 0..1+
struct Gesture { const GesturePt* p; int n; float length; };

inline constexpr GesturePt kTideGentle[] = {
    // t     level  dens  size  bright width
    { 0.0f,  -3.0f, 0.6f, 1.0f,  0.0f, 0.63f },
    { 0.4f,   3.4f, 1.2f, 1.2f, -0.2f, 0.61f },
    { 0.7f,   5.8f, 1.6f, 1.3f, -0.3f, 0.50f },   // the wave arrives
    { 1.0f,   4.0f, 1.4f, 1.0f,  0.0f, 0.74f },
    { 1.5f,   3.6f, 2.0f, 0.6f,  0.4f, 0.80f },
    { 2.0f,   9.5f, 5.0f, 0.3f,  1.0f, 0.85f },   // the backwash: a dense rattle of tiny bright bubbles, wide
    { 2.5f,   5.8f, 3.0f, 0.35f, 0.8f, 0.75f },
    { 3.5f,   2.0f, 1.2f, 0.6f,  0.3f, 0.66f },
};
inline constexpr GesturePt kTideHeavy[] = {
    { 0.0f,  -6.0f, 0.4f, 1.0f,  0.0f, 0.61f },
    { 0.4f,   3.2f, 1.5f, 2.0f, -0.5f, 0.47f },   // the build
    { 0.7f,   6.6f, 2.5f, 3.0f, -1.0f, 0.42f },
    { 1.0f,   8.0f, 3.0f, 3.5f, -1.2f, 0.42f },   // the crest: big, low, dark bubbles, narrow
    { 1.5f,   6.5f, 3.5f, 1.5f, -0.3f, 0.50f },
    { 2.0f,   3.5f, 3.0f, 0.8f,  0.3f, 0.56f },   // the wash: spreading, smaller, brighter
    { 2.5f,   2.3f, 2.5f, 0.6f,  0.5f, 0.60f },
    { 3.5f,   5.5f, 3.0f, 1.2f,  0.0f, 0.48f },   // a second, smaller surge
    { 4.5f,   0.0f, 1.2f, 0.7f,  0.4f, 0.62f },
};
inline constexpr Gesture kTideGesture[2] = { { kTideGentle, 8, 3.5f }, { kTideHeavy, 9, 3.8f } };

inline GesturePt gestureAt(const Gesture& g, float t)
{
    const GesturePt* p = g.p;
    if (t <= p[0].t) return p[0];
    for (int i = 1; i < g.n; ++i)
        if (t < p[i].t)
        {
            const float u = (t - p[i - 1].t) / (p[i].t - p[i - 1].t);
            auto L = [u](float a, float b) { return a + u * (b - a); };
            const GesturePt& a = p[i - 1]; const GesturePt& b = p[i];
            return { t, L(a.levelDb, b.levelDb), L(a.dens, b.dens), L(a.size, b.size), L(a.bright, b.bright), L(a.width, b.width) };
        }
    // after the last point: glide back to the first (the loop closes over the rest of the length)
    const GesturePt& a = p[g.n - 1]; const GesturePt& b = p[0];
    const float u = std::clamp((t - a.t) / std::max(0.05f, g.length - a.t), 0.0f, 1.0f);
    auto L = [u](float x, float y) { return x + u * (y - x); };
    return { t, L(a.levelDb, b.levelDb), L(a.dens, b.dens), L(a.size, b.size), L(a.bright, b.bright), L(a.width, b.width) };
}

} // namespace excite
