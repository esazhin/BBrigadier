// editor/png.h - headless rendering to a PNG (editor_png, screenshots)
// (split out of editor.h, 2026-12-13: verbatim moves; included by editor.h)
// SPDX-License-Identifier: MIT
#pragma once
#include "ui.h"

namespace ebui {

// Render the editor to a PNG without a window (tests / screenshots).
inline bool renderPng(Ui& ui, const char* path, int w = Ui::W, int h = Ui::H)
{
    cairo_surface_t* s = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
    cairo_t* cr = cairo_create(s);
    cairo_scale(cr, w / (double)Ui::W, h / (double)Ui::H);
    ui.draw(cr, w, h);
    cairo_destroy(cr);
    const bool ok = cairo_surface_write_to_png(s, path) == CAIRO_STATUS_SUCCESS;
    cairo_surface_destroy(s);
    return ok;
}

} // namespace ebui
