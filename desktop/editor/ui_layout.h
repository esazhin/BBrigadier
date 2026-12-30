// editor/ui_layout.h - Ui: layout: sections, pages and cells -> controls; hit testing
// (split out of editor.h, 2026-12-13: verbatim moves; included by editor.h)
// SPDX-License-Identifier: MIT
#pragma once
#include "ui.h"

namespace ebui {

inline void Ui::layout()
{
    ctls_.clear(); secR_.assign(sections_.size(), {}); gtabR_.clear();
    int rows = 0, pages = 1, groups = 0;
    for (auto& s : sections_) { rows = std::max(rows, s.row + s.rowSpan); pages = std::max(pages, s.page + 1); groups = std::max(groups, s.group + 1); }
    gpage_.resize((size_t)groups, 0);
    auto width = [](const Section& s) { return std::max(s.minWidth, s.ids.size() * cellW(s) + 2 * kPad); };
    // a box's width: a group's widest page
    auto boxW = [&](size_t si) {
        double w = width(sections_[si]);
        if (sections_[si].group >= 0) for (auto& t : sections_) if (t.group == sections_[si].group) w = std::max(w, width(t));
        return w;
    };
    auto first = [&](size_t si) {                  // the group's first member places the box; the others share it
        const int g = sections_[si].group;
        if (g < 0) return true;
        for (size_t j = 0; j < si; ++j) if (sections_[j].group == g) return false;
        return true;
    };
    for (int pg = 0; pg < pages; ++pg)
    for (int row = 0; row < rows; ++row)
    {
        double total = 0; int n = 0;
        for (size_t si = 0; si < sections_.size(); ++si)
        {
            const auto& s = sections_[si];
            if (s.page != pg || !first(si)) continue;
            if (s.row == row || (s.rowSpan > 1 && row > s.row && row < s.row + s.rowSpan)) { total += boxW(si); ++n; }
        }
        if (n == 0) continue;
        const double rowGapX = (pg == 0 && row == 2) ? 24.0 : kGapX;
        total += (n - 1) * rowGapX;
        double x = (pg == 0 && row == 2) ? 18.0 : (W - total) * 0.5;
        double y = kTop + row * (kRowH + kRowGap);
        if (pg == 1)
        {   // 3-Row FX Hydraulic Layout: Row 0 Chorus, Row 1 Delay, Row 2 Glass-Bronze Cauldron + Params!
            y = (row == 0) ? 104.0 : (row == 1 ? 374.0 : 678.0);
            x = 34.0;
        }
        if (pg == 2)
        {   // MASTER FX page: Row 0 REVERB (centered top), Row 1 XY MORPH pad (centered below)!
            y = (row == 0) ? 118.0 : 358.0;
        }
        for (size_t si = 0; si < sections_.size(); ++si)
        {
            auto& s = sections_[si];
            if (s.page != pg || s.row != row || s.rowSpan > 1) continue;
            double bx = x;
            double by = y;
            double w = boxW(si);
            double h = s.xyPad ? 484.0 : kRowH;
            if (pg == 1)
            {
                if (std::strcmp(s.title, "LANE A SENDS") == 0 || std::strcmp(s.title, "LANE B SENDS") == 0) bx = 34.0;
                else if (std::strcmp(s.title, "BBD CHORUS") == 0 || std::strcmp(s.title, "BBD DELAY") == 0) bx = 408.0;
                else if (std::strcmp(s.title, "CHORUS OUT") == 0) bx = 1110.0;
                else if (std::strcmp(s.title, "DELAY OUT") == 0) bx = 1352.0;
                else if (s.cauldronVessel) { bx = 442.0; by = 656.0; w = 232.0; h = 256.0; }
                else if (std::strcmp(s.title, "CAULDRON") == 0) bx = 744.0;
            }
            if (!first(si)) { for (size_t j = 0; j < si; ++j) if (sections_[j].group == s.group) { bx = secR_[j].x; break; } }
            secR_[si] = { bx, by, w, h };
            if (s.xyPad && s.ids.size() >= 2)
            {
                ctls_.push_back({ s.ids[0], (int)si, Kind::XYPad, { bx + 12.0, by + 32.0, w - 24.0, h - 42.0 },
                                  s.page > 0 && !f_.pages[(size_t)s.page - 1].lane, s.ids[1] });
            }
            else
            {
                const double cw = cellW(s);
                const double contentW = s.ids.size() * cw;
                const double x0 = (s.minWidth > 0.0 && w > contentW + 2 * kPad) ? (bx + (w - contentW) * 0.5) : (bx + kPad);
                for (size_t k = 0; k < s.ids.size(); ++k)
                {
                    const int id = s.ids[k];
                    const int st = id < 0 ? 0 : h_.steps(id);            // lane 0's view: same kinds in every lane
                    Kind kind = id == kSrcGrid ? Kind::SrcGrid : (id < 0 ? Kind::Source : (s.faders ? Kind::Fader : Kind::Knob));
                    if (id < 0) {}
                    else if ((!s.page && id == f_.stagesId) || (s.page == 1 && (id == f_.chStagesId || id == f_.dlStagesId))) kind = Kind::Selector;
                    else if (!s.page && id == f_.voicesId) kind = Kind::Stepper;
                    else if (st > 1 && st <= 5) kind = Kind::Selector;          // switches and short choice lists
                    else if (st > 5 && st <= 12) kind = Kind::Stepper;     // small counts: - n +
                    Rect cr = (kind == Kind::SrcGrid) ? Rect{ x0 + k * cw, by + 14.0, cw, h - 28.0 }
                                                      : Rect{ x0 + k * cw, by + 32.0, cw, h - 40.0 };
                    if (s.cauldronVessel)
                    {
                        // Center the interactive Flame red valve cleanly on the front-center bronze boss of the Cauldron!
                        const double vcx = bx + w * 0.5;
                        const double vcy = by + (h - 250.0) * 0.5 + 4.0 + 132.5;
                        cr = { vcx - 42.0, vcy - 65.0, 84.0, 130.0 };
                    }
                    ctls_.push_back({ id, (int)si, kind, cr, s.page > 0 && !f_.pages[(size_t)s.page - 1].lane });
                }
            }
            if (s.gtabs && first(si))                                 // the box's page tabs, shifted clear of top-right corner gussets
            {
                std::string t = s.gtabs; std::vector<std::string> names; size_t p0 = 0;
                for (size_t q; (q = t.find('|', p0)) != std::string::npos; p0 = q + 1) names.push_back(t.substr(p0, q - p0));
                names.push_back(t.substr(p0));
                double tx = bx + w - 22;
                for (int i = (int)names.size() - 1; i >= 0; --i)
                {
                    const double tw = 8 + 7.0 * names[(size_t)i].size();
                    tx -= tw;
                    gtabR_.push_back({ s.group, i, names[(size_t)i], { tx, by + 8, tw, 20 }, pg });
                    tx -= 4;
                }
            }
            if (first(si)) x += w + rowGapX;
        }
        // a box spanning rows: placed at the right end of its first row, as tall as its rows
        for (size_t si = 0; si < sections_.size(); ++si)
        {
            auto& s = sections_[si];
            if (s.page != pg || s.row != row || s.rowSpan <= 1) continue;
            const double w = boxW(si), h = s.rowSpan * kRowH + (s.rowSpan - 1) * kRowGap;
            secR_[si] = { x, y, w, h };
            const double cw = cellW(s);
            for (size_t k = 0; k < s.ids.size(); ++k)
                ctls_.push_back({ s.ids[k], (int)si, s.faders ? Kind::Fader : Kind::Knob, { x + kPad + k * cw, y + 32, cw, h - 40 }, s.page > 0 && !f_.pages[(size_t)s.page - 1].lane });
        }
    }
    // header (76px tall weathered copper header bar: 5 tabs + Preset bar + < DICE > + 6 header boxes cleanly fit 1480px!)
    const double tabW = 64.0, tabStep = 67.0;
    for (int t = 0; t < tabs(); ++t) tabR_[t] = { 176.0 + t * tabStep, 17, tabW, 42 };
    const double px = 176.0 + tabs() * tabStep + 5.0;   // 516
    prevR_ = { px, 17, 28, 42 };
    const bool canSave = (bool)h_.savePreset;
    nameR_ = { px + 31, 17, canSave ? 178.0 : 202.0, 42 };
    nextR_ = { nameR_.x + nameR_.w + 3, 17, 28, 42 };
    if (canSave) saveR_ = { nextR_.x + 34, 17, 46, 42 };
    diceR_ = { canSave ? saveR_.x + 52 : px + 272, 17, canSave ? 80.0 : 104.0, 42 };   // .. 892: < DICE >
    double hx = 902.0;
    for (int id : f_.headerIds) { ctls_.push_back({ id, -1, Kind::Box, { hx, 10, 91, 56 }, true }); hx += 95.0; }
}

inline int Ui::hit(double x, double y) const
{
    for (size_t c = 0; c < ctls_.size(); ++c) if (shown(ctls_[c]) && in(ctls_[c].r, x, y)) return (int)c;
    return -1;
}

} // namespace ebui
