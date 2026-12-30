// editor/ui_anim.h - Ui: animation physics (Steamworks flywheels, zero idle CPU) and the redraw hash
// (split out of editor.h, 2026-12-13: verbatim moves; included by editor.h)
// SPDX-License-Identifier: MIT
#pragma once
#include "ui.h"

namespace ebui {

inline void Ui::advanceAnim(double dt)
{
    if (!animated())
    {
        anim_ = {}; animActive_ = false;
        return;
    }
    dt = std::clamp(dt, 0.004, 0.06);
    auto stepWheel = [&](double rawLin, double& lv, double& vel, double& phase, double maxBps) {
        const double targetLv = meterPos((float)rawLin);
        lv += (targetLv - lv) * (targetLv > lv ? std::min(1.0, dt * 18.0) : std::min(1.0, dt * 4.5));
        if (lv < 0.004 && targetLv <= 0.0) lv = 0.0;
        // Smooth flywheel inertia: snaps up on note attacks, coasts gracefully down as resonance dies out!
        const double targetVel = lv > 0.01 ? (0.18 + 0.82 * std::pow(lv, 0.85)) * maxBps : 0.0;
        vel += (targetVel - vel) * (targetVel > vel ? std::min(1.0, dt * 10.0) : std::min(1.0, dt * 2.2));
        if (vel < 0.012 && targetVel <= 0.0) vel = 0.0;
        phase += vel * dt;
        if (phase > 10000.0) phase -= 10000.0;
        return vel > 0.0 || lv > 0.004;
    };

    const float resRaw = h_.meter ? std::max(h_.meter(lane_, 7), h_.meter(lane_, 2) * 0.65f) : 0.0f;
    const float chRaw  = h_.meter ? h_.meter(0, 4) : 0.0f;
    const float dlRaw  = h_.meter ? h_.meter(0, 5) : 0.0f;
    const float caRaw  = h_.meter ? h_.meter(0, 8) : 0.0f;
    const float outRaw = h_.meter ? h_.meter(0, 6) : 0.0f;
    const double fbAmt = f_.feedbackId >= 0 ? (double)h_.getNorm(lane_ * f_.laneParams + f_.feedbackId) : 0.5;
    const double vFrac = h_.activeVoices ? std::clamp(h_.activeVoices() / 16.0, 0.0, 1.0) : 0.0;

    bool active = false;
    active |= stepWheel(resRaw, anim_.resLv, anim_.resVel, anim_.resPhase, 2.35);
    active |= stepWheel(chRaw,  anim_.chLv,  anim_.chVel,  anim_.chPhase,  2.10);
    active |= stepWheel(dlRaw,  anim_.dlLv,  anim_.dlVel,  anim_.dlPhase,  2.20);

    // Cauldron furnace flame & measured boiling bubbles (active when on FX page with Cauldron On!)
    const bool caOn = f_.caOnId >= 0 && h_.getNorm(f_.caOnId) >= 0.5f;
    const double caFl = f_.caFlameId >= 0 ? (double)h_.getNorm(f_.caFlameId) : 0.4;
    const double caTarget = caOn ? meterPos(caRaw) : 0.0;
    anim_.caLv += (caTarget - anim_.caLv) * (caTarget > anim_.caLv ? std::min(1.0, dt * 14.0) : std::min(1.0, dt * 3.5));
    if (anim_.caLv < 0.005 && caTarget <= 0.0) anim_.caLv = 0.0;
    if (page() == 1 && caOn && (caFl > 0.02 || anim_.caLv > 0.005))
    {
        const double caVel = 0.75 + 1.35 * caFl + 1.85 * anim_.caLv;
        anim_.caPhase += caVel * dt;
        if (anim_.caPhase > 10000.0) anim_.caPhase -= 10000.0;
        active = true;
    }

    // Feedback return aqua-glass bubble speed: driven by resonator energy * feedback depth
    const double fbTarget = anim_.resLv * (0.20 + 0.80 * fbAmt);
    anim_.fbLv += (fbTarget - anim_.fbLv) * (fbTarget > anim_.fbLv ? std::min(1.0, dt * 14.0) : std::min(1.0, dt * 3.5));
    if (anim_.fbLv < 0.005 && fbTarget <= 0.0) anim_.fbLv = 0.0;
    const double fbVel = anim_.fbLv > 0.01 ? (0.14 + 0.95 * anim_.fbLv) : 0.0;
    anim_.fbPhase += fbVel * dt;
    if (anim_.fbPhase > 10000.0) anim_.fbPhase -= 10000.0;
    active |= (anim_.fbLv > 0.005);

    // Master Output faucet pressure: live stereo output peak + active voices across BOTH lanes (0..16)!
    const double outTarget = meterPos(outRaw);
    anim_.outLv += (outTarget - anim_.outLv) * (outTarget > anim_.outLv ? std::min(1.0, dt * 16.0) : std::min(1.0, dt * 4.0));
    if (anim_.outLv < 0.005 && outTarget <= 0.0) anim_.outLv = 0.0;
    anim_.outVoices += (vFrac - anim_.outVoices) * (vFrac > anim_.outVoices ? std::min(1.0, dt * 14.0) : std::min(1.0, dt * 3.5));
    if (anim_.outVoices < 0.004 && vFrac <= 0.0) anim_.outVoices = 0.0;
    if (anim_.outLv > 0.008 || anim_.outVoices > 0.008)
    {
        anim_.outPhase += (0.85 + 1.45 * std::max(anim_.outLv, anim_.outVoices)) * dt;
        if (anim_.outPhase > 10000.0) anim_.outPhase -= 10000.0;
        active = true;
    }
    animActive_ = active;
    if (active) ++animTick_;
}

inline void Ui::tickAnim()
{
    const auto now = std::chrono::steady_clock::now();
    if (!animClockInit_) { animClockInit_ = true; lastAnim_ = now; advanceAnim(1.0 / 30.0); return; }
    const double dt = std::chrono::duration<double>(now - lastAnim_).count();
    if (dt < 0.025) return; // cap smooth animation physics at ~35 Hz for ultra-low CPU
    lastAnim_ = now;
    advanceAnim(dt);
}

inline uint64_t Ui::stateHash() const
{
    uint64_t hsh = 1469598103934665603ull;
    auto mix = [&](uint64_t v) { hsh ^= v; hsh *= 1099511628211ull; };
    for (int i = 0; i < h_.numParams(); ++i) { const float v = h_.getNorm(i); uint32_t b; std::memcpy(&b, &v, 4); mix(b); }
    if (h_.presetShown) mix((uint64_t)std::hash<std::string>{}(h_.presetShown()));
    if (saveOpen_) { mix((uint64_t)std::hash<std::string>{}(saveText_ + "|" + saveMsg_)); mix(saveFresh_ ? 71u : 72u); }
    mix((uint64_t)h_.numPrograms() + 700); mix((uint64_t)h_.program()); mix((uint64_t)listOpen_); mix((uint64_t)listScroll_ + 900); mix((uint64_t)(hover_ + 7)); mix((uint64_t)(drag_ + 3)); mix((uint64_t)lane_); mix((uint64_t)tab_ + 100); mix((uint64_t)mapSrc_ + 300); mix((uint64_t)(dicePos_ + 1) + 400); for (int g : gpage_) mix((uint64_t)g + 500);
    if (h_.srcLevel) for (int s : f_.gridSources) { const float v = h_.srcLevel(s); if (v == v) mix((uint64_t)(v * 64.0f) + 900u * (uint64_t)s); }
    if (h_.meter && page() == 0)
    {
        for (int j = 0; j < 4; ++j) mix((uint64_t)(meterPos(h_.meter(lane_, j)) * 80.0) + 2000u * (uint64_t)j);
        mix((uint64_t)(std::clamp((double)h_.meter(lane_, 9),  0.0, 1.2) * 80.0) + 18000u);
        mix((uint64_t)(std::clamp((double)h_.meter(lane_, 10), 0.0, 1.2) * 80.0) + 20000u);
    }
    if (animated() && animActive_) mix(animTick_ + 900000u);
    return hsh;
}

} // namespace ebui
