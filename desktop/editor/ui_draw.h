// editor/ui_draw.h - Ui: drawing: the cached chassis, frame, header, sections, flow arrows, FX routing, group tabs, source buttons, list
// (split out of editor.h, 2026-12-13: verbatim moves; included by editor.h)
// SPDX-License-Identifier: MIT
#pragma once
#include "ui.h"

namespace ebui {

// Static chassis cache key: changes ONLY on skin/tab/lane/page-tab/filter-model/MOD-slot changes (never on meters or animation!)
inline uint64_t Ui::staticChassisKey() const
{
    uint64_t k = 1469598103934665603ull;
    auto mix = [&](uint64_t v) { k ^= v; k *= 1099511628211ull; };
    mix((uint64_t)skinMode() + 1u);
    mix((uint64_t)page() + 11u);
    mix((uint64_t)lane_ + 29u);
    for (int g : gpage_) mix((uint64_t)g + 101u);
    for (size_t si = 0; si < sections_.size(); ++si)
    {
        if (!secShown(si)) continue;
        const Section& s = sections_[si];
        if (s.titleId >= 0)
        {
            const int id = s.page > 0 && !f_.pages[(size_t)s.page - 1].lane ? s.titleId : lane_ * f_.laneParams + s.titleId;
            mix((uint64_t)std::lround(h_.getNorm(id) * 100.0f) + 300u * si);
        }
        if (s.slot && h_.modSlotSrc) mix((uint64_t)h_.modSlotSrc(lane_, slotIndexOf(si)) + 700u * si);
    }
    return k;
}

inline void Ui::ensureStaticChassis(int pixW, int pixH)
{
    pixW = std::max(1, pixW);
    pixH = std::max(1, pixH);
    const uint64_t key = staticChassisKey();
    if (bgCache_ && bgKey_ == key && bgW_ == pixW && bgH_ == pixH) return;
    if (bgCache_ && (bgW_ != pixW || bgH_ != pixH)) { cairo_surface_destroy(bgCache_); bgCache_ = nullptr; }
    if (!bgCache_)
    {
        bgCache_ = cairo_image_surface_create(CAIRO_FORMAT_RGB24, pixW, pixH);
        bgW_ = pixW; bgH_ = pixH;
    }
    bgKey_ = key;
    cairo_t* bcr = cairo_create(bgCache_);
    if (pixW != W || pixH != H) cairo_scale(bcr, (double)pixW / (double)W, (double)pixH / (double)H);
    const bool spMode = steampunk();
    if (spMode) sp::drawBackground(bcr, W, H);
    else
    {
        cairo_pattern_t* bg = cairo_pattern_create_linear(0, 0, 0, H);
        cairo_pattern_add_color_stop_rgb(bg, 0, 0.105, 0.11, 0.125);
        cairo_pattern_add_color_stop_rgb(bg, 1, 0.07, 0.072, 0.082);
        cairo_set_source(bcr, bg); cairo_paint(bcr); cairo_pattern_destroy(bg);
    }
    if (spMode) sp::drawLogo(bcr);
    else { cairo_set_source_rgb(bcr, 0.93, 0.62, 0.25); text(bcr, "BBrigadier", 20, 46, 25, true, -1); }
    if (spMode) drawBackPipesSp(bcr);
    for (size_t s = 0; s < sections_.size(); ++s) if (secShown(s)) drawSectionStatic(bcr, s);
    if (spMode) drawFrontPipesStaticSp(bcr);
    else if (page() == 0) drawFlowArrows(bcr);
    else if (page() == 1) drawFxRouting(bcr);   // (Digital skin: the FX page's routes; a guide for the Steamworks pipes)
    cairo_destroy(bcr);
}

inline void Ui::draw(cairo_t* cr, int pixW, int pixH, bool fastResize)
{
    const bool spMode = steampunk();
    // 1. Blit resolution-matched weathered-copper chassis & static pipes 1:1 via opaque memcpy (<0.5 ms!),
    //    or during live window corner-dragging, bilinearly stretch existing bgCache_ (~3 ms) until resize settles.
    const int pw = std::max(1, pixW), ph = std::max(1, pixH);
    const bool reuseForResize = fastResize && bgCache_ && (bgW_ != pw || bgH_ != ph) && bgKey_ == staticChassisKey();
    if (!reuseForResize) ensureStaticChassis(pw, ph);
    cairo_save(cr);
    cairo_identity_matrix(cr);
    if (reuseForResize) cairo_scale(cr, (double)pw / (double)bgW_, (double)ph / (double)bgH_);
    cairo_set_source_surface(cr, bgCache_, 0.0, 0.0);
    cairo_pattern_set_filter(cairo_get_source(cr), reuseForResize ? CAIRO_FILTER_BILINEAR : CAIRO_FILTER_FAST);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_paint(cr);
    cairo_restore(cr);

    // 2. Dynamic header controls & module page tabs
    drawHeader(cr);
    drawGroupTabs(cr);

    // 3. Live hydraulic overlays (animated in Steamworks, static in Steampunk, digital meters in Digital!)
    for (size_t s = 0; s < sections_.size(); ++s) if (secShown(s)) drawSectionLive(cr, s);
    if (spMode && page() == 0) drawFeedbackLoopLiveSp(cr);

    // 4. Interactive controls + Blender capillary overlays
    for (size_t c = 0; c < ctls_.size(); ++c) if (shown(ctls_[c])) drawCtl(cr, c);
    if (spMode && page() == 0)
        for (size_t s = 0; s < sections_.size(); ++s)
            if (secShown(s) && sections_[s].rowSpan > 1)
                sp::drawBlenderSumpOverlay(cr, secR_[s].x, secR_[s].y, secR_[s].w, secR_[s].h);
    if (page() == 0 && laneOff())
    {
        cairo_set_source_rgb(cr, 0.93, 0.62, 0.25);
        text(cr, std::string("Lane ") + (char)('A' + lane_) + " is off: add voices (VOICES +) to play it", W / 2.0, kTop - 6, 13, true);
    }
    else if (page() == 0 && laneMuted(lane_))
    {
        cairo_set_source_rgb(cr, 0.95, 0.36, 0.30);
        text(cr, std::string("Lane ") + (char)('A' + lane_) + " is muted \xe2\x80\x94 click LANE " + (char)('A' + lane_) + " again to unmute", W / 2.0, kTop - 6, 13, true);
    }
    if (listOpen_) drawList(cr);
    if (saveOpen_) drawSave(cr);
}

inline void Ui::drawMeter(cairo_t* cr, double x, double ty, double w, double th, float lin, const Rgb& c)
{
    if (steampunk()) { sp::drawGlassMeter(cr, x, ty, w, th, meterPos(lin), lin); return; }
    rrect(cr, x, ty, w, th, 1.5); cairo_set_source_rgb(cr, 0.07, 0.075, 0.085); cairo_fill(cr);
    const double p = meterPos(lin);
    if (p <= 0.0) return;
    const double hgt = p * th;
    (void)c;                                                              // meters in meter colours, not the box's
    if (lin >= 0.89f) cairo_set_source_rgb(cr, 0.95, 0.3, 0.25);           // ~-1 dB and up: hot
    else if (lin >= 0.5f) cairo_set_source_rgb(cr, 0.95, 0.78, 0.3);       // -6 dB and up
    else cairo_set_source_rgb(cr, 0.42, 0.85, 0.52);
    cairo_rectangle(cr, x, ty + th - hgt, w, hgt); cairo_fill(cr);
}

inline void Ui::drawHeader(cairo_t* cr)
{
    const bool spMode = steampunk();
    // (logo is baked into bgCache_)
    // lane tabs
    for (int l = 0; l < tabs(); ++l)
    {
        const Rect& r = tabR_[l];
        if (l >= f_.lanes)
        {
            const bool on = l == tab_;
            if (spMode)
            {
                const Rgb tabTint = on ? Rgb{ 0.92, 0.72, 0.34 } : Rgb{ 0.24, 0.30, 0.31 };
                sp::drawPatinaBrassButton(cr, r.x, r.y, r.w, r.h, tabTint, on, false, 6.0, true);
                if (on) cairo_set_source_rgb(cr, 0.12, 0.08, 0.04); else cairo_set_source_rgb(cr, 0.90, 0.86, 0.78);
            }
            else
            {
                rrect(cr, r.x, r.y, r.w, r.h, 6);
                if (on) cairo_set_source_rgb(cr, 0.93, 0.62, 0.25); else cairo_set_source_rgb(cr, 0.17, 0.18, 0.21);
                cairo_fill(cr);
                if (on) cairo_set_source_rgb(cr, 0.08, 0.08, 0.09); else cairo_set_source_rgb(cr, 0.88, 0.89, 0.92);
            }
            const std::string tLab = f_.pages[(size_t)(l - f_.lanes)].name + (f_.pages[(size_t)(l - f_.lanes)].lane ? std::string(" ") + (char)('A' + lane_) : std::string());
            text(cr, tLab, r.x + r.w / 2, r.y + 26, tLab.size() > 6 ? 11.2 : 12.2, true);
            continue;
        }
        const int nv = f_.voicesId >= 0 ? (int)std::lround(h_.getNorm(l * f_.laneParams + f_.voicesId) * (h_.steps(l * f_.laneParams + f_.voicesId) - 1)) : 0;
        const bool on = l == tab_;
        const bool muted = laneMuted(l);
        if (spMode)
        {
            const Rgb tabTint = muted ? (on ? Rgb{ 0.44, 0.26, 0.20 } : Rgb{ 0.24, 0.16, 0.16 })
                                      : (on ? Rgb{ 0.92, 0.72, 0.34 } : (nv ? Rgb{ 0.30, 0.34, 0.32 } : Rgb{ 0.20, 0.23, 0.24 }));
            sp::drawPatinaBrassButton(cr, r.x, r.y, r.w, r.h, tabTint, on && !muted, false, 6.0, true);
            if (muted) cairo_set_source_rgba(cr, 0.78, 0.68, 0.62, 0.62);
            else if (on) cairo_set_source_rgb(cr, 0.12, 0.08, 0.04);
            else cairo_set_source_rgb(cr, nv ? 0.90 : 0.48, nv ? 0.86 : 0.48, nv ? 0.78 : 0.46);
        }
        else
        {
            rrect(cr, r.x, r.y, r.w, r.h, 6);
            if (muted) cairo_set_source_rgb(cr, on ? 0.32 : 0.16, on ? 0.18 : 0.13, on ? 0.18 : 0.14);
            else if (on) cairo_set_source_rgb(cr, 0.93, 0.62, 0.25);
            else cairo_set_source_rgb(cr, 0.17, 0.18, 0.21);
            cairo_fill(cr);
            if (muted) cairo_set_source_rgba(cr, 0.78, 0.66, 0.66, 0.62);
            else if (on) cairo_set_source_rgb(cr, 0.08, 0.08, 0.09);
            else cairo_set_source_rgb(cr, nv ? 0.88 : 0.45, nv ? 0.89 : 0.46, nv ? 0.92 : 0.5);
        }
        if (muted && spMode)
        {
            text(cr, std::string("LANE ") + (char)('A' + l), r.x + r.w / 2, r.y + 15.0, 11.2, true);
            sp::drawCrossedBucket(cr, r.x + r.w * 0.5, r.y + 29.0, 21.0);
        }
        else
        {
            text(cr, std::string("LANE ") + (char)('A' + l), r.x + r.w / 2, r.y + 19, 12.0, true);
            char b[24];
            if (muted) std::snprintf(b, sizeof b, "MUTED");
            else std::snprintf(b, sizeof b, nv == 0 ? "off" : (nv == 1 ? "mono" : "%d voices"), nv);
            text(cr, b, r.x + r.w / 2, r.y + 35, 9.8);
            if (muted)
            {
                cairo_save(cr);
                cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
                const double m = 10.0;
                cairo_set_line_width(cr, 3.2); cairo_set_source_rgba(cr, 0.06, 0.04, 0.04, 0.50);
                cairo_move_to(cr, r.x + m, r.y + 8.0); cairo_line_to(cr, r.x + r.w - m, r.y + r.h - 8.0); cairo_stroke(cr);
                cairo_move_to(cr, r.x + r.w - m, r.y + 8.0); cairo_line_to(cr, r.x + m, r.y + r.h - 8.0); cairo_stroke(cr);
                cairo_set_line_width(cr, 1.8); cairo_set_source_rgba(cr, 0.95, 0.26, 0.22, 0.78);
                cairo_move_to(cr, r.x + m, r.y + 8.0); cairo_line_to(cr, r.x + r.w - m, r.y + r.h - 8.0); cairo_stroke(cr);
                cairo_move_to(cr, r.x + r.w - m, r.y + 8.0); cairo_line_to(cr, r.x + m, r.y + r.h - 8.0); cairo_stroke(cr);
                cairo_restore(cr);
            }
        }
    }
    // preset (< and > are heavy brushed patina brass buttons!)
    auto button = [&](const Rect& r, const char* s) {
        if (spMode)
        {
            sp::drawPatinaBrassButton(cr, r.x, r.y, r.w, r.h, { 0.74, 0.56, 0.30 }, false, true, 6.0, true);
            cairo_set_source_rgb(cr, 0.96, 0.90, 0.76);
        }
        else { rrect(cr, r.x, r.y, r.w, r.h, 6); cairo_set_source_rgb(cr, 0.17, 0.18, 0.21); cairo_fill(cr); cairo_set_source_rgb(cr, 0.85, 0.86, 0.9); }
        text(cr, s, r.x + r.w / 2, r.y + 27, 16, true);
    };
    button(prevR_, "<"); button(nextR_, ">");
    if (saveR_.w > 0)
    {
        button(saveR_, "");
        cairo_set_source_rgb(cr, spMode ? 0.98 : 0.95, spMode ? 0.94 : 0.95, spMode ? 0.84 : 0.97);
        text(cr, "SAVE", saveR_.x + saveR_.w / 2, saveR_.y + 26.5, 12.8, true);
    }
    rrect(cr, nameR_.x, nameR_.y, nameR_.w, nameR_.h, 6);
    if (spMode)
    {
        cairo_set_source_rgb(cr, 0.09, 0.105, 0.11); cairo_fill_preserve(cr);
        cairo_pattern_t* br = sp::brassV(nameR_.x, nameR_.y, nameR_.h, 0.92);
        cairo_set_source(cr, br); cairo_set_line_width(cr, 1.4); cairo_stroke(cr); cairo_pattern_destroy(br);
        cairo_set_source_rgb(cr, 0.96, 0.93, 0.85);
    }
    else
    {
        cairo_set_source_rgb(cr, 0.13, 0.135, 0.16); cairo_fill_preserve(cr);
        cairo_set_source_rgb(cr, 0.93, 0.62, 0.25); cairo_set_line_width(cr, 1.2); cairo_stroke(cr);
        cairo_set_source_rgb(cr, 0.95, 0.95, 0.97);
    }
    {
        const std::string pn = (h_.presetShown ? h_.presetShown() : h_.programName(h_.program())) + (h_.presetModified && h_.presetModified() ? " *" : "");
        double fs = 14.5;
        ebui::applyUiFont(cr, true, fs);
        cairo_text_extents_t e; cairo_text_extents(cr, pn.c_str(), &e);
        const double maxW = nameR_.w - 46.0;
        if (e.width > maxW && e.width > 1.0) fs *= maxW / e.width;
        text(cr, pn, nameR_.x + (nameR_.w - 32.0) * 0.5, nameR_.y + 27, fs, true);
    }
    cairo_set_source_rgb(cr, spMode ? 0.66 : 0.5, spMode ? 0.62 : 0.52, spMode ? 0.54 : 0.58);
    char b[32];
    if (h_.program() >= 0) std::snprintf(b, sizeof b, "%d/%d", h_.program() + 1, h_.numPrograms());
    else std::snprintf(b, sizeof b, "-/%d", h_.numPrograms());                        // (a user preset whose file has gone)
    text(cr, b, nameR_.x + nameR_.w - 7, nameR_.y + 26, 9.8, false, 1);

    // < DICE > Wavestate-style randomizer button right next to Preset bar
    if (spMode)
    {
        sp::drawPatinaBrassButton(cr, diceR_.x, diceR_.y, diceR_.w, diceR_.h, { 0.72, 0.42, 0.28 }, false, true, 6.0, true);
    }
    else
    {
        rrect(cr, diceR_.x, diceR_.y, diceR_.w, diceR_.h, 6);
        cairo_set_source_rgb(cr, 0.14, 0.145, 0.175); cairo_fill_preserve(cr);
        cairo_set_source_rgb(cr, 0.93, 0.62, 0.25); cairo_set_line_width(cr, 1.2); cairo_stroke(cr);
    }
    const bool canBack = dicePos_ > 0;
    cairo_set_source_rgba(cr, spMode ? 0.96 : 0.93, spMode ? 0.84 : 0.62, spMode ? 0.56 : 0.25, canBack ? 0.96 : 0.30);
    text(cr, "<", diceR_.x + 14.0, diceR_.y + 27.0, 15.0, true);
    cairo_set_source_rgb(cr, spMode ? 0.96 : 0.93, spMode ? 0.84 : 0.62, spMode ? 0.56 : 0.25);
    text(cr, ">", diceR_.x + diceR_.w - 14.0, diceR_.y + 27.0, 15.0, true);
    cairo_set_source_rgb(cr, spMode ? 0.98 : 0.95, spMode ? 0.94 : 0.95, spMode ? 0.84 : 0.97);
    text(cr, "DICE", diceR_.x + diceR_.w * 0.5, diceR_.y + (dicePos_ > 0 ? 22.0 : 26.5), 12.8, true);
    if (dicePos_ > 0)
    {
        char hb[16]; std::snprintf(hb, sizeof hb, "#%d", dicePos_);
        cairo_set_source_rgb(cr, spMode ? 0.82 : 0.66, spMode ? 0.74 : 0.68, spMode ? 0.56 : 0.74);
        text(cr, hb, diceR_.x + diceR_.w * 0.5, diceR_.y + 35.5, 9.2, false);
    }
}

// Static half of each module panel (baked into bgCache_ — zero per-frame copper tiling cost!)
inline void Ui::drawSectionStatic(cairo_t* cr, size_t si)
{
    const Rect& r = secR_[si];
    const Section& s = sections_[si];
    const bool spMode = steampunk();
    std::string t = s.title;
    if (s.titleId >= 0) { const int id = s.page > 0 && !f_.pages[(size_t)s.page - 1].lane ? s.titleId : lane_ * f_.laneParams + s.titleId; t += h_.text(id, h_.getNorm(id)); }

    if (spMode && s.cauldronVessel) return; // Glass-Bronze Cauldron is a free-standing physical vessel (no rectangular panel behind it!)
    if (!spMode)
    {
        const Rect dr = s.cauldronVessel ? Rect{ r.x + 60.0, 678.0, 112.0, kRowH } : r;
        rrect(cr, dr.x, dr.y, dr.w, dr.h, 10);
        cairo_set_source_rgb(cr, 0.135, 0.14, 0.16); cairo_fill_preserve(cr);
        cairo_set_source_rgba(cr, s.accent.r, s.accent.g, s.accent.b, 0.35); cairo_set_line_width(cr, 1.0); cairo_stroke(cr);
        rrect(cr, dr.x + 10, dr.y + 10, 4, 16, 2); cairo_set_source_rgb(cr, s.accent.r, s.accent.g, s.accent.b); cairo_fill(cr);
        cairo_set_source_rgb(cr, 0.88, 0.89, 0.92); text(cr, t, dr.x + 22, dr.y + 24, 13, true, -1);
        return;
    }

    // ---- Steampunk / Steamworks copper enclosure (weathered patina + riveted brass corner gussets!) ----------
    const int slotSrc = (s.slot && h_.modSlotSrc) ? h_.modSlotSrc(lane_, slotIndexOf(si)) : 0;
    const Rgb sc = slotSrc > 0 ? srcColour(slotSrc) : Rgb{ 0, 0, 0 };
    sp::drawApothecaryPanel(cr, r.x, r.y, r.w, r.h, slotSrc > 0, sc, s.slot);

    if (page() == 3 && !s.slot)
    {
        sp::drawModHeaderTube(cr, r.x, r.y, r.w, s.accent, t);
    }
    else
    {
        if (slotSrc > 0)
        {
            cairo_set_source_rgb(cr, std::min(1.0, sc.r * 0.45 + 0.55), std::min(1.0, sc.g * 0.45 + 0.55), std::min(1.0, sc.b * 0.45 + 0.55));
        }
        else cairo_set_source_rgb(cr, 0.94, 0.89, 0.78);
        if (s.meterOnly >= 0) text(cr, t, r.x + r.w * 0.5, r.y + 23, 12.0, true, 0);
        else                  text(cr, t, r.x + 20, r.y + 23, 12.5, true, -1);
    }

    if (s.rowSpan > 1)
    {
        // BLENDER: Solid 3D cylindrical weathered copper boiler tank + top/bottom domes + 4-bolt flanges (static chassis!)
        sp::drawBlenderVesselBackdrop(cr, r.x, r.y, r.w, r.h);
    }
}

// Live per-frame hydraulic embellishments & meters (lightweight overlay over bgCache_!)
inline void Ui::drawSectionLive(cairo_t* cr, size_t si)
{
    const Rect& r = secR_[si];
    const Section& s = sections_[si];
    const bool spMode = steampunk();
    const bool anim   = animated();

    if (!spMode)
    {
        if (s.meterOnly >= 0 && h_.meter && page() == 0)
        {
            const float lin = h_.meter(lane_, s.meterOnly);
            const double mw = 14.0, ty = r.y + 42.0, th = r.h - 74.0;
            drawMeter(cr, r.x + (r.w - mw) * 0.5, ty, mw, th, lin, s.accent);
            char db[24];
            if (lin <= 0.0005f) std::snprintf(db, sizeof db, "-inf");
            else std::snprintf(db, sizeof db, "%.1f dB", 20.0 * std::log10((double)lin));
            cairo_set_source_rgb(cr, 0.78, 0.80, 0.85);
            text(cr, db, r.x + r.w * 0.5, r.y + r.h - 12.0, 10.0, true);
            return;
        }
        if (s.meterRight >= 0 && h_.meter && page() == 0)
        {
            double mx = r.x + r.w - 12, ty = r.y + 60, th = r.h - 98, mw = 6, ly = r.y + 46;
            if (!s.faders)
            {
                const Ctl* last = nullptr;
                for (const Ctl& k : ctls_) if (k.section == (int)si && k.kind == Kind::Knob) last = &k;
                if (last) { const double kcx = last->r.x + last->r.w / 2, kcy = last->r.y + 62; mx = kcx + 33; th = 40; ty = kcy - th / 2; mw = 5; ly = ty - 6; }
            }
            cairo_set_source_rgb(cr, 0.72, 0.74, 0.8);
            if (s.meterLabel) text(cr, s.meterLabel, mx + mw / 2, ly, 9, true);
            drawMeter(cr, mx, ty, mw, th, h_.meter(lane_, s.meterRight), s.accent);
        }
        return;
    }

    if (page() == 0 && std::strcmp(s.title, "BBD RESONATOR") == 0)
    {
        const int st = f_.stagesId >= 0 ? (int)std::lround(h_.getNorm(lane_ * f_.laneParams + f_.stagesId) * (h_.steps(lane_ * f_.laneParams + f_.stagesId) - 1)) : 4;
        const float lv = anim ? (float)anim_.resLv : (h_.meter ? (float)meterPos(h_.meter(lane_, 7)) : 0.0f);
        sp::drawBbdConduitAndWheel(cr, r.x, r.y, s.gtabs ? (r.w - 154.0) : r.w, st, lv, anim ? anim_.resPhase : 0.0);
    }
    if (page() == 0 && std::strcmp(s.title, "OUTPUT") == 0)
    {
        sp::drawOutputSpout(cr, r.x, r.y, r.w, r.h, anim_.outLv, anim_.outVoices, anim_.outPhase, anim);
    }
    if (page() == 1 && std::strcmp(s.title, "BBD CHORUS") == 0)
    {
        const double gx0 = r.x + 126.0, gx1 = (s.gtabs ? r.x + r.w - 122.0 : r.x + r.w - 24.0);
        sp::drawFxBbdConduit(cr, gx0, gx1, r.y, anim ? (float)anim_.chLv : 0.0f, anim ? anim_.chPhase : 0.0);
    }
    if (page() == 1 && std::strcmp(s.title, "BBD DELAY") == 0)
    {
        const double gx0 = r.x + 126.0, gx1 = (s.gtabs ? r.x + r.w - 224.0 : r.x + r.w - 24.0);
        sp::drawFxBbdConduit(cr, gx0, gx1, r.y, anim ? (float)anim_.dlLv : 0.0f, anim ? anim_.dlPhase : 0.0);
    }
    if (page() == 1 && s.cauldronVessel)
    {
        const bool caOn = f_.caOnId >= 0 ? h_.getNorm(f_.caOnId) >= 0.5f : true;
        const double fl = f_.caFlameId >= 0 ? (double)h_.getNorm(f_.caFlameId) : 0.4;
        const double dp = f_.caDepthId >= 0 ? (double)h_.getNorm(f_.caDepthId) : 0.5;
        const bool lid  = f_.caLidId >= 0 ? h_.getNorm(f_.caLidId) >= 0.5f : false;
        sp::drawCauldronVessel(cr, r.x, r.y, r.w, r.h, fl, dp, lid, caOn,
                               anim ? anim_.caLv : 0.0, anim ? anim_.caPhase : 0.65, anim);
        return;
    }
    if (s.meterOnly >= 0 && h_.meter && page() == 0)
    {
        // Standalone BBD IN signal-level brass gauge module (left of BBD RESONATOR!)
        const float lin = h_.meter(lane_, s.meterOnly);
        const double lv = meterPos(lin);
        sp::drawStandaloneInGauge(cr, r.x + r.w * 0.5, r.y + r.h * 0.54, 29.0, lv, lin);
    }
}

// arrows: along each signal row (0..2) between the boxes shown; rows that lead into a box spanning rows (the
// BLENDER) end in it, and it leads down to the next row; other rows lead down to the next one
inline void Ui::drawFlowArrows(cairo_t* cr)
{
    cairo_set_source_rgb(cr, 0.42, 0.44, 0.5); cairo_set_line_width(cr, 2.0);
    auto head = [cr](double x, double y, bool down) {
        if (down) { cairo_move_to(cr, x, y); cairo_line_to(cr, x - 5, y - 8); cairo_line_to(cr, x + 5, y - 8); }
        else { cairo_move_to(cr, x, y); cairo_line_to(cr, x - 8, y - 5); cairo_line_to(cr, x - 8, y + 5); }
        cairo_close_path(cr); cairo_fill(cr);
    };
    auto across = [&](double x0, double x1, double y) { cairo_move_to(cr, x0, y); cairo_line_to(cr, x1 - 2, y); cairo_stroke(cr); head(x1, y, false); };
    std::vector<size_t> vis; int span = -1;
    for (size_t i = 0; i < sections_.size(); ++i) if (secShown(i)) { if (sections_[i].rowSpan > 1) span = (int)i; else vis.push_back(i); }
    auto lastIn = [&](int row) { int r = -1; for (size_t i : vis) if (sections_[i].row == row) r = (int)i; return r; };
    auto firstIn = [&](int row) { for (size_t i : vis) if (sections_[i].row == row) return (int)i; return -1; };
    for (size_t j = 0; j + 1 < vis.size(); ++j)
    {
        const size_t i = vis[j], n = vis[j + 1];
        if (sections_[i].row != sections_[n].row || sections_[i].row > kSignalRows - 1) continue;
        const Rect& a = secR_[i]; const Rect& b = secR_[n];
        across(a.x + a.w + 4, b.x - 4, a.y + a.h / 2);
    }
    auto down = [&](const Rect& a, const Rect& b) {
        const double xa = a.x + a.w - 30, ya = a.y + a.h + 1, yb = b.y - 1, xb = b.x + 30, ym = (ya + yb) / 2;
        cairo_move_to(cr, xa, ya); cairo_line_to(cr, xa, ym); cairo_line_to(cr, xb, ym); cairo_line_to(cr, xb, yb - 6); cairo_stroke(cr);
        head(xb, yb, true);
    };
    const int s0 = span >= 0 ? sections_[(size_t)span].row : -1, s1 = span >= 0 ? s0 + sections_[(size_t)span].rowSpan : -1;
    if (span >= 0)
    {
        const Rect& b = secR_[(size_t)span];
        for (int row = s0; row < s1; ++row)
        {
            const int l = lastIn(row);
            if (l < 0) continue;
            const Rect& a = secR_[(size_t)l];
            across(a.x + a.w + 4, b.x - 4, a.y + a.h / 2);
        }
        const int f = firstIn(s1);
        if (f >= 0) down(b, secR_[(size_t)f]);
    }
    for (int row = 0; row + 1 < kSignalRows; ++row)
    {
        if (span >= 0 && row >= s0 && row < s1) continue;     // these rows end in the spanning box
        const int l = lastIn(row), f = firstIn(row + 1);
        if (l >= 0 && f >= 0) down(secR_[(size_t)l], secR_[(size_t)f]);
    }
}

// FX page routes (Digital skin; Claude 2026-12-09 with Eugene's OK - the reference for the Steamworks pipes):
//   ORANGE  the CAULDRON INSERT: each lane's "Cauldron Mix" -> FLAME -> CAULDRON (lanes A and B join one bus)
//   GREY    sends: each lane's Chorus / Delay sends (both lanes reach both effects), CHORUS OUT -> Delay
//   TEAL    the cauldron's own sends (CAULDRON MORE page: To Chorus / To Delay), up into the chorus and the delay
//   DASHED  returns INTO the cauldron: Chorus>Cauldron, Delay>Cauldron (they arrive one chunk late: a safe loop)
// Positions come from the boxes as laid out (secR_), so a layout change moves the routes with it.
inline void Ui::drawFxRouting(cairo_t* cr)
{
    auto find = [&](const char* t) { for (size_t i = 0; i < sections_.size(); ++i) if (secShown(i) && std::strcmp(sections_[i].title, t) == 0) return (int)i; return -1; };
    const int la = find("LANE A SENDS"), lb = find("LANE B SENDS"), ch = find("BBD CHORUS"), co = find("CHORUS OUT");
    const int dl = find("BBD DELAY"), dout = find("DELAY OUT"), fl = find("FLAME"), ca = find("CAULDRON");
    if (la < 0 || lb < 0 || ch < 0 || co < 0 || dl < 0 || dout < 0 || ca < 0) return;
    const Rect A = secR_[(size_t)la], B = secR_[(size_t)lb], C = secR_[(size_t)ch], CO = secR_[(size_t)co];
    const Rect D = secR_[(size_t)dl], DO = secR_[(size_t)dout], K = secR_[(size_t)ca];
    const Rect F = fl >= 0 ? Rect{ secR_[(size_t)fl].x + 60.0, 678.0, 112.0, kRowH } : K;   // (the FLAME box as drawn)
    auto col = [cr](double r, double g, double b, double w, bool dash) {
        cairo_set_source_rgb(cr, r, g, b); cairo_set_line_width(cr, w);
        const double d[] = { 6.0, 4.0 }; cairo_set_dash(cr, d, dash ? 2 : 0, 0.0);
    };
    auto head = [cr](double x, double y, int dir) {   // 0 right, 1 down, 2 left, 3 up
        cairo_set_dash(cr, nullptr, 0, 0.0);
        const double a[4][4] = { { -8, -5, -8, 5 }, { -5, -8, 5, -8 }, { 8, -5, 8, 5 }, { -5, 8, 5, 8 } };
        cairo_move_to(cr, x, y); cairo_line_to(cr, x + a[dir][0], y + a[dir][1]); cairo_line_to(cr, x + a[dir][2], y + a[dir][3]);
        cairo_close_path(cr); cairo_fill(cr);
    };
    auto path = [cr](std::initializer_list<std::pair<double, double>> pts) {
        bool first = true; for (auto& p : pts) { if (first) cairo_move_to(cr, p.first, p.second); else cairo_line_to(cr, p.first, p.second); first = false; }
        cairo_stroke(cr);
    };
    auto dot = [cr](double x, double y) { cairo_arc(cr, x, y, 3.5, 0, 6.2832); cairo_fill(cr); };
    const double laY = A.y + A.h * 0.5, lbY = B.y + B.h * 0.5, kY = K.y + K.h * 0.5;
    // GREY: sends. A send bus right of the lanes; both lanes join it, it feeds the chorus (row 0) and the delay (row 1)
    const double sx = A.x + A.w + 44.0;
    col(0.46, 0.48, 0.55, 2.0, false);
    path({ { A.x + A.w + 3, laY - 14 }, { sx, laY - 14 } }); path({ { B.x + B.w + 3, lbY - 14 }, { sx, lbY - 14 } });
    path({ { sx, laY - 14 }, { sx, lbY - 14 } }); dot(sx, laY - 14); dot(sx, lbY - 14);
    path({ { sx, laY - 14 }, { C.x - 4, laY - 14 } }); head(C.x - 2, laY - 14, 0);
    path({ { sx, lbY - 14 }, { D.x - 4, lbY - 14 } }); head(D.x - 2, lbY - 14, 0);
    // chorus -> its out box, delay -> its out box; CHORUS OUT -> the delay (Chorus>Delay)
    path({ { C.x + C.w + 3, C.y + C.h * 0.5 }, { CO.x - 4, C.y + C.h * 0.5 } }); head(CO.x - 2, C.y + C.h * 0.5, 0);
    path({ { D.x + D.w + 3, D.y + D.h * 0.5 }, { DO.x - 4, D.y + D.h * 0.5 } }); head(DO.x - 2, D.y + D.h * 0.5, 0);
    const double cdx = std::min(CO.x + 40.0, D.x + D.w - 30.0);
    path({ { cdx, CO.y + CO.h + 3 }, { cdx, D.y - 4 } }); head(cdx, D.y - 2, 1);
    // ORANGE: the insert. The lanes' Cauldron Mix down a bus to the FLAME and the CAULDRON
    const double ix = A.x + A.w + 18.0;
    col(0.93, 0.55, 0.20, 2.6, false);
    path({ { A.x + A.w + 3, laY + 22 }, { ix, laY + 22 } }); path({ { B.x + B.w + 3, lbY + 22 }, { ix, lbY + 22 } });
    path({ { ix, laY + 22 }, { ix, kY }, { F.x - 4, kY } }); head(F.x - 2, kY, 0); dot(ix, lbY + 22);
    if (fl >= 0) { path({ { F.x + F.w + 3, kY }, { K.x - 4, kY } }); head(K.x - 2, kY, 0); }
    // TEAL: the cauldron's own sends - out of its right side, up the gap between the delay and DELAY OUT, into the
    // delay (from below) and on up into the chorus (from below, in the gap between the rows)
    const double ux = 0.5 * (D.x + D.w + DO.x), gapY = 0.5 * (C.y + C.h + D.y), kTop = K.y - 4;
    col(0.32, 0.84, 0.78, 2.2, false);
    path({ { K.x + K.w + 3, kY - 20 }, { ux, kY - 20 }, { ux, gapY }, { C.x + C.w - 60, gapY }, { C.x + C.w - 60, C.y + C.h + 4 } });
    head(C.x + C.w - 60, C.y + C.h + 2, 3);
    const double dly = 0.5 * (D.y + D.h + K.y);
    path({ { ux, dly }, { D.x + D.w - 60, dly }, { D.x + D.w - 60, D.y + D.h + 4 } }); head(D.x + D.w - 60, D.y + D.h + 2, 3); dot(ux, dly);
    // DASHED TEAL: chorus / delay returns INTO the cauldron (one chunk late)
    col(0.32, 0.84, 0.78, 1.6, true);
    const double rx = DO.x + DO.w * 0.5, rY = kTop - 12;
    path({ { CO.x + CO.w + 3, CO.y + CO.h * 0.5 }, { CO.x + CO.w + 22, CO.y + CO.h * 0.5 }, { CO.x + CO.w + 22, DO.y - 14 }, { rx, DO.y - 14 }, { rx, DO.y - 3 } });
    path({ { rx, DO.y + DO.h + 3 }, { rx, rY }, { K.x + K.w - 40, rY }, { K.x + K.w - 40, kTop } }); head(K.x + K.w - 40, kTop + 2, 1);
    cairo_set_dash(cr, nullptr, 0, 0.0);
    // legend
    const double lx = 40, ly = K.y + K.h + 30;
    auto key = [&](double x, double r, double g, double b, bool dash, const char* t) {
        col(r, g, b, 2.4, dash); path({ { x, ly }, { x + 28, ly } }); cairo_set_dash(cr, nullptr, 0, 0.0);
        cairo_set_source_rgb(cr, 0.62, 0.64, 0.70); text(cr, t, x + 36, ly + 4, 11, false, -1);
    };
    key(lx, 0.93, 0.55, 0.20, false, "Cauldron insert (Cauldron Mix)");
    key(lx + 250, 0.46, 0.48, 0.55, false, "Sends");
    key(lx + 360, 0.32, 0.84, 0.78, false, "Cauldron's own sends");
    key(lx + 560, 0.32, 0.84, 0.78, true, "Returns into the cauldron");
}

inline void Ui::drawGroupTabs(cairo_t* cr)
{
    const bool spMode = steampunk();
    for (const GTab& t : gtabR_)
    {
        if (t.uiPage != page()) continue;
        const bool on = gpage_[(size_t)t.group] == t.page;
        Rgb a{ 0.6, 0.62, 0.7 };
        for (const auto& sc : sections_) if (sc.group == t.group) { a = sc.accent; break; }
        if (spMode)
        {
            const Rgb tabTint = on ? Rgb{ 0.92, 0.72, 0.34 } : Rgb{ 0.24, 0.30, 0.31 };
            sp::drawPatinaBrassButton(cr, t.r.x, t.r.y, t.r.w, t.r.h, tabTint, on, false, 4.0, false);
            if (on) cairo_set_source_rgb(cr, 0.12, 0.08, 0.04); else cairo_set_source_rgb(cr, 0.86, 0.82, 0.72);
        }
        else
        {
            rrect(cr, t.r.x, t.r.y, t.r.w, t.r.h, 4);
            if (on) cairo_set_source_rgb(cr, a.r, a.g, a.b); else cairo_set_source_rgb(cr, 0.09, 0.095, 0.11);
            cairo_fill_preserve(cr);
            cairo_set_source_rgba(cr, a.r, a.g, a.b, 0.7); cairo_set_line_width(cr, 1.0); cairo_stroke(cr);
            if (on) cairo_set_source_rgb(cr, 0.08, 0.08, 0.09); else cairo_set_source_rgb(cr, a.r, a.g, a.b);
        }
        text(cr, t.name, t.r.x + t.r.w / 2, t.r.y + 14, 10, true);
    }
}

inline void Ui::drawSourceButton(cairo_t* cr, const Rect& b, int src, double size)
{
    const Rgb c = srcColour(src);
    const bool on = mapSrc_ == src;
    if (steampunk())
    {
        // Heavy colored-patina brass button (brushed brass + weathered colored patina + corner pins!)
        if (on)
        {
            rrect(cr, b.x - 2.5, b.y - 2.5, b.w + 5, b.h + 5, 6);
            cairo_set_source_rgba(cr, c.r, c.g, c.b, 0.38); cairo_fill(cr);
        }
        sp::drawPatinaBrassButton(cr, b.x, b.y, b.w, b.h, c, on, true, 4.5, true);
        if (on) cairo_set_source_rgb(cr, 0.07, 0.06, 0.05); else cairo_set_source_rgb(cr, 0.97, 0.95, 0.90);
        text(cr, h_.modSrcName ? h_.modSrcName(src) : "?", b.x + b.w / 2, b.y + b.h / 2 + size * 0.36, size, true);
    }
    else
    {
        rrect(cr, b.x, b.y, b.w, b.h, 5);
        if (on) cairo_set_source_rgb(cr, c.r, c.g, c.b); else cairo_set_source_rgb(cr, 0.09, 0.095, 0.11);
        cairo_fill_preserve(cr);
        cairo_set_source_rgba(cr, c.r, c.g, c.b, on ? 1.0 : 0.6); cairo_set_line_width(cr, 1.2); cairo_stroke(cr);
        if (on) cairo_set_source_rgb(cr, 0.08, 0.08, 0.09); else cairo_set_source_rgb(cr, c.r, c.g, c.b);
        text(cr, h_.modSrcName ? h_.modSrcName(src) : "?", b.x + b.w / 2, b.y + b.h / 2 + size * 0.36, size, true);
    }
    const float lv = h_.srcLevel ? h_.srcLevel(src) : NAN;
    if (lv == lv && lv > 0.004f)
    {   // the live value (is the controller arriving?): a bar along the bottom edge
        cairo_set_source_rgba(cr, c.r, c.g, c.b, on ? 0.5 : 0.95);
        cairo_rectangle(cr, b.x + 3, b.y + b.h - 4, (b.w - 6) * std::min(1.0f, lv), 2.5); cairo_fill(cr);
    }
}

inline void Ui::drawSave(cairo_t* cr)
{
    const bool spMode = steampunk();
    const Rgb gold = spMode ? Rgb{ 0.82, 0.65, 0.36 } : Rgb{ 0.93, 0.62, 0.25 };
    cairo_set_source_rgba(cr, 0, 0, 0, 0.48); cairo_paint(cr);
    const Rect b = saveBox();
    rrect(cr, b.x, b.y, b.w, b.h, 8);
    cairo_set_source_rgb(cr, spMode ? 0.11 : 0.15, spMode ? 0.135 : 0.155, spMode ? 0.14 : 0.18); cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, gold.r, gold.g, gold.b); cairo_set_line_width(cr, 1.3); cairo_stroke(cr);
    text(cr, "SAVE PRESET", b.x + 14, b.y + 24, 13, true, -1);
    cairo_set_source_rgb(cr, 0.95, 0.70, 0.45);
    text(cr, saveMsg_, b.x + b.w - 14, b.y + 24, 12.5, false, 1);
    // the name
    const Rect f{ b.x + 14, b.y + 34, b.w - 28, 34 };
    rrect(cr, f.x, f.y, f.w, f.h, 5); cairo_set_source_rgb(cr, 0.05, 0.055, 0.06); cairo_fill(cr);
    ebui::applyUiFont(cr, false, 16);
    cairo_text_extents_t e; cairo_text_extents(cr, saveText_.c_str(), &e);
    cairo_save(cr); cairo_rectangle(cr, f.x + 4, f.y, f.w - 8, f.h); cairo_clip(cr);
    const double tx = f.x + 10 - std::max(0.0, e.x_advance - (f.w - 24));     // a long name: its end in view
    if (saveFresh_) { cairo_set_source_rgba(cr, gold.r, gold.g, gold.b, 0.45); cairo_rectangle(cr, tx - 2, f.y + 6, e.x_advance + 4, f.h - 12); cairo_fill(cr); }
    cairo_set_source_rgb(cr, 0.95, 0.94, 0.90); text(cr, saveText_, tx, f.y + 23, 16, false, -1);
    if (!saveFresh_) { cairo_rectangle(cr, tx + e.x_advance + 1, f.y + 7, 1.6, f.h - 14); cairo_fill(cr); }
    cairo_restore(cr);
    // where it goes
    std::string where = h_.userFolder();
    ebui::applyUiFont(cr, false, 11.5);
    for (cairo_text_extents(cr, where.c_str(), &e); e.x_advance > b.w - 28 && where.size() > 8; cairo_text_extents(cr, where.c_str(), &e)) where = "..." + where.substr(where.compare(0, 3, "...") == 0 ? 5 : 4);
    cairo_set_source_rgb(cr, 0.62, 0.62, 0.60); text(cr, where, b.x + 14, b.y + 88, 11.5, false, -1);
    for (const bool ok : { false, true })
    {
        const Rect k = saveBtn(ok);
        rrect(cr, k.x, k.y, k.w, k.h, 5);
        if (ok) cairo_set_source_rgb(cr, gold.r, gold.g, gold.b); else cairo_set_source_rgb(cr, 0.24, 0.25, 0.27);
        cairo_fill(cr);
        if (ok) cairo_set_source_rgb(cr, 0.08, 0.07, 0.05); else cairo_set_source_rgb(cr, 0.9, 0.89, 0.86);
        text(cr, ok ? (saveReplace_ ? "REPLACE" : "SAVE") : "CANCEL", k.x + k.w / 2, k.y + 20, 13, true);
    }
}

inline void Ui::drawList(cairo_t* cr)
{
    const bool spMode = steampunk();
    cairo_set_source_rgba(cr, 0, 0, 0, 0.48); cairo_paint(cr);
    const Rect r = listRect();
    rrect(cr, r.x, r.y, r.w, r.h, 8);
    cairo_set_source_rgb(cr, spMode ? 0.11 : 0.15, spMode ? 0.135 : 0.155, spMode ? 0.14 : 0.18); cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, spMode ? 0.80 : 0.93, spMode ? 0.65 : 0.62, spMode ? 0.38 : 0.25); cairo_set_line_width(cr, 1.3); cairo_stroke(cr);
    const bool bar = listScrolls();
    const double rowW = r.w - 12 - (bar ? kListBar + 6 : 0);
    cairo_save(cr);
    cairo_rectangle(cr, r.x + 2, r.y + 2, r.w - 4, r.h - 4); cairo_clip(cr);
    const int k1 = std::min(h_.numPrograms(), listScroll_ + listRows());
    for (int k = listScroll_; k < k1; ++k)
    {
        const double y = r.y + 6 + (k - listScroll_) * kListRow;
        if (k == h_.program()) { rrect(cr, r.x + 6, y, rowW, 28, 5); cairo_set_source_rgb(cr, spMode ? 0.82 : 0.93, spMode ? 0.65 : 0.62, spMode ? 0.36 : 0.25); cairo_fill(cr); cairo_set_source_rgb(cr, 0.08, 0.07, 0.05); }
        else cairo_set_source_rgb(cr, spMode ? 0.92 : 0.88, spMode ? 0.88 : 0.89, spMode ? 0.80 : 0.92);
        text(cr, h_.programName(k), r.x + 20, y + 20, 15, k == h_.program(), -1);
        if (h_.isUserProgram && h_.isUserProgram(k))
        {
            text(cr, "USER", r.x + rowW - 2, y + 19, 10, true, 1);
            if (k > listScroll_ && !h_.isUserProgram(k - 1))
            {
                cairo_set_source_rgba(cr, 1, 1, 1, 0.25); cairo_set_line_width(cr, 1.0);
                cairo_move_to(cr, r.x + 14, y - 1); cairo_line_to(cr, r.x + rowW, y - 1); cairo_stroke(cr);
            }
        }
    }
    if (bar)
    {
        const Rect b = listBarRect();
        const int n = h_.numPrograms();
        rrect(cr, b.x, b.y, b.w, b.h, b.w / 2); cairo_set_source_rgba(cr, 1, 1, 1, 0.08); cairo_fill(cr);
        const double th = std::max(24.0, b.h * listRows() / (double)n);
        const double ty = b.y + (b.h - th) * listScroll_ / (double)listMaxScroll();
        rrect(cr, b.x + 2, ty, b.w - 4, th, (b.w - 4) / 2);
        cairo_set_source_rgb(cr, spMode ? 0.80 : 0.93, spMode ? 0.65 : 0.62, spMode ? 0.38 : 0.25); cairo_fill(cr);
    }
    cairo_restore(cr);
}

} // namespace ebui
