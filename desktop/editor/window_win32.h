// editor/window_win32.h - the Windows window (host GUI thread, WM_TIMER + WM_PAINT, DIB section + Cairo, HiDPI)
// (split out of editor.h, 2026-12-13: verbatim moves; included by editor.h)
// SPDX-License-Identifier: MIT
#pragma once
#include "ui.h"

namespace ebui {

// The Win32 child window (host GUI thread, WM_TIMER redraws, zero-flicker 32-bit DIBSection + Cairo).
class Win32Window
{
public:
    Win32Window(EditorHost h, std::vector<Section> s, Frame f) : ui_(std::move(h), std::move(s), std::move(f)) { ui_.setNativeSave(true); }
    ~Win32Window() { close(); }

    bool open(void* parent)
    {
        close();
        parent_ = static_cast<HWND>(parent);
        if (!parent_ || !IsWindow(parent_)) return false;
        HINSTANCE hinst = moduleHandle();
        ensureClass(hinst);
        // Fit parent client rect if already sized by host, else use configured w_/h_
        RECT rc{};
        if (GetClientRect(parent_, &rc) && (rc.right - rc.left) >= 300 && (rc.bottom - rc.top) >= 180)
        {
            w_ = rc.right - rc.left;
            h_ = rc.bottom - rc.top;
        }
        hwnd_ = CreateWindowExW(0, kClassName, L"BBrigadier",
            WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | (visible_ ? WS_VISIBLE : 0),
            0, 0, w_, h_, parent_, nullptr, hinst, this);
        if (!hwnd_) return false;
        allocBackbuffer(w_, h_);
        dirty_ = true;
        shown_ = 0;
        redrawNow();
        timer_ = SetTimer(hwnd_, 1, 16, nullptr);
        return true;
    }

    void close()
    {
        if (dlg_) { HWND d = dlg_; dlg_ = nullptr; EndDialog(d, 0); }      // (the SAVE dialog, should the host close us under it)
        if (hwnd_)
        {
            if (IsWindow(hwnd_))
            {
                if (timer_) { KillTimer(hwnd_, timer_); timer_ = 0; }
                SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
                DestroyWindow(hwnd_);
            }
            hwnd_ = nullptr;
        }
        timer_ = 0;
        freeBackbuffer();
        down_ = false;
        tracking_ = false;
    }

    void setVisible(bool v)
    {
        visible_ = v;
        if (hwnd_ && IsWindow(hwnd_))
        {
            ShowWindow(hwnd_, v ? SW_SHOW : SW_HIDE);
            if (v) { dirty_ = true; InvalidateRect(hwnd_, nullptr, FALSE); }
        }
    }

    void setSize(int w, int h)
    {
        w_ = std::max(300, w);
        h_ = std::max(180, h);
        sized_ = true;
        if (hwnd_ && IsWindow(hwnd_))
        {
            const bool sizeChanged = (w_ != cw_ || h_ != ch_);
            SetWindowPos(hwnd_, nullptr, 0, 0, w_, h_, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOMOVE);
            allocBackbuffer(w_, h_);
            if (sizeChanged) { lastResize_ = std::chrono::steady_clock::now(); resizePending_ = true; }
            dirty_ = true;
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
    }

    void setScale(double sc)
    {
        if (sc <= 0.1 || sc > 4.0) return;
        scale_ = sc;
        if (!sized_)
        {
            w_ = (int)std::lround(Ui::W * scale_);
            h_ = (int)std::lround(Ui::H * scale_);
        }
    }

    double scale() const { return scale_; }
    int width() const { return w_; }
    int height() const { return h_; }
    Ui& ui() { return ui_; }

private:
    static constexpr const wchar_t* kClassName = L"BBrigadierEditorWin32";

    static HINSTANCE moduleHandle()
    {
        HMODULE mod = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&Win32Window::wndProc), &mod);
        return mod;
    }

    static void ensureClass(HINSTANCE hinst)
    {
        WNDCLASSEXW wc{};
        if (GetClassInfoExW(hinst, kClassName, &wc)) return;
        wc.cbSize = sizeof(wc);
        wc.style = CS_OWNDC | CS_DBLCLKS;
        wc.lpfnWndProc = &Win32Window::wndProc;
        wc.hInstance = hinst;
        wc.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
        wc.lpszClassName = kClassName;
        RegisterClassExW(&wc);
    }

    void allocBackbuffer(int w, int h)
    {
        if (w <= 0 || h <= 0) return;
        if (w == cw_ && h == ch_ && surf_ && memDc_) return;
        freeBackbuffer();
        HDC screen = GetDC(hwnd_);
        memDc_ = CreateCompatibleDC(screen);
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = w;
        bmi.bmiHeader.biHeight = -h; // top-down matches Cairo's row order
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        dib_ = CreateDIBSection(memDc_, &bmi, DIB_RGB_COLORS, &bits_, nullptr, 0);
        if (screen) ReleaseDC(hwnd_, screen);
        if (!dib_ || !bits_) { freeBackbuffer(); return; }
        oldBmp_ = SelectObject(memDc_, dib_);
        surf_ = cairo_image_surface_create_for_data(static_cast<unsigned char*>(bits_), CAIRO_FORMAT_RGB24, w, h, w * 4);
        cw_ = w;
        ch_ = h;
    }

    void freeBackbuffer()
    {
        if (surf_) { cairo_surface_destroy(surf_); surf_ = nullptr; }
        if (memDc_ && oldBmp_) { SelectObject(memDc_, oldBmp_); oldBmp_ = nullptr; }
        if (dib_) { DeleteObject(dib_); dib_ = nullptr; }
        if (memDc_) { DeleteDC(memDc_); memDc_ = nullptr; }
        bits_ = nullptr;
        cw_ = ch_ = 0;
    }

    double sx(int x) const { return cw_ > 0 ? (double)x * Ui::W / (double)cw_ : 0.0; }
    double sy(int y) const { return ch_ > 0 ? (double)y * Ui::H / (double)ch_ : 0.0; }

    void redrawNow()
    {
        if (!surf_ || cw_ <= 0 || ch_ <= 0) return;
        const auto now = std::chrono::steady_clock::now();
        const bool fastResize = resizePending_ && (now - lastResize_ < std::chrono::milliseconds(160));
        cairo_t* cr = cairo_create(surf_);
        cairo_scale(cr, (double)cw_ / (double)Ui::W, (double)ch_ / (double)Ui::H);
        ui_.draw(cr, cw_, ch_, fastResize);
        cairo_destroy(cr);
        cairo_surface_flush(surf_);
        shown_ = ui_.stateHash();
        dirty_ = false;
        if (!fastResize) resizePending_ = false;
        lastPaint_ = now;
    }

    LRESULT handleMsg(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
    {
        switch (msg)
        {
            case WM_ERASEBKGND:
                return 1;
            case WM_SIZE:
            {
                const int nw = LOWORD(lp), nh = HIWORD(lp);
                if (nw > 0 && nh > 0)
                {
                    const bool sizeChanged = (nw != cw_ || nh != ch_);
                    w_ = nw; h_ = nh;
                    allocBackbuffer(nw, nh);
                    if (sizeChanged) { lastResize_ = std::chrono::steady_clock::now(); resizePending_ = true; }
                    dirty_ = true;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }
            case WM_PAINT:
            {
                PAINTSTRUCT ps;
                HDC dc = BeginPaint(hwnd, &ps);
                if (dirty_) redrawNow();
                if (memDc_ && cw_ > 0 && ch_ > 0) BitBlt(dc, 0, 0, cw_, ch_, memDc_, 0, 0, SRCCOPY);
                EndPaint(hwnd, &ps);
                return 0;
            }
            case WM_TIMER:
            {
                if (!visible_) return 0;
                ui_.tickAnim();
                const uint64_t hsh = ui_.stateHash();
                if (hsh != shown_) dirty_ = true;
                const auto now = std::chrono::steady_clock::now();
                if (resizePending_ && now - lastResize_ >= std::chrono::milliseconds(160)) dirty_ = true;
                const auto minGap = (down_ || !ui_.isAnimating()) ? std::chrono::milliseconds(15) : std::chrono::milliseconds(30);
                if (dirty_ && now - lastPaint_ >= minGap)
                {
                    redrawNow();
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }
            case WM_LBUTTONDOWN:
            case WM_LBUTTONDBLCLK:
            case WM_RBUTTONDOWN:
            case WM_RBUTTONDBLCLK:
            {
                const bool right = (msg == WM_RBUTTONDOWN || msg == WM_RBUTTONDBLCLK);
                const bool shift = (wp & MK_SHIFT) != 0;
                SetFocus(hwnd);
                SetCapture(hwnd);
                ui_.mouseDown(sx(GET_X_LPARAM(lp)), sy(GET_Y_LPARAM(lp)), right ? 3 : 1, shift);
                down_ = true;
                if (ui_.takeSaveRequest()) { down_ = false; ReleaseCapture(); PostMessageW(hwnd, kSaveMsg, 0, 0); }
                dirty_ = true;
                redrawNow();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            case WM_MOUSEMOVE:
            {
                if (!tracking_)
                {
                    TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
                    TrackMouseEvent(&tme);
                    tracking_ = true;
                }
                const int mx = GET_X_LPARAM(lp), my = GET_Y_LPARAM(lp);
                if (down_)
                {
                    ui_.mouseDrag(sx(mx), sy(my));
                    dirty_ = true;
                    // Coalesce high-Hz mouse drags to ~60 fps so GUI thread never backs up behind WM_MOUSEMOVE
                    if (std::chrono::steady_clock::now() - lastPaint_ >= std::chrono::milliseconds(16))
                    {
                        redrawNow();
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                }
                else if (ui_.hover(sx(mx), sy(my)))
                {
                    dirty_ = true;
                }
                return 0;
            }
            case WM_MOUSELEAVE:
                tracking_ = false;
                if (!down_ && ui_.hover(-1, -1)) dirty_ = true;
                return 0;
            case WM_LBUTTONUP:
            case WM_RBUTTONUP:
                if (down_)
                {
                    down_ = false;
                    if (GetCapture() == hwnd) ReleaseCapture();
                    ui_.mouseUp();
                    dirty_ = true;
                    redrawNow();
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            case WM_CAPTURECHANGED:
                if (down_) { down_ = false; ui_.mouseUp(); dirty_ = true; }
                return 0;
            case WM_MOUSEWHEEL:
            {
                POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
                ScreenToClient(hwnd, &pt);
                const int dir = GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 1 : -1;
                const bool shift = (GET_KEYSTATE_WPARAM(wp) & MK_SHIFT) != 0;
                ui_.wheel(sx(pt.x), sy(pt.y), dir, shift);
                dirty_ = true;
                redrawNow();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            case WM_KEYDOWN:
                if (wp == VK_ESCAPE) { ui_.escape(); dirty_ = true; redrawNow(); InvalidateRect(hwnd, nullptr, FALSE); return 0; }
                break;
            case kSaveMsg:
                if (!dlg_) saveDialog(hwnd);
                return 0;                                  // (saveDialog may have outlived this object: touch nothing here)
            case WM_NCDESTROY:
                if (timer_) { KillTimer(hwnd, timer_); timer_ = 0; }
                hwnd_ = nullptr;
                break;
            default:
                break;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    // ---- SAVE: a small dialog of our own. Hosts read the keys before a plugin window gets them (REAPER's shortcuts, the space bar);
    // a modal dialog has its own message loop, so typing always works. Built in memory: no resource file
    static constexpr UINT kSaveMsg = WM_APP + 41;
    enum { kIdName = 101, kIdNote = 102 };
    struct SaveDlg { Win32Window* self; EditorHost host; };          // (a copy: the window may go while the dialog is up)

    void saveDialog(HWND hwnd)
    {
        alignas(4) WORD t[512] = {};
        WORD* p = t;
        auto dw = [&](DWORD v) { *p++ = LOWORD(v); *p++ = HIWORD(v); };
        auto str = [&](const wchar_t* s) { do *p++ = (WORD)*s; while (*s++); };
        auto item = [&](DWORD style, short x, short y, short w, short h, WORD id, WORD cls, const wchar_t* s) {
            if ((p - t) & 1) ++p;                                    // (items start on a DWORD)
            dw(style | WS_CHILD | WS_VISIBLE); dw(0); *p++ = (WORD)x; *p++ = (WORD)y; *p++ = (WORD)w; *p++ = (WORD)h; *p++ = id;
            *p++ = 0xFFFF; *p++ = cls; str(s); *p++ = 0;
        };
        dw(DS_MODALFRAME | DS_CENTER | DS_SETFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU); dw(0);
        *p++ = 5; *p++ = 0; *p++ = 0; *p++ = 250; *p++ = 92;
        *p++ = 0; *p++ = 0; str(L"BBrigadier - Save preset"); *p++ = 9; str(L"MS Shell Dlg 2");
        item(0, 8, 8, 60, 10, 0xFFFF, 0x0082, L"Preset name");
        item(ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, 8, 20, 234, 14, kIdName, 0x0081, L"");
        item(SS_NOPREFIX, 8, 40, 234, 24, kIdNote, 0x0082, L"");
        item(BS_DEFPUSHBUTTON | WS_TABSTOP, 136, 70, 50, 15, IDOK, 0x0080, L"Save");
        item(WS_TABSTOP, 192, 70, 50, 15, IDCANCEL, 0x0080, L"Cancel");
        SaveDlg d{ this, ui_.host() };
        DialogBoxIndirectParamW(moduleHandle(), reinterpret_cast<LPCDLGTEMPLATEW>(t), GetAncestor(hwnd, GA_ROOT), &Win32Window::dlgProc, reinterpret_cast<LPARAM>(&d));
        if (IsWindow(hwnd)) InvalidateRect(hwnd, nullptr, FALSE);
    }

    static INT_PTR CALLBACK dlgProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
    {
        auto* d = reinterpret_cast<SaveDlg*>(GetWindowLongPtrW(dlg, GWLP_USERDATA));
        switch (msg)
        {
            case WM_INITDIALOG:
                d = reinterpret_cast<SaveDlg*>(lp);
                SetWindowLongPtrW(dlg, GWLP_USERDATA, lp);
                d->self->dlg_ = dlg;
                SendDlgItemMessageW(dlg, kIdName, EM_LIMITTEXT, UserPresets::kMaxName, 0);
                SetDlgItemTextA(dlg, kIdName, d->host.suggestName().c_str());
                SetDlgItemTextA(dlg, kIdNote, ("Saved in " + d->host.userFolder()).c_str());
                SendDlgItemMessageW(dlg, kIdName, EM_SETSEL, 0, -1);
                SetFocus(GetDlgItem(dlg, kIdName));
                return FALSE;                                        // (the focus is set)
            case WM_COMMAND:
                if (LOWORD(wp) == IDCANCEL) { EndDialog(dlg, 0); return TRUE; }
                if (LOWORD(wp) == IDOK && d)
                {
                    char n[128] = {};
                    GetDlgItemTextA(dlg, kIdName, n, sizeof n);
                    int r = d->host.savePreset(n, false);
                    if (r == 1)
                    {
                        if (MessageBoxW(dlg, L"There is a preset with this name. Replace it?", L"BBrigadier", MB_YESNO | MB_ICONQUESTION) != IDYES) return TRUE;
                        r = d->host.savePreset(n, true);
                    }
                    if (r == 0) EndDialog(dlg, 1);
                    else SetDlgItemTextA(dlg, kIdNote, r == 2 ? "Type a name first." : ("Could not write to " + d->host.userFolder()).c_str());
                    return TRUE;
                }
                break;
            case WM_DESTROY:
                if (d && d->self->dlg_ == dlg) d->self->dlg_ = nullptr;
                break;
            default: break;
        }
        return FALSE;
    }

    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
    {
        Win32Window* self = nullptr;
        if (msg == WM_NCCREATE)
        {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            self = static_cast<Win32Window*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        else
        {
            self = reinterpret_cast<Win32Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        return self ? self->handleMsg(hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
    }

    Ui ui_;
    HWND parent_ = nullptr, hwnd_ = nullptr, dlg_ = nullptr;
    UINT_PTR timer_ = 0;
    HDC memDc_ = nullptr;
    HBITMAP dib_ = nullptr;
    HGDIOBJ oldBmp_ = nullptr;
    void* bits_ = nullptr;
    cairo_surface_t* surf_ = nullptr;
    int w_ = Ui::W, h_ = Ui::H, cw_ = 0, ch_ = 0;
    double scale_ = 1.0;
    bool visible_ = true, down_ = false, tracking_ = false, dirty_ = true, sized_ = false, resizePending_ = false;
    uint64_t shown_ = 0;
    std::chrono::steady_clock::time_point lastPaint_{}, lastResize_{};
};

} // namespace ebui
