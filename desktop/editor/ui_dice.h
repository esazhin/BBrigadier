// editor/ui_dice.h - Ui: < DICE >: the full-range randomizer with its 32-step roll history
// (split out of editor.h, 2026-12-13: verbatim moves; included by editor.h)
// SPDX-License-Identifier: MIT
#pragma once
#include "ui.h"

namespace ebui {

inline bool Ui::diceExcluded(int id) const { return h_.diceKeeps && h_.diceKeeps(id); }

inline std::vector<float> Ui::capturePatch() const
{
    const int n = h_.numParams();
    std::vector<float> snap((size_t)n, 0.0f);
    for (int i = 0; i < n; ++i) snap[(size_t)i] = h_.getNorm(i);
    return snap;
}

inline void Ui::applyPatch(const std::vector<float>& snap)
{
    const int n = std::min(h_.numParams(), (int)snap.size());
    for (int i = 0; i < n; ++i)
    {
        if (diceExcluded(i)) continue;
        const float cur = h_.getNorm(i), nxt = snap[(size_t)i];
        if (cur == nxt) continue;
        h_.gesture(i, true); h_.setNorm(i, nxt); h_.gesture(i, false);
    }
}

inline void Ui::diceRoll()
{
    if (h_.numParams() <= 0 || !h_.diceRoll) return;
    if (diceHist_.empty()) { diceHist_.push_back(capturePatch()); dicePos_ = 0; }
    else if (dicePos_ + 1 < (int)diceHist_.size()) diceHist_.resize((size_t)(dicePos_ + 1));
    std::vector<float> rolled = capturePatch();
    h_.diceRoll(rolled, diceRng_);                   // the engine's roll: the same on the MPC
    diceHist_.push_back(rolled);
    if (diceHist_.size() > kMaxDiceHist) diceHist_.erase(diceHist_.begin());
    dicePos_ = (int)diceHist_.size() - 1;
    applyPatch(rolled);
}

inline void Ui::diceBack()
{
    if (dicePos_ <= 0 || dicePos_ >= (int)diceHist_.size()) return;
    --dicePos_;
    applyPatch(diceHist_[(size_t)dicePos_]);
}

} // namespace ebui
