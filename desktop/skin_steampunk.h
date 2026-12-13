// skin_steampunk.h - "Apothecary Waterworks & Victorian Hydraulics" skin for ExciteBBD.
// Composites real high-res photorealistic sprites extracted directly from the approved mockups (embedded in
// skin_assets.h, zero external runtime files) with crisp live Cairo needles, dynamic liquid fills, Bitwig-style
// color-coded modulation rings/bars, and the Victorian Double-Pole Copper Knife Switch for Quality.
#pragma once
#include <cairo/cairo.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>
#include "skin_assets.h"
#include "font_assets.h"

namespace ebui {

struct Rgb { double r, g, b; };

namespace sp {

inline void rrect(cairo_t* cr, double x, double y, double w, double h, double r)
{
    r = std::min(r, std::min(w, h) * 0.5);
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -M_PI * 0.5, 0.0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0.0, M_PI * 0.5);
    cairo_arc(cr, x + r, y + h - r, r, M_PI * 0.5, M_PI);
    cairo_arc(cr, x + r, y + r, r, M_PI, M_PI * 1.5);
    cairo_close_path(cr);
}

inline void text(cairo_t* cr, const std::string& s, double cx, double y, double size, bool bold = false, int align = 0, const char* /*family*/ = "Sans")
{
    ebui::applyUiFont(cr, bold, size);
    cairo_text_extents_t e;
    cairo_text_extents(cr, s.c_str(), &e);
    const double x = align == 0 ? cx - e.width * 0.5 - e.x_bearing : (align < 0 ? cx : cx - e.width - e.x_bearing);
    cairo_move_to(cr, x, y);
    cairo_show_text(cr, s.c_str());
    cairo_new_path(cr);
}

// ---- Sprite drawing helpers (SIMD bilinear scaling for 60 fps live UI) ---------------------------------------------
inline void drawImg(cairo_t* cr, cairo_surface_t* s, double x, double y, double w, double h, double alpha = 1.0)
{
    if (!s || w <= 0.1 || h <= 0.1) return;
    const int sw = cairo_image_surface_get_width(s);
    const int sh = cairo_image_surface_get_height(s);
    if (sw <= 0 || sh <= 0) return;
    cairo_save(cr);
    cairo_translate(cr, x, y);
    cairo_scale(cr, w / sw, h / sh);
    cairo_set_source_surface(cr, s, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
    if (alpha >= 0.999) cairo_paint(cr);
    else cairo_paint_with_alpha(cr, alpha);
    cairo_restore(cr);
}

inline void drawImgFlipped(cairo_t* cr, cairo_surface_t* s, double x, double y, double w, double h, bool flipX, bool flipY, double alpha = 1.0)
{
    if (!s) return;
    const int sw = cairo_image_surface_get_width(s);
    const int sh = cairo_image_surface_get_height(s);
    if (sw <= 0 || sh <= 0) return;
    cairo_save(cr);
    cairo_translate(cr, x + (flipX ? w : 0.0), y + (flipY ? h : 0.0));
    cairo_scale(cr, (flipX ? -w : w) / sw, (flipY ? -h : h) / sh);
    cairo_set_source_surface(cr, s, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
    if (alpha >= 0.999) cairo_paint(cr);
    else cairo_paint_with_alpha(cr, alpha);
    cairo_restore(cr);
}

inline void drawImgRot(cairo_t* cr, cairo_surface_t* s, double cx, double cy, double w, double h, double rad, double alpha = 1.0)
{
    if (!s) return;
    const int sw = cairo_image_surface_get_width(s);
    const int sh = cairo_image_surface_get_height(s);
    if (sw <= 0 || sh <= 0) return;
    cairo_save(cr);
    cairo_translate(cr, cx, cy);
    cairo_rotate(cr, rad);
    cairo_scale(cr, w / sw, h / sh);
    cairo_translate(cr, -sw * 0.5, -sh * 0.5);
    cairo_set_source_surface(cr, s, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
    if (alpha >= 0.999) cairo_paint(cr);
    else cairo_paint_with_alpha(cr, alpha);
    cairo_restore(cr);
}

// Draw a vertical 3-slice of a sight-glass tube (preserves brass top & bottom caps without stretching them!)
inline void drawTube3Slice(cairo_t* cr, cairo_surface_t* s, double x, double y, double w, double h, double alpha = 1.0)
{
    if (!s || w <= 1 || h <= 4) return;
    const double sw = cairo_image_surface_get_width(s);
    const double sh = cairo_image_surface_get_height(s);
    if (sw <= 0 || sh <= 0) return;
    const double capSrc = 26.0; // brass cap height in 174px source sprite
    const double capDst = std::min(h * 0.25, w * (capSrc / sw));
    auto slice = [&](double sy0, double sy1, double dy0, double dy1) {
        if (dy1 <= dy0 + 0.2 || sy1 <= sy0 + 0.2) return;
        cairo_save(cr);
        cairo_rectangle(cr, x, dy0, w, dy1 - dy0);
        cairo_clip(cr);
        cairo_translate(cr, x, dy0);
        cairo_scale(cr, w / sw, (dy1 - dy0) / (sy1 - sy0));
        cairo_set_source_surface(cr, s, 0, -sy0);
        cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
        if (alpha >= 0.999) cairo_paint(cr);
        else cairo_paint_with_alpha(cr, alpha);
        cairo_restore(cr);
    };
    slice(0.0, capSrc, y, y + capDst);
    slice(capSrc, sh - capSrc, y + capDst, y + h - capDst);
    slice(sh - capSrc, sh, y + h - capDst, y + h);
}

// ---- Metallic gradients --------------------------------------------------------------------------------------------
inline cairo_pattern_t* brassV(double x, double y, double h, double k = 1.0)
{
    cairo_pattern_t* g = cairo_pattern_create_linear(x, y, x, y + h);
    cairo_pattern_add_color_stop_rgb(g, 0.00, 0.84 * k, 0.69 * k, 0.42 * k);
    cairo_pattern_add_color_stop_rgb(g, 0.38, 0.65 * k, 0.50 * k, 0.28 * k);
    cairo_pattern_add_color_stop_rgb(g, 0.78, 0.42 * k, 0.31 * k, 0.16 * k);
    cairo_pattern_add_color_stop_rgb(g, 1.00, 0.58 * k, 0.44 * k, 0.24 * k);
    return g;
}

inline cairo_pattern_t* brassH(double x, double y, double w, double k = 1.0)
{
    cairo_pattern_t* g = cairo_pattern_create_linear(x, y, x + w, y);
    cairo_pattern_add_color_stop_rgb(g, 0.00, 0.44 * k, 0.33 * k, 0.18 * k);
    cairo_pattern_add_color_stop_rgb(g, 0.28, 0.82 * k, 0.67 * k, 0.40 * k);
    cairo_pattern_add_color_stop_rgb(g, 0.58, 0.60 * k, 0.46 * k, 0.25 * k);
    cairo_pattern_add_color_stop_rgb(g, 0.86, 0.85 * k, 0.71 * k, 0.44 * k);
    cairo_pattern_add_color_stop_rgb(g, 1.00, 0.40 * k, 0.30 * k, 0.16 * k);
    return g;
}

inline cairo_pattern_t* copperV(double x, double y, double h, double k = 1.0)
{
    cairo_pattern_t* g = cairo_pattern_create_linear(x, y, x, y + h);
    cairo_pattern_add_color_stop_rgb(g, 0.00, 0.44 * k, 0.22 * k, 0.13 * k);
    cairo_pattern_add_color_stop_rgb(g, 0.32, 0.88 * k, 0.54 * k, 0.33 * k);
    cairo_pattern_add_color_stop_rgb(g, 0.65, 0.68 * k, 0.37 * k, 0.21 * k);
    cairo_pattern_add_color_stop_rgb(g, 1.00, 0.34 * k, 0.17 * k, 0.10 * k);
    return g;
}

inline cairo_pattern_t* copperH(double x, double y, double w, double k = 1.0)
{
    cairo_pattern_t* g = cairo_pattern_create_linear(x, y, x + w, y);
    cairo_pattern_add_color_stop_rgb(g, 0.00, 0.42 * k, 0.21 * k, 0.12 * k);
    cairo_pattern_add_color_stop_rgb(g, 0.32, 0.86 * k, 0.53 * k, 0.32 * k);
    cairo_pattern_add_color_stop_rgb(g, 0.68, 0.66 * k, 0.36 * k, 0.20 * k);
    cairo_pattern_add_color_stop_rgb(g, 1.00, 0.34 * k, 0.17 * k, 0.10 * k);
    return g;
}

inline void drawScrew(cairo_t* cr, double cx, double cy, double r)
{
    cairo_pattern_t* g = cairo_pattern_create_radial(cx - r * 0.3, cy - r * 0.3, r * 0.1, cx, cy, r);
    cairo_pattern_add_color_stop_rgb(g, 0.0, 0.84, 0.69, 0.43);
    cairo_pattern_add_color_stop_rgb(g, 0.7, 0.50, 0.38, 0.21);
    cairo_pattern_add_color_stop_rgb(g, 1.0, 0.22, 0.16, 0.09);
    cairo_arc(cr, cx, cy, r, 0, 2 * M_PI);
    cairo_set_source(cr, g);
    cairo_fill(cr);
    cairo_pattern_destroy(g);
    cairo_set_source_rgba(cr, 0.10, 0.07, 0.04, 0.72);
    cairo_set_line_width(cr, std::max(0.7, r * 0.32));
    cairo_move_to(cr, cx - r * 0.55, cy - r * 0.45);
    cairo_line_to(cr, cx + r * 0.55, cy + r * 0.45);
    cairo_stroke(cr);
}

inline void drawPilotLamp(cairo_t* cr, double cx, double cy, double r, bool on, const Rgb& glow = { 1.0, 0.76, 0.26 })
{
    cairo_pattern_t* bz = brassV(cx, cy - r * 1.32, r * 2.64, 0.92);
    cairo_arc(cr, cx, cy, r * 1.32, 0, 2 * M_PI);
    cairo_set_source(cr, bz);
    cairo_fill(cr);
    cairo_pattern_destroy(bz);
    cairo_arc(cr, cx, cy, r * 1.04, 0, 2 * M_PI);
    cairo_set_source_rgb(cr, 0.07, 0.08, 0.09);
    cairo_fill(cr);

    if (on)
    {
        cairo_pattern_t* h = cairo_pattern_create_radial(cx, cy, r * 0.15, cx, cy, r * 2.5);
        cairo_pattern_add_color_stop_rgba(h, 0.0, glow.r, glow.g, glow.b, 0.60);
        cairo_pattern_add_color_stop_rgba(h, 0.5, glow.r * 0.9, glow.g * 0.65, glow.b * 0.35, 0.20);
        cairo_pattern_add_color_stop_rgba(h, 1.0, glow.r * 0.8, glow.g * 0.5, glow.b * 0.2, 0.0);
        cairo_arc(cr, cx, cy, r * 2.5, 0, 2 * M_PI);
        cairo_set_source(cr, h);
        cairo_fill(cr);
        cairo_pattern_destroy(h);

        cairo_pattern_t* lg = cairo_pattern_create_radial(cx - r * 0.25, cy - r * 0.28, r * 0.08, cx, cy, r);
        cairo_pattern_add_color_stop_rgb(lg, 0.0, 1.0, 0.98, 0.90);
        cairo_pattern_add_color_stop_rgb(lg, 0.45, glow.r, glow.g, glow.b);
        cairo_pattern_add_color_stop_rgb(lg, 0.9, glow.r * 0.65, glow.g * 0.38, glow.b * 0.18);
        cairo_pattern_add_color_stop_rgb(lg, 1.0, 0.28, 0.12, 0.05);
        cairo_arc(cr, cx, cy, r, 0, 2 * M_PI);
        cairo_set_source(cr, lg);
        cairo_fill(cr);
        cairo_pattern_destroy(lg);
    }
    else
    {
        cairo_pattern_t* lg = cairo_pattern_create_radial(cx - r * 0.25, cy - r * 0.25, r * 0.1, cx, cy, r);
        cairo_pattern_add_color_stop_rgb(lg, 0.0, 0.28, 0.26, 0.23);
        cairo_pattern_add_color_stop_rgb(lg, 0.75, 0.13, 0.12, 0.11);
        cairo_pattern_add_color_stop_rgb(lg, 1.0, 0.07, 0.07, 0.07);
        cairo_arc(cr, cx, cy, r, 0, 2 * M_PI);
        cairo_set_source(cr, lg);
        cairo_fill(cr);
        cairo_pattern_destroy(lg);
    }
    cairo_arc(cr, cx - r * 0.3, cy - r * 0.3, r * 0.25, 0, 2 * M_PI);
    cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, on ? 0.65 : 0.20);
    cairo_fill(cr);
}

// ---- Background, Rugged Weathered Apothecary Patina & Top Bar Ornaments -------------------------------------------
inline void drawBackground(cairo_t* cr, int W, int H)
{
    const Assets& A = assets();
    // Base deep oiled-bronze / oxidized verdigris slate gradient
    cairo_pattern_t* bg = cairo_pattern_create_linear(0, 0, 0, H);
    cairo_pattern_add_color_stop_rgb(bg, 0.0, 0.11, 0.155, 0.16);
    cairo_pattern_add_color_stop_rgb(bg, 0.5, 0.085, 0.122, 0.128);
    cairo_pattern_add_color_stop_rgb(bg, 1.0, 0.062, 0.090, 0.096);
    cairo_set_source(cr, bg);
    cairo_paint(cr);
    cairo_pattern_destroy(bg);

    // Rich rugged old-Apothecary mottled bronze/verdigris metal patina texture
    if (A.patina_tile)
    {
        cairo_save(cr);
        cairo_pattern_t* pt = cairo_pattern_create_for_surface(A.patina_tile);
        cairo_pattern_set_extend(pt, CAIRO_EXTEND_REPEAT);
        cairo_set_source(cr, pt);
        cairo_paint_with_alpha(cr, 0.80);
        cairo_pattern_destroy(pt);
        cairo_restore(cr);
    }

    // Warm antique brass studio glow from top-center + aged dark vignette around outer edges
    cairo_pattern_t* glow = cairo_pattern_create_radial(W * 0.5, 110, 60, W * 0.5, H * 0.45, W * 0.72);
    cairo_pattern_add_color_stop_rgba(glow, 0.0, 0.82, 0.62, 0.32, 0.11);
    cairo_pattern_add_color_stop_rgba(glow, 0.65, 0.0, 0.0, 0.0, 0.02);
    cairo_pattern_add_color_stop_rgba(glow, 1.0, 0.01, 0.02, 0.02, 0.42);
    cairo_set_source(cr, glow);
    cairo_paint(cr);
    cairo_pattern_destroy(glow);

    // Real weathered copper patina top header plate (same authentic aged copper metal as the modules, taller 76px for centered elements!)
    const double hdrH = 76.0;
    cairo_save(cr);
    cairo_rectangle(cr, 0, 0, W, hdrH);
    cairo_clip(cr);

    cairo_pattern_t* hb = cairo_pattern_create_linear(0, 0, 0, hdrH);
    cairo_pattern_add_color_stop_rgb(hb, 0.0, 0.24, 0.145, 0.10);
    cairo_pattern_add_color_stop_rgb(hb, 0.5, 0.18, 0.110, 0.08);
    cairo_pattern_add_color_stop_rgb(hb, 1.0, 0.13, 0.080, 0.06);
    cairo_set_source(cr, hb); cairo_paint(cr); cairo_pattern_destroy(hb);

    if (A.copper_panel_tile)
    {
        cairo_save(cr);
        cairo_translate(cr, -42.0, -18.0);
        cairo_pattern_t* pt = cairo_pattern_create_for_surface(A.copper_panel_tile);
        cairo_pattern_set_extend(pt, CAIRO_EXTEND_REPEAT);
        cairo_set_source(cr, pt); cairo_paint_with_alpha(cr, 0.94);
        cairo_pattern_destroy(pt);
        cairo_restore(cr);
        if (A.copper_panel_tile2)
        {
            cairo_save(cr);
            cairo_translate(cr, -175.0, -64.0);
            cairo_pattern_t* pt2 = cairo_pattern_create_for_surface(A.copper_panel_tile2);
            cairo_pattern_set_extend(pt2, CAIRO_EXTEND_REPEAT);
            cairo_set_source(cr, pt2); cairo_paint_with_alpha(cr, 0.36);
            cairo_pattern_destroy(pt2);
            cairo_restore(cr);
        }
    }

    // Subtle warm top catchlight + dark tarnished bottom edge bevel on the copper header plate
    cairo_pattern_t* hv = cairo_pattern_create_linear(0, 0, 0, hdrH);
    cairo_pattern_add_color_stop_rgba(hv, 0.00, 0.95, 0.68, 0.42, 0.10);
    cairo_pattern_add_color_stop_rgba(hv, 0.45, 0.00, 0.00, 0.00, 0.00);
    cairo_pattern_add_color_stop_rgba(hv, 1.00, 0.02, 0.01, 0.008, 0.38);
    cairo_set_source(cr, hv); cairo_paint(cr); cairo_pattern_destroy(hv);
    cairo_restore(cr);

    // Embossed double brass molding rail separating header from panels
    cairo_pattern_t* hl = brassH(0, hdrH - 2.0, W, 0.96);
    cairo_set_source(cr, hl);
    cairo_set_line_width(cr, 2.2);
    cairo_move_to(cr, 0, hdrH - 1.5); cairo_line_to(cr, W, hdrH - 1.5); cairo_stroke(cr);
    cairo_pattern_destroy(hl);
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.68);
    cairo_set_line_width(cr, 1.4);
    cairo_move_to(cr, 0, hdrH + 0.5); cairo_line_to(cr, W, hdrH + 0.5); cairo_stroke(cr);

    // Symmetrical scalloped bronze corner gussets + 3D metal rivet pins on ALL FOUR corners of the top header bar!
    auto hdrCorner = [&](double cx, double cy, double sx, double sy) {
        cairo_save(cr);
        cairo_translate(cr, cx, cy);
        cairo_scale(cr, sx, sy);
        cairo_move_to(cr, 0.0, 0.0);
        cairo_line_to(cr, 20.0, 0.0);
        cairo_curve_to(cr, 18.0, 11.0, 11.0, 18.0, 0.0, 20.0);
        cairo_close_path(cr);
        cairo_pattern_t* gg = cairo_pattern_create_linear(0, 0, 19, 19);
        cairo_pattern_add_color_stop_rgb(gg, 0.0, 0.84, 0.68, 0.42);
        cairo_pattern_add_color_stop_rgb(gg, 0.55, 0.54, 0.41, 0.24);
        cairo_pattern_add_color_stop_rgb(gg, 1.0, 0.30, 0.22, 0.13);
        cairo_set_source(cr, gg); cairo_fill_preserve(cr); cairo_pattern_destroy(gg);
        cairo_set_source_rgba(cr, 0.05, 0.04, 0.03, 0.82);
        cairo_set_line_width(cr, 0.9); cairo_stroke(cr);
        const double px = 7.4, py = 7.4, pr = 2.8;
        cairo_arc(cr, px + 0.5, py + 0.7, pr + 0.3, 0, 2 * M_PI);
        cairo_set_source_rgba(cr, 0, 0, 0, 0.55); cairo_fill(cr);
        cairo_pattern_t* pin = cairo_pattern_create_radial(px - 1.0, py - 1.0, 0.3, px, py, pr);
        cairo_pattern_add_color_stop_rgb(pin, 0.0, 0.98, 0.88, 0.62);
        cairo_pattern_add_color_stop_rgb(pin, 0.55, 0.66, 0.50, 0.28);
        cairo_pattern_add_color_stop_rgb(pin, 1.0, 0.24, 0.17, 0.09);
        cairo_arc(cr, px, py, pr, 0, 2 * M_PI);
        cairo_set_source(cr, pin); cairo_fill(cr); cairo_pattern_destroy(pin);
        cairo_restore(cr);
    };
    hdrCorner(0, 0,  1.0,  1.0);
    hdrCorner(W, 0, -1.0,  1.0);
    hdrCorner(0, hdrH - 1.5,  1.0, -1.0);
    hdrCorner(W, hdrH - 1.5, -1.0, -1.0);
}

// ---- Signature Patina Brass Button (used on Lane Tabs, Preset < >, LFO 1/2, Mod Sources, Page Tabs, Selectors!) ----
inline void drawPatinaBrassButton(cairo_t* cr, double x, double y, double w, double h, const Rgb& patinaTint,
                                  bool lit, bool hot = false, double rad = 5.0, bool pins = true)
{
    const Assets& A = assets();
    // Cast drop shadow
    rrect(cr, x + 1.0, y + 1.8, w, h, rad);
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.45);
    cairo_fill(cr);

    // Metallic brushed brass base + colored oxidized patina wash
    cairo_save(cr);
    rrect(cr, x, y, w, h, rad);
    cairo_clip(cr);

    const double kB = lit ? 1.06 : (hot ? 0.86 : 0.56);
    cairo_pattern_t* base = cairo_pattern_create_linear(x, y, x, y + h);
    // Blend authentic antique brass with rich oxidized colored patina!
    const double mixP = lit ? 0.72 : (hot ? 0.68 : 0.48);
    auto mixC = [&](double brass, double pat) { return brass * (1.0 - mixP) + pat * mixP; };
    const double hiP = lit ? 1.08 : (hot ? 0.82 : 0.62);
    const double mdP = lit ? 0.88 : (hot ? 0.58 : 0.40);
    const double loP = lit ? 0.60 : (hot ? 0.36 : 0.24);
    cairo_pattern_add_color_stop_rgb(base, 0.00, std::min(1.0, mixC(0.84 * kB, patinaTint.r * hiP)),
                                                 std::min(1.0, mixC(0.69 * kB, patinaTint.g * hiP)),
                                                 std::min(1.0, mixC(0.40 * kB, patinaTint.b * hiP)));
    cairo_pattern_add_color_stop_rgb(base, 0.50, std::min(1.0, mixC(0.62 * kB, patinaTint.r * mdP)),
                                                 std::min(1.0, mixC(0.48 * kB, patinaTint.g * mdP)),
                                                 std::min(1.0, mixC(0.26 * kB, patinaTint.b * mdP)));
    cairo_pattern_add_color_stop_rgb(base, 1.00, std::min(1.0, mixC(0.38 * kB, patinaTint.r * loP)),
                                                 std::min(1.0, mixC(0.28 * kB, patinaTint.g * loP)),
                                                 std::min(1.0, mixC(0.15 * kB, patinaTint.b * loP)));
    cairo_set_source(cr, base); cairo_paint(cr); cairo_pattern_destroy(base);

    // Heavy rugged weathered patina texture overlay inside the brass button!
    if (A.patina_tile)
    {
        cairo_pattern_t* pt = cairo_pattern_create_for_surface(A.patina_tile);
        cairo_pattern_set_extend(pt, CAIRO_EXTEND_REPEAT);
        cairo_set_source(cr, pt);
        cairo_paint_with_alpha(cr, lit ? 0.20 : 0.32);
        cairo_pattern_destroy(pt);
    }

    // Subtle top metallic bevel sheen
    cairo_set_source_rgba(cr, 1.0, 0.96, 0.84, lit ? 0.26 : 0.16);
    cairo_rectangle(cr, x + 2.0, y + 1.2, w - 4.0, std::max(1.5, h * 0.14));
    cairo_fill(cr);
    cairo_restore(cr);

    // Heavy beveled antique brass border (with colored patina inner rim when lit or colored!)
    rrect(cr, x, y, w, h, rad);
    cairo_pattern_t* br = brassV(x, y, h, lit ? 1.15 : (hot ? 0.98 : 0.78));
    cairo_set_source(cr, br);
    cairo_set_line_width(cr, lit ? 1.8 : 1.4);
    cairo_stroke(cr);
    cairo_pattern_destroy(br);

    if (lit || hot)
    {
        rrect(cr, x + 1.5, y + 1.5, w - 3.0, h - 3.0, std::max(1.0, rad - 1.2));
        cairo_set_source_rgba(cr, patinaTint.r, patinaTint.g, patinaTint.b, lit ? 0.80 : 0.45);
        cairo_set_line_width(cr, 1.0);
        cairo_stroke(cr);
    }
    else
    {
        rrect(cr, x + 1.6, y + 1.6, w - 3.2, h - 3.2, std::max(1.0, rad - 1.2));
        cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.45);
        cairo_set_line_width(cr, 0.8);
        cairo_stroke(cr);
    }

    // Tiny decorative brass corner pins on full-size buttons
    if (pins && h >= 16.0 && w >= 28.0)
    {
        const double po = (h < 21.0) ? 3.2 : ((h < 28.0) ? 3.8 : 4.4);
        const double pr = (h < 21.0) ? 1.05 : ((h < 28.0) ? 1.25 : 1.35);
        for (auto [px, py] : { std::pair{x + po, y + po}, std::pair{x + w - po, y + po},
                               std::pair{x + po, y + h - po}, std::pair{x + w - po, y + h - po} })
        {
            cairo_arc(cr, px + 0.35, py + 0.45, pr + 0.25, 0, 2 * M_PI);
            cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.50);
            cairo_fill(cr);
            cairo_arc(cr, px, py, pr, 0, 2 * M_PI);
            cairo_set_source_rgba(cr, 0.94, 0.80, 0.52, lit ? 0.92 : 0.72);
            cairo_fill(cr);
        }
    }
}

// ---- Crossed-Out Bronze Bucket Mute Overlay (Steamworks / Steampunk LANE tab mute badge!) --------------------------
inline void drawCrossedBucket(cairo_t* cr, double cx, double cy, double sz)
{
    const Assets& A = assets();
    cairo_save(cr);
    // Subtle dark vignette disc so the crossed-out bucket pops cleanly on the muted brass tab
    cairo_arc(cr, cx, cy, sz * 0.54, 0, 2.0 * M_PI);
    cairo_set_source_rgba(cr, 0.05, 0.04, 0.04, 0.52);
    cairo_fill(cr);

    // Photorealistic bronze BBD bucket centered inside the badge (clearly visible behind single slash!)
    if (A.bucket_dim)
    {
        const double bw = sz * 0.86, bh = sz * 0.90;
        drawImg(cr, A.bucket_dim, cx - bw * 0.5, cy - bh * 0.5, bw, bh, 0.96);
    }

    // Crisp crimson prohibition ring + single diagonal slash (universal mute/no-entry look; bucket stays readable!)
    const double r = sz * 0.47;
    const double d = r * 0.72;
    auto strokeSlash = [&](double lw, double crR, double crG, double crB, double a) {
        cairo_set_line_width(cr, lw);
        cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
        cairo_set_source_rgba(cr, crR, crG, crB, a);
        cairo_arc(cr, cx, cy, r, 0, 2.0 * M_PI);
        cairo_stroke(cr);
        cairo_move_to(cr, cx - d, cy - d); cairo_line_to(cr, cx + d, cy + d); cairo_stroke(cr);
    };
    strokeSlash(3.2, 0.08, 0.02, 0.02, 0.82);
    strokeSlash(1.8, 0.96, 0.26, 0.20, 0.96);
    cairo_restore(cr);
}

// ---- Apothecary Header Logo ("ExciteBBD" + Victorian filigree + copper faucet & dripping bucket from mockup_2!) ----
inline void drawLogo(cairo_t* cr)
{
    const Assets& A = assets();
    if (A.logo_apothecary)
    {
        drawImg(cr, A.logo_apothecary, 20.0, 10.0, 152.0, 56.0);
    }
}

// ---- Crisp Beveled Apothecary Panel Frame + Curved Scalloped Corner Gussets & 3D Rivet Pins (even on active MOD tiles!)
inline void drawApothecaryPanel(cairo_t* cr, double x, double y, double w, double h, bool activeSlot, const Rgb& slotCol, bool dimFrame)
{
    const Assets& A = assets();
    const double rad = 9.0;

    // Outer cast drop shadow
    rrect(cr, x + 2.0, y + 3.0, w, h, rad);
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.45);
    cairo_fill(cr);

    // Heavily textured old patinated copper / red-brass metal enclosure interior (contrasts richly against cool verdigris canvas!)
    cairo_save(cr);
    rrect(cr, x, y, w, h, rad);
    cairo_clip(cr);

    cairo_pattern_t* pbg = cairo_pattern_create_linear(x, y, x, y + h);
    cairo_pattern_add_color_stop_rgb(pbg, 0.0, 0.235, 0.142, 0.098);
    cairo_pattern_add_color_stop_rgb(pbg, 0.48, 0.178, 0.108, 0.078);
    cairo_pattern_add_color_stop_rgb(pbg, 1.0, 0.132, 0.080, 0.060);
    cairo_set_source(cr, pbg); cairo_paint(cr); cairo_pattern_destroy(pbg);

    if (A.copper_panel_tile)
    {
        // Deterministic spatial hash per module so adjacent boxes organically mix & match Variant 1 (streaked verdigris copper)
        // and Variant 2 (fine-scratched burnished red-brass) with unique offsets & subtle cross-blends — zero copy-paste look!
        const unsigned h = ((unsigned)(int)(x * 0.09) * 2654435761u) ^ ((unsigned)(int)(y * 0.13) * 2246822519u);
        const unsigned mode = h % 4u; // 0: Var1, 1: Var2, 2: Var1+35% Var2, 3: Var2+35% Var1
        auto paintTile = [&](cairo_surface_t* surf, double alpha, double sx, double sy, bool flipX) {
            if (!surf) return;
            cairo_save(cr);
            const double ox = std::fmod(x * sx + y * sy, 320.0);
            const double oy = std::fmod(y * sx + x * sy, 320.0);
            if (flipX) { cairo_translate(cr, x + w, 0.0); cairo_scale(cr, -1.0, 1.0); }
            cairo_translate(cr, -ox, -oy);
            cairo_pattern_t* pt = cairo_pattern_create_for_surface(surf);
            cairo_pattern_set_extend(pt, CAIRO_EXTEND_REPEAT);
            cairo_set_source(cr, pt);
            cairo_paint_with_alpha(cr, alpha);
            cairo_pattern_destroy(pt);
            cairo_restore(cr);
        };
        const bool fx1 = (h >> 4) & 1u;
        const bool fx2 = (h >> 5) & 1u;
        if (mode == 0 || !A.copper_panel_tile2)
        {
            paintTile(A.copper_panel_tile, 0.96, 0.73, 0.37, fx1);
        }
        else if (mode == 1)
        {
            paintTile(A.copper_panel_tile2, 0.96, 0.61, 0.43, fx2);
        }
        else if (mode == 2)
        {
            paintTile(A.copper_panel_tile,  0.96, 0.79, 0.29, fx1);
            paintTile(A.copper_panel_tile2, 0.38, 0.53, 0.67, fx2);
        }
        else
        {
            paintTile(A.copper_panel_tile2, 0.96, 0.67, 0.31, fx2);
            paintTile(A.copper_panel_tile,  0.38, 0.83, 0.41, fx1);
        }
    }

    // Subtle burnished red-brass metallic center highlight + deep tarnished bronze edge vignette
    cairo_pattern_t* iv = cairo_pattern_create_radial(x + w * 0.46, y + h * 0.36, std::min(w, h) * 0.14,
                                                      x + w * 0.5, y + h * 0.5, std::max(w, h) * 0.74);
    cairo_pattern_add_color_stop_rgba(iv, 0.0, 0.94, 0.56, 0.30, 0.09);
    cairo_pattern_add_color_stop_rgba(iv, 0.55, 0.55, 0.28, 0.14, 0.02);
    cairo_pattern_add_color_stop_rgba(iv, 1.0, 0.02, 0.01, 0.008, 0.44);
    cairo_set_source(cr, iv); cairo_paint(cr); cairo_pattern_destroy(iv);

    // Subtle warm top-inner sheet-metal lip catchlight inside the box frame
    cairo_pattern_t* rim = cairo_pattern_create_linear(x, y + 3.0, x, y + 18.0);
    cairo_pattern_add_color_stop_rgba(rim, 0.0, 0.92, 0.62, 0.36, 0.11);
    cairo_pattern_add_color_stop_rgba(rim, 1.0, 0.92, 0.62, 0.36, 0.0);
    cairo_rectangle(cr, x + 3.0, y + 3.0, w - 6.0, 15.0);
    cairo_set_source(cr, rim); cairo_fill(cr); cairo_pattern_destroy(rim);

    if (activeSlot)
    {
        // Rich colored patina glaze inside active MOD routing tile (KEEPING hammered copper metal & corner gussets!)
        cairo_set_source_rgba(cr, slotCol.r, slotCol.g, slotCol.b, 0.23);
        cairo_paint(cr);
    }
    cairo_restore(cr);

    // Chunky beveled antique-bronze outer frame (always drawn, with subtle colored glow rim when activeSlot!)
    const double kB = activeSlot ? 1.02 : (dimFrame ? 0.62 : 0.92);
    rrect(cr, x, y, w, h, rad);
    cairo_set_source_rgba(cr, 0.06, 0.05, 0.04, 0.92);
    cairo_set_line_width(cr, 4.2);
    cairo_stroke(cr);

    rrect(cr, x, y, w, h, rad);
    if (activeSlot)
    {
        // Patinated brass-meets-source-color outer border!
        cairo_set_source_rgb(cr, 0.45 * 0.78 + 0.55 * slotCol.r, 0.45 * 0.63 + 0.55 * slotCol.g, 0.45 * 0.36 + 0.55 * slotCol.b);
        cairo_set_line_width(cr, 2.6);
        cairo_stroke(cr);
    }
    else
    {
        cairo_pattern_t* br = brassV(x, y, h, kB);
        cairo_set_source(cr, br);
        cairo_set_line_width(cr, 2.6);
        cairo_stroke(cr);
        cairo_pattern_destroy(br);
    }

    // Subtle inner dark recess groove (or luminous colored inner hairline on active MOD slots)
    rrect(cr, x + 2.5, y + 2.5, w - 5.0, h - 5.0, rad - 2.0);
    if (activeSlot) cairo_set_source_rgba(cr, slotCol.r, slotCol.g, slotCol.b, 0.55);
    else cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.55);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);

    // 4 Razor-Sharp Scalloped Bronze Corner Gusset Plates + Gleaming 3D Domed Metal Rivet Pins (on ALL panels!)
    auto cornerGusset = [&](double cx, double cy, double sx, double sy) {
        cairo_save(cr);
        cairo_translate(cr, cx, cy);
        cairo_scale(cr, sx, sy);
        cairo_new_sub_path(cr);
        cairo_arc(cr, rad, rad, rad, M_PI, 1.5 * M_PI);
        cairo_line_to(cr, 19.0, 0.0);
        cairo_curve_to(cr, 17.0, 10.5, 10.5, 17.0, 0.0, 19.0);
        cairo_close_path(cr);
        cairo_pattern_t* gg = cairo_pattern_create_linear(0, 0, 18, 18);
        if (activeSlot)
        {
            cairo_pattern_add_color_stop_rgb(gg, 0.0, 0.55 * 0.80 + 0.45 * slotCol.r, 0.55 * 0.65 + 0.45 * slotCol.g, 0.55 * 0.40 + 0.45 * slotCol.b);
            cairo_pattern_add_color_stop_rgb(gg, 0.6, 0.60 * 0.52 + 0.40 * slotCol.r, 0.60 * 0.40 + 0.40 * slotCol.g, 0.60 * 0.24 + 0.40 * slotCol.b);
            cairo_pattern_add_color_stop_rgb(gg, 1.0, 0.28, 0.20, 0.14);
        }
        else
        {
            cairo_pattern_add_color_stop_rgb(gg, 0.0, 0.80 * kB, 0.65 * kB, 0.40 * kB);
            cairo_pattern_add_color_stop_rgb(gg, 0.55, 0.52 * kB, 0.40 * kB, 0.24 * kB);
            cairo_pattern_add_color_stop_rgb(gg, 1.0, 0.30 * kB, 0.22 * kB, 0.13 * kB);
        }
        cairo_set_source(cr, gg);
        cairo_fill_preserve(cr);
        cairo_pattern_destroy(gg);
        cairo_set_source_rgba(cr, 0.05, 0.04, 0.03, 0.82);
        cairo_set_line_width(cr, 0.9);
        cairo_stroke(cr);

        const double px = 7.4, py = 7.4, pr = 2.8;
        cairo_arc(cr, px + 0.5, py + 0.7, pr + 0.3, 0, 2 * M_PI);
        cairo_set_source_rgba(cr, 0, 0, 0, 0.55); cairo_fill(cr);
        cairo_pattern_t* pin = cairo_pattern_create_radial(px - 1.0, py - 1.0, 0.3, px, py, pr);
        cairo_pattern_add_color_stop_rgb(pin, 0.0, 0.98 * kB, 0.88 * kB, 0.62 * kB);
        cairo_pattern_add_color_stop_rgb(pin, 0.55, 0.66 * kB, 0.50 * kB, 0.28 * kB);
        cairo_pattern_add_color_stop_rgb(pin, 1.0, 0.24 * kB, 0.17 * kB, 0.09 * kB);
        cairo_arc(cr, px, py, pr, 0, 2 * M_PI);
        cairo_set_source(cr, pin); cairo_fill(cr); cairo_pattern_destroy(pin);
        cairo_restore(cr);
    };
    cornerGusset(x,     y,      1.0,  1.0);
    cornerGusset(x + w, y,     -1.0,  1.0);
    cornerGusset(x,     y + h,  1.0, -1.0);
    cornerGusset(x + w, y + h, -1.0, -1.0);
}

// ---- Option A: Victorian Double-Pole Copper Knife Switch (Quality: HQ / ECO) ---------------------------------------
inline void drawQualityKnifeSwitch(cairo_t* cr, double x, double y, double w, double h, bool isHq, bool hot)
{
    cairo_save(cr);
    const double s = std::min(w / 96.0, h / 56.0);
    cairo_translate(cr, x + (w - 96.0 * s) * 0.5, y + (h - 56.0 * s) * 0.5);
    cairo_scale(cr, s, s);

    cairo_set_source_rgb(cr, hot ? 0.98 : 0.82, hot ? 0.92 : 0.76, hot ? 0.75 : 0.62);
    text(cr, "Quality", 48.0, 10.5, 9.5, true);

    const double bx = 3.0, by = 14.0, bw = 90.0, bh = 40.0;
    rrect(cr, bx, by, bw, bh, 5.0);
    cairo_pattern_t* bg = cairo_pattern_create_linear(bx, by, bx, by + bh);
    cairo_pattern_add_color_stop_rgb(bg, 0.0, 0.11, 0.13, 0.14);
    cairo_pattern_add_color_stop_rgb(bg, 1.0, 0.068, 0.082, 0.09);
    cairo_set_source(cr, bg);
    cairo_fill_preserve(cr);
    cairo_pattern_destroy(bg);
    cairo_pattern_t* br = brassV(bx, by, bh, hot ? 1.12 : (isHq ? 0.98 : 0.68));
    cairo_set_source(cr, br);
    cairo_set_line_width(cr, 1.4);
    cairo_stroke(cr);
    cairo_pattern_destroy(br);

    rrect(cr, bx + 2.2, by + 2.2, bw - 4.4, bh - 4.4, 3.5);
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.52);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);

    drawScrew(cr, bx + 5.5, by + 5.5, 1.7);
    drawScrew(cr, bx + bw - 5.5, by + 5.5, 1.7);
    drawScrew(cr, bx + 5.5, by + bh - 5.5, 1.7);
    drawScrew(cr, bx + bw - 5.5, by + bh - 5.5, 1.7);

    const double cxSw = 29.0, pLeft = cxSw - 7.5, pRight = cxSw + 7.5;
    const double jawY = by + 6.8, pivotY = by + bh - 14.0;
    for (double px : { pLeft, pRight })
    {
        rrect(cr, px - 3.0, jawY - 2.2, 6.0, 7.2, 1.3);
        cairo_pattern_t* jg = brassH(px - 3.0, jawY, 6.0, isHq ? 1.05 : 0.72);
        cairo_set_source(cr, jg); cairo_fill(cr); cairo_pattern_destroy(jg);
        cairo_rectangle(cr, px - 1.1, jawY - 0.8, 2.2, 5.2);
        cairo_set_source_rgb(cr, 0.06, 0.06, 0.07); cairo_fill(cr);

        if (isHq)
        {
            cairo_pattern_t* eg = cairo_pattern_create_radial(px, jawY + 1.5, 0.5, px, jawY + 1.5, 6.5);
            cairo_pattern_add_color_stop_rgba(eg, 0.0, 1.0, 0.88, 0.50, 0.55);
            cairo_pattern_add_color_stop_rgba(eg, 0.6, 0.95, 0.62, 0.18, 0.18);
            cairo_pattern_add_color_stop_rgba(eg, 1.0, 0.95, 0.62, 0.18, 0.0);
            cairo_arc(cr, px, jawY + 1.5, 6.5, 0, 2 * M_PI);
            cairo_set_source(cr, eg); cairo_fill(cr); cairo_pattern_destroy(eg);
        }
        rrect(cr, px - 3.2, pivotY - 2.4, 6.4, 6.2, 1.3);
        cairo_pattern_t* pg = brassH(px - 3.2, pivotY, 6.4, 0.88);
        cairo_set_source(cr, pg); cairo_fill(cr); cairo_pattern_destroy(pg);
        cairo_arc(cr, px, pivotY + 0.7, 1.3, 0, 2 * M_PI);
        cairo_set_source_rgb(cr, 0.22, 0.16, 0.09); cairo_fill(cr);
    }

    if (isHq)
    {
        for (double px : { pLeft, pRight })
        {
            cairo_rectangle(cr, px - 0.6, jawY + 0.5, 3.0, pivotY - jawY + 0.5);
            cairo_set_source_rgba(cr, 0, 0, 0, 0.45); cairo_fill(cr);
            cairo_rectangle(cr, px - 1.5, jawY + 0.2, 3.0, pivotY - jawY + 0.5);
            cairo_pattern_t* cg = copperH(px - 1.5, jawY, 3.0, 1.12);
            cairo_set_source(cr, cg); cairo_fill(cr); cairo_pattern_destroy(cg);
        }
        const double hy = jawY + 4.8;
        rrect(cr, pLeft - 4.0, hy - 2.3, (pRight - pLeft) + 8.0, 4.6, 1.8);
        cairo_pattern_t* hg = cairo_pattern_create_linear(0, hy - 2.3, 0, hy + 2.3);
        cairo_pattern_add_color_stop_rgb(hg, 0.0, 0.46, 0.21, 0.14);
        cairo_pattern_add_color_stop_rgb(hg, 0.5, 0.28, 0.11, 0.08);
        cairo_pattern_add_color_stop_rgb(hg, 1.0, 0.14, 0.06, 0.04);
        cairo_set_source(cr, hg); cairo_fill_preserve(cr); cairo_pattern_destroy(hg);
        cairo_set_source_rgba(cr, 0.86, 0.66, 0.38, 0.48); cairo_set_line_width(cr, 0.6); cairo_stroke(cr);

        rrect(cr, cxSw - 3.6, hy - 4.8, 7.2, 7.6, 3.0);
        cairo_pattern_t* gg = cairo_pattern_create_linear(cxSw - 3.6, 0, cxSw + 3.6, 0);
        cairo_pattern_add_color_stop_rgb(gg, 0.0, 0.20, 0.08, 0.06);
        cairo_pattern_add_color_stop_rgb(gg, 0.4, 0.58, 0.27, 0.18);
        cairo_pattern_add_color_stop_rgb(gg, 1.0, 0.16, 0.07, 0.05);
        cairo_set_source(cr, gg); cairo_fill_preserve(cr); cairo_pattern_destroy(gg);
        cairo_set_source_rgba(cr, 0.95, 0.78, 0.50, 0.5); cairo_set_line_width(cr, 0.6); cairo_stroke(cr);
    }
    else
    {
        const double hy = pivotY + 6.2;
        for (double px : { pLeft, pRight })
        {
            cairo_rectangle(cr, px - 1.5, pivotY + 0.5, 3.0, 6.2);
            cairo_pattern_t* cg = copperH(px - 1.5, pivotY, 3.0, 0.72);
            cairo_set_source(cr, cg); cairo_fill(cr); cairo_pattern_destroy(cg);
        }
        rrect(cr, pLeft - 4.0, hy - 2.1, (pRight - pLeft) + 8.0, 4.2, 1.8);
        cairo_pattern_t* hg = cairo_pattern_create_linear(0, hy - 2.1, 0, hy + 2.1);
        cairo_pattern_add_color_stop_rgb(hg, 0.0, 0.34, 0.17, 0.12);
        cairo_pattern_add_color_stop_rgb(hg, 0.5, 0.20, 0.10, 0.07);
        cairo_pattern_add_color_stop_rgb(hg, 1.0, 0.10, 0.05, 0.04);
        cairo_set_source(cr, hg); cairo_fill_preserve(cr); cairo_pattern_destroy(hg);
        cairo_set_source_rgba(cr, 0.65, 0.52, 0.34, 0.32); cairo_set_line_width(cr, 0.6); cairo_stroke(cr);

        rrect(cr, cxSw - 3.3, hy - 1.4, 6.6, 5.4, 2.5);
        cairo_pattern_t* gg = cairo_pattern_create_linear(cxSw - 3.3, 0, cxSw + 3.3, 0);
        cairo_pattern_add_color_stop_rgb(gg, 0.0, 0.16, 0.07, 0.05);
        cairo_pattern_add_color_stop_rgb(gg, 0.4, 0.40, 0.19, 0.14);
        cairo_pattern_add_color_stop_rgb(gg, 1.0, 0.12, 0.05, 0.04);
        cairo_set_source(cr, gg); cairo_fill(cr); cairo_pattern_destroy(gg);
    }

    const double rx = 69.0;
    drawPilotLamp(cr, rx, by + 12.0, 4.1, isHq);
    cairo_set_source_rgba(cr, 0.72, 0.58, 0.34, 0.35);
    cairo_set_line_width(cr, 0.8);
    cairo_move_to(cr, 54.0, by + 20.5); cairo_line_to(cr, 84.0, by + 20.5); cairo_stroke(cr);
    if (isHq) { cairo_set_source_rgb(cr, 0.98, 0.88, 0.62); text(cr, "HQ", rx, by + 33.0, 12.5, true); }
    else { cairo_set_source_rgb(cr, 0.64, 0.66, 0.67); text(cr, "ECO", rx, by + 33.0, 11.5, true); }
    cairo_restore(cr);
}

// ---- Signature Bolted Wrap-Around Brass Wall-Flange Connectors (used everywhere pipes enter/exit a module!) ----------
inline void drawPipeWallCollarV(cairo_t* cr, double cx, double y, double scale = 1.0)
{
    const double w = 26.0 * scale, h = 7.5 * scale;
    rrect(cr, cx - w * 0.5, y - h * 0.45, w, h, 2.0 * scale);
    cairo_pattern_t* fg = brassH(cx - w * 0.5, y - h * 0.45, w, 1.05);
    cairo_set_source(cr, fg); cairo_fill_preserve(cr); cairo_pattern_destroy(fg);
    cairo_set_source_rgba(cr, 0.08, 0.05, 0.03, 0.88);
    cairo_set_line_width(cr, 1.0); cairo_stroke(cr);
    drawScrew(cr, cx - 9.0 * scale, y + 0.35 * scale, 1.4 * scale);
    drawScrew(cr, cx + 9.0 * scale, y + 0.35 * scale, 1.4 * scale);
}

inline void drawPipeWallCollarH(cairo_t* cr, double x, double cy, double scale = 1.0)
{
    const double w = 7.5 * scale, h = 26.0 * scale;
    rrect(cr, x - w * 0.5, cy - h * 0.5, w, h, 2.0 * scale);
    cairo_pattern_t* fg = brassV(x - w * 0.5, cy - h * 0.5, h, 1.05);
    cairo_set_source(cr, fg); cairo_fill_preserve(cr); cairo_pattern_destroy(fg);
    cairo_set_source_rgba(cr, 0.08, 0.05, 0.03, 0.88);
    cairo_set_line_width(cr, 1.0); cairo_stroke(cr);
    drawScrew(cr, x, cy - 9.0 * scale, 1.4 * scale);
    drawScrew(cr, x, cy + 9.0 * scale, 1.4 * scale);
}

// ---- Pipe Type 2: Feedback-Style Smooth 3D Shaded Copper Pipe (4-layer metallic copper + soft cast drop shadow!) ----
template <typename PathFn>
inline void strokeFeedbackCopperPipe(cairo_t* cr, PathFn&& path, double diam = 14.5, bool withShadow = true)
{
    if (withShadow)
    {
        cairo_save(cr);
        cairo_translate(cr, 1.4, 2.8);
        cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
        cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
        path();
        cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.36);
        cairo_set_line_width(cr, diam + 3.5);
        cairo_stroke(cr);
        cairo_restore(cr);
    }
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_BUTT);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    // Dark iron rim
    path(); cairo_set_source_rgb(cr, 0.14, 0.08, 0.05); cairo_set_line_width(cr, diam); cairo_stroke(cr);
    // Rich base copper
    path(); cairo_set_source_rgb(cr, 0.56, 0.32, 0.17); cairo_set_line_width(cr, diam * 0.841); cairo_stroke(cr);
    // Warm hammered copper midtone
    path(); cairo_set_source_rgb(cr, 0.80, 0.51, 0.29); cairo_set_line_width(cr, diam * 0.565); cairo_stroke(cr);
    // Bright brass-copper specular sheen
    path(); cairo_set_source_rgba(cr, 0.96, 0.78, 0.52, 0.65); cairo_set_line_width(cr, diam * 0.221); cairo_stroke(cr);
}

// Smoothly routed orthogonal copper pipe with circular 90-degree swept elbows!
inline void drawRoundedCopperPipe(cairo_t* cr, const std::vector<std::pair<double, double>>& pts, double bendRad = 14.0, double diam = 13.5, bool withShadow = true)
{
    if (pts.size() < 2) return;
    auto buildPath = [&]() {
        cairo_move_to(cr, pts[0].first, pts[0].second);
        for (size_t i = 1; i + 1 < pts.size(); ++i)
        {
            const double x0 = pts[i - 1].first, y0 = pts[i - 1].second;
            const double x1 = pts[i].first,     y1 = pts[i].second;
            const double x2 = pts[i + 1].first, y2 = pts[i + 1].second;
            const double d1 = std::hypot(x1 - x0, y1 - y0);
            const double d2 = std::hypot(x2 - x1, y2 - y1);
            const double r  = std::min({ bendRad, d1 * 0.48, d2 * 0.48 });
            if (r < 0.5) { cairo_line_to(cr, x1, y1); continue; }
            const double u1x = (x1 - x0) / d1, u1y = (y1 - y0) / d1;
            const double u2x = (x2 - x1) / d2, u2y = (y2 - y1) / d2;
            const double sx = x1 - u1x * r, sy = y1 - u1y * r;
            const double ex = x1 + u2x * r, ey = y1 + u2y * r;
            const double k  = r * (1.0 - 0.55228475);
            cairo_line_to(cr, sx, sy);
            cairo_curve_to(cr, x1 - u1x * k, y1 - u1y * k, x1 + u2x * k, y1 + u2y * k, ex, ey);
        }
        cairo_line_to(cr, pts.back().first, pts.back().second);
    };
    strokeFeedbackCopperPipe(cr, buildPath, diam, withShadow);
}

// Style-coded hydraulic FX pipe (0 = Hammered Copper Sends, 1 = Burnished Furnace-Orange Insert,
// 2 = Teal Verdigris Cauldron Sends, 3 = Ringed Aqua-Glass Late Return Tube!)
inline void drawRoundedTintedPipe(cairo_t* cr, const std::vector<std::pair<double, double>>& pts,
                                  double bendRad = 14.0, double diam = 12.0, int style = 0, bool withShadow = true)
{
    if (pts.size() < 2) return;
    if (style == 0) { drawRoundedCopperPipe(cr, pts, bendRad, diam, withShadow); return; }
    auto buildPath = [&]() {
        cairo_move_to(cr, pts[0].first, pts[0].second);
        for (size_t i = 1; i + 1 < pts.size(); ++i)
        {
            const double x0 = pts[i - 1].first, y0 = pts[i - 1].second;
            const double x1 = pts[i].first,     y1 = pts[i].second;
            const double x2 = pts[i + 1].first, y2 = pts[i + 1].second;
            const double d1 = std::hypot(x1 - x0, y1 - y0);
            const double d2 = std::hypot(x2 - x1, y2 - y1);
            const double r  = std::min({ bendRad, d1 * 0.48, d2 * 0.48 });
            if (r < 0.5) { cairo_line_to(cr, x1, y1); continue; }
            const double u1x = (x1 - x0) / d1, u1y = (y1 - y0) / d1;
            const double u2x = (x2 - x1) / d2, u2y = (y2 - y1) / d2;
            const double sx = x1 - u1x * r, sy = y1 - u1y * r;
            const double ex = x1 + u2x * r, ey = y1 + u2y * r;
            const double k  = r * (1.0 - 0.55228475);
            cairo_line_to(cr, sx, sy);
            cairo_curve_to(cr, x1 - u1x * k, y1 - u1y * k, x1 + u2x * k, y1 + u2y * k, ex, ey);
        }
        cairo_line_to(cr, pts.back().first, pts.back().second);
    };
    if (withShadow)
    {
        cairo_save(cr);
        cairo_translate(cr, 1.4, 2.8);
        cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
        cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
        buildPath();
        cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.36);
        cairo_set_line_width(cr, diam + 3.2);
        cairo_stroke(cr);
        cairo_restore(cr);
    }
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_BUTT);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    if (style == 1)
    {
        // Burnished furnace-orange copper (Cauldron Insert: Lanes -> Cauldron Vessel -> Cauldron)
        buildPath(); cairo_set_source_rgb(cr, 0.18, 0.06, 0.02); cairo_set_line_width(cr, diam); cairo_stroke(cr);
        buildPath(); cairo_set_source_rgb(cr, 0.68, 0.28, 0.08); cairo_set_line_width(cr, diam * 0.84); cairo_stroke(cr);
        buildPath(); cairo_set_source_rgb(cr, 0.94, 0.49, 0.16); cairo_set_line_width(cr, diam * 0.56); cairo_stroke(cr);
        buildPath(); cairo_set_source_rgba(cr, 1.00, 0.82, 0.48, 0.72); cairo_set_line_width(cr, diam * 0.22); cairo_stroke(cr);
    }
    else if (style == 2)
    {
        // Verdigris teal-patina copper (Cauldron's own sends up to Delay & Chorus)
        buildPath(); cairo_set_source_rgb(cr, 0.04, 0.14, 0.14); cairo_set_line_width(cr, diam); cairo_stroke(cr);
        buildPath(); cairo_set_source_rgb(cr, 0.15, 0.48, 0.46); cairo_set_line_width(cr, diam * 0.84); cairo_stroke(cr);
        buildPath(); cairo_set_source_rgb(cr, 0.28, 0.74, 0.70); cairo_set_line_width(cr, diam * 0.56); cairo_stroke(cr);
        buildPath(); cairo_set_source_rgba(cr, 0.74, 0.98, 0.95, 0.68); cairo_set_line_width(cr, diam * 0.22); cairo_stroke(cr);
    }
    else
    {
        // Ringed aqua-glass return tube (Chorus / Delay late returns into Cauldron)
        buildPath(); cairo_set_source_rgb(cr, 0.04, 0.12, 0.14); cairo_set_line_width(cr, diam); cairo_stroke(cr);
        buildPath(); cairo_set_source_rgb(cr, 0.10, 0.34, 0.38); cairo_set_line_width(cr, diam * 0.80); cairo_stroke(cr);
        buildPath(); cairo_set_source_rgba(cr, 0.32, 0.86, 0.84, 0.82); cairo_set_line_width(cr, diam * 0.44); cairo_stroke(cr);
        // Periodic brass clamping rings (matches Digital's dashed return visual language!)
        const double dash[] = { 3.5, 11.5 };
        cairo_set_dash(cr, dash, 2, 0.0);
        buildPath(); cairo_set_source_rgba(cr, 0.86, 0.68, 0.38, 0.92); cairo_set_line_width(cr, diam * 0.96); cairo_stroke(cr);
        cairo_set_dash(cr, nullptr, 0, 0.0);
        buildPath(); cairo_set_source_rgba(cr, 0.84, 0.99, 1.00, 0.55); cairo_set_line_width(cr, diam * 0.16); cairo_stroke(cr);
    }
}

// Small embossed directional brass flow arrow on FX pipes (dir: 0 right, 1 down, 2 left, 3 up)
inline void drawPipeFlowArrow(cairo_t* cr, double cx, double cy, int dir, Rgb c)
{
    cairo_save(cr);
    cairo_translate(cr, cx, cy);
    cairo_rotate(cr, dir * (M_PI * 0.5));
    cairo_move_to(cr, 6.5, 0.0);
    cairo_line_to(cr, -4.5, -5.2);
    cairo_line_to(cr, -2.0, 0.0);
    cairo_line_to(cr, -4.5, 5.2);
    cairo_close_path(cr);
    cairo_set_source_rgb(cr, c.r, c.g, c.b);
    cairo_fill_preserve(cr);
    cairo_set_source_rgba(cr, 0.08, 0.05, 0.03, 0.92);
    cairo_set_line_width(cr, 1.1);
    cairo_stroke(cr);
    cairo_restore(cr);
}

// ---- Pipe Type 1: Direct Short Inter-Module Copper Coupling Fitting (with chevron sleeve + bolted wrap-around collars!)
inline void drawPipeH(cairo_t* cr, double x0, double x1, double y, double diam = 18.0, bool flangeEnds = true)
{
    if (x1 < x0) std::swap(x0, x1);
    const Assets& A = assets();
    const double len = x1 - x0;
    if (A.pipe_h && flangeEnds && len >= 14.0 && len <= 70.0)
    {
        // Pipe Type 1: Chunky copper chevron sleeve gripped at BOTH module edges by bolted wrap-around brass wall collars!
        const double ph = std::max(20.0, diam * 1.25);
        rrect(cr, x0 - 4.0, y - ph * 0.5 + 2.5, len + 8.0, ph, 2.5);
        cairo_set_source_rgba(cr, 0, 0, 0, 0.45); cairo_fill(cr);
        drawImg(cr, A.pipe_h, x0 - 3.0, y - ph * 0.5, len + 6.0, ph);
        drawPipeWallCollarH(cr, x0 - 0.5, y, 1.10);
        drawPipeWallCollarH(cr, x1 + 0.5, y, 1.10);
        return;
    }
    // Pipe Type 2 fallback: Feedback-style 3D shaded copper pipe!
    drawRoundedCopperPipe(cr, { { x0, y }, { x1, y } }, 0.0, diam, true);
    if (flangeEnds)
    {
        drawPipeWallCollarH(cr, x0, y, std::clamp(diam / 14.0, 0.72, 1.05));
        drawPipeWallCollarH(cr, x1, y, std::clamp(diam / 14.0, 0.72, 1.05));
    }
}

inline void drawPipeV(cairo_t* cr, double x, double y0, double y1, double diam = 13.5, bool flangeEnds = true)
{
    if (y1 < y0) std::swap(y0, y1);
    drawRoundedCopperPipe(cr, { { x, y0 }, { x, y1 } }, 0.0, diam, true);
    if (flangeEnds)
    {
        drawPipeWallCollarV(cr, x, y0, std::clamp(diam / 14.0, 0.72, 1.05));
        drawPipeWallCollarV(cr, x, y1, std::clamp(diam / 14.0, 0.72, 1.05));
    }
}

inline void drawPipeJoint(cairo_t* cr, double cx, double cy, double r = 6.5)
{
    cairo_pattern_t* g = cairo_pattern_create_radial(cx - r * 0.3, cy - r * 0.3, r * 0.1, cx, cy, r);
    cairo_pattern_add_color_stop_rgb(g, 0.0, 0.94, 0.76, 0.48);
    cairo_pattern_add_color_stop_rgb(g, 0.65, 0.64, 0.44, 0.23);
    cairo_pattern_add_color_stop_rgb(g, 1.0, 0.28, 0.16, 0.09);
    cairo_arc(cr, cx, cy, r, 0, 2 * M_PI);
    cairo_set_source(cr, g); cairo_fill(cr); cairo_pattern_destroy(g);
}

// Spotless smooth curved copper elbows + REAL photorealistic bubbling aqua-glass sight tube + bolted brass wall collars!
// In Steamworks (animated) mode, effervescent aqua bubbles & flow streaks drift right -> left (FEEDBACK -> BBD RESONATOR)!
inline void drawFeedbackReturnLoop(cairo_t* cr, double resX, double resY, double resW, double resH,
                                   double fbX, double fbY, double fbW, double fbH,
                                   float activity, double phase = 0.0, bool animated = false)
{
    const Assets& A = assets();
    const double xEnd   = resX + resW - 60.0;
    const double xStart = fbX + fbW * 0.55;
    const double yTop   = fbY + fbH;
    const double rad    = 22.0;                  // smooth 90-degree elbow bend radius
    const double yPipe  = yTop + rad + 10.0;     // centerline of horizontal aqua glass tube (dips cleanly over VOICES top!)
    const double gx0    = xEnd + rad;
    const double gx1    = xStart - rad;

    // 1. Soft cast drop shadow underneath the entire U-loop
    cairo_save(cr);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_width(cr, 18.0);
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.36);
    cairo_move_to(cr, xEnd, yTop + 4.0);
    cairo_line_to(cr, xEnd, yPipe - rad + 3.0);
    cairo_arc_negative(cr, xEnd + rad, yPipe - rad + 3.0, rad, M_PI, M_PI * 0.5);
    cairo_line_to(cr, gx1, yPipe + 3.0);
    cairo_arc_negative(cr, xStart - rad, yPipe - rad + 3.0, rad, M_PI * 0.5, 0.0);
    cairo_line_to(cr, xStart, yTop + 4.0);
    cairo_stroke(cr);
    cairo_restore(cr);

    // 2. Smooth 3D metallic curved copper elbows (using the unified Feedback-style copper pipe renderer!)
    strokeFeedbackCopperPipe(cr, [&]() {
        cairo_move_to(cr, xEnd, yTop);
        cairo_line_to(cr, xEnd, yPipe - rad);
        cairo_arc_negative(cr, xEnd + rad, yPipe - rad, rad, M_PI, M_PI * 0.5);
        cairo_line_to(cr, gx0 + 6.0, yPipe);
    }, 14.5, false);
    strokeFeedbackCopperPipe(cr, [&]() {
        cairo_move_to(cr, gx1 - 6.0, yPipe);
        cairo_arc_negative(cr, xStart - rad, yPipe - rad, rad, M_PI * 0.5, 0.0);
        cairo_line_to(cr, xStart, yTop);
    }, 14.5, false);

    // 3. REAL photorealistic bubbling glowing aqua-glass sight-tube + brass collars spanning cleanly between elbows!
    const double gh = 17.8;
    const double act = std::clamp((double)activity, 0.0, 1.0);
    if (A.aqua_glass)
    {
        drawImg(cr, A.aqua_glass, gx0 - 1.5, yPipe - gh * 0.5, (gx1 - gx0) + 3.0, gh, 0.94 + 0.06 * act);
    }

    // 3b. Live animated feedback bubbles & shimmering aqua return currents (drifting RIGHT -> LEFT into BBD RESONATOR!)
    if (animated && act > 0.015)
    {
        const double ix0 = gx0 + 11.5, ix1 = gx1 - 11.5, iw = std::max(10.0, ix1 - ix0);
        cairo_save(cr);
        rrect(cr, ix0, yPipe - 5.2, iw, 10.4, 2.5);
        cairo_clip(cr);

        // Luminous aqua surge boost proportional to feedback signal intensity
        cairo_set_operator(cr, CAIRO_OPERATOR_ADD);
        cairo_set_source_rgba(cr, 0.16, 0.62, 0.68, 0.24 * act);
        cairo_rectangle(cr, ix0, yPipe - 5.2, iw, 10.4);
        cairo_fill(cr);

        // Animated flow glints & effervescent bubbles drifting right -> left
        static const double kOff[8]  = { 0.04, 0.17, 0.31, 0.44, 0.58, 0.71, 0.83, 0.94 };
        static const double kRow[8]  = { -2.2, 1.8, -0.6, 2.4, -2.5, 0.8, -1.5, 2.0 };
        static const double kRad[8]  = { 1.7, 1.2, 2.1, 1.3, 1.5, 1.9, 1.2, 1.6 };
        static const double kSpd[8]  = { 1.00, 1.28, 0.86, 1.15, 0.94, 1.22, 0.88, 1.08 };
        for (int i = 0; i < 8; ++i)
        {
            const double t = std::fmod(phase * kSpd[i] + kOff[i], 1.0);
            const double bx = ix1 - t * iw; // right -> left return flow!
            const double by = yPipe + kRow[i] + std::sin((phase * 2.4 + i * 1.7) * 2.0 * M_PI) * 0.7;
            // Subtle trailing streak
            cairo_set_source_rgba(cr, 0.55, 0.95, 1.0, 0.24 * act);
            cairo_set_line_width(cr, kRad[i] * 0.85);
            cairo_move_to(cr, bx, by);
            cairo_line_to(cr, bx + 6.5 + 4.5 * act, by);
            cairo_stroke(cr);
            // Bright bubble bead
            cairo_arc(cr, bx, by, kRad[i], 0, 2 * M_PI);
            cairo_set_source_rgba(cr, 0.82, 0.99, 1.0, 0.58 * act);
            cairo_fill(cr);
        }
        cairo_restore(cr);
    }

    // 4. Heavy bolted wrap-around brass wall-mounting flange collars cleanly seating both top ends into BBD RESONATOR & FEEDBACK!
    drawPipeWallCollarV(cr, xEnd,   yTop, 1.0);
    drawPipeWallCollarV(cr, xStart, yTop, 1.0);
    (void)resY; (void)resH;
}

// ---- Industrial 4-Bolt Cast-Brass Floor/Wall Pipe Mounting Flange + 90-deg Elbow Entering the Panel Deck -----------
inline void drawFloorPipeFlange(cairo_t* cr, double cx, double cy, double r, bool elbowRight, double neckReach)
{
    // 1. Cast drop shadow on the metal deck beneath the round 4-bolt floor flange
    cairo_arc(cr, cx + 1.4, cy + 2.2, r + 1.2, 0, 2 * M_PI);
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.55);
    cairo_fill(cr);

    // 2. Heavy machined cast-brass circular floor/wall flange disc
    cairo_pattern_t* fg = cairo_pattern_create_radial(cx - r * 0.28, cy - r * 0.32, r * 0.12, cx, cy, r);
    cairo_pattern_add_color_stop_rgb(fg, 0.00, 0.86, 0.70, 0.42);
    cairo_pattern_add_color_stop_rgb(fg, 0.60, 0.60, 0.46, 0.25);
    cairo_pattern_add_color_stop_rgb(fg, 0.88, 0.40, 0.29, 0.15);
    cairo_pattern_add_color_stop_rgb(fg, 1.00, 0.22, 0.15, 0.08);
    cairo_arc(cr, cx, cy, r, 0, 2 * M_PI);
    cairo_set_source(cr, fg); cairo_fill_preserve(cr); cairo_pattern_destroy(fg);
    cairo_set_source_rgba(cr, 0.08, 0.05, 0.03, 0.90);
    cairo_set_line_width(cr, 1.15);
    cairo_stroke(cr);

    // Subtle machined inner bevel ring
    cairo_arc(cr, cx, cy, r * 0.84, 0, 2 * M_PI);
    cairo_set_source_rgba(cr, 0.96, 0.84, 0.58, 0.26);
    cairo_set_line_width(cr, 0.75);
    cairo_stroke(cr);

    // 3. Four unmistakable industrial countersunk bolt/screw holes at 45/135/225/315 degrees (all 4 completely clear of elbow neck!)
    const double br = r * 0.73;
    const double sr = std::max(1.65, r * 0.13);
    for (int i = 0; i < 4; ++i)
    {
        const double ang = (M_PI * 0.25) + i * (M_PI * 0.5);
        const double bx = cx + std::cos(ang) * br;
        const double by = cy + std::sin(ang) * br;
        // Dark countersunk hole recess
        cairo_arc(cr, bx, by, sr + 0.75, 0, 2 * M_PI);
        cairo_set_source_rgba(cr, 0.06, 0.04, 0.025, 0.88);
        cairo_fill(cr);
        // 3D domed brass bolt head
        drawScrew(cr, bx, by, sr);
    }

    // 4. Cast-brass pipe boss rising straight out of the deck + short 90-deg street-elbow curving into the BBD collar!
    const double pipeR = r * 0.35;
    const double dir = elbowRight ? 1.0 : -1.0;

    // Shadow cast by the rising elbow onto the flange face
    cairo_save(cr);
    cairo_move_to(cr, cx + 1.0, cy + 1.8);
    cairo_line_to(cr, cx + dir * neckReach, cy + 1.8);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_width(cr, pipeR * 2.15);
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.45);
    cairo_stroke(cr);
    cairo_restore(cr);

    // Cylindrical brass elbow neck going horizontally from center boss cleanly between inner bolts into the ribbed conduit collar
    const double xA = std::min(cx, cx + dir * neckReach);
    const double xB = std::max(cx, cx + dir * neckReach);
    cairo_rectangle(cr, xA, cy - pipeR, xB - xA, pipeR * 2.0);
    cairo_pattern_t* ng = brassV(xA, cy - pipeR, pipeR * 2.0, 0.98);
    cairo_set_source(cr, ng); cairo_fill(cr); cairo_pattern_destroy(ng);
    // Crisp dark top & bottom edges of neck
    cairo_set_source_rgba(cr, 0.08, 0.05, 0.03, 0.88);
    cairo_set_line_width(cr, 0.95);
    cairo_move_to(cr, xA, cy - pipeR); cairo_line_to(cr, xB, cy - pipeR);
    cairo_move_to(cr, xA, cy + pipeR); cairo_line_to(cr, xB, cy + pipeR);
    cairo_stroke(cr);

    // Raised cast-brass collar shoulder ring where pipe emerges vertically from flange
    cairo_arc(cr, cx, cy, pipeR * 1.18, 0, 2 * M_PI);
    cairo_pattern_t* crg = cairo_pattern_create_radial(cx - pipeR * 0.35, cy - pipeR * 0.35, 0.6, cx, cy, pipeR * 1.2);
    cairo_pattern_add_color_stop_rgb(crg, 0.0, 0.96, 0.84, 0.56);
    cairo_pattern_add_color_stop_rgb(crg, 0.55, 0.68, 0.52, 0.28);
    cairo_pattern_add_color_stop_rgb(crg, 1.0, 0.24, 0.16, 0.08);
    cairo_set_source(cr, crg); cairo_fill_preserve(cr); cairo_pattern_destroy(crg);
    cairo_set_source_rgba(cr, 0.08, 0.05, 0.03, 0.86);
    cairo_set_line_width(cr, 0.95);
    cairo_stroke(cr);

    // 3D rounded dome of the 90-degree bend turning out of the background panel toward the conduit!
    cairo_arc(cr, cx + dir * 1.0, cy, pipeR * 0.92, 0, 2 * M_PI);
    cairo_pattern_t* dome = cairo_pattern_create_radial(cx - pipeR * 0.25 + dir * 1.0, cy - pipeR * 0.32, 0.5,
                                                        cx + dir * 1.0, cy, pipeR * 0.95);
    cairo_pattern_add_color_stop_rgb(dome, 0.0, 1.00, 0.90, 0.64);
    cairo_pattern_add_color_stop_rgb(dome, 0.48, 0.78, 0.61, 0.35);
    cairo_pattern_add_color_stop_rgb(dome, 1.0, 0.32, 0.22, 0.11);
    cairo_set_source(cr, dome); cairo_fill(cr); cairo_pattern_destroy(dome);
}

// Cylindrical studio light curve matching blender_dome & blender_tank_body (bright warm highlight at u ≈ -0.32, deeper shade at right edge!)
inline double tankCylLight(double u)
{
    const double d = u - (-0.32);
    const double spec = std::exp(-d * d * 2.6);
    const double amb  = 0.56 + 0.34 * std::sqrt(std::max(0.0, 1.0 - std::min(0.95, u * u)));
    return std::clamp(amb + 0.30 * spec, 0.58, 1.18);
}

// Vertical variant of the exact same 4-bolt circular cast-brass floor/wall pipe flange — WITH 3D cylindrical foreshortening/skew & lighting!
inline void drawFloorPipeFlangeV(cairo_t* cr, double cx, double cy, double r, bool elbowDown, double neckReach, double cylU = 0.0)
{
    const double u      = std::clamp(cylU, -0.88, 0.88);
    const double scaleX = std::clamp(std::sqrt(std::max(0.32, 1.0 - u * u * 0.62)), 0.66, 1.0);
    const double skewY  = u * (elbowDown ? 0.14 : -0.14);
    const double lum    = tankCylLight(u);

    // 1..3. Round 4-bolt flange plate foreshortened & tilted to hug the curved cylindrical copper tank wall!
    cairo_save(cr);
    cairo_translate(cr, cx, cy);
    cairo_matrix_t m;
    cairo_matrix_init(&m, scaleX, skewY, 0.0, 1.0, 0.0, 0.0);
    cairo_transform(cr, &m);

    // Cast drop shadow on the cylindrical copper tank wall (pushed away from top-left studio light!)
    cairo_arc(cr, 1.4 + u * 1.2, 1.9, r + 1.0, 0, 2 * M_PI);
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.52);
    cairo_fill(cr);

    // Heavy machined cast-brass circular mounting flange disc shaded by cylindrical tank light
    cairo_pattern_t* fg = cairo_pattern_create_radial(-r * 0.28, -r * 0.32, r * 0.12, 0.0, 0.0, r);
    cairo_pattern_add_color_stop_rgb(fg, 0.00, std::min(1.0, 0.86 * lum), std::min(1.0, 0.70 * lum), std::min(1.0, 0.42 * lum));
    cairo_pattern_add_color_stop_rgb(fg, 0.60, std::min(1.0, 0.60 * lum), std::min(1.0, 0.46 * lum), std::min(1.0, 0.25 * lum));
    cairo_pattern_add_color_stop_rgb(fg, 0.88, std::min(1.0, 0.40 * lum), std::min(1.0, 0.29 * lum), std::min(1.0, 0.15 * lum));
    cairo_pattern_add_color_stop_rgb(fg, 1.00, 0.22 * lum, 0.15 * lum, 0.08 * lum);
    cairo_arc(cr, 0.0, 0.0, r, 0, 2 * M_PI);
    cairo_set_source(cr, fg); cairo_fill_preserve(cr); cairo_pattern_destroy(fg);
    cairo_set_source_rgba(cr, 0.08, 0.05, 0.03, 0.90);
    cairo_set_line_width(cr, 1.05);
    cairo_stroke(cr);

    cairo_arc(cr, 0.0, 0.0, r * 0.84, 0, 2 * M_PI);
    cairo_set_source_rgba(cr, 0.96, 0.84, 0.58, 0.24 * lum);
    cairo_set_line_width(cr, 0.7);
    cairo_stroke(cr);

    // Four unmistakable industrial countersunk bolt holes at 45/135/225/315 degrees (following the curved tank perspective!)
    const double br = r * 0.72;
    const double sr = std::clamp(r * 0.145, 0.95, 1.65);
    for (int i = 0; i < 4; ++i)
    {
        const double ang = (M_PI * 0.25) + i * (M_PI * 0.5);
        const double bx = std::cos(ang) * br;
        const double by = std::sin(ang) * br;
        cairo_arc(cr, bx, by, sr + 0.55, 0, 2 * M_PI);
        cairo_set_source_rgba(cr, 0.06, 0.04, 0.025, 0.88);
        cairo_fill(cr);
        drawScrew(cr, bx, by, sr);
    }
    cairo_restore(cr);

    // 4. Cast-brass pipe boss rising straight out of the curved tank + 90-deg street-elbow turning vertically into the glass pipe!
    const double pipeR = r * 0.36;
    const double dir = elbowDown ? 1.0 : -1.0;

    cairo_save(cr);
    cairo_move_to(cr, cx + 1.1 + u * 0.8, cy + 1.5);
    cairo_line_to(cr, cx + 1.1 + u * 0.8, cy + dir * neckReach);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_width(cr, pipeR * 2.15);
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.44);
    cairo_stroke(cr);
    cairo_restore(cr);

    const double yA = std::min(cy, cy + dir * neckReach);
    const double yB = std::max(cy, cy + dir * neckReach);
    cairo_rectangle(cr, cx - pipeR, yA, pipeR * 2.0, yB - yA);
    cairo_pattern_t* ng = brassH(cx - pipeR, yA, pipeR * 2.0, 0.98 * lum);
    cairo_set_source(cr, ng); cairo_fill(cr); cairo_pattern_destroy(ng);
    cairo_set_source_rgba(cr, 0.08, 0.05, 0.03, 0.88);
    cairo_set_line_width(cr, 0.85);
    cairo_move_to(cr, cx - pipeR, yA); cairo_line_to(cr, cx - pipeR, yB);
    cairo_move_to(cr, cx + pipeR, yA); cairo_line_to(cr, cx + pipeR, yB);
    cairo_stroke(cr);

    // Raised cast-brass collar shoulder ring + 3D rounded dome of the 90-degree bend emerging from the tank body
    cairo_arc(cr, cx, cy, pipeR * 1.16, 0, 2 * M_PI);
    cairo_pattern_t* crg = cairo_pattern_create_radial(cx - pipeR * 0.35, cy - pipeR * 0.35, 0.5, cx, cy, pipeR * 1.18);
    cairo_pattern_add_color_stop_rgb(crg, 0.0, std::min(1.0, 0.96 * lum), std::min(1.0, 0.84 * lum), std::min(1.0, 0.56 * lum));
    cairo_pattern_add_color_stop_rgb(crg, 0.55, std::min(1.0, 0.68 * lum), std::min(1.0, 0.52 * lum), std::min(1.0, 0.28 * lum));
    cairo_pattern_add_color_stop_rgb(crg, 1.0, 0.24 * lum, 0.16 * lum, 0.08 * lum);
    cairo_set_source(cr, crg); cairo_fill_preserve(cr); cairo_pattern_destroy(crg);
    cairo_set_source_rgba(cr, 0.08, 0.05, 0.03, 0.86);
    cairo_set_line_width(cr, 0.85);
    cairo_stroke(cr);

    cairo_arc(cr, cx, cy + dir * 0.8, pipeR * 0.90, 0, 2 * M_PI);
    cairo_pattern_t* dome = cairo_pattern_create_radial(cx - pipeR * 0.28, cy - pipeR * 0.30 + dir * 0.8, 0.4,
                                                        cx, cy + dir * 0.8, pipeR * 0.92);
    cairo_pattern_add_color_stop_rgb(dome, 0.0, std::min(1.0, 1.00 * lum), std::min(1.0, 0.90 * lum), std::min(1.0, 0.64 * lum));
    cairo_pattern_add_color_stop_rgb(dome, 0.48, std::min(1.0, 0.78 * lum), std::min(1.0, 0.61 * lum), std::min(1.0, 0.35 * lum));
    cairo_pattern_add_color_stop_rgb(dome, 1.0, 0.32 * lum, 0.22 * lum, 0.11 * lum);
    cairo_set_source(cr, dome); cairo_fill(cr); cairo_pattern_destroy(dome);
}

// Shared helper: Animatable BBD Waterworks Bar (rotating 8-spoke brass waterwheel + smoothly scrolling copper buckets + 4-bolt deck flanges!)
inline void drawBbdBarWithFloorFlanges(cairo_t* cr, double x0, double x1, double yTop, double gh,
                                       double phase = 0.0, float activity = 0.0f)
{
    const Assets& A = assets();
    if (!A.bbd_bucket_cell || !A.bbd_collar_l || !A.bbd_collar_r || x1 - x0 < 120.0) return;

    const double sc       = gh / 96.0;                  // preserves exact photorealistic 66px conduit + 72px wheel aspect!
    const double tubeH    = 66.0 * sc;
    const double tubeY    = yTop + 30.0 * sc;
    const double flangeR  = std::clamp(gh * 0.245, 13.0, 16.0);
    const double tubeCy   = tubeY + tubeH * 0.52;       // exact centerline of glass bucket tube seated inside module face
    const double flx      = x0 + flangeR;
    const double frx      = x1 - flangeR;
    const double barX0    = flx + flangeR * 1.12;
    const double barX1    = frx - flangeR * 1.12;
    const double neckLen  = (barX0 - flx) + 4.5;
    const double colW     = 20.0 * sc;
    const double cellW    = 40.0 * sc;

    // 1. Left & Right 4-bolt circular floor/wall pipe mounting flanges bolted flat onto the metal module face!
    drawFloorPipeFlange(cr, flx, tubeCy, flangeR, true, neckLen);
    drawFloorPipeFlange(cr, frx, tubeCy, flangeR, false, neckLen);

    // 2. Symmetrical 360-degree rotatable 8-spoke 3D brass waterwheel perched behind the center of the glass conduit!
    if (A.bbd_waterwheel)
    {
        const double whD = 72.0 * sc;
        const double whCx = (barX0 + barX1) * 0.5;
        const double whCy = yTop + whD * 0.50;
        // 1 wheel spoke passes for every 1 copper bucket scrolling underneath (clockwise rotation!)
        const double angle = phase * (2.0 * M_PI / 8.0);
        drawImgRot(cr, A.bbd_waterwheel, whCx, whCy, whD, whD, angle);
    }

    // 3. Seamless scrolling copper buckets gliding smoothly inside the clipped translucent aqua-glass trough!
    const double gx0 = barX0 + colW * 0.78;
    const double gx1 = barX1 - colW * 0.78;
    if (gx1 > gx0 + 4.0)
    {
        cairo_save(cr);
        cairo_rectangle(cr, gx0, tubeY, gx1 - gx0, tubeH);
        cairo_clip(cr);

        const double shift = std::fmod(std::fmod(phase, 1.0) + 1.0, 1.0) * cellW;
        cairo_save(cr);
        cairo_translate(cr, gx0 + shift, tubeY);
        cairo_scale(cr, sc, sc);
        cairo_pattern_t* pat = cairo_pattern_create_for_surface(A.bbd_bucket_cell);
        cairo_pattern_set_extend(pat, CAIRO_EXTEND_REPEAT);
        cairo_pattern_set_filter(pat, CAIRO_FILTER_BILINEAR);
        cairo_set_source(cr, pat);
        cairo_paint(cr);
        cairo_pattern_destroy(pat);
        cairo_restore(cr);

        // Subtle glowing cyan surge inside the aqua water stream as BBD signal intensity rises!
        const double act = std::clamp((double)activity, 0.0, 1.0);
        if (act > 0.02)
        {
            cairo_set_operator(cr, CAIRO_OPERATOR_ADD);
            cairo_pattern_t* wg = cairo_pattern_create_linear(0, tubeY + tubeH * 0.54, 0, tubeY + tubeH * 0.88);
            cairo_pattern_add_color_stop_rgba(wg, 0.0, 0.28, 0.85, 0.92, 0.24 * act);
            cairo_pattern_add_color_stop_rgba(wg, 1.0, 0.12, 0.55, 0.65, 0.06 * act);
            cairo_rectangle(cr, gx0, tubeY + tubeH * 0.52, gx1 - gx0, tubeH * 0.38);
            cairo_set_source(cr, wg); cairo_fill(cr); cairo_pattern_destroy(wg);
        }
        cairo_restore(cr);
    }

    // 4. Photorealistic left & right ribbed brass collars cleanly overlapping the clipped trough ends!
    drawImg(cr, A.bbd_collar_l, barX0, tubeY, colW, tubeH);
    drawImg(cr, A.bbd_collar_r, barX1 - colW, tubeY, colW, tubeH);
}

// ---- Unified Clean BBD RESONATOR Waterworks Header (Scrolling Buckets + Spinning Brass Waterwheel + 4-Bolt Flanges!) -
inline void drawBbdConduitAndWheel(cairo_t* cr, double rx, double ry, double rw, int stageChoice, float level, double phase = 0.0)
{
    (void)stageChoice;
    const double gx0 = rx + 154.0;
    const double gx1 = rx + rw - 24.0;
    drawBbdBarWithFloorFlanges(cr, gx0, gx1, ry - 26.0, 64.0, phase, level);
}

// Clean unified BBD bucket conduit + spinning brass waterwheel + 4-bolt deck flanges for FX page (BBD CHORUS / BBD DELAY)
inline void drawFxBbdConduit(cairo_t* cr, double x0, double x1, double ry, float level = 0.0f, double phase = 0.0)
{
    drawBbdBarWithFloorFlanges(cr, x0, x1, ry - 22.0, 56.0, phase, level);
}

// ---- Physical BLENDER Apparatus: Full Solid Cylindrical Weathered-Copper Boiler Tank + Matching Top & Bottom Domes --
// Drawn in two clean passes:
//   1. drawBlenderVesselBackdrop(): solid cylindrical hammered/weathered copper tank body capped seamlessly at the top by
//      blender_dome and at the bottom by matching dished blender_bottom_dome, with riveted boiler hoops & pipe cast shadows.
//   2. drawBlenderSumpOverlay(): chunky bolted cast-brass stand-off pipe bosses/sockets where the 4 big & 2 small exposed
//      glass pipes physically emerge OUT of and re-enter the solid metal tank body!
inline void drawBlenderVesselBackdrop(cairo_t* cr, double rx, double ry, double rw, double rh)
{
    const Assets& A = assets();
    const double vx = rx + 12.0, vw = rw - 24.0;
    const double domeY    = ry + 48.0;
    const double domeH    = vw * (42.0 / 172.0);               // ~46 px tall hammered-copper top boiler dome
    const double bodyY0   = domeY + domeH - 4.0;               // y ≈ ry + 90: top of cylindrical copper tank wall
    const double botDomeH = vw * (34.0 / 172.0);               // ~37 px tall matching hammered-copper dished bottom dome
    const double botDomeY = ry + rh - 26.0 - botDomeH;         // clean breathing gap above "70% 70% 77% 1000 Hz" readouts!
    const double bodyH    = (botDomeY + 4.0) - bodyY0;         // full ~259 px solid cylindrical copper tank body!

    // 1. Cast drop shadow behind the entire solid vertical boiler tank
    rrect(cr, vx + 4.0, bodyY0 + 2.0, vw - 4.0, bodyH + 10.0, 12.0);
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.48); cairo_fill(cr);

    // 2. SOLID 3D CYLINDRICAL WEATHERED-COPPER TANK BODY (full height from top dome to bottom dished dome!)
    const double cylX = vx + 4.0, cylW = vw - 8.0;
    if (A.blender_tank_body)
    {
        drawImg(cr, A.blender_tank_body, cylX, bodyY0, cylW, bodyH);
    }
    // Crisp dark cast-iron vertical tank wall edges
    cairo_set_source_rgba(cr, 0.07, 0.04, 0.025, 0.90);
    cairo_set_line_width(cr, 1.3);
    cairo_move_to(cr, cylX, bodyY0); cairo_line_to(cr, cylX, bodyY0 + bodyH);
    cairo_move_to(cr, cylX + cylW, bodyY0); cairo_line_to(cr, cylX + cylW, bodyY0 + bodyH);
    cairo_stroke(cr);

    // Riveted mid-tank horizontal boiler reinforcement strap wrapping cleanly around the cylindrical body
    const double midY = bodyY0 + bodyH * 0.50;
    cairo_rectangle(cr, cylX - 1.5, midY - 3.0, cylW + 3.0, 6.5);
    cairo_pattern_t* mg = brassH(cylX - 1.5, midY - 3.0, cylW + 3.0, 0.90);
    cairo_set_source(cr, mg); cairo_fill_preserve(cr); cairo_pattern_destroy(mg);
    cairo_set_source_rgba(cr, 0.07, 0.04, 0.02, 0.82); cairo_set_line_width(cr, 0.85); cairo_stroke(cr);
    for (int i = 0; i < 7; ++i)
        drawScrew(cr, cylX + 7.0 + i * ((cylW - 14.0) / 6.0), midY + 0.25, 1.25);

    // 3. Matching photorealistic hammered-copper TOP DOME & DISHED BOTTOM BOILER CAP!
    if (A.blender_dome)
    {
        drawImg(cr, A.blender_dome, vx - 2.0, domeY, vw + 4.0, domeH);
    }
    if (A.blender_bottom_dome)
    {
        drawImg(cr, A.blender_bottom_dome, vx - 2.0, botDomeY, vw + 4.0, botDomeH);
    }

    // Center glowing warm amber sight-glass porthole set into the lower copper boiler head showing the live blended mix!
    const double pcx = vx + vw * 0.5, pcy = botDomeY + botDomeH * 0.54, pr = 8.5;
    cairo_arc(cr, pcx + 0.8, pcy + 1.2, pr + 2.4, 0, 2 * M_PI);
    cairo_set_source_rgba(cr, 0, 0, 0, 0.45); cairo_fill(cr);
    cairo_pattern_t* pbz = brassV(pcx, pcy - pr - 2.2, (pr + 2.2) * 2.0, 1.02);
    cairo_arc(cr, pcx, pcy, pr + 2.2, 0, 2 * M_PI);
    cairo_set_source(cr, pbz); cairo_fill_preserve(cr); cairo_pattern_destroy(pbz);
    cairo_set_source_rgba(cr, 0.08, 0.05, 0.03, 0.85); cairo_set_line_width(cr, 0.9); cairo_stroke(cr);
    cairo_pattern_t* pg = cairo_pattern_create_radial(pcx - 1.8, pcy - 1.8, 0.9, pcx, pcy, pr);
    cairo_pattern_add_color_stop_rgb(pg, 0.0, 1.00, 0.90, 0.46);
    cairo_pattern_add_color_stop_rgb(pg, 0.6, 0.92, 0.50, 0.14);
    cairo_pattern_add_color_stop_rgb(pg, 1.0, 0.34, 0.14, 0.06);
    cairo_arc(cr, pcx, pcy, pr, 0, 2 * M_PI);
    cairo_set_source(cr, pg); cairo_fill(cr); cairo_pattern_destroy(pg);
    cairo_arc(cr, pcx - 2.6, pcy - 2.6, 2.3, 0, 2 * M_PI);
    cairo_set_source_rgba(cr, 1.0, 1.0, 0.94, 0.52); cairo_fill(cr);

    // 4. Soft recessed cast shadows on the copper tank cylinder behind the 4 big & 2 small protruding glass pipes!
    const double pTop = ry + 117.0, pBot = ry + 314.0;
    const double cylCx = cylX + cylW * 0.5, cylR = cylW * 0.5;
    for (int k = 0; k < 4; ++k)
    {
        const double cx = rx + 12.0 + k * 50.0 + 25.0;
        const double u = (cx - cylCx) / cylR;
        rrect(cr, cx - 8.5 + u * 2.5, pTop + 2.0, 21.0, pBot - pTop, 6.0);
        cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.42); cairo_fill(cr);
    }
    for (int k = 0; k < 2; ++k)
    {
        const double mx = rx + 12.0 + k * 50.0 + 25.0 - 18.5;
        const double u = (mx - cylCx) / cylR;
        rrect(cr, mx - 2.5 + u * 1.5, pTop + 2.0, 7.5, pBot - pTop, 3.0);
        cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.40); cairo_fill(cr);
    }

    // 5. Same 4-bolt circular cast-brass floor/wall pipe flanges used on BBD Resonator — cleanly INSIDE top/bottom boiler seams
    //    AND foreshortened/skewed + lit to hug the rounded cylindrical copper boiler surface!
    const double fTop = ry + 105.0, fBot = ry + 325.0;
    const double bigR = 11.0, smlR = 5.6;
    for (int k = 0; k < 4; ++k)
    {
        const double cx = rx + 12.0 + k * 50.0 + 25.0;
        const double u = (cx - cylCx) / cylR;
        drawFloorPipeFlangeV(cr, cx, fTop, bigR, true,  14.5, u);
        drawFloorPipeFlangeV(cr, cx, fBot, bigR, false, 14.5, u);
    }
    for (int k = 0; k < 2; ++k)
    {
        const double mx = rx + 12.0 + k * 50.0 + 25.0 - 18.5;
        const double u = (mx - cylCx) / cylR;
        drawFloorPipeFlangeV(cr, mx, fTop + 3.0, smlR, true,  11.5, u);
        drawFloorPipeFlangeV(cr, mx, fBot - 3.0, smlR, false, 11.5, u);
    }
}

// Overlay machined brass end-collars on the 2 thin glass capillary tubes (shaded to match tank cylindrical lighting!)
inline void drawBlenderSumpOverlay(cairo_t* cr, double rx, double ry, double rw, double rh)
{
    (void)rh;
    const double cylCx = rx + rw * 0.5, cylR = (rw - 32.0) * 0.5;
    const double pTop = ry + 117.0, pBot = ry + 314.0;
    for (int k = 0; k < 2; ++k)
    {
        const double mx = rx + 12.0 + k * 50.0 + 25.0 - 18.5;
        const double lum = tankCylLight((mx - cylCx) / cylR);
        for (double py : { pTop, pBot })
        {
            rrect(cr, mx - 4.2, py - 2.2, 8.4, 4.4, 1.2);
            cairo_pattern_t* sg = brassH(mx - 4.2, py - 2.2, 8.4, 1.04 * lum);
            cairo_set_source(cr, sg); cairo_fill_preserve(cr); cairo_pattern_destroy(sg);
            cairo_set_source_rgba(cr, 0.08, 0.05, 0.03, 0.85); cairo_set_line_width(cr, 0.75); cairo_stroke(cr);
        }
    }
}

// ---- Thin Glass Capillary Level Meter Tube (replaces flat black meter bars in BLENDER!) ----------------------------
inline void drawGlassMeter(cairo_t* cr, double x, double ty, double w, double th, double normVal, float lin, double cylU = 0.0, bool useCylLight = false)
{
    const double gw = std::max(6.0, w + 2.0);
    const double gx = x - 1.0;

    // Smoked glass capillary tube body
    rrect(cr, gx, ty, gw, th, 2.5);
    cairo_pattern_t* bg = cairo_pattern_create_linear(gx, ty, gx + gw, ty);
    cairo_pattern_add_color_stop_rgb(bg, 0.0, 0.07, 0.10, 0.11);
    cairo_pattern_add_color_stop_rgb(bg, 0.45, 0.14, 0.18, 0.19);
    cairo_pattern_add_color_stop_rgb(bg, 1.0, 0.06, 0.09, 0.10);
    cairo_set_source(cr, bg); cairo_fill_preserve(cr); cairo_pattern_destroy(bg);
    const double lum = useCylLight ? tankCylLight(cylU) : 1.0;
    cairo_set_source_rgba(cr, std::min(1.0, 0.78 * lum), std::min(1.0, 0.64 * lum), std::min(1.0, 0.40 * lum), 0.58);
    cairo_set_line_width(cr, 0.85);
    cairo_stroke(cr);

    // Rising glowing fluid column inside the glass capillary
    if (normVal > 0.005)
    {
        const double hgt = std::clamp(normVal, 0.0, 1.0) * (th - 3.0);
        const double fy = ty + th - 1.5 - hgt;
        cairo_pattern_t* fg = cairo_pattern_create_linear(gx, ty + th, gx, ty);
        cairo_pattern_add_color_stop_rgb(fg, 0.00, 0.86, 0.58, 0.18);
        cairo_pattern_add_color_stop_rgb(fg, 0.62, 1.00, 0.82, 0.28);
        cairo_pattern_add_color_stop_rgb(fg, 0.88, 0.98, 0.46, 0.16);
        cairo_pattern_add_color_stop_rgb(fg, 1.00, 0.98, 0.22, 0.16);
        rrect(cr, gx + 1.2, fy, gw - 2.4, hgt, 1.5);
        cairo_set_source(cr, fg); cairo_fill(cr); cairo_pattern_destroy(fg);
        // Meniscus highlight
        cairo_set_source_rgba(cr, 1.0, 0.98, 0.85, 0.75);
        cairo_rectangle(cr, gx + 1.4, fy, gw - 2.8, 1.4); cairo_fill(cr);
        (void)lin;
    }

    // Specular white glass reflection streak along left edge of capillary
    cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.26);
    cairo_rectangle(cr, gx + 1.4, ty + 2.0, 1.1, th - 4.0);
    cairo_fill(cr);

    // Fine tiny brass ferrules at top & bottom of glass capillary
    for (double ey : { ty - 1.5, ty + th - 1.5 })
    {
        rrect(cr, gx - 1.0, ey, gw + 2.0, 3.0, 1.0);
        cairo_pattern_t* cap = brassH(gx - 1.0, ey, gw + 2.0, 0.96);
        cairo_set_source(cr, cap); cairo_fill(cr); cairo_pattern_destroy(cap);
    }
}

inline void drawMiniManometer(cairo_t* cr, double cx, double cy, double r, double normVal, const char* label)
{
    const Assets& A = assets();
    if (label)
    {
        cairo_set_source_rgb(cr, 0.86, 0.80, 0.68);
        text(cr, label, cx, cy - r - 5.0, 8.5, true);
    }
    if (A.gauge_brass)
    {
        drawImg(cr, A.gauge_brass, cx - r - 1.5, cy - r - 1.5, (r + 1.5) * 2.0, (r + 1.5) * 2.0);
    }
    const double a = 0.75 * M_PI + std::clamp(normVal, 0.0, 1.0) * 1.5 * M_PI;
    cairo_set_source_rgb(cr, 0.12, 0.10, 0.08);
    cairo_set_line_width(cr, 1.6);
    cairo_move_to(cr, cx, cy);
    cairo_line_to(cr, cx + std::cos(a) * (r - 2.8), cy + std::sin(a) * (r - 2.8));
    cairo_stroke(cr);
    cairo_arc(cr, cx, cy, 1.8, 0, 2 * M_PI);
    cairo_set_source_rgb(cr, 0.55, 0.36, 0.16);
    cairo_fill(cr);
}

// ---- Standalone BBD IN Analog Brass Level Gauge Module (left of BBD RESONATOR: shows signal hitting the BBD) --------
inline void drawStandaloneInGauge(cairo_t* cr, double cx, double cy, double r, double normVal, float lin)
{
    const Assets& A = assets();
    const double v = std::clamp(normVal, 0.0, 1.0);
    const double a0 = 0.75 * M_PI, a1 = a0 + 1.5 * M_PI, av = a0 + v * 1.5 * M_PI;

    // Recessed dark cast-iron mounting well + outer amber/crimson signal arc
    cairo_arc(cr, cx, cy + 1.5, r + 4.8, 0, 2 * M_PI);
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.48); cairo_fill(cr);

    cairo_arc(cr, cx, cy, r + 3.0, a0, a1);
    cairo_set_source_rgba(cr, 0.14, 0.11, 0.08, 0.88);
    cairo_set_line_width(cr, 3.2); cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND); cairo_stroke(cr);

    if (v > 0.01)
    {
        const bool hot = lin >= 0.89f;
        const bool warm = lin >= 0.5f;
        if (hot) cairo_set_source_rgba(cr, 0.96, 0.28, 0.20, 0.92);
        else if (warm) cairo_set_source_rgba(cr, 0.96, 0.76, 0.26, 0.90);
        else cairo_set_source_rgba(cr, 0.92, 0.66, 0.28, 0.85);
        cairo_arc(cr, cx, cy, r + 3.0, a0, av);
        cairo_set_line_width(cr, 3.2); cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND); cairo_stroke(cr);
    }

    // Photorealistic antique brass pressure gauge face
    if (A.gauge_brass)
    {
        drawImg(cr, A.gauge_brass, cx - r - 2.0, cy - r - 2.0, (r + 2.0) * 2.0, (r + 2.0) * 2.0);
    }

    // Crisp dark-steel & crimson-tipped live level needle
    const double ca = std::cos(av), sa = std::sin(av);
    const double px = -sa, py = ca;
    const double tipR = r * 0.66, tailR = r * 0.24, bw = 2.0;
    cairo_move_to(cr, cx + ca * tipR + 1.0, cy + sa * tipR + 1.5);
    cairo_line_to(cr, cx + px * bw + 1.0,   cy + py * bw + 1.5);
    cairo_line_to(cr, cx - ca * tailR + 1.0, cy - sa * tailR + 1.5);
    cairo_line_to(cr, cx - px * bw + 1.0,   cy - py * bw + 1.5);
    cairo_close_path(cr);
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.35); cairo_fill(cr);

    cairo_move_to(cr, cx + ca * tipR, cy + sa * tipR);
    cairo_line_to(cr, cx + px * bw,   cy + py * bw);
    cairo_line_to(cr, cx - ca * tailR, cy - sa * tailR);
    cairo_line_to(cr, cx - px * bw,   cy - py * bw);
    cairo_close_path(cr);
    cairo_set_source_rgb(cr, 0.14, 0.10, 0.07); cairo_fill(cr);

    cairo_move_to(cr, cx + ca * (tipR * 0.45), cy + sa * (tipR * 0.45));
    cairo_line_to(cr, cx + ca * tipR,          cy + sa * tipR);
    cairo_set_source_rgb(cr, 0.86, 0.24, 0.16);
    cairo_set_line_width(cr, 1.7); cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND); cairo_stroke(cr);

    // Center brass pin cap
    cairo_arc(cr, cx, cy, 3.6, 0, 2 * M_PI);
    cairo_pattern_t* cap = brassV(cx, cy - 3.6, 7.2, 1.05);
    cairo_set_source(cr, cap); cairo_fill_preserve(cr); cairo_pattern_destroy(cap);
    cairo_set_source_rgba(cr, 0.10, 0.07, 0.04, 0.90); cairo_set_line_width(cr, 0.9); cairo_stroke(cr);

    // Engraved dB readout underneath gauge
    char db[24];
    if (lin <= 0.0005f) std::snprintf(db, sizeof db, "-inf dB");
    else std::snprintf(db, sizeof db, "%.1f dB", 20.0 * std::log10((double)lin));
    cairo_set_source_rgb(cr, 0.90, 0.84, 0.72);
    text(cr, db, cx, cy + r + 22.0, 10.2, true);
}

// ---- Photorealistic Ext In Brass Faucet & Graduated Glass IN Vial (from mockup_6!) ---------------------------------
inline void drawExtInFaucetAndVial(cairo_t* cr, double mx, double ty, double mw, double th, double normVal)
{
    const Assets& A = assets();
    const double cx = mx + mw * 0.5;
    if (A.ext_faucet)
    {
        // Miniature 3D brass faucet pouring golden drop right above the glass IN vial!
        drawImg(cr, A.ext_faucet, cx - 26.0, ty - 33.0, 38.0, 38.5);
    }
    if (A.ext_vial)
    {
        // Live golden liquid inside vial behind/blended with the real photorealistic glass vial!
        const double vw = 19.0, vh = 42.0;
        const double vx = cx - vw * 0.5, vy = ty + 1.0;
        if (normVal > 0.01)
        {
            const double hgt = std::clamp(normVal, 0.0, 1.0) * (vh - 8.0);
            cairo_pattern_t* fg = cairo_pattern_create_linear(vx, vy + vh, vx, vy);
            cairo_pattern_add_color_stop_rgb(fg, 0.0, 0.94, 0.62, 0.18);
            cairo_pattern_add_color_stop_rgb(fg, 0.7, 1.00, 0.84, 0.32);
            cairo_pattern_add_color_stop_rgb(fg, 1.0, 0.98, 0.34, 0.18);
            rrect(cr, vx + 3.5, vy + vh - 3.0 - hgt, vw - 7.0, hgt, 2.0);
            cairo_set_source(cr, fg); cairo_fill(cr); cairo_pattern_destroy(fg);
        }
        drawImg(cr, A.ext_vial, vx, vy, vw, vh, 0.94);
    }
    cairo_set_source_rgb(cr, 0.86, 0.80, 0.68);
    text(cr, "IN", cx, ty + th + 13.0, 9.0, true);
}

// ---- Heavy-Duty Master Output Brass Faucet (sized for full 8+8 dual-lane polyphony; live water flow scales with signal & active voices!)
inline void drawOutputSpout(cairo_t* cr, double rx, double ry, double rw, double rh,
                            double flowLevel = 0.45, double voiceFrac = 0.25, double phase = 0.0, bool animated = false)
{
    const Assets& A = assets();
    const double sx = rx + rw, sy = ry + rh * 0.50;

    // Heavy 4-bolt cast-brass wall mounting flange bolted onto the right edge of OUTPUT
    rrect(cr, sx - 4.0, sy - 20.0, 9.5, 40.0, 2.2);
    cairo_pattern_t* fg = brassV(sx - 4.0, sy - 20.0, 40.0, 1.05);
    cairo_set_source(cr, fg); cairo_fill_preserve(cr); cairo_pattern_destroy(fg);
    cairo_set_source_rgba(cr, 0.08, 0.06, 0.04, 0.88);
    cairo_set_line_width(cr, 1.0); cairo_stroke(cr);
    drawScrew(cr, sx + 0.75, sy - 14.5, 1.65);
    drawScrew(cr, sx + 0.75, sy + 14.5, 1.65);

    // Bigger, bolder master photorealistic brass faucet (74x76 — sized to handle both lanes roaring at 16 voices!)
    const double fw = 74.0, fh = 76.0;
    const double fx = sx + 2.5, fy = sy - 37.0;

    // Exact center of the brass nozzle opening inside out_faucet (100x102): x ≈ 80.5%, y ≈ 77.5%!
    const double nx = fx + fw * 0.805;
    const double ny = fy + fh * 0.775;

    // Combined hydraulic pressure: in static Steampunk mode, a handsome steady medium stream;
    // in Steamworks (animated), dynamically scales from a quiet hanging bead at silence -> slender trickle at 1 voice ->
    // full pressurized foamy torrent when both lanes blast up to 16 voices!
    const double lv = std::clamp(flowLevel, 0.0, 1.0);
    const double vf = std::clamp(voiceFrac, 0.0, 1.0);
    const double power = animated ? (lv > 0.012 ? std::clamp(lv * 0.72 + vf * 0.48, 0.06, 1.15) : 0.0) : 0.46;

    if (power > 0.02)
    {
        // Strictly fits INSIDE the brass nozzle lip (max half-width 5.4px at ny), then flares into a frothy pressurized plume below at high voice counts!
        const double wTop = 1.6 + std::min(1.0, power) * 3.8;      // 1.8 px trickle .. 5.4 px full nozzle bore!
        const double wMid = 1.8 + power * 6.2;                     // pressurized bulge/flare below lip on full dual-lane chords!
        const double wBot = 1.0 + power * 4.8;                     // tapering cascade below
        const double sh   = 34.0 + power * 52.0;                   // stream length (37 px trickle .. 94 px full 16-voice cascade!)
        const double w1   = animated ? std::sin(phase * 2.0 * M_PI) * (0.45 + 0.90 * power) : 0.0;
        const double w2   = animated ? std::cos(phase * 2.0 * M_PI * 1.35) * (0.55 + 1.05 * power) : 0.0;

        // Soft pale-aqua caustic mist growing with stream intensity
        const double mistR = 11.0 + power * 20.0;
        cairo_pattern_t* mist = cairo_pattern_create_radial(nx, ny + sh * 0.56, 1.5, nx, ny + sh * 0.60, mistR);
        cairo_pattern_add_color_stop_rgba(mist, 0.0, 0.68, 0.93, 0.96, 0.14 + 0.24 * std::min(1.0, power));
        cairo_pattern_add_color_stop_rgba(mist, 1.0, 0.40, 0.78, 0.84, 0.0);
        cairo_arc(cr, nx, ny + sh * 0.60, mistR, 0, 2 * M_PI);
        cairo_set_source(cr, mist); cairo_fill(cr); cairo_pattern_destroy(mist);

        // Organic, rippling translucent water column emerging cleanly from inside the brass nozzle lip
        cairo_move_to(cr, nx - wTop, ny);
        cairo_curve_to(cr, nx - wMid + w1, ny + sh * 0.28, nx - wBot * 1.25 - w2, ny + sh * 0.62, nx - wBot, ny + sh);
        cairo_line_to(cr, nx + wBot, ny + sh);
        cairo_curve_to(cr, nx + wBot * 1.25 + w2, ny + sh * 0.62, nx + wMid - w1, ny + sh * 0.28, nx + wTop, ny);
        cairo_close_path(cr);
        cairo_pattern_t* wg = cairo_pattern_create_linear(nx - wMid, ny, nx + wMid, ny + sh);
        cairo_pattern_add_color_stop_rgba(wg, 0.00, 0.86, 0.97, 0.98, 0.66 + 0.22 * std::min(1.0, power));
        cairo_pattern_add_color_stop_rgba(wg, 0.30, 0.54, 0.86, 0.91, 0.60 + 0.22 * std::min(1.0, power));
        cairo_pattern_add_color_stop_rgba(wg, 0.72, 0.64, 0.90, 0.94, 0.34 + 0.14 * std::min(1.0, power));
        cairo_pattern_add_color_stop_rgba(wg, 1.00, 0.78, 0.95, 0.98, 0.00);
        cairo_set_source(cr, wg); cairo_fill(cr); cairo_pattern_destroy(wg);

        // Animated specular water refraction ribbons & white-aqua foam streaks at high voice count!
        cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
        const int ribbons = power > 0.65 ? 3 : 2;
        for (int r = 0; r < ribbons; ++r)
        {
            const double frac = (ribbons == 2) ? (r == 0 ? -0.35 : 0.38) : ((r - 1) * 0.48);
            const double ox = frac * wTop;
            const double sway = animated ? std::sin((phase * 1.8 + r * 0.37) * 2.0 * M_PI) * (0.7 + 0.7 * power) : 0.0;
            cairo_set_source_rgba(cr, 0.96, 1.0, 1.0, (r == 0 ? 0.62 : 0.44) + 0.18 * std::min(1.0, power));
            cairo_set_line_width(cr, 0.95 + 0.75 * power);
            cairo_move_to(cr, nx + ox, ny + 2.0);
            cairo_curve_to(cr, nx + ox + sway, ny + sh * 0.32, nx + ox * 0.75 - sway, ny + sh * 0.65, nx + ox * 0.6, ny + sh - 10.0);
            cairo_stroke(cr);
        }
        cairo_set_line_cap(cr, CAIRO_LINE_CAP_BUTT);

        // Falling animated water droplets & side spray beads (more spray when both lanes roar!)
        const int nDrops = power > 0.70 ? 6 : 3;
        for (int i = 0; i < nDrops; ++i)
        {
            const double dt = animated ? std::fmod(phase * (1.15 + 0.25 * (i % 3)) + i * 0.19, 1.0) : (0.35 + i * 0.22);
            const double side = (i % 2 == 0 ? -1.0 : 1.0) * (0.28 + 0.32 * (i % 3)) * (wBot + 2.5 * dt);
            const double dy = ny + sh * 0.45 + dt * (sh * 0.62 + 12.0);
            const double drx = 1.0 + 0.55 * power * (1.0 - 0.35 * dt);
            const double dry = drx * 1.75;
            const double al  = (1.0 - dt) * (0.48 + 0.30 * std::min(1.0, power));
            cairo_save(cr);
            cairo_translate(cr, nx + side, dy);
            cairo_scale(cr, drx, dry);
            cairo_arc(cr, 0, 0, 1.0, 0, 2 * M_PI);
            cairo_set_source_rgba(cr, 0.86, 0.98, 1.0, al);
            cairo_fill(cr);
            cairo_restore(cr);
        }
    }
    else if (animated)
    {
        // Silent in Steamworks: tiny calm glistening droplet clinging subtly to the brass nozzle lip
        cairo_save(cr);
        cairo_translate(cr, nx, ny + 2.5);
        cairo_scale(cr, 1.5, 2.2);
        cairo_arc(cr, 0, 0, 1.0, 0, 2 * M_PI);
        cairo_set_source_rgba(cr, 0.78, 0.95, 0.98, 0.45);
        cairo_fill(cr);
        cairo_restore(cr);
    }

    // Draw the big brass faucet ON TOP of the water top so the stream emerges cleanly from INSIDE the nozzle lip!
    if (A.out_faucet)
    {
        drawImg(cr, A.out_faucet, fx, fy, fw, fh);
    }
}

// ---- Controls: Photorealistic Apothecary Brass Pressure-Gauge Dial (Pitch / Freq / Time / Shape / Mode) ------------
inline void drawPressureGauge(cairo_t* cr, double cx, double cy, double rad, double v, bool bipolar, const Rgb& accent, bool hot)
{
    const Assets& A = assets();
    const double a0 = 0.75 * M_PI, a1 = 2.25 * M_PI, av = a0 + v * (a1 - a0);

    // Crisp luminous outer value arc (leaves clean margin for Bitwig concentric modulation rings!)
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_width(cr, 3.6);
    cairo_set_source_rgba(cr, 0.12, 0.16, 0.17, 0.95);
    cairo_arc(cr, cx, cy, rad, a0, a1);
    cairo_stroke(cr);

    cairo_set_source_rgb(cr, accent.r, accent.g, accent.b);
    if (bipolar)
    {
        const double am = 1.5 * M_PI;
        if (av >= am) cairo_arc(cr, cx, cy, rad, am, av);
        else cairo_arc(cr, cx, cy, rad, av, am);
    }
    else cairo_arc(cr, cx, cy, rad, a0, av);
    cairo_stroke(cr);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_BUTT);

    // REAL 3D antique brass & parchment pressure-gauge dial sprite from mockup_6 (full bold size!)
    const double d = (rad - 1.5) * 2.0;
    if (A.gauge_brass)
    {
        // Soft drop shadow
        cairo_arc(cr, cx + 1.2, cy + 2.2, rad - 1.8, 0, 2 * M_PI);
        cairo_set_source_rgba(cr, 0, 0, 0, 0.45); cairo_fill(cr);
        drawImg(cr, A.gauge_brass, cx - d * 0.5, cy - d * 0.5, d, d);
        if (hot)
        {
            cairo_arc(cr, cx, cy, rad - 2.0, 0, 2 * M_PI);
            cairo_set_source_rgba(cr, 1.0, 0.92, 0.72, 0.14);
            cairo_fill(cr);
        }
    }

    // Crisp LIVE rotating dark-iron pressure needle + antique brass center cap
    const double fr = rad - 6.2;
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    // Needle shadow
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.32);
    cairo_set_line_width(cr, 2.8);
    cairo_move_to(cr, cx - std::cos(av) * 3.5 + 0.9, cy - std::sin(av) * 3.5 + 1.3);
    cairo_line_to(cr, cx + std::cos(av) * (fr - 1.5) + 0.9, cy + std::sin(av) * (fr - 1.5) + 1.3);
    cairo_stroke(cr);
    // Needle blade
    cairo_set_source_rgb(cr, 0.13, 0.11, 0.09);
    cairo_set_line_width(cr, 2.5);
    cairo_move_to(cr, cx - std::cos(av) * 3.8, cy - std::sin(av) * 3.8);
    cairo_line_to(cr, cx + std::cos(av) * (fr - 1.0), cy + std::sin(av) * (fr - 1.0));
    cairo_stroke(cr);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_BUTT);

    // Center brass pivot nut
    cairo_pattern_t* pv = brassV(cx, cy - 3.6, 7.2, 1.05);
    cairo_arc(cr, cx, cy, 3.6, 0, 2 * M_PI);
    cairo_set_source(cr, pv); cairo_fill(cr); cairo_pattern_destroy(pv);
    cairo_arc(cr, cx, cy, 1.4, 0, 2 * M_PI);
    cairo_set_source_rgb(cr, 0.22, 0.16, 0.08); cairo_fill(cr);
}

// ---- Controls: Round Vintage VU/Signal Gauge (Rotate to dial in level/drive; live red arrow jumps with live signal!)
inline void drawExtInMeterGauge(cairo_t* cr, double cx, double cy, double rad, double v, double meterNorm, const Rgb& accent, bool hot, const char* dialTag = "IN")
{
    const Assets& A = assets();
    const double a0 = 0.75 * M_PI, a1 = 2.25 * M_PI;
    const double av = a0 + std::clamp(v, 0.0, 1.0) * (a1 - a0);
    const double lv = std::clamp(meterNorm, 0.0, 1.0);
    const double am = a0 + lv * (a1 - a0);

    // 1. Outer luminous Ext In gain setting ring (shows dialed-in level even at silence)
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_width(cr, 3.6);
    cairo_set_source_rgba(cr, 0.12, 0.16, 0.17, 0.95);
    cairo_arc(cr, cx, cy, rad, a0, a1);
    cairo_stroke(cr);

    if (v > 0.002)
    {
        cairo_set_source_rgb(cr, accent.r, accent.g, accent.b);
        cairo_arc(cr, cx, cy, rad, a0, av);
        cairo_stroke(cr);
    }
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_BUTT);

    // 2. Photorealistic 3D antique brass & parchment gauge body
    const double d = (rad - 1.5) * 2.0;
    if (A.gauge_brass)
    {
        cairo_arc(cr, cx + 1.2, cy + 2.2, rad - 1.8, 0, 2 * M_PI);
        cairo_set_source_rgba(cr, 0, 0, 0, 0.45); cairo_fill(cr);
        drawImg(cr, A.gauge_brass, cx - d * 0.5, cy - d * 0.5, d, d);
        if (hot)
        {
            cairo_arc(cr, cx, cy, rad - 2.0, 0, 2 * M_PI);
            cairo_set_source_rgba(cr, 1.0, 0.92, 0.72, 0.14);
            cairo_fill(cr);
        }
    }

    // 3. Vintage red VU "HOT" zone arc inside the upper-right dial scale + tiny "IN" engraving
    const double fr = rad - 6.2;
    const double aRed = a0 + 0.72 * (a1 - a0);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_width(cr, 2.2);
    cairo_set_source_rgba(cr, 0.78, 0.18, 0.12, 0.85);
    cairo_arc(cr, cx, cy, fr - 2.0, aRed, a1 - 0.05);
    cairo_stroke(cr);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_BUTT);

    // Subtle warm signal glow inside glass when incoming signal runs hot
    if (lv > 0.10)
    {
        cairo_pattern_t* sg = cairo_pattern_create_radial(cx, cy, 1.0, cx, cy, fr);
        const double ga = std::min(0.28, lv * 0.28);
        if (lv > 0.75) { cairo_pattern_add_color_stop_rgba(sg, 0.0, 1.0, 0.42, 0.18, ga); cairo_pattern_add_color_stop_rgba(sg, 1.0, 1.0, 0.22, 0.10, 0.0); }
        else           { cairo_pattern_add_color_stop_rgba(sg, 0.0, 0.98, 0.76, 0.28, ga * 0.85); cairo_pattern_add_color_stop_rgba(sg, 1.0, 0.95, 0.65, 0.20, 0.0); }
        cairo_arc(cr, cx, cy, fr, 0, 2 * M_PI);
        cairo_set_source(cr, sg); cairo_fill(cr); cairo_pattern_destroy(sg);
    }

    cairo_set_source_rgba(cr, 0.26, 0.20, 0.13, 0.82);
    text(cr, dialTag ? dialTag : "IN", cx, cy + rad * 0.46, 7.6, true);

    // 4. Crisp outer bezel setpoint pointer bug showing the dialed-in Ext In level (rotates as you drag!)
    {
        const double brOut = rad + 1.6, brIn = rad - 3.6;
        const double ca = std::cos(av), sa = std::sin(av);
        const double px = -sa * 3.0, py = ca * 3.0;
        cairo_move_to(cr, cx + ca * brIn, cy + sa * brIn);
        cairo_line_to(cr, cx + ca * brOut + px, cy + sa * brOut + py);
        cairo_line_to(cr, cx + ca * brOut - px, cy + sa * brOut - py);
        cairo_close_path(cr);
        cairo_set_source_rgb(cr, 1.00, 0.92, 0.68);
        cairo_fill_preserve(cr);
        cairo_set_source_rgba(cr, 0.16, 0.10, 0.04, 0.90);
        cairo_set_line_width(cr, 0.85);
        cairo_stroke(cr);
    }

    // 5. LIVE jumping incoming-signal arrow needle inside the dial (jumps with external audio level!)
    const double ca = std::cos(am), sa = std::sin(am);
    const double tipR = fr - 1.2;
    const double headBase = fr - 6.8;
    const double nx = -sa, ny = ca;

    // Needle shadow
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.30);
    cairo_set_line_width(cr, 2.4);
    cairo_move_to(cr, cx - ca * 4.0 + 0.9, cy - sa * 4.0 + 1.3);
    cairo_line_to(cr, cx + ca * tipR + 0.9, cy + sa * tipR + 1.3);
    cairo_stroke(cr);

    // Needle shaft (crimson-red signal meter needle so it's unmistakably a live VU meter arrow!)
    cairo_set_source_rgb(cr, 0.72, 0.14, 0.10);
    cairo_set_line_width(cr, 2.0);
    cairo_move_to(cr, cx - ca * 4.2, cy - sa * 4.2);
    cairo_line_to(cr, cx + ca * (headBase + 1.0), cy + sa * (headBase + 1.0));
    cairo_stroke(cr);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_BUTT);

    // Crisp pointed arrowhead at tip
    cairo_move_to(cr, cx + ca * tipR, cy + sa * tipR);
    cairo_line_to(cr, cx + ca * headBase + nx * 2.8, cy + sa * headBase + ny * 2.8);
    cairo_line_to(cr, cx + ca * headBase - nx * 2.8, cy + sa * headBase - ny * 2.8);
    cairo_close_path(cr);
    cairo_set_source_rgb(cr, 0.82, 0.16, 0.12);
    cairo_fill(cr);

    // Center antique brass pivot cap
    cairo_pattern_t* pv = brassV(cx, cy - 3.6, 7.2, 1.05);
    cairo_arc(cr, cx, cy, 3.6, 0, 2 * M_PI);
    cairo_set_source(cr, pv); cairo_fill(cr); cairo_pattern_destroy(pv);
    cairo_arc(cr, cx, cy, 1.4, 0, 2 * M_PI);
    cairo_set_source_rgb(cr, 0.22, 0.16, 0.08); cairo_fill(cr);
}

// ---- Controls: Photorealistic Rotating Red Round Spoked Gate-Valve Handwheel (ALL % Knobs!) ------------------------
inline void drawRedGateValve(cairo_t* cr, double cx, double cy, double rad, double v, bool bipolar, const Rgb& accent, bool hot, bool isFeedback)
{
    const Assets& A = assets();
    const double a0 = 0.75 * M_PI, a1 = 2.25 * M_PI, av = a0 + v * (a1 - a0);

    // Outer luminous value arc (Feedback shifts smoothly into glowing amber-red overpressure past 100%!)
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_width(cr, isFeedback ? 4.0 : 3.6);
    cairo_set_source_rgba(cr, 0.12, 0.16, 0.17, 0.95);
    cairo_arc(cr, cx, cy, rad, a0, a1);
    cairo_stroke(cr);

    if (isFeedback)
    {
        const double a100 = a0 + (100.0 / 105.0) * (a1 - a0);
        cairo_set_source_rgb(cr, accent.r, accent.g, accent.b);
        cairo_arc(cr, cx, cy, rad, a0, std::min(av, a100));
        cairo_stroke(cr);
        if (av > a100)
        {
            cairo_set_source_rgb(cr, 1.0, 0.44, 0.18);
            cairo_arc(cr, cx, cy, rad, a100, av);
            cairo_stroke(cr);
        }
    }
    else
    {
        cairo_set_source_rgb(cr, accent.r, accent.g, accent.b);
        if (bipolar)
        {
            const double am = 1.5 * M_PI;
            if (av >= am) cairo_arc(cr, cx, cy, rad, am, av);
            else cairo_arc(cr, cx, cy, rad, av, am);
        }
        else cairo_arc(cr, cx, cy, rad, a0, av);
        cairo_stroke(cr);
    }
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_BUTT);

    // Dark recessed well + shadow
    const double d = (rad - 1.2) * 2.0;
    cairo_arc(cr, cx, cy, rad - 2.0, 0, 2 * M_PI);
    cairo_set_source_rgb(cr, 0.065, 0.085, 0.09);
    cairo_fill(cr);

    // REAL 3D red spoked gate-valve handwheel sprite from mockup_6, ROTATING LIVE WITH av!
    if (A.valve_red)
    {
        drawImgRot(cr, A.valve_red, cx, cy, d, d, av - M_PI * 0.5);
        if (hot)
        {
            cairo_arc(cr, cx, cy, rad - 2.2, 0, 2 * M_PI);
            cairo_set_source_rgba(cr, 1.0, 0.88, 0.65, 0.12);
            cairo_fill(cr);
        }
    }

    // Crisp bright ivory/brass indicator pip on the rim at angle av so exact knob position reads at a glance!
    const double pr = rad - 4.8;
    cairo_arc(cr, cx + std::cos(av) * pr, cy + std::sin(av) * pr, 2.7, 0, 2 * M_PI);
    cairo_set_source_rgb(cr, 0.99, 0.95, 0.80);
    cairo_fill_preserve(cr);
    cairo_set_source_rgba(cr, 0.15, 0.05, 0.03, 0.8);
    cairo_set_line_width(cr, 0.8);
    cairo_stroke(cr);
}

// ---- Controls: Consistent Pixel-Aligned 90-Degree Quarter-Turn Ball Valve Lever (NO red-handle mismatch!) ----------
inline void drawBallValve(cairo_t* cr, double cx, double yTop, bool openHoriz, const std::string& val, bool hot, bool isOnOff)
{
    const Assets& A = assets();
    const double cy = yTop + 48.0;
    (void)isOnOff;

    // BOTH ball_on and ball_off share the EXACT 130x88 canvas & pipe centerline so toggling NEVER jumps or changes size!
    cairo_surface_t* s = openHoriz ? A.ball_on : A.ball_off;
    if (s)
    {
        const double sw = 74.0;
        const double sh = sw * (88.0 / 130.0);
        drawImg(cr, s, cx - sw * 0.5, cy - sh * 0.5, sw, sh);
    }

    // Patinated antique brass state plaque with 4 corner pins directly underneath
    const double pw = 66.0, ph = 24.0, px = cx - pw * 0.5, py = yTop + 81.0;
    const Rgb plaqueTint = openHoriz ? Rgb{ 0.78, 0.58, 0.28 } : Rgb{ 0.28, 0.34, 0.34 };
    drawPatinaBrassButton(cr, px, py, pw, ph, plaqueTint, false, hot, 4.0, true);
    cairo_set_source_rgb(cr, openHoriz ? 0.98 : 0.78, openHoriz ? 0.94 : 0.76, openHoriz ? 0.82 : 0.70);
    text(cr, val, cx, py + 16.0, val.size() > 5 ? 10.8 : 12.2, true);
}

// ---- Controls: Photorealistic BBD Stages Flip-Counter + 4 Miniature Copper Buckets (from mockup_6!) ----------------
inline void drawStageCounter(cairo_t* cr, double cx, double yTop, int sel, int count, const std::string& val, bool hot)
{
    const Assets& A = assets();
    const double bw = 78.0, bh = 34.0, bx = cx - bw * 0.5, by = yTop + 40.0;
    if (A.stage_counter)
    {
        drawImg(cr, A.stage_counter, bx, by, bw, bh);
        if (hot)
        {
            rrect(cr, bx + 1, by + 1, bw - 2, bh - 2, 3.0);
            cairo_set_source_rgba(cr, 1.0, 0.88, 0.55, 0.18); cairo_stroke(cr);
        }
    }
    // Crisp digits centered inside the 4 mechanical flip-drum windows
    cairo_set_source_rgb(cr, 0.97, 0.95, 0.88);
    const std::string padded = val.size() < 4 ? std::string(4 - val.size(), ' ') + val : val;
    const double slotW = (bw - 18.0) / 4.0;
    for (int i = 0; i < 4 && i < (int)padded.size(); ++i)
    {
        if (padded[(size_t)i] == ' ') continue;
        text(cr, std::string(1, padded[(size_t)i]), bx + 9.0 + (i + 0.5) * slotW, by + 23.0, 15.0, true);
    }

    // Photorealistic miniature copper buckets underneath (fits 4..7 stages cleanly; active stage glows brightly!)
    const int n = std::max(1, count);
    const double step = std::min(18.0, 70.0 / std::max(1, n - 1));
    const double baseW = n > 5 ? 11.5 : (n > 4 ? 14.0 : 16.5);
    const double litW  = baseW + 2.5;
    for (int i = 0; i < n; ++i)
    {
        const double dx = cx + (i - (n - 1) * 0.5) * step;
        cairo_surface_t* bs = (i == sel) ? A.bucket_lit : A.bucket_dim;
        if (bs)
        {
            const double w = (i == sel) ? litW : baseW;
            const double h = w * ((double)cairo_image_surface_get_height(bs) / cairo_image_surface_get_width(bs));
            drawImg(cr, bs, dx - w * 0.5, by + bh + 7.0 + (i == sel ? -1.5 : 0.0), w, h);
        }
    }
}

// ---- Controls: Photorealistic Glowing Edison Vacuum-Tube Voice Lamps (from mockup_4!) ------------------------------
inline void drawEdisonLamp(cairo_t* cr, double cx, double cy, bool on)
{
    const Assets& A = assets();
    const double w = 12.0, h = 21.0;
    const double gy = cy - 1.2; // center of glass filament chamber
    if (on)
    {
        // Soft warm incandescent amber halo illuminating the copper panel around the lit bulb
        cairo_pattern_t* halo = cairo_pattern_create_radial(cx, gy, 1.0, cx, gy, 10.5);
        cairo_pattern_add_color_stop_rgba(halo, 0.00, 1.00, 0.84, 0.36, 0.46);
        cairo_pattern_add_color_stop_rgba(halo, 0.48, 1.00, 0.68, 0.18, 0.22);
        cairo_pattern_add_color_stop_rgba(halo, 1.00, 1.00, 0.58, 0.10, 0.00);
        cairo_arc(cr, cx, gy, 10.5, 0, 2 * M_PI);
        cairo_set_source(cr, halo); cairo_fill(cr); cairo_pattern_destroy(halo);
    }
    cairo_surface_t* s = on ? A.lamp_on : A.lamp_off;
    if (s)
    {
        drawImg(cr, s, cx - w * 0.5, cy - h * 0.5 + 2.0, w, h);
    }
    if (on)
    {
        // Bright incandescent tungsten filament bloom inside the glass bulb
        cairo_save(cr);
        cairo_set_operator(cr, CAIRO_OPERATOR_ADD);
        cairo_pattern_t* core = cairo_pattern_create_radial(cx, gy - 0.5, 0.4, cx, gy - 0.5, 4.8);
        cairo_pattern_add_color_stop_rgba(core, 0.00, 0.85, 0.72, 0.36, 0.70);
        cairo_pattern_add_color_stop_rgba(core, 0.55, 0.65, 0.42, 0.12, 0.36);
        cairo_pattern_add_color_stop_rgba(core, 1.00, 0.40, 0.20, 0.04, 0.00);
        cairo_arc(cr, cx, gy - 0.5, 4.8, 0, 2 * M_PI);
        cairo_set_source(cr, core); cairo_fill(cr); cairo_pattern_destroy(core);
        cairo_restore(cr);
    }
}

// ---- Controls: Photorealistic Sight-Glass Liquid Faders + Dynamic Molten-Red HEAT & Gold-to-Purple COLOR! ----------
inline void drawSightGlassFader(cairo_t* cr, double cx, double ty, double tb, double v, bool bipolar,
                                const Rgb& accent, bool hot, bool isHeat, bool isColor = false, bool useCylLight = false, double cylU = 0.0)
{
    const Assets& A = assets();
    const double th = tb - ty;
    const double tw = 21.5;
    const double tx = cx - tw * 0.5;
    const double yv = tb - v * th;
    const double lum = useCylLight ? tankCylLight(cylU) : 1.0;

    // Graduation ticks beside glass tube
    cairo_set_source_rgba(cr, 0.78, 0.70, 0.54, 0.34);
    cairo_set_line_width(cr, 0.75);
    for (int i = 0; i <= 8; ++i)
    {
        const double yy = ty + th * (i / 8.0);
        const double len = (i % 4 == 0) ? 4.2 : 2.2;
        cairo_move_to(cr, tx - 1.5 - len, yy);
        cairo_line_to(cr, tx - 1.5, yy);
        cairo_stroke(cr);
    }

    // 1. REAL 3D smoked-glass burette tube with machined brass top/bottom collars (3-sliced so caps never distort!)
    if (A.tube_empty) drawTube3Slice(cr, A.tube_empty, tx, ty - 3.0, tw, th + 6.0, 1.0);

    // 2. Dynamic liquid column clipped cleanly inside the glass tube!
    const double fy0 = bipolar ? std::min(ty + th * 0.5, yv) : yv;
    const double fh  = bipolar ? std::fabs(yv - (ty + th * 0.5)) : (tb - yv);
    if (fh > 0.6)
    {
        if (isHeat && A.tube_heat35 && A.tube_heat70 && A.tube_heat100)
        {
            // REAL photorealistic molten-fire HEAT textures from mockup_6 crossfading dynamically with v!
            const double t = std::clamp(v, 0.0, 1.0);
            if (t > 0.20)
            {
                const double ha = (t - 0.20) / 0.80;
                cairo_pattern_t* halo = cairo_pattern_create_linear(cx - 17, fy0, cx + 17, fy0);
                cairo_pattern_add_color_stop_rgba(halo, 0.0, 1.0, 0.24, 0.08, 0.0);
                cairo_pattern_add_color_stop_rgba(halo, 0.5, 1.0, 0.34 - 0.18 * ha, 0.08, 0.42 * ha);
                cairo_pattern_add_color_stop_rgba(halo, 1.0, 1.0, 0.24, 0.08, 0.0);
                cairo_rectangle(cr, cx - 17, fy0 - 3, 34, fh + 6);
                cairo_set_source(cr, halo); cairo_fill(cr); cairo_pattern_destroy(halo);
            }
            cairo_save(cr);
            rrect(cr, tx + 2.4, fy0, tw - 4.8, fh, 2.0);
            cairo_clip(cr);
            if (t < 0.50)
            {
                const double w70 = std::clamp((t - 0.15) / 0.35, 0.0, 1.0);
                drawTube3Slice(cr, A.tube_heat35, tx, ty - 3.0, tw, th + 6.0, 1.0);
                if (w70 > 0.01) drawTube3Slice(cr, A.tube_heat70, tx, ty - 3.0, tw, th + 6.0, w70);
            }
            else
            {
                const double w100 = std::clamp((t - 0.50) / 0.40, 0.0, 1.0);
                drawTube3Slice(cr, A.tube_heat70, tx, ty - 3.0, tw, th + 6.0, 1.0);
                if (w100 > 0.01) drawTube3Slice(cr, A.tube_heat100, tx, ty - 3.0, tw, th + 6.0, w100);
            }
            cairo_set_source_rgba(cr, 1.0, 0.90 - 0.35 * t, 0.45 - 0.25 * t, 0.85);
            cairo_rectangle(cr, tx + 2.5, fy0, tw - 5.0, 2.0); cairo_fill(cr);
            cairo_restore(cr);
        }
        else if (isColor)
        {
            // Dynamic alchemical Gold -> Rose-Magenta -> Glowing Royal Purple gradient for BLENDER COLOR!
            const double t = std::clamp(v, 0.0, 1.0);
            if (t > 0.18)
            {
                const double ha = (t - 0.18) / 0.82;
                cairo_pattern_t* halo = cairo_pattern_create_linear(cx - 16, fy0, cx + 16, fy0);
                cairo_pattern_add_color_stop_rgba(halo, 0.0, 0.62, 0.26, 0.92, 0.0);
                cairo_pattern_add_color_stop_rgba(halo, 0.5, 0.72 - 0.10 * ha, 0.34 - 0.08 * ha, 0.88, 0.32 * ha);
                cairo_pattern_add_color_stop_rgba(halo, 1.0, 0.62, 0.26, 0.92, 0.0);
                cairo_rectangle(cr, cx - 16, fy0 - 3, 32, fh + 6);
                cairo_set_source(cr, halo); cairo_fill(cr); cairo_pattern_destroy(halo);
            }
            cairo_save(cr);
            rrect(cr, tx + 3.0, fy0, tw - 6.0, fh, 2.0);
            cairo_clip(cr);
            // Rich vertical Gold (bottom) -> Amber-Rose (mid) -> Luminous Royal Purple (top) liquid gradient
            cairo_pattern_t* vg = cairo_pattern_create_linear(tx, tb, tx, ty);
            cairo_pattern_add_color_stop_rgb(vg, 0.00, 0.96, 0.74, 0.22); // warm liquid gold at bottom
            cairo_pattern_add_color_stop_rgb(vg, 0.32, 0.94, 0.56, 0.30); // glowing golden-amber
            cairo_pattern_add_color_stop_rgb(vg, 0.62, 0.82, 0.36, 0.66); // iridescent orchid-magenta transition
            cairo_pattern_add_color_stop_rgb(vg, 1.00, 0.56, 0.24, 0.95); // vibrant luminous royal purple at top!
            cairo_rectangle(cr, tx + 2.5, fy0, tw - 5.0, fh);
            cairo_set_source(cr, vg); cairo_fill(cr); cairo_pattern_destroy(vg);
            // Cylindrical 3D liquid shading across the glass tube width (darker curved walls, glowing core)
            cairo_pattern_t* hg = cairo_pattern_create_linear(tx + 2.5, fy0, tx + tw - 2.5, fy0);
            cairo_pattern_add_color_stop_rgba(hg, 0.00, 0.04, 0.02, 0.08, 0.50);
            cairo_pattern_add_color_stop_rgba(hg, 0.36, 1.00, 0.95, 1.00, 0.22);
            cairo_pattern_add_color_stop_rgba(hg, 0.72, 0.10, 0.04, 0.14, 0.18);
            cairo_pattern_add_color_stop_rgba(hg, 1.00, 0.03, 0.01, 0.06, 0.58);
            cairo_rectangle(cr, tx + 2.5, fy0, tw - 5.0, fh);
            cairo_set_source(cr, hg); cairo_fill(cr); cairo_pattern_destroy(hg);
            // Bright iridescent meniscus rim at top of liquid
            cairo_set_source_rgba(cr, 1.0, 0.88 - 0.18 * t, 0.68 + 0.30 * t, 0.88);
            cairo_rectangle(cr, tx + 3.0, fy0, tw - 6.0, 1.8); cairo_fill(cr);
            cairo_restore(cr);
        }
        else
        {
            // Luminous apothecary fluid column inside the 3D glass burette
            cairo_pattern_t* lg = cairo_pattern_create_linear(tx + 2.5, fy0, tx + tw - 2.5, fy0);
            cairo_pattern_add_color_stop_rgba(lg, 0.00, accent.r * 0.55, accent.g * 0.55, accent.b * 0.55, 0.92);
            cairo_pattern_add_color_stop_rgba(lg, 0.38, std::min(1.0, accent.r * 1.15), std::min(1.0, accent.g * 1.15), std::min(1.0, accent.b * 1.15), 0.95);
            cairo_pattern_add_color_stop_rgba(lg, 0.75, accent.r * 0.82, accent.g * 0.82, accent.b * 0.82, 0.92);
            cairo_pattern_add_color_stop_rgba(lg, 1.00, accent.r * 0.42, accent.g * 0.42, accent.b * 0.42, 0.92);
            rrect(cr, tx + 3.0, fy0, tw - 6.0, fh, 2.0);
            cairo_set_source(cr, lg); cairo_fill(cr); cairo_pattern_destroy(lg);
            // Meniscus surface glint
            cairo_set_source_rgba(cr, 1.0, 0.98, 0.88, 0.55);
            cairo_rectangle(cr, tx + 3.2, fy0, tw - 6.4, 1.6); cairo_fill(cr);
        }
        // Subtle specular glass highlight composited ON TOP of liquid so fluid sits authentically inside the glass!
        cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.22 * std::clamp(lum, 0.65, 1.2));
        cairo_rectangle(cr, tx + 3.5, ty + 4.0, 1.8, th - 8.0);
        cairo_fill(cr);
    }

    // Apply cylindrical boiler studio lighting & shade across the tube housing & brass collars when mounted on BLENDER!
    if (useCylLight)
    {
        if (lum < 0.98)
        {
            const double sh = std::clamp((0.98 - lum) * 0.82, 0.0, 0.34);
            rrect(cr, tx + 0.5, ty - 2.5, tw - 1.0, th + 5.0, 3.0);
            cairo_set_source_rgba(cr, 0.06, 0.03, 0.02, sh);
            cairo_fill(cr);
        }
        else if (lum > 1.02)
        {
            const double hi = std::clamp((lum - 1.02) * 0.65, 0.0, 0.14);
            rrect(cr, tx + 1.0, ty - 2.0, tw * 0.55, th + 4.0, 2.5);
            cairo_set_source_rgba(cr, 1.0, 0.90, 0.72, hi);
            cairo_fill(cr);
        }
    }

    // 3. REAL machined knurled-brass slider thumb cap from mockup_4 (shaded to match cylindrical boiler light!)
    const double cw = 27.0, ch = 19.0;
    if (A.fader_cap)
    {
        rrect(cr, cx - cw * 0.5 + 1.0 + (useCylLight ? cylU * 1.5 : 0.0), yv - ch * 0.5 + 1.5, cw, ch, 2.5);
        cairo_set_source_rgba(cr, 0, 0, 0, 0.45); cairo_fill(cr);
        drawImg(cr, A.fader_cap, cx - cw * 0.5, yv - ch * 0.5, cw, ch);
        if (useCylLight && lum < 0.98)
        {
            rrect(cr, cx - cw * 0.5 + 0.5, yv - ch * 0.5 + 0.5, cw - 1.0, ch - 1.0, 2.0);
            cairo_set_source_rgba(cr, 0.06, 0.03, 0.02, std::clamp((0.98 - lum) * 0.85, 0.0, 0.34));
            cairo_fill(cr);
        }
        else if (useCylLight && lum > 1.03)
        {
            rrect(cr, cx - cw * 0.5 + 0.5, yv - ch * 0.5 + 0.5, cw - 1.0, ch - 1.0, 2.0);
            cairo_set_source_rgba(cr, 1.0, 0.92, 0.74, std::clamp((lum - 1.03) * 0.70, 0.0, 0.15));
            cairo_fill(cr);
        }
        if (hot)
        {
            rrect(cr, cx - cw * 0.5, yv - ch * 0.5, cw, ch, 2.5);
            cairo_set_source_rgba(cr, 1.0, 0.92, 0.65, 0.25); cairo_fill(cr);
        }
    }
}

// ---- Photorealistic MOD A Top Source Rippled Water Header Tubes (from mockup_8!) -----------------------------------
inline void drawModHeaderTube(cairo_t* cr, double rx, double ry, double rw, const Rgb& c, const std::string& title)
{
    const Assets& A = assets();
    // Pick the exact matching pre-tinted photorealistic rippled water tube sprite!
    cairo_surface_t* tube = A.mod_tube_violet;
    if (c.r > 0.85 && c.b > 0.60) tube = A.mod_tube_magenta;        // LFO 2 (rose-magenta)
    else if (c.r > 0.85 && c.g > 0.70) tube = A.mod_tube_gold;      // ENV 1 (gold)
    else if (c.r > 0.85 && c.g < 0.50) tube = A.mod_tube_crimson;   // PRESSURE (crimson)

    const double tx = rx + 12.0, tw = rw - 24.0, ty = ry + 9.0, th = 19.0;
    if (tube) drawImg(cr, tube, tx, ty, tw, th);

    // Center antique-brass & dark-enamel title badge sitting cleanly over the glowing liquid tube
    ebui::applyUiFont(cr, true, 11.5);
    cairo_text_extents_t e; cairo_text_extents(cr, title.c_str(), &e);
    const double bw = e.width + 18.0, bx = rx + (rw - bw) * 0.5;
    rrect(cr, bx, ty - 1.0, bw, th + 2.0, 3.5);
    cairo_set_source_rgb(cr, 0.10, 0.12, 0.13); cairo_fill_preserve(cr);
    cairo_pattern_t* br = brassV(bx, ty, th, 0.92);
    cairo_set_source(cr, br); cairo_set_line_width(cr, 1.1); cairo_stroke(cr); cairo_pattern_destroy(br);
    cairo_set_source_rgb(cr, 0.96, 0.93, 0.84);
    text(cr, title, rx + rw * 0.5, ty + 13.5, 11.5, true);
}

// ---- Physical Glass-Belly Bronze/Copper-Reinforced CAULDRON Granular FX Vessel -------------------------------------
// Physical layer order:
//   1. Dynamic hearth fire under the rounded glass belly (tracks Flame 0..100%; animated in Steamworks, static in Steampunk)
//   2. Smoked-glass back interior + glowing turquoise/amber brew + measured rising/popping bubbles (tracks Flame + live audio!)
//   3. Photorealistic riveted weathered-copper & bronze reinforcement cage + specular glass glare (A.cauldron_cage)
//   4. Hinged domed riveted bronze Lid (clamps flush shut when Lid/Freeze = On; tilts open on top-right when Off)
//   (The interactive Red Spoked Gate Valve for Flame is drawn right on top of the front-center bronze boss by drawCtl!)
inline void drawCauldronVessel(cairo_t* cr, double rx, double ry, double rw, double rh,
                               double flame, double depth, bool lidOn, bool enabled,
                               double audioLv, double phase, bool animated)
{
    const Assets& A = assets();
    // Cauldron sprite is 230 x 250; anchor centered inside [rx..rx+rw, ry..ry+rh]
    const double cw = 230.0, ch = 250.0;
    const double ox = rx + (rw - cw) * 0.5;
    const double oy = ry + (rh - ch) * 0.5 + 4.0;
    const double cx = ox + 115.0;
    const double cy = oy + 124.5;       // exact center of photorealistic borosilicate glass belly
    const double brx = 65.5, bry = 58.5;
    const double fl = enabled ? std::clamp(flame, 0.0, 1.0) : 0.0;
    const double lv = enabled ? std::clamp(audioLv, 0.0, 1.0) : 0.0;
    const double t  = animated ? phase : 0.65;

    // 1. Cast ground shadow underneath cast-bronze legs & hearth
    cairo_save(cr);
    cairo_translate(cr, cx, oy + 232.0);
    cairo_scale(cr, 1.0, 0.22);
    cairo_arc(cr, 0, 0, 76.0, 0, 2 * M_PI);
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.56);
    cairo_fill(cr);
    cairo_restore(cr);

    // 2. Hearth fire glow & dancing furnace flame tongues inside the arched cast-bronze hearth beneath the glass bottom!
    const double fireBaseY = oy + 223.0;
    if (enabled)
    {
        // Warm amber hearth radiance illuminating the copper legs & underside of the glass pot
        const double glowA = 0.16 + 0.55 * fl + 0.12 * lv;
        cairo_pattern_t* fg = cairo_pattern_create_radial(cx, fireBaseY - 12.0, 4.0, cx, fireBaseY - 14.0, 44.0 + 38.0 * fl);
        cairo_pattern_add_color_stop_rgba(fg, 0.00, 1.00, 0.78, 0.28, std::min(0.88, glowA));
        cairo_pattern_add_color_stop_rgba(fg, 0.48, 0.96, 0.42, 0.10, std::min(0.65, glowA * 0.75));
        cairo_pattern_add_color_stop_rgba(fg, 1.00, 0.80, 0.16, 0.04, 0.0);
        cairo_arc(cr, cx, fireBaseY - 12.0, 46.0 + 38.0 * fl, 0, 2 * M_PI);
        cairo_set_source(cr, fg); cairo_fill(cr); cairo_pattern_destroy(fg);

        // Layered flame tongues scaling from gentle glowing coals (fl=0.05) to roaring furnace flames (fl=1.0)
        if (fl > 0.03)
        {
            static const double kOffX[7]  = { -28, -18, -8, 0, 9, 19, 28 };
            static const double kScale[7] = { 0.58, 0.80, 0.96, 1.08, 0.92, 0.76, 0.55 };
            static const double kFreq[7]  = { 2.3, 3.1, 2.7, 3.5, 2.9, 3.3, 2.5 };
            for (int i = 0; i < 7; ++i)
            {
                const double sway = animated ? std::sin(t * kFreq[i] + i * 1.4) * (2.5 + 3.5 * fl) : (i % 2 ? 1.8 : -1.5);
                const double pulse = animated ? (0.88 + 0.14 * std::sin(t * (kFreq[i] * 1.35) + i * 2.1)) : 1.0;
                const double fh = (10.0 + 30.0 * fl) * kScale[i] * pulse;
                const double fw = (7.5 + 5.0 * fl) * kScale[i];
                const double bx = cx + kOffX[i] * (0.65 + 0.35 * fl);

                cairo_move_to(cr, bx - fw, fireBaseY);
                cairo_curve_to(cr, bx - fw * 0.8, fireBaseY - fh * 0.55,
                                   bx + sway * 0.6 - fw * 0.25, fireBaseY - fh * 0.85,
                                   bx + sway, fireBaseY - fh);
                cairo_curve_to(cr, bx + sway * 0.6 + fw * 0.25, fireBaseY - fh * 0.85,
                                   bx + fw * 0.8, fireBaseY - fh * 0.55,
                                   bx + fw, fireBaseY);
                cairo_close_path(cr);
                cairo_pattern_t* tp = cairo_pattern_create_linear(bx, fireBaseY, bx, fireBaseY - fh);
                cairo_pattern_add_color_stop_rgba(tp, 0.00, 1.00, 0.92, 0.46, 0.88);
                cairo_pattern_add_color_stop_rgba(tp, 0.45, 0.98, 0.48, 0.12, 0.80);
                cairo_pattern_add_color_stop_rgba(tp, 1.00, 0.86, 0.16, 0.04, 0.18);
                cairo_set_source(cr, tp); cairo_fill(cr); cairo_pattern_destroy(tp);
            }
        }
    }

    // 3. Smoked-glass spherical cauldron interior + glowing granular brew + measured rising bubbles!
    cairo_save(cr);
    cairo_save(cr);
    cairo_translate(cr, cx, cy);
    cairo_scale(cr, brx, bry);
    cairo_arc(cr, 0, 0, 1.0, 0, 2 * M_PI);
    cairo_restore(cr);
    cairo_clip(cr);

    // Dark smoked-glass back wall
    cairo_pattern_t* gbg = cairo_pattern_create_radial(cx - 18.0, cy - 22.0, 8.0, cx, cy, brx + 6.0);
    cairo_pattern_add_color_stop_rgba(gbg, 0.0, 0.13, 0.20, 0.22, 0.86);
    cairo_pattern_add_color_stop_rgba(gbg, 0.65, 0.06, 0.11, 0.13, 0.92);
    cairo_pattern_add_color_stop_rgba(gbg, 1.0, 0.03, 0.05, 0.07, 0.96);
    cairo_set_source(cr, gbg); cairo_paint(cr); cairo_pattern_destroy(gbg);

    // Liquid brew fill level (responds subtly to Pot Depth: 46%..72% full!)
    const double fillFrac = 0.46 + 0.26 * std::clamp(depth, 0.0, 1.0);
    const double surfY = (cy + bry) - fillFrac * (2.0 * bry);
    const double waveAmp = enabled && !lidOn ? (1.2 + 2.2 * fl + 2.8 * lv) : 0.4;

    cairo_move_to(cr, cx - brx - 4.0, cy + bry + 4.0);
    cairo_line_to(cr, cx - brx - 4.0, surfY);
    for (int s = 0; s <= 24; ++s)
    {
        const double u = s / 24.0;
        const double wx = (cx - brx - 4.0) + u * (2.0 * brx + 8.0);
        const double wy = surfY + std::sin(u * 4.0 * M_PI + t * 2.2) * waveAmp
                                + std::cos(u * 7.0 * M_PI - t * 1.6) * (waveAmp * 0.45);
        cairo_line_to(cr, wx, wy);
    }
    cairo_line_to(cr, cx + brx + 4.0, cy + bry + 4.0);
    cairo_close_path(cr);

    cairo_pattern_t* brew = cairo_pattern_create_linear(cx, surfY - 4.0, cx, cy + bry);
    if (!enabled)
    {
        cairo_pattern_add_color_stop_rgba(brew, 0.0, 0.14, 0.22, 0.24, 0.78);
        cairo_pattern_add_color_stop_rgba(brew, 1.0, 0.07, 0.11, 0.12, 0.88);
    }
    else if (lidOn)
    {
        // Frozen crystalline aqua-emerald brew when Lid (Freeze) is clamped shut!
        cairo_pattern_add_color_stop_rgba(brew, 0.00, 0.56, 0.94, 0.96, 0.88);
        cairo_pattern_add_color_stop_rgba(brew, 0.55, 0.22, 0.72, 0.82, 0.90);
        cairo_pattern_add_color_stop_rgba(brew, 1.00, 0.10, 0.34, 0.46, 0.94);
    }
    else
    {
        // Luminous apothecary turquoise brew warmed from below by the furnace flame!
        cairo_pattern_add_color_stop_rgba(brew, 0.00, 0.34 + 0.18 * fl, 0.88, 0.86 - 0.12 * fl, 0.88);
        cairo_pattern_add_color_stop_rgba(brew, 0.58, 0.16 + 0.22 * fl, 0.64 - 0.08 * fl, 0.68 - 0.24 * fl, 0.90);
        cairo_pattern_add_color_stop_rgba(brew, 1.00, 0.38 + 0.56 * fl, 0.28 + 0.22 * fl, 0.16, 0.95);
    }
    cairo_set_source(cr, brew); cairo_fill(cr); cairo_pattern_destroy(brew);

    // Bright frothy meniscus along brew surface
    if (enabled)
    {
        cairo_move_to(cr, cx - brx, surfY);
        for (int s = 0; s <= 24; ++s)
        {
            const double u = s / 24.0;
            const double wx = (cx - brx) + u * (2.0 * brx);
            const double wy = surfY + std::sin(u * 4.0 * M_PI + t * 2.2) * waveAmp;
            cairo_line_to(cr, wx, wy);
        }
        cairo_set_source_rgba(cr, lidOn ? 0.82 : 0.78, 0.98, 0.98, 0.58 + 0.24 * lv);
        cairo_set_line_width(cr, 2.2); cairo_stroke(cr);
    }

    // Measured boiling bubbles rising cleanly inside the glass belly!
    if (enabled)
    {
        const double boil = lidOn ? 0.18 : std::clamp(0.16 + 0.48 * fl + 0.65 * lv, 0.0, 1.0);
        const int nBub = std::clamp((int)std::lround(4 + boil * 11.0), 4, 15);
        static const double kBx[15]  = { -0.68,-0.46,-0.22, 0.06, 0.32, 0.56, 0.70,-0.58,-0.32, 0.18, 0.44,-0.10, 0.62,-0.38, 0.24 };
        static const double kSpd[15] = {  0.72, 1.05, 0.84, 1.18, 0.90, 0.78, 1.10, 0.95, 1.22, 0.82, 1.02, 0.88, 1.14, 0.76, 0.98 };
        static const double kRad[15] = {  3.2,  4.4,  2.8,  5.0,  3.8,  3.0,  4.0,  3.6,  2.6,  4.6,  3.4,  4.2,  2.9,  3.7,  3.3 };
        for (int i = 0; i < nBub; ++i)
        {
            const double life = lidOn
                ? std::fmod(i * 0.23 + 0.18, 0.88)
                : std::fmod((animated ? t * 0.38 * kSpd[i] : 0.42) + i * 0.173, 1.0);
            const double by = (cy + bry - 10.0) - life * ((cy + bry - 10.0) - (surfY - 2.0));
            const double wobble = std::sin(life * 8.0 + i * 1.7) * 4.5;
            const double bx = cx + kBx[i] * (brx * 0.78) + wobble;
            const double r  = kRad[i] * (0.65 + 0.45 * life);
            const double al = (life > 0.86 ? (1.0 - life) / 0.14 : 1.0) * (0.45 + 0.45 * boil);
            if (al <= 0.02) continue;

            // Translucent glowing bubble sphere
            cairo_arc(cr, bx, by, r, 0, 2 * M_PI);
            cairo_set_source_rgba(cr, 0.64, 0.98, 0.98, 0.24 * al); cairo_fill_preserve(cr);
            cairo_set_source_rgba(cr, 0.88, 1.00, 1.00, 0.78 * al);
            cairo_set_line_width(cr, 1.1); cairo_stroke(cr);
            // Tiny bubble specular highlight dot
            cairo_arc(cr, bx - r * 0.32, by - r * 0.32, r * 0.26, 0, 2 * M_PI);
            cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.82 * al); cairo_fill(cr);
        }
    }
    cairo_restore(cr); // end glass belly clip

    // 4. Popping surface bubbles & delicate steam wisps rising above the open rim (Steamworks / open Lid!)
    if (enabled && !lidOn && (fl > 0.08 || lv > 0.05))
    {
        const double boil = std::clamp(0.20 + 0.45 * fl + 0.60 * lv, 0.0, 1.0);
        const double rimY = oy + 46.0;
        for (int i = 0; i < 6; ++i)
        {
            const double p = std::fmod((animated ? t * (0.42 + 0.11 * i) : 0.35) + i * 0.19, 1.0);
            const double bx = cx + (-36.0 + i * 14.5) + std::sin(p * 6.0 + i) * 5.0;
            const double by = rimY - p * (26.0 + 16.0 * boil);
            const double br = (2.6 + 2.8 * (i % 3)) * (0.7 + 0.6 * p);
            const double ba = std::sin(p * M_PI) * 0.58 * boil;
            if (ba <= 0.02) continue;
            // Popping bubble ring near mouth / rising mist wisp higher up
            cairo_arc(cr, bx, by, br, 0, 2 * M_PI);
            cairo_set_source_rgba(cr, 0.76, 0.98, 0.98, ba * 0.72);
            cairo_set_line_width(cr, p < 0.45 ? 1.1 : 0.7);
            cairo_stroke(cr);
        }
    }

    // 5. Photorealistic Glass Specular + Riveted Bronze/Copper Reinforcement Cage (A.cauldron_cage)
    if (A.cauldron_cage)
    {
        drawImg(cr, A.cauldron_cage, ox, oy, cw, ch, enabled ? 1.0 : 0.68);
    }

    // 6. Hinged Domed Riveted Antique-Brass Lid (clamps flush shut when Lid/Freeze = On; hinged open on top-right when Off!)
    if (A.cauldron_lid)
    {
        if (lidOn)
        {
            // Clamped flush onto the bolted top brass collar (bottom flange at y=90 inside 230x100 -> oy + 46!)
            drawImg(cr, A.cauldron_lid, ox, oy - 44.0, 230.0, 100.0, enabled ? 1.0 : 0.72);
            // Subtle frozen cyan pressure glow leaking faintly at lid seam
            if (enabled)
            {
                cairo_set_source_rgba(cr, 0.52, 0.96, 1.00, 0.36 + 0.25 * lv);
                cairo_set_line_width(cr, 1.8);
                cairo_move_to(cr, cx - 48.0, oy + 45.0);
                cairo_line_to(cr, cx + 48.0, oy + 45.0);
                cairo_stroke(cr);
            }
        }
        else
        {
            // Tilted cleanly open off the upper-right collar hinge so the open bolted mouth & rising steam/bubbles show!
            drawImgRot(cr, A.cauldron_lid, ox + 172.0, oy + 18.0, 224.0, 97.0, 0.68, enabled ? 0.98 : 0.70);
        }
    }

    // 7. Bolted 4-Port Cast-Bronze Inlet Manifold mounted snugly on the left shoulder of the Cauldron!
    const double mx = ox + 26.0, my = oy + 62.0, mw = 20.0, mh = 114.0;
    rrect(cr, mx - 2.0, my - 2.0, mw + 4.0, mh + 4.0, 4.0);
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.45); cairo_fill(cr);
    rrect(cr, mx, my, mw, mh, 3.5);
    cairo_pattern_t* mf = brassH(mx, my, mw, 0.96);
    cairo_set_source(cr, mf); cairo_fill_preserve(cr); cairo_pattern_destroy(mf);
    cairo_set_source_rgba(cr, 0.08, 0.05, 0.03, 0.90); cairo_set_line_width(cr, 1.1); cairo_stroke(cr);
    for (int p = 0; p < 4; ++p)
    {
        const double py = my + 15.0 + p * 28.0;
        drawPipeWallCollarH(cr, mx, py, 0.68);
        drawScrew(cr, mx + mw - 4.5, py, 1.5);
    }

    // Engraved "CAULDRON" nameplate plaque tucked neatly along bottom edge
    const double plW = 88.0, plH = 16.0, plX = cx - plW * 0.5, plY = oy + ch - 11.0;
    rrect(cr, plX, plY, plW, plH, 3.0);
    cairo_set_source_rgba(cr, 0.09, 0.06, 0.04, 0.92); cairo_fill_preserve(cr);
    cairo_pattern_t* pb = brassV(plX, plY, plH, 0.90);
    cairo_set_source(cr, pb); cairo_set_line_width(cr, 1.0); cairo_stroke(cr); cairo_pattern_destroy(pb);
    cairo_set_source_rgb(cr, 0.96, 0.88, 0.68);
    text(cr, "CAULDRON", cx, plY + 11.5, 9.8, true);
}

// ---- Steampunk Brass-and-Smoked-Glass XY Morph Pad (MASTER FX page) --------------------------------------------------
inline void drawXyPad(cairo_t* cr, double px, double py, double pw, double ph,
                      double vx, double vy, bool hot, bool dragging)
{
    vx = std::clamp(vx, 0.0, 1.0);
    vy = std::clamp(vy, 0.0, 1.0);

    // 1. Heavy beveled cast-brass recessed frame around the square coordinate glass viewport
    rrect(cr, px - 5.0, py - 5.0, pw + 10.0, ph + 10.0, 10.0);
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.45); cairo_fill(cr);

    rrect(cr, px - 4.0, py - 4.0, pw + 8.0, ph + 8.0, 9.0);
    cairo_pattern_t* br = brassV(px - 4.0, py - 4.0, ph + 8.0, hot || dragging ? 1.08 : 0.95);
    cairo_set_source(cr, br); cairo_fill_preserve(cr); cairo_pattern_destroy(br);
    cairo_set_source_rgba(cr, 0.08, 0.05, 0.03, 0.92);
    cairo_set_line_width(cr, 1.3); cairo_stroke(cr);

    // 2. Deep smoked observatory glass interior (radial warm vignette + subtle brass corner bolts)
    cairo_save(cr);
    rrect(cr, px, py, pw, ph, 6.0);
    cairo_clip(cr);
    const double cx = px + pw * 0.5, cy = py + ph * 0.5;
    const double dotX = px + vx * pw, dotY = py + (1.0 - vy) * ph;

    cairo_pattern_t* bg = cairo_pattern_create_radial(dotX, dotY, 6.0, cx, cy, pw * 0.85);
    cairo_pattern_add_color_stop_rgb(bg, 0.00, 0.16, 0.14, 0.11);
    cairo_pattern_add_color_stop_rgb(bg, 0.45, 0.09, 0.105, 0.11);
    cairo_pattern_add_color_stop_rgb(bg, 1.00, 0.045, 0.055, 0.060);
    cairo_set_source(cr, bg); cairo_paint(cr); cairo_pattern_destroy(bg);

    // 3. Etched brass navigation reticle: 4x4 grid + concentric compass rings + center unity bullseye
    cairo_set_line_width(cr, 0.85);
    for (int i = 1; i <= 3; ++i)
    {
        const double gx = px + pw * (i * 0.25);
        const double gy = py + ph * (i * 0.25);
        cairo_set_source_rgba(cr, 0.78, 0.62, 0.36, i == 2 ? 0.34 : 0.14);
        cairo_move_to(cr, gx, py); cairo_line_to(cr, gx, py + ph);
        cairo_move_to(cr, px, gy); cairo_line_to(cr, px + pw, gy);
        cairo_stroke(cr);
    }
    for (double f : { 0.18, 0.36, 0.54 })
    {
        cairo_arc(cr, cx, cy, pw * f, 0, 2 * M_PI);
        cairo_set_source_rgba(cr, 0.82, 0.66, 0.38, 0.13);
        cairo_set_line_width(cr, 0.9);
        cairo_stroke(cr);
    }
    // Unity center diamond marker (50% / 50%)
    cairo_arc(cr, cx, cy, 4.0, 0, 2 * M_PI);
    cairo_set_source_rgba(cr, 0.94, 0.74, 0.38, 0.42);
    cairo_set_line_width(cr, 1.1);
    cairo_stroke(cr);

    // 4. Warm amber glowing quadrant tint + precision crosshairs locked onto the puck
    cairo_pattern_t* glow = cairo_pattern_create_radial(dotX, dotY, 2.0, dotX, dotY, pw * 0.34);
    cairo_pattern_add_color_stop_rgba(glow, 0.0, 0.98, 0.62, 0.20, dragging ? 0.34 : 0.22);
    cairo_pattern_add_color_stop_rgba(glow, 1.0, 0.98, 0.56, 0.16, 0.0);
    cairo_set_source(cr, glow); cairo_paint(cr); cairo_pattern_destroy(glow);

    cairo_set_source_rgba(cr, 0.96, 0.72, 0.34, dragging ? 0.85 : 0.58);
    cairo_set_line_width(cr, 1.2);
    cairo_move_to(cr, dotX, py); cairo_line_to(cr, dotX, py + ph);
    cairo_move_to(cr, px, dotY); cairo_line_to(cr, px + pw, dotY);
    cairo_stroke(cr);

    // Edge vernier tick indicators where crosshairs meet the frame
    cairo_set_source_rgb(cr, 0.98, 0.78, 0.38);
    cairo_arc(cr, dotX, py + 3.0, 2.5, 0, 2 * M_PI); cairo_fill(cr);
    cairo_arc(cr, dotX, py + ph - 3.0, 2.5, 0, 2 * M_PI); cairo_fill(cr);
    cairo_arc(cr, px + 3.0, dotY, 2.5, 0, 2 * M_PI); cairo_fill(cr);
    cairo_arc(cr, px + pw - 3.0, dotY, 2.5, 0, 2 * M_PI); cairo_fill(cr);

    // Subtle curved glass top-left specular sheen
    cairo_pattern_t* spec = cairo_pattern_create_linear(px, py, px + pw * 0.55, py + ph * 0.45);
    cairo_pattern_add_color_stop_rgba(spec, 0.0, 1.0, 0.96, 0.88, 0.10);
    cairo_pattern_add_color_stop_rgba(spec, 0.5, 1.0, 0.96, 0.88, 0.02);
    cairo_pattern_add_color_stop_rgba(spec, 1.0, 1.0, 0.96, 0.88, 0.0);
    cairo_set_source(cr, spec); cairo_paint(cr); cairo_pattern_destroy(spec);

    // Inner bevel shadow
    rrect(cr, px + 0.5, py + 0.5, pw - 1.0, ph - 1.0, 5.5);
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.65);
    cairo_set_line_width(cr, 2.0); cairo_stroke(cr);
    cairo_restore(cr);

    // 5. 3D Knurled Brass-and-Ruby Compass Puck!
    const double pr = dragging ? 16.5 : 15.0;
    // Puck drop shadow
    cairo_arc(cr, dotX + 2.0, dotY + 3.2, pr + 1.5, 0, 2 * M_PI);
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.58); cairo_fill(cr);
    // Outer brass bezel
    cairo_pattern_t* pb = cairo_pattern_create_radial(dotX - pr * 0.35, dotY - pr * 0.35, 1.5, dotX, dotY, pr);
    cairo_pattern_add_color_stop_rgb(pb, 0.00, 1.00, 0.90, 0.62);
    cairo_pattern_add_color_stop_rgb(pb, 0.55, 0.78, 0.58, 0.28);
    cairo_pattern_add_color_stop_rgb(pb, 1.00, 0.32, 0.20, 0.09);
    cairo_arc(cr, dotX, dotY, pr, 0, 2 * M_PI);
    cairo_set_source(cr, pb); cairo_fill_preserve(cr); cairo_pattern_destroy(pb);
    cairo_set_source_rgba(cr, 0.08, 0.05, 0.03, 0.92);
    cairo_set_line_width(cr, 1.2); cairo_stroke(cr);
    // Glowing amber-ruby jewel core
    const double jr = pr * 0.56;
    cairo_pattern_t* jb = cairo_pattern_create_radial(dotX - jr * 0.32, dotY - jr * 0.32, 0.6, dotX, dotY, jr);
    cairo_pattern_add_color_stop_rgb(jb, 0.00, 1.00, 0.92, 0.68);
    cairo_pattern_add_color_stop_rgb(jb, 0.42, 0.96, 0.46, 0.14);
    cairo_pattern_add_color_stop_rgb(jb, 1.00, 0.45, 0.10, 0.04);
    cairo_arc(cr, dotX, dotY, jr, 0, 2 * M_PI);
    cairo_set_source(cr, jb); cairo_fill_preserve(cr); cairo_pattern_destroy(jb);
    cairo_set_source_rgba(cr, 0.18, 0.07, 0.03, 0.85);
    cairo_set_line_width(cr, 0.9); cairo_stroke(cr);

    // 4 Corner brass frame pins
    drawScrew(cr, px - 0.5,      py - 0.5,      1.8);
    drawScrew(cr, px + pw + 0.5, py - 0.5,      1.8);
    drawScrew(cr, px - 0.5,      py + ph + 0.5, 1.8);
    drawScrew(cr, px + pw + 0.5, py + ph + 0.5, 1.8);
}

} // namespace sp
} // namespace ebui
