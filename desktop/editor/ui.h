// editor/ui.h - class Ui: state, small helpers and the declarations (the long member functions are in ui_*.h)
// (split out of editor.h, 2026-12-13: verbatim moves; included by editor.h)
// SPDX-License-Identifier: MIT
#pragma once
#include "model.h"

namespace ebui {

class Ui
{
public:
    static constexpr int W = 1480, H = 958;
    Ui(EditorHost h, std::vector<Section> sections, Frame f) : h_(std::move(h)), sections_(std::move(sections)), f_(std::move(f))
    {
        const uint64_t t = (uint64_t)std::chrono::steady_clock::now().time_since_epoch().count();
        diceRng_ = (uint32_t)(t ^ (t >> 32) ^ (uintptr_t)this) | 1u;
        layout();
    }
    ~Ui() { if (bgCache_) cairo_surface_destroy(bgCache_); }
    Ui(const Ui&) = delete;
    Ui& operator=(const Ui&) = delete;

    // ---- input -------------------------------------------------------------------------------------------------------
    void mouseDown(double x, double y, int button, bool shift);
    void mouseDrag(double x, double y);
    void mouseUp();
    void wheel(double x, double y, int dir, bool shift);
    void escape() { listOpen_ = false; listDrag_ = false; mapSrc_ = 0; saveOpen_ = false; }
    // SAVE: a small panel with a name field (key() types into it: characters, 8 backspace, 13 save, 27 cancel). A window that
    // cannot count on getting the keys (Windows: hosts take them) sets nativeSave and asks in a dialog of its own
    bool saving() const { return saveOpen_; }
    void key(int c);
    void setNativeSave(bool on) { nativeSave_ = on; }
    bool takeSaveRequest() { const bool r = saveRequest_; saveRequest_ = false; return r; }
    const EditorHost& host() const { return h_; }
    bool hover(double x, double y);
    void setLane(int l) { tab_ = std::clamp(l, 0, tabs() - 1); if (tab_ < f_.lanes) lane_ = tab_; }

    // ---- animation physics (Steamworks mode: smooth flywheel momentum + zero-idle CPU!) ------------------------------
    int skinMode() const
    {
        if (f_.skinId < 0) return 0;
        const int st = std::max(2, h_.steps(f_.skinId));
        return std::clamp((int)std::lround(h_.getNorm(f_.skinId) * (st - 1)), 0, st - 1);
    }
    bool steampunk() const { return skinMode() < 2; }           // 0 = Steamworks (animated), 1 = Steampunk (static), 2 = Digital (Classic)
    bool animated()  const { return skinMode() == 0; }
    bool isAnimating() const { return animated() && animActive_; }

    void advanceAnim(double dt);
    void tickAnim();

    uint64_t stateHash() const;

    // ---- drawing -----------------------------------------------------------------------------------------------------
    int slotIndexOf(size_t si) const
    {
        int idx = 0;
        for (size_t i = 0; i < si; ++i) if (sections_[i].slot) ++idx;
        return idx;
    }
    // Static chassis cache key: changes ONLY on skin/tab/lane/page-tab/filter-model/MOD-slot changes (never on meters or animation!)
    uint64_t staticChassisKey() const;
    void ensureStaticChassis(int pixW, int pixH);
    void draw(cairo_t* cr, int pixW = W, int pixH = H, bool fastResize = false);

private:
    enum class Kind { Knob, Selector, Stepper, Box, Source, SrcGrid, Fader, XYPad };
    struct GTab { int group, page; std::string name; struct { double x, y, w, h; } r; int uiPage; };
    struct Rect { double x, y, w, h; };
    struct Ctl { int id; int section; Kind kind; Rect r; bool global; int id2 = -1; };
    static bool in(const Rect& r, double x, double y) { return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; }
    static Rect xyPadInner(const Rect& r)
    {
        const double side = std::min(r.w - 136.0, r.h - 76.0);
        return { r.x + (r.w - side) * 0.5, r.y + 30.0, side, side };
    }

    static constexpr double kTop = 94, kRowH = 192, kRowGap = 24, kCell = 80, kPad = 12, kGapX = 26, kFader = 50;

    int tabs() const { return f_.lanes + (int)f_.pages.size(); }
    int page() const { return tab_ < f_.lanes ? 0 : 1 + tab_ - f_.lanes; }
    bool secShown(size_t si) const
    {
        const Section& s = sections_[si];
        return s.page == page() && (s.group < 0 || gpage_[(size_t)s.group] == s.gpage);
    }
    bool shown(const Ctl& k) const { return k.section < 0 || secShown((size_t)k.section); }
    static double cellW(const Section& s)
    {
        if (s.faders) return kFader;
        if (s.page == 0 && s.row == 2) return s.ids.size() >= 8 ? 75.0 : 76.0; // fits standalone BBD IN + Resonator + Feedback + Output + right faucet cleanly
        return kCell;
    }
    // meters: -48..0 dB over the height
    static double meterPos(float lin) { return lin <= 0.0f ? 0.0 : std::clamp((20.0 * std::log10((double)lin) + 48.0) / 48.0, 0.0, 1.0); }
    void drawMeter(cairo_t* cr, double x, double ty, double w, double th, float lin, const Rgb& c);
    int faderMeter(int localId) const { for (auto& m : f_.faderMeters) if (m.first == localId) return m.second; return -1; }
    int swapped(int localId) const
    {
        for (const auto& w : f_.swaps)
            if (w.id == localId)
            {
                const int c = lane_ * f_.laneParams + w.cond;
                if ((int)std::lround(h_.getNorm(c) * (h_.steps(c) - 1)) == w.value) return w.alt;
            }
        return localId;
    }
    int modeOf(int src) const { for (auto& m : f_.srcModes) if (m.first == src) return m.second; return -1; }
    int idOf(const Ctl& k) const { return k.global ? k.id : lane_ * f_.laneParams + (k.id >= 0 && page() == 0 ? swapped(k.id) : k.id); }
    bool laneOff() const { return f_.voicesId >= 0 && h_.getNorm(lane_ * f_.laneParams + f_.voicesId) < 0.001f; }
    bool laneMuted(int l) const { return f_.laneMuteId >= 0 && l >= 0 && l < f_.lanes && h_.getNorm(l * f_.laneParams + f_.laneMuteId) >= 0.5f; }
    bool dimmed(const Ctl& k) const
    {
        if (k.global && (k.id == f_.splitId || k.id == f_.splitFadeId) && f_.modeId >= 0) return std::lround(h_.getNorm(f_.modeId) * (h_.steps(f_.modeId) - 1)) != 1;
        if (k.global && k.section < 0) return false;
        if (k.global)
            for (const auto& r : f_.activeIn)
                if (r.id == k.id)
                {
                    const long v = std::lround(h_.getNorm(r.selector) * (h_.steps(r.selector) - 1));
                    if (!(r.mask >> v & 1u)) return true;
                }
        if (!k.global && laneOff() && k.id != f_.voicesId && k.id >= 0) return true;
        if (k.section < 0) return false;
        const int en = sections_[(size_t)k.section].enableId;
        if (en < 0 || k.id == en) return false;
        return h_.getNorm(k.global ? en : lane_ * f_.laneParams + en) < 0.5f;
    }

    void layout();
    int hit(double x, double y) const;
    void stepSelector(int id, int dir, int st, bool wrap);
    void stepProgram(int dir);
    // ---- < DICE > Wavestate-style full-range randomizer (with 32-step roll history, writes via host gestures) ----
    bool diceExcluded(int id) const;
    std::vector<float> capturePatch() const;
    void applyPatch(const std::vector<float>& snap);
    void diceRoll();
    void diceBack();
    // The preset list: drops from the name box, stays inside the window; rows past its height scroll (wheel or the
    // bar on its right edge: click or drag).
    static constexpr double kListRow = 30, kListBar = 14;
    Rect listRect() const
    {
        const int n = h_.numPrograms();
        const double y0 = nameR_.y + nameR_.h + 4;
        return { nameR_.x, y0, std::max(nameR_.w, 262.0), std::min((double)H - 16 - y0, n * kListRow + 12) };
    }
    int listRows() const { return std::max(1, (int)((listRect().h - 12) / kListRow)); }
    int listMaxScroll() const { return std::max(0, h_.numPrograms() - listRows()); }
    bool listScrolls() const { return listMaxScroll() > 0; }
    Rect listBarRect() const { const Rect r = listRect(); return { r.x + r.w - kListBar - 4, r.y + 6, kListBar, r.h - 12 }; }
    void openList();
    Rect saveBox() const { return { nameR_.x, nameR_.y + nameR_.h + 8, 430, 158 }; }
    Rect saveBtn(bool ok) const { const Rect b = saveBox(); return { b.x + b.w - (ok ? 116 : 228), b.y + b.h - 42, 102, 30 }; }
    void openSave();
    void commitSave();
    void drawSave(cairo_t* cr);
    void listScrollTo(double y);
    void pickFromList(double x, double y);

    static void rrect(cairo_t* cr, double x, double y, double w, double h, double r)
    {
        cairo_new_sub_path(cr);
        cairo_arc(cr, x + w - r, y + r, r, -M_PI / 2, 0); cairo_arc(cr, x + w - r, y + h - r, r, 0, M_PI / 2);
        cairo_arc(cr, x + r, y + h - r, r, M_PI / 2, M_PI); cairo_arc(cr, x + r, y + r, r, M_PI, 1.5 * M_PI);
        cairo_close_path(cr);
    }
    static void text(cairo_t* cr, const std::string& s, double cx, double y, double size, bool bold = false, int align = 0)
    {
        ebui::applyUiFont(cr, bold, size);
        cairo_text_extents_t e; cairo_text_extents(cr, s.c_str(), &e);
        const double x = align == 0 ? cx - e.width / 2 - e.x_bearing : (align < 0 ? cx : cx - e.width - e.x_bearing);
        cairo_move_to(cr, x, y); cairo_show_text(cr, s.c_str());
        cairo_new_path(cr);                          // (show_text leaves a current point: arcs would join it)
    }
    // the parameter's name without the lane prefix ("A Feedback" -> "Feedback")
    std::string shortName(int id) const
    {
        std::string n = h_.name(id);
        if (n.size() > 2 && (n[0] == 'A' || n[0] == 'B') && n[1] == ' ') n = n.substr(2);
        if (n.rfind("Mod ", 0) == 0) { const size_t sp = n.find(' ', 4); if (sp != std::string::npos) n = n.substr(sp + 1); }   // "Mod 3 Depth" -> "Depth"
        return n;
    }

    void drawHeader(cairo_t* cr);
    // Static half of each module panel (baked into bgCache_ — zero per-frame copper tiling cost!)
    void drawSectionStatic(cairo_t* cr, size_t si);

    // Live per-frame hydraulic embellishments & meters (lightweight overlay over bgCache_!)
    void drawSectionLive(cairo_t* cr, size_t si);
    // Steampunk background feed pipes (drawn behind BBD RESONATOR's sculpted waterwheel crest!)
    void drawBackPipesSp(cairo_t* cr);
    // Static inter-module copper fittings, FX routing pipes & MOD manifold (baked into bgCache_!)
    void drawFrontPipesStaticSp(cairo_t* cr);
    // Live animated aqua-glass Feedback return loop (drawn over bgCache_ on Lane A/B!)
    void drawFeedbackLoopLiveSp(cairo_t* cr);
    // arrows: along each signal row (0..2) between the boxes shown; rows that lead into a box spanning rows (the
    // BLENDER) end in it, and it leads down to the next row; other rows lead down to the next one
    void drawFlowArrows(cairo_t* cr);
    // FX page routes (Digital skin; Claude 2026-12-09 with Eugene's OK - the reference for the Steamworks pipes):
    //   ORANGE  the CAULDRON INSERT: each lane's "Cauldron Mix" -> FLAME -> CAULDRON (lanes A and B join one bus)
    //   GREY    sends: each lane's Chorus / Delay sends (both lanes reach both effects), CHORUS OUT -> Delay
    //   TEAL    the cauldron's own sends (CAULDRON MORE page: To Chorus / To Delay), up into the chorus and the delay
    //   DASHED  returns INTO the cauldron: Chorus>Cauldron, Delay>Cauldron (they arrive one chunk late: a safe loop)
    // Positions come from the boxes as laid out (secR_), so a layout change moves the routes with it.
    void drawFxRouting(cairo_t* cr);
    void drawGroupTabs(cairo_t* cr);
    // a fader's label: short, so it fits a narrow cell ("F Attack 1" -> "ATK")
    std::string faderName(int id) const
    {
        std::string n = shortName(id);
        if (n.rfind("F ", 0) == 0) n = n.substr(2);
        if (n.rfind("FM ", 0) == 0) n = n.substr(n.rfind("FM 2 ", 0) == 0 ? 5 : 3);   // ENVELOPE x > FM
        if (n.rfind("Amp ", 0) == 0 && n != "Amp Env") n = n.substr(4);   // the OUTPUT AMP envelope's faders
        if (n.size() > 2 && n[n.size() - 2] == ' ' && (n.back() == '1' || n.back() == '2')) n = n.substr(0, n.size() - 2);
        if (n.size() > 4 && n.compare(n.size() - 4, 4, " Out") == 0) n = n.substr(0, n.size() - 4);   // the output filter's
        static const std::pair<const char*, const char*> ab[] = { { "Delay", "DLY" }, { "Attack", "ATK" }, { "Decay", "DEC" },
            { "Sustain", "SUS" }, { "Release", "REL" }, { "Velocity", "VEL" }, { "Env Amt", "AMT" }, { "Amount", "AMT" }, { "Level", "EXC 1" },
            { "Heat", "HEAT" }, { "Color", "COLOR" } };
        if (shortName(id) == "Level 2") return "EXC 2";
        for (auto& [k, v] : ab) if (n == k) return v;
        return n;
    }
    static Rgb srcColour(int src)
    {
        static const Rgb c[] = { { 0.5, 0.5, 0.5 }, { 0.70, 0.50, 0.95 }, { 0.95, 0.45, 0.75 }, { 0.92, 0.80, 0.30 }, { 0.95, 0.60, 0.25 },
                                 { 0.45, 0.85, 0.45 }, { 0.30, 0.80, 0.85 }, { 0.40, 0.60, 0.95 }, { 0.95, 0.40, 0.40 }, { 0.75, 0.75, 0.78 } };
        return c[std::clamp(src, 0, 9)];
    }
    void drawSourceButton(cairo_t* cr, const Rect& b, int src, double size);
    void drawCtl(cairo_t* cr, size_t c);
    void drawList(cairo_t* cr);

    static constexpr int kSignalRows = 3;   // rows 0..2 are the signal path (arrows); row 3: modulation / voices / out
    EditorHost h_;
    std::vector<Section> sections_;
    Frame f_;
    std::vector<Rect> secR_;
    std::vector<Ctl> ctls_;
    Rect nameR_{}, prevR_{}, nextR_{}, saveR_{}, diceR_{}, tabR_[8]{};
    static constexpr size_t kMaxDiceHist = 32;
    std::vector<std::vector<float>> diceHist_;
    int dicePos_ = -1;
    uint32_t diceRng_ = 0x51A7E29Du;
    bool saveOpen_ = false, saveFresh_ = false, saveReplace_ = false, nativeSave_ = false, saveRequest_ = false;
    std::string saveText_, saveMsg_;
    bool listOpen_ = false, fine_ = false, listDrag_ = false;
    int listScroll_ = 0;
    std::vector<int> gpage_;
    std::vector<GTab> gtabR_;
    int drag_ = -1, hover_ = -1, lane_ = 0, tab_ = 0, mapSrc_ = 0;
    bool dragMod_ = false;
    double dragX_ = 0, dragY_ = 0, dragVx_ = 0, dragV_ = 0, lastX_ = -100, lastY_ = -100;
    std::chrono::steady_clock::time_point lastClick_{};
    // Offscreen static chassis cache (rebuilt only on skin/tab/lane/model/size change -> ultra-low CPU during animation!)
    cairo_surface_t* bgCache_ = nullptr;
    uint64_t bgKey_ = 0;
    int bgW_ = 0, bgH_ = 0;
    // Live flywheel animation physics state (Steamworks mode only)
    struct AnimState
    {
        double resLv = 0, resVel = 0, resPhase = 0;
        double chLv  = 0, chVel  = 0, chPhase  = 0;
        double dlLv  = 0, dlVel  = 0, dlPhase  = 0;
        double fbLv  = 0, fbPhase = 0;
        double caLv  = 0, caPhase = 0;
        double outLv = 0, outVoices = 0, outPhase = 0;
    } anim_{};
    bool animActive_ = false, animClockInit_ = false;
    uint64_t animTick_ = 0;
    std::chrono::steady_clock::time_point lastAnim_{};
};

} // namespace ebui
