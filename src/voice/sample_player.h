// voice/sample_player.h - SAMPLE exciter (2026-12-13, Eugene's design: "EXT IN with pre-loaded samples"): a WAV file
// from the sample folder (Content/Samples, see presetfile::findSampleFolder) as an exciter's source, mixed into the
// exciter BEFORE its envelope, filter and grain - so it is shaped like the oscillator it replaces.
// The bank is read once per process (all instances share it, read-only afterwards); the FILE parameter is a choice
// list of its names, built in the constructor. A file is mono (channels averaged), at most kMaxSeconds long.
// SPDX-License-Identifier: MIT
#pragma once

#include "settings.h"
#include "../preset_file.h"
#include "dsp/wav.h"

#include <mutex>
#include <string>
#include <vector>

namespace excite {

struct SampleData { std::string name; double sr = 48000.0; float root = 60.0f; std::vector<float> x; };

struct SampleBank
{
    static constexpr int kMaxFiles = 128;
    static constexpr double kMaxSeconds = 20.0;
    std::string folder;
    std::vector<SampleData> s;
};

// ROOT NOTE: a note name ending the file name ("Piano Hit C2", "Bell F#4", "Gong Bb1") is the pitch it was recorded at
// (KEY 100 %: that key plays it as is); without one, C4
inline float sampleRoot(const std::string& name)
{
    const size_t sp = name.find_last_of(' ');
    if (sp == std::string::npos) return 60.0f;
    const std::string t = name.substr(sp + 1);
    static const int semi[] = { 9, 11, 0, 2, 4, 5, 7 };   // A B C D E F G
    if (t.size() < 2 || t.size() > 4) return 60.0f;
    const char c = (char)std::toupper((unsigned char)t[0]);
    if (c < 'A' || c > 'G') return 60.0f;
    size_t i = 1; int n = semi[c - 'A'];
    if (t[i] == '#') { ++n; ++i; } else if (t[i] == 'b') { --n; ++i; }
    bool neg = false; if (i < t.size() && t[i] == '-') { neg = true; ++i; }
    if (i + 1 != t.size() || t[i] < '0' || t[i] > '9') return 60.0f;
    const int oct = (t[i] - '0') * (neg ? -1 : 1);
    return (float)(12 * (oct + 1) + n);
}

// "03 Felt Thump.wav" -> "Felt Thump" (the number only sorts the list)
inline std::string sampleName(const std::string& path)
{
    size_t a = path.find_last_of("/\\"); a = a == std::string::npos ? 0 : a + 1;
    std::string n = path.substr(a, path.size() - a - 4);
    size_t d = 0; while (d < n.size() && n[d] >= '0' && n[d] <= '9') ++d;
    if (d > 0 && d < n.size() && (n[d] == ' ' || n[d] == '_' || n[d] == '-')) n = n.substr(d + 1);
    return n.empty() ? std::string("Sample") : n;
}

inline const SampleBank& sampleBank()
{
    static SampleBank bank;
    static std::once_flag once;
    std::call_once(once, [] {
        bank.folder = presetfile::findSampleFolder(mpc::pluginFolder());
        if (bank.folder.empty()) return;
        std::vector<std::string> files;
        presetfile::listFiles(bank.folder, files, 0, ".wav");
        std::sort(files.begin(), files.end());
        for (const std::string& f : files)
        {
            if ((int)bank.s.size() >= SampleBank::kMaxFiles) break;
            dsp::WavData w;
            if (!dsp::loadWav(f, w) || w.numFrames() < 2 || w.sampleRate < 1000.0) continue;
            SampleData d; d.name = sampleName(f); d.sr = w.sampleRate; d.root = sampleRoot(d.name);
            // mono; the silence before the sound is dropped (below 0.1 % of the peak, keeping 1 ms): it hits on the key
            const size_t total = w.numFrames();
            std::vector<float> m(total, 0.0f);
            const float k = 1.0f / (float)w.numChannels();
            for (const auto& ch : w.channels) for (size_t i = 0; i < total; ++i) m[i] += k * ch[i];
            float pk = 0.0f; for (float v : m) pk = std::max(pk, std::fabs(v));
            size_t on = 0; while (on < total && std::fabs(m[on]) < 0.001f * pk) ++on;
            on -= std::min(on, (size_t)(0.001 * w.sampleRate));
            const size_t n = std::min(total - on, (size_t)(SampleBank::kMaxSeconds * w.sampleRate));
            if (n < 2) continue;
            d.x.assign(m.begin() + (long)on, m.begin() + (long)(on + n));
            bank.s.push_back(std::move(d));
        }
    });
    return bank;
}

// one exciter's player on one card: from START for LENGTH (in the file's own time: played higher it is shorter, as a
// sample is), 4-point Hermite, a 0.5 ms fade in when it starts inside the file and a fade out (<= 4 ms) at the end
class SamplePlayer
{
public:
    void start(const SmpSet& s)
    {
        d_ = s.data; on_ = false;
        if (!d_ || d_->x.size() < 2) return;
        const double n = (double)d_->x.size() - 1.0;
        pos_ = begin_ = std::floor(mpc::clamp(s.start, 0.0f, 1.0f) * n);
        end_ = s.len < 0.0f ? n : std::min(n, begin_ + (double)s.len * d_->sr);
        if (end_ - begin_ < 2.0) return;
        fadeIn_ = begin_ > 0.0 ? 0.0005 * d_->sr : 0.0;
        fadeOut_ = std::min(0.004 * d_->sr, 0.5 * (end_ - begin_));
        on_ = true;
    }
    void setRate(double r) { rate_ = r; }           // file samples per output sample
    double fileRate() const { return d_ ? d_->sr : 48000.0; }
    float root() const { return d_ ? d_->root : 60.0f; }
    void stop() { on_ = false; }
    float tick()
    {
        if (!on_) return 0.0f;
        if (pos_ >= end_) { on_ = false; return 0.0f; }
        const std::vector<float>& x = d_->x;
        const long last = (long)x.size() - 1;
        const long i = (long)pos_;
        const float t = (float)(pos_ - (double)i);
        const float xm = x[(size_t)std::max(0L, i - 1)], x0 = x[(size_t)i], x1 = x[(size_t)std::min(last, i + 1)], x2 = x[(size_t)std::min(last, i + 2)];
        const float c1 = 0.5f * (x1 - xm), c2 = xm - 2.5f * x0 + 2.0f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm) + 1.5f * (x0 - x1);
        float v = ((c3 * t + c2) * t + c1) * t + x0;
        if (fadeIn_ > 0.0 && pos_ - begin_ < fadeIn_) v *= (float)((pos_ - begin_) / fadeIn_);
        if (end_ - pos_ < fadeOut_) v *= (float)((end_ - pos_) / fadeOut_);
        pos_ += rate_;
        return v;
    }

private:
    const SampleData* d_ = nullptr;
    double pos_ = 0.0, begin_ = 0.0, end_ = 0.0, rate_ = 1.0, fadeIn_ = 0.0, fadeOut_ = 0.0;
    bool on_ = false;
};

} // namespace excite
