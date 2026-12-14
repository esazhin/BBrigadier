// editor/ui_pipes.h - Ui: Steamworks: the pipes behind / in front of the sections and the live feedback loop
// (split out of editor.h, 2026-12-13: verbatim moves; included by editor.h)
// SPDX-License-Identifier: MIT
#pragma once
#include "ui.h"

namespace ebui {

// Steampunk background feed pipes (drawn behind BBD RESONATOR's sculpted waterwheel crest!)
inline void Ui::drawBackPipesSp(cairo_t* cr)
{
    std::vector<size_t> vis; int span = -1;
    for (size_t i = 0; i < sections_.size(); ++i) if (secShown(i)) { if (sections_[i].rowSpan > 1) span = (int)i; else vis.push_back(i); }
    if (page() == 0 && span >= 0)
    {
        // BLENDER -> BBD RESONATOR overhead feed pipe (Feedback-style smooth curved 3D copper pipe; wall collars drawn in front!)
        const Rect& b = secR_[(size_t)span];
        const int s1 = sections_[(size_t)span].row + sections_[(size_t)span].rowSpan;
        int f = -1; for (size_t i : vis) if (sections_[i].row == s1) { f = (int)i; break; }
        if (f >= 0)
        {
            const Rect& dst = secR_[(size_t)f];
            const double xa = b.x + b.w * 0.5, ya = b.y + b.h, yb = dst.y, xb = dst.x + dst.w * 0.5, ym = (ya + yb) * 0.5;
            sp::drawRoundedCopperPipe(cr, { { xa, ya }, { xa, ym }, { xb, ym }, { xb, yb } }, 10.0, 13.0, true);
        }
    }
}

// Static inter-module copper fittings, FX routing pipes & MOD manifold (baked into bgCache_!)
inline void Ui::drawFrontPipesStaticSp(cairo_t* cr)
{
    std::vector<size_t> vis; int span = -1;
    for (size_t i = 0; i < sections_.size(); ++i) if (secShown(i)) { if (sections_[i].rowSpan > 1) span = (int)i; else vis.push_back(i); }
    auto findByTitle = [&](const char* nm) -> int {
        for (size_t i : vis) if (std::strcmp(sections_[i].title, nm) == 0) return (int)i;
        return -1;
    };

    if (page() == 0)
    {
        auto lastIn = [&](int row) { int r = -1; for (size_t i : vis) if (sections_[i].row == row) r = (int)i; return r; };
        for (size_t j = 0; j + 1 < vis.size(); ++j)
        {
            const size_t i = vis[j], n = vis[j + 1];
            if (sections_[i].row != sections_[n].row || sections_[i].row > kSignalRows - 1) continue;
            const Rect& a = secR_[i]; const Rect& b = secR_[n];
            sp::drawPipeH(cr, a.x + a.w, b.x, a.y + a.h * 0.5, 18.0, true);
        }
        if (span >= 0)
        {
            const Rect& b = secR_[(size_t)span];
            const int s0 = sections_[(size_t)span].row, s1 = s0 + sections_[(size_t)span].rowSpan;
            for (int row = s0; row < s1; ++row)
            {
                const int l = lastIn(row);
                if (l < 0) continue;
                const Rect& a = secR_[(size_t)l];
                sp::drawPipeH(cr, a.x + a.w, b.x, a.y + a.h * 0.5, 18.0, true);
            }
            // Bolted wrap-around wall collars for the BLENDER -> BBD RESONATOR overhead feed pipe!
            int f = -1; for (size_t i : vis) if (sections_[i].row == s1) { f = (int)i; break; }
            if (f >= 0)
            {
                const Rect& dst = secR_[(size_t)f];
                sp::drawPipeWallCollarV(cr, b.x + b.w * 0.5, b.y + b.h, 0.96);
                sp::drawPipeWallCollarV(cr, dst.x + dst.w * 0.5, dst.y, 0.96);
            }
        }
    }
    else if (page() == 1)
    {
        // Dedicated 3-Row FX Hydraulic Routing (matches Digital's drawFxRouting!):
        //   Style 0 (Copper)         = Lane sends (A/B -> Chorus / Delay) & Chorus Out -> Delay
        //   Style 1 (Furnace-Orange) = Cauldron Insert (Lane A/B Cauldron Mix -> Cauldron Vessel -> CAULDRON)
        //   Style 2 (Teal Patina)    = Cauldron's own sends (CAULDRON -> BBD DELAY & BBD CHORUS from below!)
        //   Style 3 (Ringed Aqua)    = Late feedback returns (CHORUS OUT & DELAY OUT -> Cauldron Vessel Ports 3 & 4)
        const int sa = findByTitle("LANE A SENDS"), ch = findByTitle("BBD CHORUS"), co = findByTitle("CHORUS OUT");
        const int sb = findByTitle("LANE B SENDS"), dl = findByTitle("BBD DELAY"),  tc = findByTitle("DELAY OUT");
        const int cp = findByTitle("FLAME"),        ca = findByTitle("CAULDRON");
        if (sa >= 0 && sb >= 0 && ch >= 0 && dl >= 0)
        {
            const Rect& ra = secR_[(size_t)sa]; const Rect& rb = secR_[(size_t)sb];
            const Rect& rc = secR_[(size_t)ch]; const Rect& rd = secR_[(size_t)dl];
            const double xL = ra.x + ra.w;          // right edge of aligned LANE A / B SENDS (298)
            const double xR = rc.x;                 // left edge of aligned BBD CHORUS / DELAY (408)
            const double xTrackA = xL + 44.0;       // LANE A -> DELAY vertical track (342)
            const double xTrackB = xL + 78.0;       // LANE B -> CHORUS vertical track (376)
            const double yA_Ch = ra.y + 52.0;       // LANE A -> CHORUS direct
            const double yA_Dl = ra.y + 112.0;      // LANE A -> DELAY exit
            const double yB_Ch = rb.y + 52.0;       // LANE B -> CHORUS exit
            const double yB_Dl = rb.y + 132.0;      // LANE B -> DELAY direct
            const double yCh_InB = rc.y + 134.0;    // CHORUS lower-left inlet (from LANE B)
            const double yDl_InA = rd.y + 78.0;     // DELAY upper-left inlet (from LANE A)

            sp::drawRoundedTintedPipe(cr, { { xL, yA_Dl }, { xTrackA, yA_Dl }, { xTrackA, yDl_InA }, { xR, yDl_InA } }, 14.0, 12.0, 0, true);
            sp::drawRoundedTintedPipe(cr, { { xL, yB_Ch }, { xTrackB, yB_Ch }, { xTrackB, yCh_InB }, { xR, yCh_InB } }, 14.0, 12.0, 0, true);
            sp::drawRoundedTintedPipe(cr, { { xL, yA_Ch }, { xR, yA_Ch } }, 0.0, 12.0, 0, true);
            sp::drawRoundedTintedPipe(cr, { { xL, yB_Dl }, { xR, yB_Dl } }, 0.0, 12.0, 0, true);

            for (double y : { yA_Ch, yA_Dl, yB_Ch, yB_Dl }) sp::drawPipeWallCollarH(cr, xL, y, 0.92);
            for (double y : { yA_Ch, yCh_InB, yDl_InA, yB_Dl }) sp::drawPipeWallCollarH(cr, xR, y, 0.92);
        }
        if (ch >= 0 && co >= 0)
        {
            sp::drawPipeH(cr, secR_[(size_t)ch].x + secR_[(size_t)ch].w, secR_[(size_t)co].x, secR_[(size_t)ch].y + secR_[(size_t)ch].h * 0.5, 16.0, true);
        }
        // CAULDRON'S OWN SENDS (Teal Verdigris Patina Copper: CAULDRON right side -> up into BBD DELAY & BBD CHORUS from below!)
        if (ca >= 0 && dl >= 0 && ch >= 0 && tc >= 0)
        {
            const Rect& rca = secR_[(size_t)ca]; const Rect& rd = secR_[(size_t)dl];
            const Rect& rc  = secR_[(size_t)ch]; const Rect& rtc = secR_[(size_t)tc];
            const double ux   = 0.5 * (rd.x + rd.w + rtc.x);       // 1332: clean corridor between BBD DELAY & DELAY OUT
            const double gapY = 0.5 * (rc.y + rc.h + rd.y);        // 335: center of Row 0..1 gap
            const double dlyY = 650.0;                             // clean lower track in Row 1..2 gap (below returns at 596/620)
            const double xChIn = rc.x + rc.w - 64.0;               // 1008: bottom-right inlet of BBD CHORUS
            const double xDlIn = rd.x + rd.w - 68.0;               // 1244: bottom-right inlet of BBD DELAY
            const double yOutCh = rca.y + 72.0;                    // upper teal exit on CAULDRON right edge
            const double yOutDl = rca.y + 114.0;                   // lower teal exit on CAULDRON right edge

            sp::drawRoundedTintedPipe(cr, { { rca.x + rca.w, yOutCh }, { ux, yOutCh }, { ux, gapY }, { xChIn, gapY }, { xChIn, rc.y + rc.h } }, 14.0, 11.0, 2, true);
            sp::drawRoundedTintedPipe(cr, { { rca.x + rca.w, yOutDl }, { rca.x + rca.w + 38.0, yOutDl }, { rca.x + rca.w + 38.0, dlyY }, { xDlIn, dlyY }, { xDlIn, rd.y + rd.h } }, 14.0, 11.0, 2, true);

            sp::drawPipeWallCollarH(cr, rca.x + rca.w, yOutCh, 0.85);
            sp::drawPipeWallCollarH(cr, rca.x + rca.w, yOutDl, 0.85);
            sp::drawPipeWallCollarV(cr, xChIn, rc.y + rc.h, 0.88);
            sp::drawPipeWallCollarV(cr, xDlIn, rd.y + rd.h, 0.88);
            sp::drawPipeFlowArrow(cr, xChIn, rc.y + rc.h + 18.0, 3, { 0.36, 0.88, 0.84 });
            sp::drawPipeFlowArrow(cr, xDlIn, rd.y + rd.h + 18.0, 3, { 0.36, 0.88, 0.84 });
        }
        if (co >= 0 && dl >= 0)
        {
            // Chorus>Delay vertical drop (classic copper, cleanly over the teal horizontal track!)
            const Rect& a = secR_[(size_t)co]; const Rect& b = secR_[(size_t)dl];
            const double xa = a.x + 52.0;
            sp::drawRoundedTintedPipe(cr, { { xa, a.y + a.h }, { xa, b.y } }, 0.0, 12.0, 0, true);
            sp::drawPipeWallCollarV(cr, xa, a.y + a.h, 0.92);
            sp::drawPipeWallCollarV(cr, xa, b.y,       0.92);
            sp::drawPipeFlowArrow(cr, xa, 0.5 * (a.y + a.h + b.y), 1, { 0.94, 0.72, 0.42 });
        }
        // CAULDRON INSERT (Furnace-Orange Copper: Ports 1 & 2) + LATE RETURNS (Ringed Aqua-Glass: Ports 3 & 4)!
        if (cp >= 0 && sa >= 0 && sb >= 0 && co >= 0 && tc >= 0)
        {
            const Rect& ra = secR_[(size_t)sa]; const Rect& rb = secR_[(size_t)sb];
            const Rect& rco = secR_[(size_t)co]; const Rect& rtc = secR_[(size_t)tc];
            const Rect& rcp = secR_[(size_t)cp];
            const double ox = rcp.x + (rcp.w - 230.0) * 0.5;
            const double oy = rcp.y + (rcp.h - 250.0) * 0.5 + 4.0;
            const double xMan = ox + 26.0;                      // left face of 4-port bronze manifold on Cauldron
            const double yP0 = oy + 77.0;                       // Port 1: Lane A Cauldron Mix (Insert)
            const double yP1 = oy + 105.0;                      // Port 2: Lane B Cauldron Mix (Insert)
            const double yP2 = oy + 133.0;                      // Port 3: Chorus>Cauldron (Late Return)
            const double yP3 = oy + 161.0;                      // Port 4: Delay>Cauldron  (Late Return)

            // Insert Pipe 1 (Lane A Cauldron Mix -> Port 1, Furnace-Orange Copper)
            const double xLa = ra.x + ra.w, yLa = ra.y + 164.0;
            sp::drawRoundedTintedPipe(cr, { { xLa, yLa }, { xLa + 18.0, yLa }, { xLa + 18.0, yP0 }, { xMan, yP0 } }, 12.0, 11.5, 1, true);
            sp::drawPipeWallCollarH(cr, xLa, yLa, 0.88);
            sp::drawPipeFlowArrow(cr, xMan - 26.0, yP0, 0, { 1.00, 0.68, 0.28 });

            // Insert Pipe 2 (Lane B Cauldron Mix -> Port 2, Furnace-Orange Copper)
            const double xLb = rb.x + rb.w - 48.0, yLb = rb.y + rb.h;
            sp::drawRoundedTintedPipe(cr, { { xLb, yLb }, { xLb, yP1 }, { xMan, yP1 } }, 14.0, 11.5, 1, true);
            sp::drawPipeWallCollarV(cr, xLb, yLb, 0.88);
            sp::drawPipeFlowArrow(cr, xMan - 26.0, yP1, 0, { 1.00, 0.68, 0.28 });

            // Late Return Pipe 3 (Chorus>Cauldron -> Port 3, Ringed Aqua-Glass Tube routed cleanly right of DELAY OUT!)
            const double xCo = rco.x + rco.w, yCo = rco.y + rco.h * 0.5;
            sp::drawRoundedTintedPipe(cr, { { xCo, yCo }, { 1468.0, yCo }, { 1468.0, 596.0 }, { 352.0, 596.0 }, { 352.0, yP2 }, { xMan, yP2 } }, 12.0, 10.0, 3, true);
            sp::drawPipeWallCollarH(cr, xCo, yCo, 0.85);
            sp::drawPipeFlowArrow(cr, xMan - 26.0, yP2, 0, { 0.44, 0.94, 0.92 });

            // Late Return Pipe 4 (Delay>Cauldron -> Port 4, Ringed Aqua-Glass Tube!)
            const double xTc = rtc.x + rtc.w * 0.5, yTc = rtc.y + rtc.h;
            sp::drawRoundedTintedPipe(cr, { { xTc, yTc }, { xTc, 620.0 }, { 384.0, 620.0 }, { 384.0, yP3 }, { xMan, yP3 } }, 12.0, 10.0, 3, true);
            sp::drawPipeWallCollarV(cr, xTc, yTc, 0.85);
            sp::drawPipeFlowArrow(cr, xMan - 26.0, yP3, 0, { 0.44, 0.94, 0.92 });

            // Outlet pipe: Glass-Bronze Cauldron right shoulder -> CAULDRON params module (Furnace-Orange Copper!)
            if (ca >= 0)
            {
                const Rect& rca = secR_[(size_t)ca];
                const double yOut = rca.y + rca.h * 0.5;
                sp::drawRoundedTintedPipe(cr, { { ox + 184.0, yOut }, { rca.x, yOut } }, 0.0, 14.0, 1, true);
                sp::drawPipeWallCollarH(cr, ox + 184.0, yOut, 0.95);
                sp::drawPipeWallCollarH(cr, rca.x, yOut, 0.95);
                sp::drawPipeFlowArrow(cr, 0.5 * (ox + 184.0 + rca.x), yOut, 0, { 1.00, 0.68, 0.28 });
            }
        }
        if (dl >= 0 && tc >= 0)
        {
            // Drawn cleanly OVER the teal Cauldron->Chorus pipe at x=1332 so the short BBD DELAY -> DELAY OUT bridge stays crisp!
            sp::drawPipeH(cr, secR_[(size_t)dl].x + secR_[(size_t)dl].w, secR_[(size_t)tc].x, secR_[(size_t)dl].y + secR_[(size_t)dl].h * 0.5, 16.0, true);
        }
        // Engraved brass pipe routing legend plaque tucked along the bottom of the FX page!
        {
            const double lx = 34.0, ly = 918.0, lw = 890.0, lh = 26.0;
            rrect(cr, lx, ly, lw, lh, 5.0);
            cairo_set_source_rgba(cr, 0.07, 0.06, 0.045, 0.84); cairo_fill_preserve(cr);
            cairo_pattern_t* br = sp::brassV(lx, ly, lh, 0.80);
            cairo_set_source(cr, br); cairo_set_line_width(cr, 1.0); cairo_stroke(cr); cairo_pattern_destroy(br);
            auto item = [&](double x, int style, const char* label) {
                sp::drawRoundedTintedPipe(cr, { { x, ly + lh * 0.5 }, { x + 32.0, ly + lh * 0.5 } }, 0.0, 7.5, style, false);
                cairo_set_source_rgb(cr, 0.90, 0.85, 0.72);
                text(cr, label, x + 40.0, ly + 17.0, 10.5, true, -1);
            };
            item(lx + 14.0,  1, "Cauldron Insert (Mix)");
            item(lx + 210.0, 0, "Lane Sends");
            item(lx + 345.0, 2, "Cauldron Sends (To Chorus / Delay)");
            item(lx + 622.0, 3, "Returns into Cauldron (Late Loop)");
        }
    }
    else if (page() == 3)
    {
        // MOD A distribution manifold using Feedback-style 3D copper pipes + bolted wrap-around wall collars!
        const double ym = kTop + kRowH + kRowGap * 0.5;
        double x0 = W, x1 = 0;
        for (size_t i : vis) if (sections_[i].row == 1) { x0 = std::min(x0, secR_[i].x + 40.0); x1 = std::max(x1, secR_[i].x + secR_[i].w - 40.0); }
        if (x1 > x0)
        {
            for (size_t i : vis)
            {
                if (sections_[i].row == 0)
                {
                    const double sx = secR_[i].x + secR_[i].w * 0.5;
                    sp::drawRoundedCopperPipe(cr, { { sx, secR_[i].y + secR_[i].h }, { sx, ym } }, 0.0, 9.5, true);
                }
                else if (sections_[i].row == 1)
                {
                    const double sx = secR_[i].x + secR_[i].w * 0.5;
                    sp::drawRoundedCopperPipe(cr, { { sx, ym }, { sx, secR_[i].y } }, 0.0, 9.5, true);
                }
            }
            sp::drawRoundedCopperPipe(cr, { { x0, ym }, { x1, ym } }, 0.0, 10.5, true);
            for (size_t i : vis)
            {
                if (sections_[i].row == 0)
                {
                    const double sx = secR_[i].x + secR_[i].w * 0.5;
                    sp::drawPipeWallCollarV(cr, sx, secR_[i].y + secR_[i].h, 0.78);
                    sp::drawPipeWallCollarH(cr, sx, ym, 0.62);
                }
                else if (sections_[i].row == 1)
                {
                    const double sx = secR_[i].x + secR_[i].w * 0.5;
                    sp::drawPipeWallCollarV(cr, sx, secR_[i].y, 0.78);
                    sp::drawPipeWallCollarH(cr, sx, ym, 0.62);
                }
            }
        }
    }
}

// Live animated aqua-glass Feedback return loop (drawn over bgCache_ on Lane A/B!)
inline void Ui::drawFeedbackLoopLiveSp(cairo_t* cr)
{
    int res = -1, fb = -1;
    for (size_t i = 0; i < sections_.size(); ++i)
    {
        if (!secShown(i)) continue;
        if (std::strcmp(sections_[i].title, "BBD RESONATOR") == 0) res = (int)i;
        else if (std::strcmp(sections_[i].title, "FEEDBACK") == 0) fb = (int)i;
    }
    if (res >= 0 && fb >= 0)
    {
        const Rect& rr = secR_[(size_t)res]; const Rect& rf = secR_[(size_t)fb];
        const bool anim = animated();
        const float act = anim ? (float)anim_.fbLv : (h_.meter ? h_.meter(lane_, 2) : 0.0f);
        sp::drawFeedbackReturnLoop(cr, rr.x, rr.y, rr.w, rr.h, rf.x, rf.y, rf.w, rf.h, act, anim ? anim_.fbPhase : 0.0, anim);
    }
}

} // namespace ebui
