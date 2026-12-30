// editor/model.h - what the editor is built from: EditorHost (the engine side), Section / PageDef / Frame (the layout description)
// (split out of editor.h, 2026-12-13: verbatim moves; included by editor.h)
// SPDX-License-Identifier: MIT
#pragma once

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
    // the user's own presets (desktop/user_presets.h): listed after the factory ones, saved with SAVE
    std::function<bool(int)> isUserProgram;
    std::function<std::string()> presetShown;             // the name in the header (kept when a user preset's file has gone)
    std::function<bool()> presetModified;                // settings changed since: the name gets a "*"
    std::function<void()> rescanPresets;
    std::function<std::string()> suggestName;
    std::function<std::string()> userFolder;
    std::function<int(const std::string&, bool)> savePreset;   // (name, replace) -> 0 saved, 1 there is one already, 2 no name, 3 failed
    // modulation routings (lane-local parameter k): can it be a target, the depth of src -> k (NAN: none), set / remove
    std::function<bool(int)> mappable;
    std::function<bool(int)> diceKeeps;                   // < DICE >: the engine's rules (src/engine/dice.h)
    std::function<void(std::vector<float>&, uint32_t&)> diceRoll;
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
    int modFirst = -1, modEnd = -1;
};

} // namespace ebui
