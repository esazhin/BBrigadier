// editor/ui_draw_ctl.h - Ui: drawing one control (knobs, faders, selectors, switches, meters, XY pad) in every skin
// (split out of editor.h, 2026-12-13: verbatim moves; included by editor.h)
// SPDX-License-Identifier: MIT
#pragma once
#include "ui.h"

namespace ebui {

inline void Ui::drawCtl(cairo_t* cr, size_t c)
{
    const Ctl& k = ctls_[c];
    const bool spMode = steampunk();
    if (k.kind == Kind::Source)
    {
        const int src = -100 - k.id;
        const double cx = k.r.x + k.r.w / 2;
        cairo_set_source_rgb(cr, spMode ? 0.80 : 0.72, spMode ? 0.76 : 0.74, spMode ? 0.66 : 0.8); text(cr, "map", cx, k.r.y + 14, 11.5, true);
        drawSourceButton(cr, { k.r.x + 6, k.r.y + 30, k.r.w - 12, 38 }, src, 13);
        const int md = modeOf(src);
        if (md >= 0)
        {   // FREE / RETRIG / SYNC: click cycles (right click back)
            const int id = lane_ * f_.laneParams + md;
            const Rgb sc = srcColour(src);
            const Rect b{ k.r.x + 8, k.r.y + 88, k.r.w - 16, 24 };
            if (spMode) sp::drawPatinaBrassButton(cr, b.x, b.y, b.w, b.h, sc, false, false, 4.5, true);
            else { rrect(cr, b.x, b.y, b.w, b.h, 5); cairo_set_source_rgb(cr, 0.09, 0.095, 0.11); cairo_fill_preserve(cr); cairo_set_source_rgba(cr, sc.r, sc.g, sc.b, 0.72); cairo_set_line_width(cr, 1.0); cairo_stroke(cr); }
            cairo_set_source_rgb(cr, 0.96, 0.93, 0.86); text(cr, h_.text(id, h_.getNorm(id)), cx, b.y + 16, 10.5, true);
        }
        cairo_set_source_rgb(cr, spMode ? 0.62 : 0.5, spMode ? 0.60 : 0.52, spMode ? 0.54 : 0.58);
        text(cr, mapSrc_ == src ? "drag a lit knob" : "click to map", cx, k.r.y + 128, 9);
        return;
    }
    if (k.kind == Kind::SrcGrid)
    {
        const int n = (int)f_.gridSources.size();
        const double gap = 5.0;
        const double bh = (k.r.h - gap * std::max(0, n - 1)) / std::max(1, n);
        for (int i = 0; i < n; ++i)
            drawSourceButton(cr, { k.r.x + 4, k.r.y + i * (bh + gap), k.r.w - 8, bh }, f_.gridSources[(size_t)i], 9.5);
        return;
    }
    if (k.kind == Kind::XYPad)
    {
        const int idX = idOf(k), idY = k.id2;
        const double vx = (double)h_.getNorm(idX), vy = (double)h_.getNorm(idY);
        const Rect p = xyPadInner(k.r);
        const bool hot = (int)c == hover_ || (int)c == drag_;
        const bool dragging = (int)c == drag_;
        if (spMode)
        {
            sp::drawXyPad(cr, p.x, p.y, p.w, p.h, vx, vy, hot, dragging);
        }
        else
        {
            rrect(cr, p.x, p.y, p.w, p.h, 8);
            cairo_set_source_rgb(cr, 0.08, 0.085, 0.105); cairo_fill_preserve(cr);
            cairo_set_source_rgba(cr, 0.93, 0.62, 0.25, hot ? 0.85 : 0.45);
            cairo_set_line_width(cr, 1.4); cairo_stroke(cr);
            cairo_set_line_width(cr, 0.9);
            for (int i = 1; i <= 3; ++i)
            {
                cairo_set_source_rgba(cr, 0.55, 0.58, 0.66, i == 2 ? 0.35 : 0.14);
                cairo_move_to(cr, p.x + p.w * i * 0.25, p.y); cairo_line_to(cr, p.x + p.w * i * 0.25, p.y + p.h);
                cairo_move_to(cr, p.x, p.y + p.h * i * 0.25); cairo_line_to(cr, p.x + p.w, p.y + p.h * i * 0.25);
                cairo_stroke(cr);
            }
            const double dx = p.x + vx * p.w, dy = p.y + (1.0 - vy) * p.h;
            cairo_set_source_rgba(cr, 0.93, 0.62, 0.25, 0.65); cairo_set_line_width(cr, 1.2);
            cairo_move_to(cr, dx, p.y); cairo_line_to(cr, dx, p.y + p.h);
            cairo_move_to(cr, p.x, dy); cairo_line_to(cr, p.x + p.w, dy);
            cairo_stroke(cr);
            cairo_arc(cr, dx, dy, dragging ? 12.0 : 10.5, 0, 2 * M_PI);
            cairo_set_source_rgb(cr, 0.95, 0.65, 0.28); cairo_fill_preserve(cr);
            cairo_set_source_rgb(cr, 0.98, 0.96, 0.92); cairo_set_line_width(cr, 1.6); cairo_stroke(cr);
        }
        cairo_set_source_rgb(cr, spMode ? 0.94 : 0.85, spMode ? 0.86 : 0.86, spMode ? 0.68 : 0.90);
        text(cr, "EXC 2",  p.x + p.w * 0.5, p.y - 10.0, 11.2, true, 0);
        text(cr, "EXC 1",  p.x + p.w * 0.5, p.y + p.h + 18.0, 11.2, true, 0);
        text(cr, "LANE A", p.x - 12.0,      p.y + p.h * 0.5 + 4.0, 11.2, true, 1);
        text(cr, "LANE B", p.x + p.w + 12.0, p.y + p.h * 0.5 + 4.0, 11.2, true, -1);
        const std::string rd = "X: " + h_.text(idX, (float)vx) + "   |   Y: " + h_.text(idY, (float)vy) + "   (dbl-click: center)";
        cairo_set_source_rgb(cr, spMode ? 0.84 : 0.72, spMode ? 0.78 : 0.74, spMode ? 0.64 : 0.80);
        text(cr, rd, p.x + p.w * 0.5, k.r.y + k.r.h - 10.0, 10.5, false, 0);
        return;
    }
    const int id = idOf(k);
    Rgb a = k.section >= 0 ? sections_[(size_t)k.section].accent : Rgb{ 0.93, 0.62, 0.25 };
    // Distinct color for LFO 2 Rate (rose-magenta) in the MODULATION box, and active MOD slot Depth wheels!
    if (k.section >= 0 && page() == 0 && std::strcmp(sections_[(size_t)k.section].title, "MODULATION") == 0 && c > 0 && ctls_[c - 1].kind == Kind::Source)
        a = srcColour(-100 - ctls_[c - 1].id);
    if (k.section >= 0 && sections_[(size_t)k.section].slot && h_.modSlotSrc)
        if (const int ss = h_.modSlotSrc(lane_, slotIndexOf((size_t)k.section)); ss > 0) a = srcColour(ss);

    const float v = h_.getNorm(id);
    const double cx = k.r.x + k.r.w / 2;
    const bool hot = (int)c == hover_ || (int)c == drag_;
    const bool dim = dimmed(k);
    if (dim)
    {
        // Clip group to this control's bounding box so dimmed controls don't allocate a full-window offscreen surface!
        cairo_save(cr);
        cairo_rectangle(cr, k.r.x - 18.0, k.r.y - 18.0, k.r.w + 36.0, k.r.h + 36.0);
        cairo_clip(cr);
        cairo_push_group(cr);
    }
    const std::string val = h_.text(id, v);
    if (k.kind == Kind::Fader)
    {
        const bool inBlender = spMode && k.section >= 0 && sections_[(size_t)k.section].rowSpan > 1;
        cairo_set_source_rgb(cr, hot ? 0.98 : (spMode ? 0.88 : 0.72), hot ? 0.95 : (spMode ? 0.84 : 0.74), hot ? 0.86 : (spMode ? 0.74 : 0.8));
        text(cr, faderName(id), cx, k.r.y + (inBlender ? 11.0 : 14.0), 10.5, true);
        const double ty = k.r.y + (inBlender ? 85.0 : 28.0), tb = k.r.y + k.r.h - (inBlender ? 86.0 : 30.0), th = tb - ty;
        const double yv = tb - v * th;
        double cylU = 0.0;
        if (inBlender)
        {
            const Rect& sr = secR_[(size_t)k.section];
            const double cylCx = sr.x + sr.w * 0.5;
            const double cylR  = (sr.w - 32.0) * 0.5;
            cylU = std::clamp((cx - cylCx) / std::max(1.0, cylR), -0.92, 0.92);
        }
        if (const int fm = (!k.global && page() == 0 && h_.meter) ? faderMeter(k.id) : -1; fm >= 0)
        {
            const double mx = cx - (spMode ? 20.5 : 14);
            if (spMode && inBlender)
            {
                const Rect& sr = secR_[(size_t)k.section];
                const double cylCx = sr.x + sr.w * 0.5;
                const double cylR  = (sr.w - 32.0) * 0.5;
                const double mU = std::clamp((mx + 2.0 - cylCx) / std::max(1.0, cylR), -0.92, 0.92);
                sp::drawGlassMeter(cr, mx, ty, 4, th, meterPos(h_.meter(lane_, fm)), h_.meter(lane_, fm), mU, true);
            }
            else drawMeter(cr, mx, ty, 4, th, h_.meter(lane_, fm), a);        // what this fader lets through
        }
        if (spMode)
        {
            const bool isHeat  = !k.global && k.id == f_.heatId;
            const bool isColor = !k.global && k.id == f_.colorId;
            sp::drawSightGlassFader(cr, cx, ty, tb, v, h_.bipolar(id), a, hot, isHeat, isColor, inBlender, cylU);
        }
        else
        {
            rrect(cr, cx - 3, ty, 6, th, 3); cairo_set_source_rgb(cr, 0.21, 0.22, 0.26); cairo_fill(cr);
            cairo_set_source_rgb(cr, a.r, a.g, a.b);
            if (h_.bipolar(id)) { const double ym = ty + th / 2; rrect(cr, cx - 3, std::min(ym, yv), 6, std::fabs(yv - ym), 2); }
            else rrect(cr, cx - 3, yv, 6, tb - yv, 3);
            cairo_fill(cr);
        }
        std::string shownVal = val;
        if (!k.global && h_.mappable && h_.mappable(k.id))
        {   // routings: a bar beside the track per source, from the value to value + depth; mapping: the track glows
            if (mapSrc_ > 0)
            {
                const Rgb mc = srcColour(mapSrc_);
                rrect(cr, cx - 10, ty - 4, 20, th + 8, 5); cairo_set_source_rgba(cr, mc.r, mc.g, mc.b, 0.65); cairo_set_line_width(cr, 1.5); cairo_stroke(cr);
                const float d = h_.modDepth(lane_, mapSrc_, k.id);
                if (!std::isnan(d)) { char b[32]; std::snprintf(b, sizeof b, "%+.0f%%", d * 100.0f); shownVal = b; }
            }
            double bx = cx + (spMode ? 13 : 7);
            for (int src = 1; src <= 9; ++src)
            {
                const float d = h_.modDepth(lane_, src, k.id);
                if (std::isnan(d)) continue;
                const Rgb mc = srcColour(src);
                const double ye = tb - std::clamp((double)v + d, 0.0, 1.0) * th;
                cairo_set_source_rgb(cr, mc.r, mc.g, mc.b); cairo_rectangle(cr, bx, std::min(yv, ye), 3, std::fabs(ye - yv)); cairo_fill(cr);
                bx += 4;
            }
        }
        if (!spMode) { rrect(cr, cx - 11, yv - 5, 22, 10, 3); cairo_set_source_rgb(cr, hot ? 0.98 : 0.88, hot ? 0.98 : 0.89, hot ? 0.98 : 0.92); cairo_fill(cr); }
        cairo_set_source_rgb(cr, hot ? 1.0 : (spMode ? 0.92 : 0.82), hot ? 0.92 : (spMode ? 0.88 : 0.83), hot ? 0.75 : (spMode ? 0.78 : 0.88));
        text(cr, shownVal, cx, k.r.y + k.r.h - (inBlender ? 4.0 : 9.0), shownVal.size() > 6 ? 9.0 : 10.2);
        if (dim) { cairo_pop_group_to_source(cr); cairo_paint_with_alpha(cr, 0.3); cairo_restore(cr); }
        return;
    }
    if (k.kind == Kind::Box)
    {
        if (spMode && id == f_.qualityId)
        {
            sp::drawQualityKnifeSwitch(cr, k.r.x, k.r.y, k.r.w, k.r.h, v >= 0.5f, hot);
        }
        else if (spMode)
        {
            cairo_set_source_rgb(cr, 0.82, 0.77, 0.65); text(cr, shortName(id), cx, k.r.y + 11, 10, true);
            const double by = k.r.y + 16, bh = 36;
            sp::drawPatinaBrassButton(cr, k.r.x + 3, by, k.r.w - 6, bh, { 0.42, 0.40, 0.32 }, false, hot, 5.0, true);
            cairo_set_source_rgb(cr, 0.97, 0.94, 0.86);
            text(cr, val, cx, by + 23.5, val.size() > 7 ? 12.0 : 13.5, true);
        }
        else
        {
            cairo_set_source_rgb(cr, 0.6, 0.62, 0.68); text(cr, shortName(id), cx, k.r.y + 12, 10.5, true);
            const double by = k.r.y + 18, bh = 34;
            rrect(cr, k.r.x + 4, by, k.r.w - 8, bh, 6); cairo_set_source_rgb(cr, 0.13, 0.135, 0.16); cairo_fill_preserve(cr);
            cairo_set_source_rgba(cr, a.r, a.g, a.b, hot ? 0.9 : 0.45); cairo_set_line_width(cr, 1.2); cairo_stroke(cr);
            cairo_set_source_rgb(cr, 0.95, 0.95, 0.97); text(cr, val, cx, by + 23, val.size() > 7 ? 12.0 : 14.0, true);
        }
    }
    else
    {
        const bool onCauldron = spMode && k.section >= 0 && sections_[(size_t)k.section].cauldronVessel;
        if (!onCauldron)
        {
            cairo_set_source_rgb(cr, hot ? 0.98 : (spMode ? 0.86 : 0.72), hot ? 0.95 : (spMode ? 0.82 : 0.74), hot ? 0.84 : (spMode ? 0.72 : 0.8));
            std::string lab = shortName(id);
            if (k.section >= 0)                    // inside "BBD CHORUS": "Chorus Low Cut" -> "Low Cut"; inside "CAULDRON": "Cauldron Return" -> "Return"
            {
                const std::string t = sections_[(size_t)k.section].title;
                if (t.rfind("BBD ", 0) == 0 && t.size() > 4)
                {
                    std::string w = t.substr(4); for (size_t i = 1; i < w.size(); ++i) w[i] = (char)std::tolower((unsigned char)w[i]);
                    if (lab.rfind(w + " ", 0) == 0) lab = lab.substr(w.size() + 1);
                }
                else if (t == "REVERB" && lab.rfind("Reverb ", 0) == 0) lab = lab.substr(7);
                else if (t == "CAULDRON")
                {
                    if (lab.rfind("Cauldron>", 0) == 0) lab = "To " + lab.substr(9);   // its own sends: "To Chorus"
                    else if (lab.rfind("Cauldron ", 0) == 0) lab = lab.substr(9);
                    else if (lab.rfind("Bubble ", 0) == 0) lab = lab.substr(7);
                    else if (lab.rfind("Pot ", 0) == 0) lab = lab.substr(4);
                }
                else if (t.rfind("EXCITER ", 0) == 0 && lab.rfind("Grain ", 0) == 0)   // the GRAIN tab says it (Eugene)
                    lab = lab.substr(lab.rfind("Grain 2 ", 0) == 0 ? 8 : 6);
                else if (t.rfind("EXCITER ", 0) == 0 && lab.rfind("Sample ", 0) == 0)  // ... and the SAMPLE tab
                    lab = lab.substr(lab.rfind("Sample 2 ", 0) == 0 ? 9 : 7);
                else if (t == "CHORUS OUT" && lab.rfind("Chorus>", 0) == 0) lab = lab.substr(7);
                else if (t == "DELAY OUT"  && lab.rfind("Delay>",  0) == 0) lab = lab.substr(6);
                else if ((t == "LANE A SENDS" || t == "LANE B SENDS") && lab.size() > 5 && lab.compare(lab.size() - 5, 5, " Send") == 0)
                    lab = lab.substr(0, lab.size() - 5);
            }
            text(cr, lab, cx, k.r.y + 13, spMode ? 11.8 : 11.5, true);
        }
    }
    if (k.kind == Kind::Selector)
    {
        const int st = h_.steps(id);
        const int sel = (int)std::lround(v * (st - 1));
        const bool isStageCounter = spMode && ((!k.global && k.id == f_.stagesId) || (k.global && (k.id == f_.chStagesId || k.id == f_.dlStagesId)));
        if (isStageCounter)
        {
            sp::drawStageCounter(cr, cx, k.r.y, sel, st, val, hot);
        }
        else if (spMode && st == 2)
        {
            const std::string z0 = h_.text(id, 0.0f);
            const bool isOnOff = (z0 == "Off" || z0 == "Free");
            const bool openHoriz = isOnOff ? (sel == 1) : (sel == 0);
            sp::drawBallValve(cr, cx, k.r.y, openHoriz, val, hot, isOnOff);
        }
        else
        {
            const double bw = 68, bh = 34, bx = cx - bw / 2, by = k.r.y + 40;
            if (spMode)
            {
                sp::drawPatinaBrassButton(cr, bx, by, bw, bh, a, false, hot, 5.0, true);
            }
            else
            {
                rrect(cr, bx, by, bw, bh, 5);
                cairo_set_source_rgb(cr, 0.09, 0.095, 0.11); cairo_fill_preserve(cr);
                cairo_set_source_rgba(cr, a.r, a.g, a.b, hot ? 0.9 : 0.5); cairo_set_line_width(cr, 1.2); cairo_stroke(cr);
            }
            double fs = val.size() > 5 ? 12 : 15;
            {
                ebui::applyUiFont(cr, true, fs);
                cairo_text_extents_t e; cairo_text_extents(cr, val.c_str(), &e);
                if (e.width > bw - 10) fs *= (bw - 10) / e.width;
            }
            cairo_set_source_rgb(cr, spMode ? 0.96 : 0.96, spMode ? 0.93 : 0.96, spMode ? 0.85 : 0.98); text(cr, val, cx, by + 23, fs, true);
            if (spMode)
            {
                const double step = std::min(12.0, 74.0 / std::max(1, st - 1));
                for (int i = 0; i < st; ++i)
                {
                    const double dx = cx + (i - (st - 1) * 0.5) * step;
                    sp::drawEdisonLamp(cr, dx, by + bh + 15.0, i == sel);
                }
            }
            else
            {
                for (int i = 0; i < st; ++i)
                {
                    const double dx = cx + (i - (st - 1) / 2.0) * 11;
                    cairo_arc(cr, dx, by + bh + 14, 3, 0, 2 * M_PI);
                    if (i == sel) cairo_set_source_rgb(cr, a.r, a.g, a.b); else cairo_set_source_rgb(cr, 0.25, 0.26, 0.3);
                    cairo_fill(cr);
                }
            }
        }
    }
    else if (k.kind == Kind::Stepper)
    {
        const double bw = 76, bh = 36, bx = cx - bw / 2, by = k.r.y + 38;
        const bool isVoices = spMode && !k.global && k.id == f_.voicesId;
        const bool isSlot   = spMode && k.section >= 0 && sections_[(size_t)k.section].slot;
        const bool isChoice = spMode && !isVoices; // Filter Models, MOD Source assignments, Delay Modes/Taps -> "< >" + single bulb position!
        const bool isModel  = isChoice && !isSlot && !k.global;
        if (spMode)
        {
            const Rgb stTint = isModel ? Rgb{ 0.44, 0.58, 0.36 } : (isSlot ? a : Rgb{ 0.34, 0.38, 0.35 });
            sp::drawPatinaBrassButton(cr, bx, by, bw, bh, stTint, false, hot, 5.0, true);
            cairo_set_source_rgb(cr, 0.92, 0.78, 0.48);
        }
        else
        {
            rrect(cr, bx, by, bw, bh, 5);
            cairo_set_source_rgb(cr, 0.09, 0.095, 0.11); cairo_fill_preserve(cr);
            cairo_set_source_rgba(cr, a.r, a.g, a.b, hot ? 0.9 : 0.5); cairo_set_line_width(cr, 1.2); cairo_stroke(cr);
            cairo_set_source_rgb(cr, a.r, a.g, a.b);
        }
        text(cr, isChoice ? "<" : "-", bx + 10, by + 24.5, isChoice ? 15 : 18, true);
        text(cr, isChoice ? ">" : "+", bx + bw - 10, by + 24.5, isChoice ? 15 : 18, true);
        double fs = val.size() > 5 ? 11.0 : (val.size() > 3 ? 12.5 : 16.0);
        {
            ebui::applyUiFont(cr, true, fs);
            cairo_text_extents_t e; cairo_text_extents(cr, val.c_str(), &e);
            if (e.width > bw - 28.0) fs *= (bw - 28.0) / e.width;
        }
        cairo_set_source_rgb(cr, spMode ? 0.97 : 0.96, spMode ? 0.94 : 0.96, spMode ? 0.86 : 0.98);
        text(cr, val, cx, by + 23.5, fs, true);
        // Indicators underneath:
        //   Steampunk: VOICES lights 1..n Edison bulbs cumulatively; ALL choice steppers (Filter Models, MOD Source assignments, etc.)
        //              light ONLY the single selected bulb position (with 0="Off" leaving all 9 MOD source bulbs unlit)!
        const int st = h_.steps(id), n = (int)std::lround(v * (st - 1));
        if (isChoice)
        {
            if (isSlot)
            {
                // MOD routing source: 0 = Off (all 9 bulbs dark), 1..9 lights ONLY that single source bulb position!
                const int cnt = std::max(1, st - 1);
                const double step = std::min(11.0, 74.0 / std::max(1, cnt - 1));
                for (int i = 1; i < st; ++i)
                {
                    const double dx = cx + ((i - 1) - (cnt - 1) * 0.5) * step;
                    sp::drawEdisonLamp(cr, dx, by + bh + 15.0, i == n);
                }
            }
            else
            {
                const double step = std::min(11.0, 74.0 / std::max(1, st - 1));
                for (int i = 0; i < st; ++i)
                {
                    const double dx = cx + (i - (st - 1) * 0.5) * step;
                    sp::drawEdisonLamp(cr, dx, by + bh + 15.0, i == n);
                }
            }
        }
        else
        {
            if (st > 9)
            {   // 16 voices: two tidy banks of 8 Edison lamps (1..8 top row, 9..16 bottom row)
                const int perRow = (st - 1 + 1) / 2;
                for (int i = 1; i < st; ++i)
                {
                    const int row = (i - 1) / perRow, col = (i - 1) % perRow;
                    const double dx = cx + (col - (perRow - 1) * 0.5) * 9.0;
                    const double dy = by + bh + 10.5 + row * 10.5;
                    if (isVoices) sp::drawEdisonLamp(cr, dx, dy, i <= n);
                    else
                    {
                        rrect(cr, dx - 3, dy - 3, 6, 6, 1.5);
                        if (i <= n) cairo_set_source_rgb(cr, a.r, a.g, a.b); else cairo_set_source_rgb(cr, 0.25, 0.26, 0.3);
                        cairo_fill(cr);
                    }
                }
            }
            else
            {
                for (int i = 1; i < st; ++i)
                {
                    const double dx = cx + (i - st / 2.0) * 8.8;
                    if (isVoices) sp::drawEdisonLamp(cr, dx, by + bh + 15.0, i <= n);
                    else
                    {
                        rrect(cr, dx - 3, by + bh + 10, 6, 8, 1.5);
                        if (i <= n) cairo_set_source_rgb(cr, a.r, a.g, a.b); else cairo_set_source_rgb(cr, 0.25, 0.26, 0.3);
                        cairo_fill(cr);
                    }
                }
            }
        }
    }
    else if (k.kind == Kind::Knob)
    {
        const double cy = k.r.y + (spMode ? 65.0 : 62.0), rad = spMode ? 27.5 : 24.0;
        const double a0 = 0.75 * M_PI, a1 = 2.25 * M_PI, av = a0 + v * (a1 - a0);
        if (spMode)
        {
            const bool pct = h_.isPercent && h_.isPercent(id);
            const bool isFb = !k.global && k.id == f_.feedbackId;
            const bool isExtIn   = !k.global && k.id == f_.extInId;
            const bool isPreDrv  = !k.global && k.id == f_.preDriveId;
            const bool isAmpDrv  = !k.global && k.id == f_.ampDriveId;
            if (isExtIn)
            {
                const double mlv = h_.meter ? meterPos(h_.meter(lane_, 3)) : 0.0;
                sp::drawExtInMeterGauge(cr, cx, cy, rad, v, mlv, a, hot, "IN");
            }
            else if (isPreDrv || isAmpDrv)
            {
                const int mIdx = isPreDrv ? 9 : 10;
                const double mlv = h_.meter ? std::clamp((double)h_.meter(lane_, mIdx), 0.0, 1.0) : 0.0;
                sp::drawExtInMeterGauge(cr, cx, cy, rad, v, mlv, a, hot, isPreDrv ? "PRE" : "AMP");
            }
            else if (pct) sp::drawRedGateValve(cr, cx, cy, rad, v, h_.bipolar(id), a, hot, isFb);
            else sp::drawPressureGauge(cr, cx, cy, rad, v, h_.bipolar(id), a, hot);
        }
        else
        {
            cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
            cairo_set_line_width(cr, 5);
            cairo_set_source_rgb(cr, 0.21, 0.22, 0.26); cairo_arc(cr, cx, cy, rad, a0, a1); cairo_stroke(cr);
            cairo_set_source_rgb(cr, a.r, a.g, a.b);
            if (h_.bipolar(id)) { const double am = 1.5 * M_PI; if (av >= am) cairo_arc(cr, cx, cy, rad, am, av); else cairo_arc(cr, cx, cy, rad, av, am); }
            else cairo_arc(cr, cx, cy, rad, a0, av);
            cairo_stroke(cr);
            cairo_arc(cr, cx, cy, rad - 8, 0, 2 * M_PI);
            cairo_pattern_t* g = cairo_pattern_create_radial(cx - 5, cy - 6, 2, cx, cy, rad - 8);
            cairo_pattern_add_color_stop_rgb(g, 0, hot ? 0.36 : 0.30, hot ? 0.37 : 0.31, hot ? 0.41 : 0.35);
            cairo_pattern_add_color_stop_rgb(g, 1, 0.15, 0.155, 0.18);
            cairo_set_source(cr, g); cairo_fill(cr); cairo_pattern_destroy(g);
            cairo_set_line_width(cr, 2.5); cairo_set_source_rgb(cr, 0.95, 0.95, 0.97);
            cairo_move_to(cr, cx + std::cos(av) * 5, cy + std::sin(av) * 5); cairo_line_to(cr, cx + std::cos(av) * (rad - 10), cy + std::sin(av) * (rad - 10)); cairo_stroke(cr);
        }
        // routings: an outer arc per source from the value to value + depth; while mapping, the targets glow
        std::string shownVal = val;
        if (!k.global && h_.mappable && h_.mappable(k.id))
        {
            cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
            if (mapSrc_ > 0)
            {
                const Rgb mc = srcColour(mapSrc_);
                cairo_set_line_width(cr, 1.8); cairo_set_source_rgba(cr, mc.r, mc.g, mc.b, 0.70);
                cairo_arc(cr, cx, cy, rad + (spMode ? 6.5 : 9.0), 0, 2 * M_PI); cairo_stroke(cr);
                const float d = h_.modDepth(lane_, mapSrc_, k.id);
                if (!std::isnan(d)) { char b[32]; std::snprintf(b, sizeof b, "%+.0f%%", d * 100.0f); shownVal = b; }
            }
            double r2 = rad + (spMode ? 3.8 : 5.0);
            for (int src = 1; src <= 9; ++src)
            {
                const float d = h_.modDepth(lane_, src, k.id);
                if (std::isnan(d)) continue;
                const Rgb mc = srcColour(src);
                const double e = a0 + std::clamp((double)v + d, 0.0, 1.0) * (a1 - a0);
                cairo_set_line_width(cr, 3.0); cairo_set_source_rgb(cr, mc.r, mc.g, mc.b);
                if (e >= av) cairo_arc(cr, cx, cy, r2, av, e); else cairo_arc(cr, cx, cy, r2, e, av);
                cairo_stroke(cr);
                r2 += 3.6;
            }
        }
        cairo_set_line_cap(cr, CAIRO_LINE_CAP_BUTT);
        const bool onCauldron = spMode && k.section >= 0 && sections_[(size_t)k.section].cauldronVessel;
        if (onCauldron)
        {
            // Engraved brass readout badge directly below the Flame Red Valve on the Cauldron!
            const std::string pill = "FLAME " + shownVal;
            const double pw = 76.0, ph = 16.0, px = cx - pw * 0.5, py = cy + rad + 8.0;
            rrect(cr, px, py, pw, ph, 3.5);
            cairo_set_source_rgba(cr, 0.08, 0.05, 0.03, 0.92); cairo_fill_preserve(cr);
            cairo_pattern_t* br = sp::brassV(px, py, ph, 0.92);
            cairo_set_source(cr, br); cairo_set_line_width(cr, 1.0); cairo_stroke(cr); cairo_pattern_destroy(br);
            cairo_set_source_rgb(cr, hot ? 1.0 : 0.98, hot ? 0.94 : 0.90, hot ? 0.78 : 0.72);
            text(cr, pill, cx, py + 11.8, 10.2, true);
        }
        else
        {
            cairo_set_source_rgb(cr, hot ? 1.0 : (spMode ? 0.92 : 0.82), hot ? 0.92 : (spMode ? 0.88 : 0.83), hot ? 0.75 : (spMode ? 0.78 : 0.88));
            text(cr, shownVal, cx, spMode ? (cy + rad + 20.0) : (cy + 24 + 21), spMode ? 12.0 : 11.5);
        }
    }
    if (dim) { cairo_pop_group_to_source(cr); cairo_paint_with_alpha(cr, 0.3); cairo_restore(cr); }
}

} // namespace ebui
