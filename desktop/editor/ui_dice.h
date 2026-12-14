// editor/ui_dice.h - Ui: < DICE >: the full-range randomizer with its 32-step roll history
// (split out of editor.h, 2026-12-13: verbatim moves; included by editor.h)
// SPDX-License-Identifier: MIT
#pragma once
#include "ui.h"

namespace ebui {

inline bool Ui::diceExcluded(int id) const
{
    for (int g : f_.diceExcludeGlobal) if (id == g) return true;
    if (f_.laneParams > 0 && id < f_.lanes * f_.laneParams)
    {
        const int k = id % f_.laneParams;
        for (int e : f_.diceExcludeLane) if (k == e) return true;
    }
    return false;
}

inline bool Ui::diceDefaulted(int id) const
{
    if (f_.laneParams > 0 && id < f_.lanes * f_.laneParams)
    {
        const int k = id % f_.laneParams;
        for (int d : f_.diceDefaultLane) if (k == d) return true;
    }
    return false;
}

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
    const int n = h_.numParams();
    if (n <= 0) return;
    if (diceHist_.empty()) { diceHist_.push_back(capturePatch()); dicePos_ = 0; }
    else if (dicePos_ + 1 < (int)diceHist_.size()) diceHist_.resize((size_t)(dicePos_ + 1));

    std::vector<float> rolled = capturePatch();
    std::vector<int> mappableIds;
    if (h_.mappable && f_.laneParams > 0)
        for (int k = 0; k < f_.laneParams; ++k) if (h_.mappable(k)) mappableIds.push_back(k);

    for (int i = 0; i < n; ++i)
    {
        if (diceExcluded(i)) continue;
        if (diceDefaulted(i)) { rolled[(size_t)i] = h_.defNorm(i); continue; }
        if (f_.laneParams > 0 && f_.modFirst >= 0 && f_.modEnd > f_.modFirst && i < f_.lanes * f_.laneParams)
        {
            const int k = i % f_.laneParams;
            if (k >= f_.modFirst && k < f_.modEnd) continue;
        }
        const int st = h_.steps(i);
        if (st > 1) rolled[(size_t)i] = (float)(diceNext() % (uint32_t)st) / (float)(st - 1);
        else rolled[(size_t)i] = diceFloat();
    }
    if (f_.laneParams > 0 && f_.modFirst >= 0 && f_.modEnd > f_.modFirst && !mappableIds.empty())
    {
        const int nSlots = (f_.modEnd - f_.modFirst) / 3;
        for (int l = 0; l < f_.lanes; ++l)
        {
            for (int m = 0; m < nSlots; ++m)
            {
                const int iSrc = l * f_.laneParams + f_.modFirst + 3 * m;
                const int iDst = iSrc + 1;
                const int iDep = iSrc + 2;
                const int stSrc = std::max(2, h_.steps(iSrc));
                const int stDst = std::max(2, h_.steps(iDst));
                if ((diceNext() & 1u) == 0u)
                {
                    rolled[(size_t)iSrc] = 0.0f;
                    rolled[(size_t)iDst] = 0.0f;
                    rolled[(size_t)iDep] = 0.5f;
                }
                else
                {
                    const int src = 1 + (int)(diceNext() % (uint32_t)(stSrc - 1));
                    const int dst = mappableIds[diceNext() % (uint32_t)mappableIds.size()];
                    rolled[(size_t)iSrc] = (float)src / (float)(stSrc - 1);
                    rolled[(size_t)iDst] = std::clamp((float)(dst + 1) / (float)(stDst - 1), 0.0f, 1.0f);
                    rolled[(size_t)iDep] = diceFloat();
                }
            }
        }
    }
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
