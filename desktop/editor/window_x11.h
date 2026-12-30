// editor/window_x11.h - the Linux window (X11 + Cairo, its own thread)
// (split out of editor.h, 2026-12-13: verbatim moves; included by editor.h)
// SPDX-License-Identifier: MIT
#pragma once
#include "ui.h"

namespace ebui {

// The X11 child window (own thread, own Display), drawing scaled to any size with the editor's aspect.
class X11Window
{
public:
    X11Window(EditorHost h, std::vector<Section> s, Frame f) : ui_(std::move(h), std::move(s), std::move(f)) {}
    ~X11Window() { close(); }
    bool open(unsigned long parent)
    {
        close();
        parent_ = parent; running_ = true; ok_ = -1;
        thread_ = std::thread([this] { loop(); });
        while (ok_.load() < 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        if (!ok_.load()) { close(); return false; }
        return true;
    }
    void close() { running_ = false; if (thread_.joinable()) thread_.join(); }
    void setVisible(bool v) { visible_ = v; }
    void setSize(int w, int h) { w_ = w; h_ = h; }
    int width() const { return w_; }
    int height() const { return h_; }
    Ui& ui() { return ui_; }

private:
    void loop()
    {
        Display* d = XOpenDisplay(nullptr);
        if (!d) { ok_ = 0; return; }
        const int scr = DefaultScreen(d);
        XSetWindowAttributes a{}; a.background_pixel = BlackPixel(d, scr);
        a.event_mask = ExposureMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask | StructureNotifyMask | KeyPressMask | LeaveWindowMask;
        int cw = w_, ch = h_;
        Window w = XCreateWindow(d, (Window)parent_, 0, 0, (unsigned)cw, (unsigned)ch, 0, CopyFromParent, InputOutput, CopyFromParent, CWBackPixel | CWEventMask, &a);
        if (!w) { XCloseDisplay(d); ok_ = 0; return; }
        XMapWindow(d, w); XFlush(d);
        cairo_surface_t* surf = cairo_xlib_surface_create(d, w, DefaultVisual(d, scr), cw, ch);
        cairo_surface_t* img = nullptr;    // the frame, drawn in memory (see the draw below)
        ok_ = 1;
        bool mapped = true, down = false, dirty = true;
        uint64_t shown = 0;
        auto last = std::chrono::steady_clock::now() - std::chrono::seconds(1);
        auto sx = [&](double x) { return x * Ui::W / (double)cw; };
        auto sy = [&](double y) { return y * Ui::H / (double)ch; };
        while (running_)
        {
            if (w_ != cw || h_ != ch)
            {
                cw = w_; ch = h_;
                XResizeWindow(d, w, (unsigned)cw, (unsigned)ch);
                cairo_xlib_surface_set_size(surf, cw, ch);
                dirty = true;
            }
            while (XPending(d))
            {
                XEvent e; XNextEvent(d, &e);
                switch (e.type)
                {
                    case Expose: dirty = true; break;
                    case ButtonPress:
                    {
                        const bool shift = (e.xbutton.state & ShiftMask) != 0;
                        if (e.xbutton.button == 4 || e.xbutton.button == 5) ui_.wheel(sx(e.xbutton.x), sy(e.xbutton.y), e.xbutton.button == 4 ? 1 : -1, shift);
                        else if (e.xbutton.button == 1 || e.xbutton.button == 3)
                        { XSetInputFocus(d, w, RevertToParent, CurrentTime); ui_.mouseDown(sx(e.xbutton.x), sy(e.xbutton.y), (int)e.xbutton.button, shift); down = true; }
                        break;
                    }
                    case MotionNotify:
                        while (XCheckTypedWindowEvent(d, w, MotionNotify, &e)) {}
                        if (down) ui_.mouseDrag(sx(e.xmotion.x), sy(e.xmotion.y)); else ui_.hover(sx(e.xmotion.x), sy(e.xmotion.y));
                        break;
                    case LeaveNotify: if (!down) ui_.hover(-1, -1); break;
                    case ButtonRelease: if (e.xbutton.button == 1 || e.xbutton.button == 3) { ui_.mouseUp(); down = false; } break;
                    case KeyPress:
                    {
                        char kb[16]; KeySym ks = 0;
                        const int kn = XLookupString(&e.xkey, kb, sizeof kb, &ks, nullptr);
                        if (ui_.saving()) { for (int i = 0; i < kn; ++i) ui_.key((unsigned char)kb[i]); }
                        else if (ks == XK_Escape) ui_.escape();
                        break;
                    }
                    default: break;
                }
            }
            if (visible_ != mapped) { mapped = visible_; if (mapped) XMapWindow(d, w); else XUnmapWindow(d, w); }
            const auto now = std::chrono::steady_clock::now();
            if (mapped) ui_.tickAnim();
            const uint64_t hsh = ui_.stateHash();
            if (hsh != shown) dirty = true;
            const auto minGap = (down || !ui_.isAnimating()) ? std::chrono::milliseconds(15) : std::chrono::milliseconds(30);
            if (mapped && dirty && now - last > minGap)
            {
                last = now; shown = hsh; dirty = false;
                // Draw into an image surface (text rasterised here), then blit it: text drawn straight onto the
                // xlib surface puts glyphs on the X server, and cairo's glyph cache is shared by every instance in
                // the process (one font face) while each editor has its own Display. Closing one editor freed
                // glyphs through the wrong connection: RenderBadGlyph in RenderFreeGlyphs, and Xlib's default
                // handler kills the host (Bitwig 2026-12-18; tools: scratchpad guistress, 3 editors open / close).
                if (!img || cairo_image_surface_get_width(img) != cw || cairo_image_surface_get_height(img) != ch)
                {
                    if (img) cairo_surface_destroy(img);
                    img = cairo_image_surface_create(CAIRO_FORMAT_RGB24, cw, ch);
                }
                cairo_t* ci = cairo_create(img);
                cairo_set_source_rgb(ci, 0, 0, 0); cairo_paint(ci);
                cairo_scale(ci, cw / (double)Ui::W, ch / (double)Ui::H);
                ui_.draw(ci, cw, ch);
                cairo_destroy(ci); cairo_surface_flush(img);
                cairo_t* cr = cairo_create(surf);
                cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
                cairo_set_source_surface(cr, img, 0, 0); cairo_paint(cr);
                cairo_destroy(cr); cairo_surface_flush(surf); XFlush(d);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(8));
        }
        if (img) cairo_surface_destroy(img);
        cairo_surface_destroy(surf);
        XDestroyWindow(d, w); XCloseDisplay(d);
    }

    Ui ui_;
    unsigned long parent_ = 0;
    std::thread thread_;
    std::atomic<bool> running_{ false }, visible_{ true };
    std::atomic<int> ok_{ -1 }, w_{ Ui::W }, h_{ Ui::H };
};

} // namespace ebui
