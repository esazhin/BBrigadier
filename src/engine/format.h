// engine/format.h - ExciteBBD: value text for the host / editor / MPC screen
// Included by ExciteBBD.cpp after the class (one translation unit: the MPC build compiles src/*.cpp only).
// SPDX-License-Identifier: MIT
#pragma once

inline bool ExciteBBD::formatValue(int index, float v, std::string& out)
{
    char b[32];
    if (index == kSplit) { out = noteName((int)std::lround(v)); return true; }
    const int lp = index < 2 * kLaneParams ? index % kLaneParams : -1;
    if (lp == kHamHard || lp == kHamMass || lp == kHam2Hard || lp == kHam2Mass)
    {   // HAMMER dials show what the hammer is (Eugene): tip material / weight, then the value
        static const char* const tip[] = { "Felt", "Felt/Wood", "Wood", "Plastic", "Steel" };
        static const char* const wt[] = { "Light", "Mallet", "Hammer", "Sledge", "Forge", "Press" };
        const bool hard = lp == kHamHard || lp == kHam2Hard;
        const int z = hard ? std::min(4, (int)(v / 20.0f)) : std::min(5, (int)(v / 16.67f));
        std::snprintf(b, sizeof b, "%s %d", hard ? tip[z] : wt[z], (int)std::lround(v)); out = b;
        return true;
    }
    if (index == kCaV1 || index == kCaV2 || index == kCaV3)
    {   // (the host's value comes back as -0.0 just below the middle: show "0 st", never "-0 st")
        const int st = (int)std::lround(v);
        if (st == 0) out = "0 st"; else { std::snprintf(b, sizeof b, "%+d st", st); out = b; }
        return true;
    }
    if (index < 2 * kLaneParams && (index % kLaneParams == kSmpLen || index % kLaneParams == kSmp2Len) && v >= 1999.5f)
    {   out = "Full"; return true; }   // SAMPLE LENGTH at the top: to the end of the file
    if ((lp == kFmRel || lp == kFm2Rel) && v >= 7999.0f) { out = "Hold"; return true; }   // FM RELEASE at the top: no release
    if (index == kSplitFade)
    {
        const int n = (int)std::lround(v);
        if (n <= 0) out = "Off"; else { std::snprintf(b, sizeof b, "%d st", n); out = b; }
        return true;
    }
    if (index == kDlSwell)
    {
        const float ms = swellMs(v);
        if (ms <= 0.0f) out = "Off"; else if (ms >= 1000.0f) { std::snprintf(b, sizeof b, "%.2f s", ms / 1000.0f); out = b; } else { std::snprintf(b, sizeof b, "%.0f ms", ms); out = b; }
        return true;
    }
    if (index == kDlRamp)
    {   // semitones per repeat
        if (std::fabs(v) < 0.05f) out = "0 st"; else { std::snprintf(b, sizeof b, "%+.1f st", v); out = b; }
        return true;
    }
    if (index == kDlDuckRel)
    {
        if (v >= 1000.0f) std::snprintf(b, sizeof b, "%.2f s", v / 1000.0f); else std::snprintf(b, sizeof b, "%.0f ms", v);
        out = b; return true;
    }
    if (index == kChLow || index == kChHigh || index == kDlLow || index == kDlHigh)
    {
        if (v >= 1000.0f) std::snprintf(b, sizeof b, "%.1f kHz", v / 1000.0f); else std::snprintf(b, sizeof b, "%.0f Hz", v);
        if ((index == kChLow || index == kDlLow) && v <= 20.5f) std::snprintf(b, sizeof b, "Off");
        if ((index == kChHigh || index == kDlHigh) && v >= 19900.0f) std::snprintf(b, sizeof b, "Off");
        out = b; return true;
    }
    if (index >= 2 * kLaneParams) return false;
    const int lk = index % kLaneParams;
    if (lk == kTubeBass || lk == kTubeMid || lk == kTubeTreble)
    {
        if (std::fabs(v) < 0.05f) out = "0.0 dB"; else { std::snprintf(b, sizeof b, "%+.1f dB", v); out = b; }
        return true;
    }
    if (lk == kPreDrive || lk == kAmpDrive)
    {
        if (v < 0.5f) out = "Off"; else { std::snprintf(b, sizeof b, "%.0f %%", v); out = b; }
        return true;
    }
    if (lk == kExcExt)
    {   // 0..50 %: the input added; 50..100 %: the oscillator fading out (100 % = the input only)
        if (v <= 0.0f) out = "Off";
        else if (v <= 50.0f) { std::snprintf(b, sizeof b, "%.0f %%", v); out = b; }
        else if (v >= 99.5f) out = "Input only";
        else { std::snprintf(b, sizeof b, "Osc %.0f %%", 200.0f - 2.0f * v); out = b; }
        return true;
    }
    if (index < 2 * kLaneParams && (index % kLaneParams == kSendCh || index % kLaneParams == kSendDl))
    {
        if (v <= 0.0f) out = "Off"; else { std::snprintf(b, sizeof b, "%.1f dB", 20.0f * std::log10(sendGain(v))); out = b; }
        return true;
    }
    if (index % kLaneParams == fp(0, excite::kFMode) || index % kLaneParams == fp(1, excite::kFMode) || index % kLaneParams == fp(2, excite::kFMode))
    {
        static const char* n[] = { "LP", "BP", "HP" };
        const int s = std::min((int)(v / 50.0f), 1); const float f = (v - 50.0f * s) / 50.0f;
        if (f < 0.02f) out = n[s]; else if (f > 0.98f) out = n[s + 1];
        else { std::snprintf(b, sizeof b, "%s>%s %d%%", n[s], n[s + 1], (int)std::lround(f * 100)); out = b; }
        return true;
    }
    if (index % kLaneParams >= kMod0 && index % kLaneParams < kModEnd && (index % kLaneParams - kMod0) % 3 == 1)      // a routing's target: its name
    {
        const int t = (int)std::lround(v);
        out = t < 0 || t >= kLaneParams ? "-" : param(t).name.substr(2);                                   // lane A's name without "A "
        return true;
    }
    switch (index % kLaneParams)
    {
        case kExWarp: case kExFold: case kEx2Warp: case kEx2Fold:
            if (v <= 0.0f) out = "Off"; else { std::snprintf(b, sizeof b, v < 1.0f ? "%.1f %%" : "%.0f %%", v); out = b; }
            return true;
        case kExSync: case kEx2Sync:
        {   // with the ratio the oscillator runs at (x1 .. x8 the note, exponential)
            if (v <= 0.0f) { out = "Off"; return true; }
            std::snprintf(b, sizeof b, "%.0f%% x%.2g", v, std::exp2(0.03f * v));
            if (v >= 99.95f) std::snprintf(b, sizeof b, "100%% x8");
            out = b; return true;
        }
        case kExcShape: case kEx2Shape:
        {
            static const char* n[] = { "Sine", "Tri", "Saw", "Square" };
            const int s = (int)v; const float f = v - s;
            if (f < 0.02f || s >= 3) std::snprintf(b, sizeof b, "%s", n[std::min(s, 3)]);
            else std::snprintf(b, sizeof b, "%s>%s %d%%", n[s], n[s + 1], (int)std::lround(f * 100));
            out = b; return true;
        }
        case kNoiseRate: case kEx2NoiseRate: case kInCut: case kFbCut: case fp(0, excite::kFCut): case fp(1, excite::kFCut): case fp(2, excite::kFCut):
            if (v >= 1000.0f) std::snprintf(b, sizeof b, "%.1f kHz", v / 1000.0f); else std::snprintf(b, sizeof b, "%.0f Hz", v);
            if ((index % kLaneParams == kNoiseRate || index % kLaneParams == kEx2NoiseRate) && v >= 47000.0f) std::snprintf(b, sizeof b, "White");
            out = b; return true;
        case kEnvAttack: case kEnvDecay: case kEnvRelease: case kEnvDelay: case kGlide:
        case kEnv2Attack: case kEnv2Decay: case kEnv2Release: case kEnv2Delay:
        case fp(0, excite::kFDly): case fp(0, excite::kFAtt): case fp(0, excite::kFDec): case fp(0, excite::kFRel):
        case fp(1, excite::kFDly): case fp(1, excite::kFAtt): case fp(1, excite::kFDec): case fp(1, excite::kFRel): case kAtRamp:
        case fp(2, excite::kFDly): case fp(2, excite::kFAtt): case fp(2, excite::kFDec): case fp(2, excite::kFRel):
        case kAmpDelay: case kAmpAttack: case kAmpDecay: case kAmpRelease:
            if (v >= 1000.0f) std::snprintf(b, sizeof b, "%.2f s", v / 1000.0f);
            else std::snprintf(b, sizeof b, v < 1.0f ? "%.2f ms" : (v < 10.0f ? "%.1f ms" : "%.0f ms"), v);
            out = b; return true;
        case kRelDamp:
        {   // the decay after note off (T60), as the voice computes it
            if (v < 0.05f) { out = "Off"; return true; }
            const float t = 4.0f * std::pow(0.01f, v * 0.01f);
            if (t >= 1.0f) std::snprintf(b, sizeof b, "%.1f s", t); else std::snprintf(b, sizeof b, "%.0f ms", t * 1000.0f);
            out = b; return true;
        }
        case kFeedback:
        {
            // with the decay time at C3 (what every note gets with FB TRACK 100 %)
            const float g = excite::feedbackGain(v);
            if (v >= 100.05f) std::snprintf(b, sizeof b, "%.1f%% osc", v);
            else if (v >= 99.95f) std::snprintf(b, sizeof b, "100%% hold");
            else
            {
                const float t60 = g > 0.0f ? -3.0f / (std::log10(g) * (float)excite::kRefHz) : 0.0f;
                if (t60 >= 60.0f) std::snprintf(b, sizeof b, "%.1f%% >1min", v);
                else if (t60 >= 10.0f) std::snprintf(b, sizeof b, "%.0f%% %.0fs", v, t60);
                else if (t60 >= 1.0f) std::snprintf(b, sizeof b, "%.0f%% %.1fs", v, t60);
                else std::snprintf(b, sizeof b, "%.0f%% %.0fms", v, t60 * 1000.0f);
            }
            out = b; return true;
        }
        case kPan:
            if (std::fabs(v) < 0.5f) std::snprintf(b, sizeof b, "C"); else std::snprintf(b, sizeof b, "%s%.0f", v < 0 ? "L" : "R", std::fabs(v));
            out = b; return true;
        case kVoices:
            if (v < 0.5f) out = "Off"; else if (v < 1.5f) out = "Mono"; else { std::snprintf(b, sizeof b, "%d", (int)std::lround(v)); out = b; }
            return true;
        default: return false;
    }
}

inline std::string ExciteBBD::noteName(int n)
{
    static const char* k[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    char b[16]; std::snprintf(b, sizeof b, "%s%d", k[((n % 12) + 12) % 12], n / 12 - 2);   // 60 = C3
    return b;
}
