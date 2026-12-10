// hq_filter.h - the desktop build's filter models: the Surge synth team's sst-filters (GPL-3.0) behind one small mono
// low-pass, adapted from Sixteen04's desktop/hq_dsp.h. Used by every voice filter (exciter 1, exciter 2, output) when
// the build defines EXCITEBBD_HQ and QUALITY is HQ; the MPC build and ECO use the plain SVF (CLEAN).
// Licence: sst-filters / sst-basic-blocks are GPL-3.0, so a desktop binary built with them is GPL-3.0 (source: MIT).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>
#include "sst/filters++.h"

namespace excitehq {

namespace sfpp = sst::filtersplusplus;

struct ModelDef { const char* name; sfpp::FilterModel model; const char* config; float gain; };
// gain: level trim so every model's passband sits near CLEAN (Sixteen04's table, DIODE / K35 / WARM / SURGE
// re-measured here: `render outfilter` with OF_RES=0, within ~0.5 dB)
inline const ModelDef kModels[] = {
    { "CLEAN",  sfpp::FilterModel::None,           "",                                   1.0f },
    { "OB 12",  sfpp::FilterModel::OBXD_2Pole,     "Lowpass Standard",                   1.365f },
    { "OB 24",  sfpp::FilterModel::OBXD_4Pole,     "Lowpass 24 dB",                      1.778f },
    { "LADDER", sfpp::FilterModel::VintageLadder,  "Lowpass Runge-Kutta Compensated",    1.900f },
    { "DIODE",  sfpp::FilterModel::DiodeLadder,    "Lowpass 24 dB",                      2.100f },
    { "K35",    sfpp::FilterModel::K35,            "Lowpass Moderate",                   0.685f },
    { "WARM",   sfpp::FilterModel::CutoffWarp,     "Lowpass OJD 2 Stage",                0.547f },
    { "SURGE",  sfpp::FilterModel::VemberClassic,  "Lowpass 24 dB Driven",               1.250f },
};
constexpr int kNumModels = (int)(sizeof(kModels) / sizeof(kModels[0]));

// One model low-pass. The sst filters run in 16-sample blocks: coefficients are latched at each block start (the
// voice updates its controls every 16 samples anyway). Every model's instance is built in setSampleRate (activate,
// not the audio thread): a model switch is then a selection and a reset, no allocation while processing.
class ModelLowpass
{
public:
    static constexpr int kBlock = 16;
    void setSampleRate(double sr)
    {
        if (sr == sr_ && built_) return;
        sr_ = sr; built_ = true; pos_ = 0;
        for (int m = 1; m < kNumModels; ++m) build(m);
    }
    void setModel(int m) { m = std::clamp(m, 0, kNumModels - 1); if (m != model_) { model_ = m; pos_ = 0; if (cur()) cur()->reset(); } }
    int model() const { return model_; }
    // cutoff Hz, resonance = the RESONANCE fader 0..1 (each model has its own curve)
    void set(float cutoffHz, float res) { note_ = 12.0f * std::log2(std::max(5.0f, cutoffHz) / 440.0f); res_ = res; }
    void reset() { if (cur()) cur()->reset(); pos_ = 0; }
    bool ready() const { return model_ > 0 && slot_[model_].f != nullptr; }
    float process(float x)                                  // call only when ready()
    {
        sfpp::Filter* f = cur();
        if (pos_ == 0)
        {
            f->makeCoefficients(0, note_, std::min(0.97f, res_ * 0.97f));   // 1.0 self-oscillates hard on most models
            f->prepareBlock();
        }
        const float y = f->processMonoSample(x) * kModels[model_].gain;
        if (++pos_ == kBlock) { f->concludeBlock(); pos_ = 0; }
        return y;
    }
private:
    struct Slot { std::unique_ptr<sfpp::Filter> f; std::vector<float> delay; };
    sfpp::Filter* cur() { return model_ > 0 ? slot_[model_].f.get() : nullptr; }
    void build(int m)
    {
        Slot& sl = slot_[m];
        sl.f.reset();
        const ModelDef& d = kModels[m];
        auto f = std::make_unique<sfpp::Filter>();
        f->setFilterModel(d.model);
        bool found = false;
        for (auto& c : sfpp::Filter::availableModelConfigurations(d.model))
            if (c.toString() == d.config) { f->setModelConfiguration(c); found = true; break; }
        if (!found) return;                                   // (unknown config: that model plays CLEAN rather than guess)
        f->setSampleRateAndBlockSize(sr_, kBlock);
        f->setMono();
        const size_t dl = sfpp::Filter::requiredDelayLinesSizes(d.model, f->getModelConfiguration());
        if (dl > 0) { sl.delay.assign(dl * 4 + 64, 0.0f); f->provideAllDelayLines(sl.delay.data()); }
        if (!f->prepareInstance()) return;
        f->reset();
        sl.f = std::move(f);
    }
    double sr_ = 48000.0;
    bool built_ = false;
    Slot slot_[kNumModels];
    int model_ = 0, pos_ = 0;
    float note_ = 0.0f, res_ = 0.0f;
};

} // namespace excitehq
