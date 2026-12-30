// editor/ui_input.h - Ui: mouse, wheel and hover; stepping selectors / presets; the preset list
// (split out of editor.h, 2026-12-13: verbatim moves; included by editor.h)
// SPDX-License-Identifier: MIT
#pragma once
#include "ui.h"

namespace ebui {

inline void Ui::mouseDown(double x, double y, int button, bool shift)
{
    const auto now = std::chrono::steady_clock::now();
    const bool dbl = now - lastClick_ < std::chrono::milliseconds(350) && std::fabs(x - lastX_) < 4 && std::fabs(y - lastY_) < 4;
    lastClick_ = now; lastX_ = x; lastY_ = y;
    if (saveOpen_)
    {
        if (in(saveBtn(true), x, y)) commitSave();
        else if (in(saveBtn(false), x, y) || !in(saveBox(), x, y)) saveOpen_ = false;
        return;
    }
    if (listOpen_) { pickFromList(x, y); return; }
    if (h_.savePreset && in(saveR_, x, y)) { openSave(); return; }
    if (in(prevR_, x, y)) { stepProgram(-1); return; }
    if (in(nextR_, x, y)) { stepProgram(+1); return; }
    if (in(nameR_, x, y)) { openList(); return; }
    if (in(diceR_, x, y))
    {
        if (x < diceR_.x + 28.0) diceBack();
        else diceRoll();
        return;
    }
    for (int t = 0; t < tabs(); ++t)
        if (in(tabR_[t], x, y))
        {
            if (t < f_.lanes && f_.laneMuteId >= 0)
            {
                const int nv = f_.voicesId >= 0 ? (int)std::lround(h_.getNorm(t * f_.laneParams + f_.voicesId) * (h_.steps(t * f_.laneParams + f_.voicesId) - 1)) : 1;
                const bool m = laneMuted(t);
                // Right-click any lane tab, OR left-click the already-active lane tab (when it has voices or is muted) -> toggle Mute!
                if (button == 3 || (t == tab_ && (nv > 0 || m)))
                {
                    const int mid = t * f_.laneParams + f_.laneMuteId;
                    h_.gesture(mid, true); h_.setNorm(mid, m ? 0.0f : 1.0f); h_.gesture(mid, false);
                    return;
                }
            }
            tab_ = t; if (t < f_.lanes) lane_ = t; return;
        }
    for (const GTab& t : gtabR_)
        if (t.uiPage == page() && x >= t.r.x && x < t.r.x + t.r.w && y >= t.r.y && y < t.r.y + t.r.h) { gpage_[(size_t)t.group] = t.page; return; }
    const int c = hit(x, y);
    if (c < 0) { mapSrc_ = 0; return; }                       // a click on nothing ends mapping
    const Ctl& k = ctls_[(size_t)c];
    if (k.kind == Kind::Source)
    {
        const int src = -100 - k.id, md = modeOf(src);
        if (md >= 0 && y > k.r.y + 84)                       // the mode switch under the map button
        {
            const int id = lane_ * f_.laneParams + md;
            stepSelector(id, button == 3 ? -1 : 1, h_.steps(id), true);
            return;
        }
        mapSrc_ = mapSrc_ == src ? 0 : src;
        return;
    }
    if (k.kind == Kind::SrcGrid)
    {
        const int n = (int)f_.gridSources.size();
        const double gap = 5.0, step = (k.r.h + gap) / std::max(1, n);
        const int row = std::clamp((int)((y - k.r.y) / step), 0, std::max(0, n - 1));
        if (row >= 0 && row < n) { const int src = f_.gridSources[(size_t)row]; mapSrc_ = mapSrc_ == src ? 0 : src; }
        return;
    }
    if (mapSrc_ > 0 && !k.global && (k.kind == Kind::Knob || k.kind == Kind::Fader) && h_.mappable && h_.mappable(k.id))
    {   // MAPPING: this knob's routing from the source (drag = depth, double / right click = remove)
        if (dbl || button == 3) { h_.setModDepth(lane_, mapSrc_, k.id, 0.0f, 3); return; }
        const float d = h_.modDepth(lane_, mapSrc_, k.id);
        drag_ = c; dragY_ = y; dragV_ = std::isnan(d) ? 0.0 : d; fine_ = shift; dragMod_ = true;
        h_.setModDepth(lane_, mapSrc_, k.id, (float)dragV_, 0);
        return;
    }
    const int id = idOf(k);
    const int st = h_.steps(id);
    if (k.kind == Kind::XYPad)
    {
        const int id2 = k.id2;
        if (dbl || button == 3)
        {
            h_.gesture(id, true); h_.gesture(id2, true);
            h_.setNorm(id, h_.defNorm(id)); h_.setNorm(id2, h_.defNorm(id2));
            h_.gesture(id, false); h_.gesture(id2, false);
            return;
        }
        drag_ = c; dragX_ = x; dragY_ = y;
        dragVx_ = h_.getNorm(id); dragV_ = h_.getNorm(id2); fine_ = shift;
        h_.gesture(id, true); h_.gesture(id2, true);
        if (!fine_)
        {
            const Rect p = xyPadInner(k.r);
            const float nx = (float)std::clamp((x - p.x) / std::max(1.0, p.w), 0.0, 1.0);
            const float ny = (float)std::clamp(1.0 - (y - p.y) / std::max(1.0, p.h), 0.0, 1.0);
            h_.setNorm(id, nx); h_.setNorm(id2, ny);
            dragVx_ = nx; dragV_ = ny;
        }
        return;
    }
    switch (k.kind)
    {
        case Kind::Selector: stepSelector(id, button == 3 ? -1 : 1, st, true); return;
        case Kind::Stepper:
            if (x < k.r.x + k.r.w * 0.36) stepSelector(id, -1, st, false);
            else if (x > k.r.x + k.r.w * 0.64) stepSelector(id, +1, st, false);
            return;
        default: break;
    }
    if (k.kind == Kind::Box && st > 1 && st <= 5) { stepSelector(id, button == 3 ? -1 : 1, st, true); return; }
    if (dbl || button == 3) { h_.gesture(id, true); h_.setNorm(id, h_.defNorm(id)); h_.gesture(id, false); return; }
    drag_ = c; dragY_ = y; dragV_ = h_.getNorm(id); fine_ = shift;
    h_.gesture(id, true);
}

inline void Ui::mouseDrag(double x, double y)
{
    if (listDrag_) { listScrollTo(y); return; }
    if (drag_ < 0) return;
    if (dragMod_)
    {
        const double range = fine_ ? 1200.0 : 220.0;
        h_.setModDepth(lane_, mapSrc_, ctls_[(size_t)drag_].id, (float)std::clamp(dragV_ + (dragY_ - y) / range, -1.0, 1.0), 1);
        return;
    }
    const Ctl& k = ctls_[(size_t)drag_];
    if (k.kind == Kind::XYPad)
    {
        const Rect p = xyPadInner(k.r);
        float nx, ny;
        if (fine_)
        {
            nx = (float)std::clamp(dragVx_ + (x - dragX_) / (p.w * 4.0), 0.0, 1.0);
            ny = (float)std::clamp(dragV_  + (dragY_ - y) / (p.h * 4.0), 0.0, 1.0);
        }
        else
        {
            nx = (float)std::clamp((x - p.x) / std::max(1.0, p.w), 0.0, 1.0);
            ny = (float)std::clamp(1.0 - (y - p.y) / std::max(1.0, p.h), 0.0, 1.0);
        }
        h_.setNorm(idOf(k), nx); h_.setNorm(k.id2, ny);
        return;
    }
    const int id = idOf(k);
    const int st = h_.steps(id);
    const double range = fine_ ? 1200.0 : (st > 1 ? std::max(220.0, 6.0 * st) : 220.0);   // px for the full range
    float v = (float)std::clamp(dragV_ + (dragY_ - y) / range, 0.0, 1.0);
    if (st > 1) v = std::round(v * (st - 1)) / (float)(st - 1);
    h_.setNorm(id, v);
}

inline void Ui::mouseUp()
{
    listDrag_ = false;
    if (drag_ >= 0 && dragMod_) h_.setModDepth(lane_, mapSrc_, ctls_[(size_t)drag_].id, 0.0f, 2);
    else if (drag_ >= 0 && ctls_[(size_t)drag_].kind == Kind::XYPad) { h_.gesture(idOf(ctls_[(size_t)drag_]), false); h_.gesture(ctls_[(size_t)drag_].id2, false); }
    else if (drag_ >= 0) h_.gesture(idOf(ctls_[(size_t)drag_]), false);
    drag_ = -1; dragMod_ = false;
}

inline void Ui::wheel(double x, double y, int dir, bool shift)
{
    if (saveOpen_) return;
    if (listOpen_) { listScroll_ = std::clamp(listScroll_ - 3 * dir, 0, listMaxScroll()); return; }
    if (in(nameR_, x, y) || in(prevR_, x, y) || in(nextR_, x, y)) { stepProgram(-dir); return; }
    const int c = hit(x, y);
    if (c < 0 || ctls_[(size_t)c].id < 0) return;
    const int id = idOf(ctls_[(size_t)c]);
    const int st = h_.steps(id);
    if (st > 1) { stepSelector(id, dir, st, false); return; }
    const float d = shift ? 0.002f : 0.01f;
    h_.gesture(id, true); h_.setNorm(id, std::clamp(h_.getNorm(id) + dir * d, 0.0f, 1.0f)); h_.gesture(id, false);
}

inline bool Ui::hover(double x, double y)
{
    const int h = hit(x, y);
    if (h == hover_) return false;
    hover_ = h;
    return true;
}

inline void Ui::stepSelector(int id, int dir, int st, bool wrap)
{
    int k = (int)std::lround(h_.getNorm(id) * (st - 1)) + dir;
    if (wrap) { if (k < 0) k = st - 1; if (k > st - 1) k = 0; }      // a click always moves
    else k = std::clamp(k, 0, st - 1);
    h_.gesture(id, true); h_.setNorm(id, (float)k / (float)(st - 1)); h_.gesture(id, false);
}

inline void Ui::stepProgram(int dir)
{
    const int n = h_.numPrograms();
    if (n < 1) return;
    h_.setProgram(((h_.program() + dir) % n + n) % n);
}

inline void Ui::openSave()
{
    if (nativeSave_) { saveRequest_ = true; return; }
    saveText_ = h_.suggestName(); saveMsg_.clear();
    saveFresh_ = true; saveReplace_ = false; saveOpen_ = true;
}

inline void Ui::commitSave()
{
    const int r = h_.savePreset(saveText_, saveReplace_);
    if (r == 0) { saveOpen_ = false; return; }
    saveReplace_ = r == 1; saveFresh_ = false;
    saveMsg_ = r == 1 ? "There is one with this name: replace it?" : r == 2 ? "Type a name first" : "Could not write to the folder below";
}

inline void Ui::key(int c)
{
    if (!saveOpen_) return;
    if (c == 27) { saveOpen_ = false; return; }
    if (c == 13) { commitSave(); return; }
    if (c != 8 && !UserPresets::nameChar(c)) return;
    if (saveFresh_) saveText_.clear();                       // the suggested name is selected: typing replaces it
    else if (c == 8 && !saveText_.empty()) saveText_.pop_back();
    if (c != 8 && saveText_.size() < UserPresets::kMaxName) saveText_ += (char)c;
    saveFresh_ = saveReplace_ = false; saveMsg_.clear();     // (another name: asked again)
}

inline void Ui::openList()
{
    if (h_.rescanPresets) h_.rescanPresets();                // files added or removed since
    listOpen_ = true; listDrag_ = false;
    listScroll_ = std::clamp(h_.program() - listRows() / 2, 0, listMaxScroll());   // the current preset in view
}

inline void Ui::listScrollTo(double y)
{
    const Rect b = listBarRect();
    const double t = std::clamp((y - b.y) / std::max(1.0, b.h), 0.0, 1.0);
    listScroll_ = std::clamp((int)std::lround(t * h_.numPrograms() - listRows() / 2.0), 0, listMaxScroll());
}

inline void Ui::pickFromList(double x, double y)
{
    const Rect r = listRect();
    if (listScrolls())
    {
        const Rect b = listBarRect();
        if (in({ b.x - 4, b.y, b.w + 8, b.h }, x, y)) { listDrag_ = true; listScrollTo(y); return; }   // stays open
    }
    listOpen_ = false;
    if (!in(r, x, y)) return;
    const int row = (int)((y - r.y - 6) / kListRow);
    const int k = listScroll_ + row;
    if (row >= 0 && row < listRows() && k < h_.numPrograms()) h_.setProgram(k);
}

} // namespace ebui
