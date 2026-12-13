// editor.h - ExciteBBD's editor (desktop CLAP, Linux X11 + cairo): preset browser, LANE A / B tabs, the global
// controls (mode, split, master) in the header, and the shown lane's parameters in signal-flow order:
//   EXCITER 1 -> ENVELOPE 1, EXCITER 2 (+ blend) -> ENVELOPE 2, INPUT FILTER -> RESONATOR -> FEEDBACK,
//   MODULATION | VOICES | OUTPUT
// Kinds: knob (drag / wheel / double-click = default), selector (click / right-click), stepper (- n +), header box.
// Knobs: drag up/down (shift = fine), wheel, double-click = default. Selectors: click = next, right-click = back,
// wheel. Preset: arrows, or click the name for the list.
// The window runs on its own thread with its own X connection; edits go to the engine through EditorHost.
#pragma once
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef _USE_MATH_DEFINES
#define _USE_MATH_DEFINES
#endif
#include <windows.h>
#include <windowsx.h>
#include <cairo/cairo.h>
#else
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <cairo/cairo-xlib.h>
#undef Bool          // Xlib macros that collide with the engine's names (Param::Kind::Bool)
#undef None
#endif
#include <atomic>
#include <chrono>
#include <algorithm>
#include <cmath>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#include <cstring>
#include <functional>
#include <string>
#include <thread>
#include <vector>
#include "skin_steampunk.h"

namespace ebui {

struct EditorHost
{
    std::function<int()> numParams;
    std::function<float(int)> getNorm;
    std::function<void(int, float)> setNorm;              // normalised 0..1, reported to the host
    std::function<void(int, bool)> gesture;               // begin / end of a drag
    std::function<std::string(int, float)> text;          // value text for a normalised value
    std::function<std::string(int)> name;
    std::function<int(int)> steps;                        // 0 = continuous, else number of positions (choices, ints)
    std::function<float(int)> defNorm;
    std::function<bool(int)> bipolar;
    std::function<int()> numPrograms;
    std::function<std::string(int)> programName;
    std::function<int()> program;
    std::function<void(int)> setProgram;
    // modulation routings (lane-local parameter k): can it be a target, the depth of src -> k (NAN: none), set / remove
    std::function<bool(int)> mappable;
    std::function<float(int, int, int)> modDepth;               // (lane, src, k) -> -1..1 or NAN
    std::function<void(int, int, int, float, int)> setModDepth; // (lane, src, k, depth, phase: 0 begin, 1 move, 2 end, 3 remove)
    std::function<std::string(int)> modSrcName;
    std::function<float(int, int)> meter;                       // (lane, which) -> live peak level (linear)
    std::function<int()> activeVoices;                          // total active ringing voices across both lanes (0..16)
    std::function<float(int)> srcLevel;                         // live value of a source (wheel, aftertouch), or NAN
    std::function<bool(int)> isPercent;                         // true for % / flow knobs (red gate-valve handwheels in Steampunk skin)
    std::function<int(int, int)> modSlotSrc;                    // (lane, slot) -> assigned source index (0 = Off)
};

// one panel: title, accent colour, parameter ids, row. Lane sections hold lane-local ids (the Ui adds the lane's base);
// global sections hold absolute ids. enableId (lane-local, -1 = none): the section is dimmed while it is 0, except
// that control itself (EXCITER 2's on switch).
// page 0: a lane page (ids lane-local, shown for the lane in the tabs); page >= 1: an extra tab (Frame::pages says if
// its ids are lane-local or absolute). titleId (lane-local, -1 none): the title is followed by that parameter's text.
// Pseudo ids: kSrcId(src) = a modulation source button (click: map it), kSrcGrid = a column of the other sources.
struct Section
{
    const char* title; Rgb accent; std::vector<int> ids; int row; int enableId = -1; int page = 0; int titleId = -1;
    bool faders = false;          // continuous controls as vertical faders (narrow cells)
    int group = -1, gpage = 0;    // sections of one group share a box; tabs (gtabs, "AMP|FILTER") pick the one shown
    const char* gtabs = nullptr;
    int rowSpan = 1;              // > 1: the box sits at the right end of its rows (the BLENDER), the rows lead into it
    int meterRight = -1;          // >= 0: a level meter (EditorHost::meter index) along the box's right edge
    int meterOnly = -1;           // >= 0: standalone level-gauge module (reads EditorHost::meter index, e.g. BBD IN)
    const char* meterLabel = nullptr;
    bool slot = false;            // a routing slot (MOD page: source + depth, its target in the title)
    double minWidth = 0.0;        // optional minimum box width (centres controls inside, e.g. AFTERTOUCH on MOD)
    bool cauldronVessel = false;  // Glass-Bronze Cauldron object on FX page (hosts the red Flame valve)
    bool xyPad = false;           // Interactive 2D XY Morph pad (MASTER FX page: binds ids[0] = X, ids[1] = Y)
};
constexpr int kSrcGrid = -200;
constexpr int kSrcId(int src) { return -100 - src; }
struct PageDef { std::string name; bool lane; };

// the editor's frame: lanes and the header's global controls
struct Frame
{
    int lanes = 2, laneParams = 0;
    int voicesId = -1;                    // lane-local VOICES (lane tabs show it; 0 dims the lane)
    int laneMuteId = -1;                  // lane-local MUTE (click active lane tab or right-click any lane tab)
    std::vector<int> headerIds;           // absolute ids of the header boxes (mode, split, master, skin, quality)
    int splitId = -1, modeId = -1;        // SPLIT is dimmed unless MODE = Split (1)
    int splitFadeId = -1;                 // (its OVERLAP too)
    int qualityId = -1, skinId = -1;      // QUALITY (mains knife switch) and SKIN (Steampunk / Classic)
    int feedbackId = -1, stagesId = -1, heatId = -1, colorId = -1, extInId = -1;   // lane-local hero widget ids
    int preDriveId = -1, ampDriveId = -1;                                          // lane-local live VU drive gauges (PRE / AMP)
    int chStagesId = -1, dlStagesId = -1;                                          // global FX BBD stage counters
    int caFlameId = -1, caDepthId = -1, caLidId = -1, caOnId = -1;                 // global CAULDRON hero widget ids
    // a global control that only acts in some values of a selector (the delay MODE's own settings): dimmed otherwise.
    // {control id, selector id, bit mask of the selector values it acts in}
    struct ActiveIn { int id, selector; unsigned mask; };
    std::vector<ActiveIn> activeIn;
    std::vector<PageDef> pages;           // extra tabs after the lanes ("FX", ...): Section::page 1, 2, ...
    std::vector<int> gridSources;         // the sources in a kSrcGrid cell
    // a control showing another parameter while a switch has a value (LFO RATE -> DIV in SYNC); lane-local ids
    struct Swap { int id, alt, cond, value; };
    std::vector<Swap> swaps;
    std::vector<std::pair<int, int>> srcModes; // source -> its mode switch (lane-local), shown under the map button
    std::vector<std::pair<int, int>> faderMeters; // fader (lane-local id) -> a level meter beside its track
    // < DICE > randomizer config: exclusions + lane params reset to default + lane-local mod slot range
    std::vector<int> diceExcludeGlobal;
    std::vector<int> diceExcludeLane;
    std::vector<int> diceDefaultLane;
    int modFirst = -1, modEnd = -1;
};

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
    void mouseDown(double x, double y, int button, bool shift)
    {
        const auto now = std::chrono::steady_clock::now();
        const bool dbl = now - lastClick_ < std::chrono::milliseconds(350) && std::fabs(x - lastX_) < 4 && std::fabs(y - lastY_) < 4;
        lastClick_ = now; lastX_ = x; lastY_ = y;
        if (listOpen_) { pickFromList(x, y); return; }
        if (in(prevR_, x, y)) { stepProgram(-1); return; }
        if (in(nextR_, x, y)) { stepProgram(+1); return; }
        if (in(nameR_, x, y)) { listOpen_ = true; return; }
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
    void mouseDrag(double x, double y)
    {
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
    void mouseUp()
    {
        if (drag_ >= 0 && dragMod_) h_.setModDepth(lane_, mapSrc_, ctls_[(size_t)drag_].id, 0.0f, 2);
        else if (drag_ >= 0 && ctls_[(size_t)drag_].kind == Kind::XYPad) { h_.gesture(idOf(ctls_[(size_t)drag_]), false); h_.gesture(ctls_[(size_t)drag_].id2, false); }
        else if (drag_ >= 0) h_.gesture(idOf(ctls_[(size_t)drag_]), false);
        drag_ = -1; dragMod_ = false;
    }
    void wheel(double x, double y, int dir, bool shift)
    {
        if (listOpen_) return;
        if (in(nameR_, x, y) || in(prevR_, x, y) || in(nextR_, x, y)) { stepProgram(-dir); return; }
        const int c = hit(x, y);
        if (c < 0 || ctls_[(size_t)c].id < 0) return;
        const int id = idOf(ctls_[(size_t)c]);
        const int st = h_.steps(id);
        if (st > 1) { stepSelector(id, dir, st, false); return; }
        const float d = shift ? 0.002f : 0.01f;
        h_.gesture(id, true); h_.setNorm(id, std::clamp(h_.getNorm(id) + dir * d, 0.0f, 1.0f)); h_.gesture(id, false);
    }
    void escape() { listOpen_ = false; mapSrc_ = 0; }
    bool hover(double x, double y)
    {
        const int h = hit(x, y);
        if (h == hover_) return false;
        hover_ = h;
        return true;
    }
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

    void advanceAnim(double dt)
    {
        if (!animated())
        {
            anim_ = {}; animActive_ = false;
            return;
        }
        dt = std::clamp(dt, 0.004, 0.06);
        auto stepWheel = [&](double rawLin, double& lv, double& vel, double& phase, double maxBps) {
            const double targetLv = meterPos((float)rawLin);
            lv += (targetLv - lv) * (targetLv > lv ? std::min(1.0, dt * 18.0) : std::min(1.0, dt * 4.5));
            if (lv < 0.004 && targetLv <= 0.0) lv = 0.0;
            // Smooth flywheel inertia: snaps up on note attacks, coasts gracefully down as resonance dies out!
            const double targetVel = lv > 0.01 ? (0.18 + 0.82 * std::pow(lv, 0.85)) * maxBps : 0.0;
            vel += (targetVel - vel) * (targetVel > vel ? std::min(1.0, dt * 10.0) : std::min(1.0, dt * 2.2));
            if (vel < 0.012 && targetVel <= 0.0) vel = 0.0;
            phase += vel * dt;
            if (phase > 10000.0) phase -= 10000.0;
            return vel > 0.0 || lv > 0.004;
        };

        const float resRaw = h_.meter ? std::max(h_.meter(lane_, 7), h_.meter(lane_, 2) * 0.65f) : 0.0f;
        const float chRaw  = h_.meter ? h_.meter(0, 4) : 0.0f;
        const float dlRaw  = h_.meter ? h_.meter(0, 5) : 0.0f;
        const float caRaw  = h_.meter ? h_.meter(0, 8) : 0.0f;
        const float outRaw = h_.meter ? h_.meter(0, 6) : 0.0f;
        const double fbAmt = f_.feedbackId >= 0 ? (double)h_.getNorm(lane_ * f_.laneParams + f_.feedbackId) : 0.5;
        const double vFrac = h_.activeVoices ? std::clamp(h_.activeVoices() / 16.0, 0.0, 1.0) : 0.0;

        bool active = false;
        active |= stepWheel(resRaw, anim_.resLv, anim_.resVel, anim_.resPhase, 2.35);
        active |= stepWheel(chRaw,  anim_.chLv,  anim_.chVel,  anim_.chPhase,  2.10);
        active |= stepWheel(dlRaw,  anim_.dlLv,  anim_.dlVel,  anim_.dlPhase,  2.20);

        // Cauldron furnace flame & measured boiling bubbles (active when on FX page with Cauldron On!)
        const bool caOn = f_.caOnId >= 0 && h_.getNorm(f_.caOnId) >= 0.5f;
        const double caFl = f_.caFlameId >= 0 ? (double)h_.getNorm(f_.caFlameId) : 0.4;
        const double caTarget = caOn ? meterPos(caRaw) : 0.0;
        anim_.caLv += (caTarget - anim_.caLv) * (caTarget > anim_.caLv ? std::min(1.0, dt * 14.0) : std::min(1.0, dt * 3.5));
        if (anim_.caLv < 0.005 && caTarget <= 0.0) anim_.caLv = 0.0;
        if (page() == 1 && caOn && (caFl > 0.02 || anim_.caLv > 0.005))
        {
            const double caVel = 0.75 + 1.35 * caFl + 1.85 * anim_.caLv;
            anim_.caPhase += caVel * dt;
            if (anim_.caPhase > 10000.0) anim_.caPhase -= 10000.0;
            active = true;
        }

        // Feedback return aqua-glass bubble speed: driven by resonator energy * feedback depth
        const double fbTarget = anim_.resLv * (0.20 + 0.80 * fbAmt);
        anim_.fbLv += (fbTarget - anim_.fbLv) * (fbTarget > anim_.fbLv ? std::min(1.0, dt * 14.0) : std::min(1.0, dt * 3.5));
        if (anim_.fbLv < 0.005 && fbTarget <= 0.0) anim_.fbLv = 0.0;
        const double fbVel = anim_.fbLv > 0.01 ? (0.14 + 0.95 * anim_.fbLv) : 0.0;
        anim_.fbPhase += fbVel * dt;
        if (anim_.fbPhase > 10000.0) anim_.fbPhase -= 10000.0;
        active |= (anim_.fbLv > 0.005);

        // Master Output faucet pressure: live stereo output peak + active voices across BOTH lanes (0..16)!
        const double outTarget = meterPos(outRaw);
        anim_.outLv += (outTarget - anim_.outLv) * (outTarget > anim_.outLv ? std::min(1.0, dt * 16.0) : std::min(1.0, dt * 4.0));
        if (anim_.outLv < 0.005 && outTarget <= 0.0) anim_.outLv = 0.0;
        anim_.outVoices += (vFrac - anim_.outVoices) * (vFrac > anim_.outVoices ? std::min(1.0, dt * 14.0) : std::min(1.0, dt * 3.5));
        if (anim_.outVoices < 0.004 && vFrac <= 0.0) anim_.outVoices = 0.0;
        if (anim_.outLv > 0.008 || anim_.outVoices > 0.008)
        {
            anim_.outPhase += (0.85 + 1.45 * std::max(anim_.outLv, anim_.outVoices)) * dt;
            if (anim_.outPhase > 10000.0) anim_.outPhase -= 10000.0;
            active = true;
        }
        animActive_ = active;
        if (active) ++animTick_;
    }
    void tickAnim()
    {
        const auto now = std::chrono::steady_clock::now();
        if (!animClockInit_) { animClockInit_ = true; lastAnim_ = now; advanceAnim(1.0 / 30.0); return; }
        const double dt = std::chrono::duration<double>(now - lastAnim_).count();
        if (dt < 0.025) return; // cap smooth animation physics at ~35 Hz for ultra-low CPU
        lastAnim_ = now;
        advanceAnim(dt);
    }

    uint64_t stateHash() const
    {
        uint64_t hsh = 1469598103934665603ull;
        auto mix = [&](uint64_t v) { hsh ^= v; hsh *= 1099511628211ull; };
        for (int i = 0; i < h_.numParams(); ++i) { const float v = h_.getNorm(i); uint32_t b; std::memcpy(&b, &v, 4); mix(b); }
        mix((uint64_t)h_.program()); mix((uint64_t)listOpen_); mix((uint64_t)(hover_ + 7)); mix((uint64_t)(drag_ + 3)); mix((uint64_t)lane_); mix((uint64_t)tab_ + 100); mix((uint64_t)mapSrc_ + 300); mix((uint64_t)(dicePos_ + 1) + 400); for (int g : gpage_) mix((uint64_t)g + 500);
        if (h_.srcLevel) for (int s : f_.gridSources) { const float v = h_.srcLevel(s); if (v == v) mix((uint64_t)(v * 64.0f) + 900u * (uint64_t)s); }
        if (h_.meter && page() == 0)
        {
            for (int j = 0; j < 4; ++j) mix((uint64_t)(meterPos(h_.meter(lane_, j)) * 80.0) + 2000u * (uint64_t)j);
            mix((uint64_t)(std::clamp((double)h_.meter(lane_, 9),  0.0, 1.2) * 80.0) + 18000u);
            mix((uint64_t)(std::clamp((double)h_.meter(lane_, 10), 0.0, 1.2) * 80.0) + 20000u);
        }
        if (animated() && animActive_) mix(animTick_ + 900000u);
        return hsh;
    }

    // ---- drawing -----------------------------------------------------------------------------------------------------
    int slotIndexOf(size_t si) const
    {
        int idx = 0;
        for (size_t i = 0; i < si; ++i) if (sections_[i].slot) ++idx;
        return idx;
    }
    // Static chassis cache key: changes ONLY on skin/tab/lane/page-tab/filter-model/MOD-slot changes (never on meters or animation!)
    uint64_t staticChassisKey() const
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
    void ensureStaticChassis(int pixW, int pixH)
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
    void draw(cairo_t* cr, int pixW = W, int pixH = H, bool fastResize = false)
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
    }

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
    void drawMeter(cairo_t* cr, double x, double ty, double w, double th, float lin, const Rgb& c)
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

    void layout()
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
        nameR_ = { px + 31, 17, 202, 42 };
        nextR_ = { px + 236, 17, 28, 42 };
        diceR_ = { px + 272, 17, 104, 42 };                 // 788..892: < DICE >
        double hx = 902.0;
        for (int id : f_.headerIds) { ctls_.push_back({ id, -1, Kind::Box, { hx, 10, 91, 56 }, true }); hx += 95.0; }
    }
    int hit(double x, double y) const
    {
        for (size_t c = 0; c < ctls_.size(); ++c) if (shown(ctls_[c]) && in(ctls_[c].r, x, y)) return (int)c;
        return -1;
    }
    void stepSelector(int id, int dir, int st, bool wrap)
    {
        int k = (int)std::lround(h_.getNorm(id) * (st - 1)) + dir;
        if (wrap) { if (k < 0) k = st - 1; if (k > st - 1) k = 0; }      // a click always moves
        else k = std::clamp(k, 0, st - 1);
        h_.gesture(id, true); h_.setNorm(id, (float)k / (float)(st - 1)); h_.gesture(id, false);
    }
    void stepProgram(int dir)
    {
        const int n = h_.numPrograms();
        if (n < 1) return;
        h_.setProgram(((h_.program() + dir) % n + n) % n);
    }
    // ---- < DICE > Wavestate-style full-range randomizer (with 32-step roll history, writes via host gestures) ----
    uint32_t diceNext() { uint32_t x = diceRng_; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return diceRng_ = x ? x : 1u; }
    float diceFloat() { return (float)(diceNext() >> 8) * (1.0f / 16777216.0f); }
    bool diceExcluded(int id) const
    {
        for (int g : f_.diceExcludeGlobal) if (id == g) return true;
        if (f_.laneParams > 0 && id < f_.lanes * f_.laneParams)
        {
            const int k = id % f_.laneParams;
            for (int e : f_.diceExcludeLane) if (k == e) return true;
        }
        return false;
    }
    bool diceDefaulted(int id) const
    {
        if (f_.laneParams > 0 && id < f_.lanes * f_.laneParams)
        {
            const int k = id % f_.laneParams;
            for (int d : f_.diceDefaultLane) if (k == d) return true;
        }
        return false;
    }
    std::vector<float> capturePatch() const
    {
        const int n = h_.numParams();
        std::vector<float> snap((size_t)n, 0.0f);
        for (int i = 0; i < n; ++i) snap[(size_t)i] = h_.getNorm(i);
        return snap;
    }
    void applyPatch(const std::vector<float>& snap)
    {
        const int n = std::min(h_.numParams(), (int)snap.size());
        for (int i = 0; i < n; ++i)
        {
            if (diceExcluded(i)) continue;
            const float cur = h_.getNorm(i), nxt = snap[(size_t)i];
            if (cur == nxt) continue;
            h_.gesture(i, true); h_.setNorm(i, nxt); h_.gesture(i, false);
        }
    }
    void diceRoll()
    {
        const int n = h_.numParams();
        if (n <= 0) return;
        if (diceHist_.empty()) { diceHist_.push_back(capturePatch()); dicePos_ = 0; }
        else if (dicePos_ + 1 < (int)diceHist_.size()) diceHist_.resize((size_t)(dicePos_ + 1));

        std::vector<float> rolled = capturePatch();
        std::vector<int> mappableIds;
        if (h_.mappable && f_.laneParams > 0)
            for (int k = 0; k < f_.laneParams; ++k) if (h_.mappable(k)) mappableIds.push_back(k);

        for (int i = 0; i < n; ++i)
        {
            if (diceExcluded(i)) continue;
            if (diceDefaulted(i)) { rolled[(size_t)i] = h_.defNorm(i); continue; }
            if (f_.laneParams > 0 && f_.modFirst >= 0 && f_.modEnd > f_.modFirst && i < f_.lanes * f_.laneParams)
            {
                const int k = i % f_.laneParams;
                if (k >= f_.modFirst && k < f_.modEnd) continue;
            }
            const int st = h_.steps(i);
            if (st > 1) rolled[(size_t)i] = (float)(diceNext() % (uint32_t)st) / (float)(st - 1);
            else rolled[(size_t)i] = diceFloat();
        }
        if (f_.laneParams > 0 && f_.modFirst >= 0 && f_.modEnd > f_.modFirst && !mappableIds.empty())
        {
            const int nSlots = (f_.modEnd - f_.modFirst) / 3;
            for (int l = 0; l < f_.lanes; ++l)
            {
                for (int m = 0; m < nSlots; ++m)
                {
                    const int iSrc = l * f_.laneParams + f_.modFirst + 3 * m;
                    const int iDst = iSrc + 1;
                    const int iDep = iSrc + 2;
                    const int stSrc = std::max(2, h_.steps(iSrc));
                    const int stDst = std::max(2, h_.steps(iDst));
                    if ((diceNext() & 1u) == 0u)
                    {
                        rolled[(size_t)iSrc] = 0.0f;
                        rolled[(size_t)iDst] = 0.0f;
                        rolled[(size_t)iDep] = 0.5f;
                    }
                    else
                    {
                        const int src = 1 + (int)(diceNext() % (uint32_t)(stSrc - 1));
                        const int dst = mappableIds[diceNext() % (uint32_t)mappableIds.size()];
                        rolled[(size_t)iSrc] = (float)src / (float)(stSrc - 1);
                        rolled[(size_t)iDst] = std::clamp((float)(dst + 1) / (float)(stDst - 1), 0.0f, 1.0f);
                        rolled[(size_t)iDep] = diceFloat();
                    }
                }
            }
        }
        diceHist_.push_back(rolled);
        if (diceHist_.size() > kMaxDiceHist) diceHist_.erase(diceHist_.begin());
        dicePos_ = (int)diceHist_.size() - 1;
        applyPatch(rolled);
    }
    void diceBack()
    {
        if (dicePos_ <= 0 || dicePos_ >= (int)diceHist_.size()) return;
        --dicePos_;
        applyPatch(diceHist_[(size_t)dicePos_]);
    }
    Rect listRect() const
    {
        const int n = h_.numPrograms();
        return { nameR_.x, nameR_.y + nameR_.h + 4, nameR_.w, std::min((double)H - 70, n * 30.0 + 12) };
    }
    void pickFromList(double x, double y)
    {
        const Rect r = listRect();
        listOpen_ = false;
        if (!in(r, x, y)) return;
        const int k = (int)((y - r.y - 6) / 30);
        if (k >= 0 && k < h_.numPrograms()) h_.setProgram(k);
    }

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

    void drawHeader(cairo_t* cr)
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
            const std::string pn = h_.programName(h_.program());
            double fs = 14.5;
            ebui::applyUiFont(cr, true, fs);
            cairo_text_extents_t e; cairo_text_extents(cr, pn.c_str(), &e);
            const double maxW = nameR_.w - 46.0;
            if (e.width > maxW && e.width > 1.0) fs *= maxW / e.width;
            text(cr, pn, nameR_.x + (nameR_.w - 32.0) * 0.5, nameR_.y + 27, fs, true);
        }
        cairo_set_source_rgb(cr, spMode ? 0.66 : 0.5, spMode ? 0.62 : 0.52, spMode ? 0.54 : 0.58);
        char b[32]; std::snprintf(b, sizeof b, "%d/%d", h_.program() + 1, h_.numPrograms());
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
    void drawSectionStatic(cairo_t* cr, size_t si)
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
    void drawSectionLive(cairo_t* cr, size_t si)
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
    // Steampunk background feed pipes (drawn behind BBD RESONATOR's sculpted waterwheel crest!)
    void drawBackPipesSp(cairo_t* cr)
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
    void drawFrontPipesStaticSp(cairo_t* cr)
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
    void drawFeedbackLoopLiveSp(cairo_t* cr)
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
    // arrows: along each signal row (0..2) between the boxes shown; rows that lead into a box spanning rows (the
    // BLENDER) end in it, and it leads down to the next row; other rows lead down to the next one
    void drawFlowArrows(cairo_t* cr)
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
    void drawFxRouting(cairo_t* cr)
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
    void drawGroupTabs(cairo_t* cr)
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
    // a fader's label: short, so it fits a narrow cell ("F Attack 1" -> "ATK")
    std::string faderName(int id) const
    {
        std::string n = shortName(id);
        if (n.rfind("F ", 0) == 0) n = n.substr(2);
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
    void drawSourceButton(cairo_t* cr, const Rect& b, int src, double size)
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
    void drawCtl(cairo_t* cr, size_t c)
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
    void drawList(cairo_t* cr)
    {
        const bool spMode = steampunk();
        cairo_set_source_rgba(cr, 0, 0, 0, 0.48); cairo_paint(cr);
        const Rect r = listRect();
        rrect(cr, r.x, r.y, r.w, r.h, 8);
        cairo_set_source_rgb(cr, spMode ? 0.11 : 0.15, spMode ? 0.135 : 0.155, spMode ? 0.14 : 0.18); cairo_fill_preserve(cr);
        cairo_set_source_rgb(cr, spMode ? 0.80 : 0.93, spMode ? 0.65 : 0.62, spMode ? 0.38 : 0.25); cairo_set_line_width(cr, 1.3); cairo_stroke(cr);
        for (int k = 0; k < h_.numPrograms(); ++k)
        {
            const double y = r.y + 6 + k * 30;
            if (k == h_.program()) { rrect(cr, r.x + 6, y, r.w - 12, 28, 5); cairo_set_source_rgb(cr, spMode ? 0.82 : 0.93, spMode ? 0.65 : 0.62, spMode ? 0.36 : 0.25); cairo_fill(cr); cairo_set_source_rgb(cr, 0.08, 0.07, 0.05); }
            else cairo_set_source_rgb(cr, spMode ? 0.92 : 0.88, spMode ? 0.88 : 0.89, spMode ? 0.80 : 0.92);
            text(cr, h_.programName(k), r.x + 20, y + 20, 15, k == h_.program(), -1);
        }
    }

    static constexpr int kSignalRows = 3;   // rows 0..2 are the signal path (arrows); row 3: modulation / voices / out
    EditorHost h_;
    std::vector<Section> sections_;
    Frame f_;
    std::vector<Rect> secR_;
    std::vector<Ctl> ctls_;
    Rect nameR_{}, prevR_{}, nextR_{}, diceR_{}, tabR_[8]{};
    static constexpr size_t kMaxDiceHist = 32;
    std::vector<std::vector<float>> diceHist_;
    int dicePos_ = -1;
    uint32_t diceRng_ = 0x51A7E29Du;
    bool listOpen_ = false, fine_ = false;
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

#if defined(_WIN32)
// The Win32 child window (host GUI thread, WM_TIMER redraws, zero-flicker 32-bit DIBSection + Cairo).
class Win32Window
{
public:
    Win32Window(EditorHost h, std::vector<Section> s, Frame f) : ui_(std::move(h), std::move(s), std::move(f)) {}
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
            case WM_NCDESTROY:
                if (timer_) { KillTimer(hwnd, timer_); timer_ = 0; }
                hwnd_ = nullptr;
                break;
            default:
                break;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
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
    HWND parent_ = nullptr, hwnd_ = nullptr;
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
#else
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
                    case KeyPress: if (XLookupKeysym(&e.xkey, 0) == XK_Escape) ui_.escape(); break;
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
                cairo_t* cr = cairo_create(surf);
                cairo_push_group(cr);
                cairo_scale(cr, cw / (double)Ui::W, ch / (double)Ui::H);
                ui_.draw(cr, cw, ch);
                cairo_pop_group_to_source(cr); cairo_paint(cr);
                cairo_destroy(cr); cairo_surface_flush(surf); XFlush(d);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(8));
        }
        cairo_surface_destroy(surf);
        XDestroyWindow(d, w); XCloseDisplay(d);
    }

    Ui ui_;
    unsigned long parent_ = 0;
    std::thread thread_;
    std::atomic<bool> running_{ false }, visible_{ true };
    std::atomic<int> ok_{ -1 }, w_{ Ui::W }, h_{ Ui::H };
};
#endif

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
