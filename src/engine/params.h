// engine/params.h - ExciteBBD: the parameter list: the constructor (globals) and addLaneParams (per lane)
// Included by ExciteBBD.cpp after the class (one translation unit: the MPC build compiles src/*.cpp only).
// SPDX-License-Identifier: MIT
#pragma once

inline ExciteBBD::ExciteBBD() : mpc::Plugin(makeInfo())
{
    for (int l = 0; l < kLanes; ++l) addLaneParams(l);
    addParam(mpc::choiceParam("mode", "Lane Mode", { "Layer", "Split", "Channel" }, 0));
    addParam(mpc::intParam("split", "Split Key", 0, 127, 60));
    addParam(mpc::floatParam("master", "Master", -36.0f, 6.0f, 0.0f, "dB", 1));
    // shared FX
    addParam(mpc::logParam  ("chrate",  "Chorus Rate", 0.05f, 10.0f, 0.5f, "Hz", 2));
    addParam(mpc::floatParam("chdepth", "Chorus Depth", 0.0f, 100.0f, 50.0f, "%", 0));
    addParam(mpc::logParam  ("chtime",  "Chorus Time", 1.5f, 20.0f, 4.0f, "ms", 1));
    addParam(mpc::floatParam("chfb",    "Chorus Fb", 0.0f, 90.0f, 0.0f, "%", 0));
    addParam(mpc::floatParam("chret",   "Chorus Return", 0.0f, 100.0f, 100.0f, "%", 0));
    addParam(mpc::choiceParam("dlsync", "Delay Sync", { "Free", "Sync" }, 1));
    addParam(mpc::logParam  ("dltime",  "Delay Time", 20.0f, 2000.0f, 375.0f, "ms", 0));
    addParam(mpc::choiceParam("dldiv",  "Delay Div", std::vector<std::string>(excite::kDivNames, excite::kDivNames + excite::kNumDivs), 6));
    addParam(mpc::floatParam("dlfb",    "Delay Fb", 0.0f, 110.0f, 40.0f, "%", 0));
    addParam(mpc::logParam  ("dltone",  "Delay Tone", 500.0f, 10000.0f, 3000.0f, "Hz", 0));
    addParam(mpc::floatParam("dlmod",   "Delay Wow", 0.0f, 100.0f, 20.0f, "%", 0));
    addParam(mpc::boolParam ("dlping",  "Ping-Pong", true));
    addParam(mpc::floatParam("dlret",   "Delay Return", 0.0f, 100.0f, 80.0f, "%", 0));
    addParam(mpc::floatParam("chtodl",  "Chorus>Delay", 0.0f, 100.0f, 0.0f, "%", 0));
    // what goes into each effect (Eugene: a BBD chorus fed lows is mud): low cut / high cut, both 2-pole
    addParam(mpc::logParam  ("chlow",   "Chorus Low Cut", 20.0f, 2000.0f, 250.0f, "Hz", 0));
    addParam(mpc::logParam  ("chhigh",  "Chorus High Cut", 1000.0f, 20000.0f, 20000.0f, "Hz", 0));
    addParam(mpc::logParam  ("dllow",   "Delay Low Cut", 20.0f, 2000.0f, 80.0f, "Hz", 0));
    addParam(mpc::logParam  ("dlhigh",  "Delay High Cut", 1000.0f, 20000.0f, 20000.0f, "Hz", 0));
    // QUALITY: HQ runs the filter models (desktop only: the MPC build has CLEAN only, so it defaults to ECO)
    addParam(mpc::choiceParam("quality", "Quality", { "ECO", "HQ" }, kHasModels ? 1 : 0));
    addParam(mpc::choiceParam("chon", "Chorus On", { "Off", "On" }, 1));
    addParam(mpc::choiceParam("dlon", "Delay On", { "Off", "On" }, 1));
    addParam(mpc::intParam("splitfade", "Overlap", 0, 48, 0));
    addParam(mpc::floatParam("dlduck",  "Delay Duck", 0.0f, 100.0f, 0.0f, "%", 0));
    addParam(mpc::logParam  ("dlduckrel", "Duck Release", 50.0f, 3000.0f, 400.0f, "ms", 0));
    addParam(mpc::choiceParam("dlmode", "Delay Mode", { "Echo", "Multi-Tap", "Pitch Ramp", "Slap" }, 0));
    addParam(mpc::choiceParam("dltaps", "Tap Pattern", std::vector<std::string>(excite::kTapPatternNames, excite::kTapPatternNames + excite::kNumTapPatterns), 0));
    addParam(mpc::floatParam("dlspread", "Tap Spread", 0.0f, 100.0f, 80.0f, "%", 0));
    addParam(mpc::floatParam("dlramp",  "Pitch Ramp", excite::BbdShifter::kMaxDown, excite::BbdShifter::kMaxUp, 0.0f, "st", 1));   // default 0 (Eugene 2026-12-15; was +5)
    addParam(mpc::logParam  ("dlslap",  "Slap Time", (float)excite::BbdDelay::kSlapMinMs, (float)excite::BbdDelay::kSlapMaxMs, 90.0f, "ms", 0));
    addParam(mpc::floatParam("dlswell", "Delay Swell", 0.0f, 100.0f, 0.0f, "%", 0));
    { mpc::Param p = mpc::choiceParam("skin", "Skin", { "Steamworks", "Steampunk", "Digital" }, 0); p.automatable = false; addParam(p); }   // (a look, not a sound: chosen in the window)
    // (v0.9) CAULDRON: bubbles (grains) from bucket brigades
    addParam(mpc::floatParam("caflame",  "Flame", 0.0f, 100.0f, 40.0f, "%", 0));
    addParam(mpc::floatParam("cadepth",  "Pot Depth", 50.0f, 1500.0f, 400.0f, "ms", 0, 0.5f));
    addParam(mpc::floatParam("capitch",  "Bubble Pitch", 0.0f, 100.0f, 50.0f, "%", 0));
    addParam(mpc::floatParam("caspread", "Bubble Spread", 0.0f, 100.0f, 70.0f, "%", 0));
    addParam(mpc::floatParam("caret",    "Cauldron Return", 0.0f, 100.0f, 100.0f, "%", 0));   // (100 % = level with its input: the level match)
    addParam(mpc::choiceParam("calid",   "Lid", { "Off", "On" }, 0));
    addParam(mpc::choiceParam("caon",    "Cauldron On", { "Off", "On" }, 1));
    addParam(mpc::floatParam("chtoca",   "Chorus>Cauldron", 0.0f, 100.0f, 0.0f, "%", 0));
    addParam(mpc::floatParam("dltoca",   "Delay>Cauldron", 0.0f, 100.0f, 0.0f, "%", 0));
    // (v0.9) MASTER REVERB: on the whole mix (after the lane FX, before MASTER)
    addParam(mpc::choiceParam("rvon",    "Reverb On", { "Off", "On" }, 0));
    addParam(mpc::choiceParam("rveng",   "Reverb Engine", { "Cloud", "Plate", "Hall" }, 0));
    addParam(mpc::choiceParam("rvsize",  "Reverb Size", { "Spoon", "Cup", "Bowl", "Bucket", "Tank", "Cistern", "Silo" }, 3));
    addParam(mpc::floatParam("rvdecay",  "Reverb Decay", 0.0f, 100.0f, 50.0f, "%", 0));
    addParam(mpc::floatParam("rvtone",   "Reverb Tone", 0.0f, 100.0f, 50.0f, "%", 0));
    addParam(mpc::floatParam("rvpre",    "Reverb Pre-Delay", 0.0f, 250.0f, 0.0f, "ms", 0));
    addParam(mpc::floatParam("rvamt",    "Reverb Amount", 0.0f, 100.0f, 25.0f, "%", 0));
    // (v0.9) CAULDRON: the bubbles FLAME starts from (its 50 %), and how soft they rise and burst
    addParam(mpc::logParam  ("casize",   "Bubble Size", 2.0f, 400.0f, 24.495f, "ms", 1));
    addParam(mpc::logParam  ("carate",   "Intensity", 0.05f, 100.0f, 7.0711f, "/s", 2));
    addParam(mpc::floatParam("casoft",   "Softness", 0.0f, 100.0f, 0.0f, "%", 0));
    // (v0.9) CAULDRON BBD stages: three harmony voices (BBD pitch shifters) and the BBD colour chain
    addParam(mpc::choiceParam("cahmode", "Harmony Mode", { "Still", "Drip", "Stream", "Bucket", "Steam", "Waterfall", "Tide", "Geyser" }, 0));
    addParam(mpc::intParam   ("cav1",    "Voice 1", -12, 7, 7, "st"));
    addParam(mpc::intParam   ("cav2",    "Voice 2", -12, 7, -5, "st"));
    addParam(mpc::intParam   ("cav3",    "Voice 3", -12, 7, -12, "st"));
    addParam(mpc::floatParam("caharm",   "Harmony", 0.0f, 100.0f, 0.0f, "%", 0));
    addParam(mpc::logParam  ("camotion", "Motion", 0.02f, 10.0f, 0.5f, "Hz", 2));
    addParam(mpc::floatParam("cacolour", "BBD Colour", 0.0f, 100.0f, 0.0f, "%", 0));
    addParam(mpc::floatParam("catoch",   "Cauldron>Chorus", 0.0f, 100.0f, 0.0f, "%", 0));
    addParam(mpc::floatParam("catodl",   "Cauldron>Delay", 0.0f, 100.0f, 0.0f, "%", 0));
    // (v0.9) XY MORPH: X = lane A <-> B (before sends), Y = exciter 1 <-> 2 (both lanes); 50/50 = exact unity
    addParam(mpc::floatParam("xyx",      "XY X", 0.0f, 100.0f, 50.0f, "%", 0));
    addParam(mpc::floatParam("xyy",      "XY Y", 0.0f, 100.0f, 50.0f, "%", 0));
    // (v1.0) BBD CHORUS & DELAY chip bench (same 4 controls as resonator CHIP tab; defaults bit-identical to v0.9)
    const std::vector<std::string> chips(bbd::kChipNames, bbd::kChipNames + bbd::kNumChips);
    addParam(mpc::choiceParam("chchip",   "Chorus Chip",      chips, 0));
    addParam(mpc::choiceParam("chstages", "Chorus Stages",    { "64", "128", "256", "512", "1024" }, 2));
    addParam(mpc::floatParam ("chcomp",   "Chorus Compander", 0.0f, 100.0f, 0.0f, "%", 0));
    addParam(mpc::floatParam ("chbleed",  "Chorus Bleed",     0.0f, 100.0f, 0.0f, "%", 0));
    addParam(mpc::choiceParam("dlchip",   "Delay Chip",       chips, 0));
    addParam(mpc::choiceParam("dlstages", "Delay Stages",     { "512", "1024", "2048", "4096", "8192" }, 3));
    addParam(mpc::floatParam ("dlcomp",   "Delay Compander",  0.0f, 100.0f, 0.0f, "%", 0));
    addParam(mpc::floatParam ("dlbleed",  "Delay Bleed",      0.0f, 100.0f, 0.0f, "%", 0));
    addParam(pageParam("pgfx", "FX More Page", { "Chorus", "Delay", "Cauldron" }));   // (v1.2) MPC skin page, UI only
    // (v1.2, Eugene 2026-12-15) MPC only, both UI state the plugin sets itself (cpu_log.h's worker, uiTick()):
    // the first-load CPU notice (Shown until "Got it" = Dismissed, then a flag file keeps it Hidden for good) and the
    // header's pressure tube (this instance's share of the block time, peak with a fall, in 5 % steps)
    addParam(pageParam("notice", "CPU Notice", { "Hidden", "Shown", "Dismissed" }));
    {
        std::vector<std::string> pc;
        for (int k = 0; k <= 20; ++k) pc.push_back(std::to_string(5 * k) + " %");
        mpc::Param p = mpc::choiceParam("cpuload", "CPU Load", pc, 0);
        p.automatable = false;
        addParam(p);
    }
    addParam(pageParam("dice", "Dice", { "Ready", "Roll", "Back" }));   // (v1.2) MPC skin DICE / BACK pills (engine/dice.h)
    addPrograms();
}

// an MPC skin page choice (UI state): not automatable (the CLAP wrapper hides it from hosts)
inline mpc::Param ExciteBBD::pageParam(const char* id, const char* name, std::initializer_list<const char*> pages)
{
    mpc::Param p = mpc::choiceParam(id, name, std::vector<std::string>(pages.begin(), pages.end()), 0);
    p.automatable = false;
    return p;
}

inline void ExciteBBD::addLaneParams(int l)
{
    using namespace mpc;
    const std::string pre = l == 0 ? "" : "b_", nm = l == 0 ? "A " : "B ";
    auto P_ = [&](Param p) { p.id = pre + p.id; p.name = nm + p.name; addParam(p); };
    // exciter 1
    P_(floatParam("exshape", "Shape", 0.0f, 3.0f, 2.0f, "", 2));
    P_(intParam  ("extune",  "Tune", -24, 24, 0, "st"));
    P_(floatParam("exfine",  "Fine", -100.0f, 100.0f, 0.0f, "ct", 0));
    P_(floatParam("exnoise", "Noise Mix", 0.0f, 100.0f, 0.0f, "%", 0));
    P_(logParam  ("nrate",   "Noise Rate", 100.0f, 48000.0f, 48000.0f, "Hz", 0));
    P_(floatParam("exext",   "Ext In", 0.0f, 100.0f, 0.0f, "%", 0));
    P_(floatParam("exlvl",   "Level", 0.0f, 100.0f, 70.0f, "%", 0));
    P_(floatParam("edly",    "Delay", 0.0f, 2000.0f, 0.0f, "ms", 0, 0.45f));
    P_(floatParam("eatt",    "Attack", 0.03f, 5000.0f, 0.16f, "ms", 2, 0.28f));
    P_(floatParam("edec",    "Decay", 1.0f, 8000.0f, 40.0f, "ms", 0, 0.333f));
    P_(floatParam("esus",    "Sustain", 0.0f, 100.0f, 0.0f, "%", 0));
    P_(floatParam("erel",    "Release", 1.0f, 8000.0f, 60.0f, "ms", 0, 0.333f));
    P_(floatParam("evel",    "Velocity", 0.0f, 100.0f, 70.0f, "%", 0));
    // exciter 2
    P_(boolParam ("x2on",    "Exciter 2", false));
    P_(floatParam("blend",   "Blend", 0.0f, 100.0f, 50.0f, "%", 0));
    P_(floatParam("x2shape", "Shape 2", 0.0f, 3.0f, 0.0f, "", 2));
    P_(intParam  ("x2tune",  "Tune 2", -24, 24, 12, "st"));
    P_(floatParam("x2fine",  "Fine 2", -100.0f, 100.0f, 0.0f, "ct", 0));
    P_(floatParam("x2noise", "Noise Mix 2", 0.0f, 100.0f, 0.0f, "%", 0));
    P_(logParam  ("x2nrate", "Noise Rate 2", 100.0f, 48000.0f, 48000.0f, "Hz", 0));
    P_(floatParam("x2lvl",   "Level 2", 0.0f, 100.0f, 70.0f, "%", 0));
    P_(floatParam("x2dly",   "Delay 2", 0.0f, 2000.0f, 0.0f, "ms", 0, 0.45f));
    P_(floatParam("x2att",   "Attack 2", 0.03f, 5000.0f, 0.16f, "ms", 2, 0.28f));
    P_(floatParam("x2dec",   "Decay 2", 1.0f, 8000.0f, 40.0f, "ms", 0, 0.333f));
    P_(floatParam("x2sus",   "Sustain 2", 0.0f, 100.0f, 0.0f, "%", 0));
    P_(floatParam("x2rel",   "Release 2", 1.0f, 8000.0f, 60.0f, "ms", 0, 0.333f));
    P_(floatParam("x2vel",   "Velocity 2", 0.0f, 100.0f, 70.0f, "%", 0));
    // input filter
    P_(logParam  ("incut",   "Input Cut", 40.0f, 18000.0f, 6000.0f, "Hz", 0));
    // resonator
    P_(intParam  ("rtune",   "Res Tune", -24, 24, 0, "st"));
    P_(floatParam("rfine",   "Res Fine", -100.0f, 100.0f, 0.0f, "ct", 0));
    P_(floatParam("fb",      "Feedback", 0.0f, 105.0f, 76.4f, "%", 1));     // knob -> excite::feedbackGain()
    P_(floatParam("fbtrack", "Fb Track", 0.0f, 100.0f, 100.0f, "%", 0));
    P_(choiceParam("pol",    "Polarity", { "+", "-" }, 0));
    P_(choiceParam("stages", "BBD Stages", { "64", "128", "256", "512", "1024", "2048", "4096" }, 4));
    P_(floatParam("hiss",    "BBD Hiss", 0.0f, 100.0f, 10.0f, "%", 0));
    P_(floatParam("rdamp",   "Rel Damp", 0.0f, 100.0f, 30.0f, "%", 0));
    // feedback path
    P_(logParam  ("fbcut",   "Fb Cut", 100.0f, 20000.0f, 7000.0f, "Hz", 0));
    P_(floatParam("drive",   "Drive", 0.0f, 100.0f, 20.0f, "%", 0));
    // output
    P_(floatParam("mix",     "Dry/Wet", 0.0f, 100.0f, 90.0f, "%", 0));
    P_(floatParam("pan",     "Pan", -100.0f, 100.0f, 0.0f, "", 0));
    P_(floatParam("level",   "Level Out", -36.0f, 6.0f, -6.0f, "dB", 1));
    // modulation
    P_(choiceParam("lshape", "LFO 1 Shape", { "Sine", "Triangle", "Ramp", "Square", "S&H" }, 0));
    P_(logParam  ("lrate",   "LFO 1 Rate", 0.05f, 30.0f, 4.5f, "Hz", 2));
    P_(floatParam("lpitch",  "LFO>Pitch", 0.0f, 100.0f, 0.0f, "ct", 0));
    P_(floatParam("lfbcut",  "LFO>Fb Cut", 0.0f, 100.0f, 0.0f, "%", 0));
    P_(floatParam("epitch",  "Env>Pitch", -24.0f, 24.0f, 0.0f, "st", 1));
    // voices
    P_(intParam  ("voices",  "Voices", 0, kVoicesPerLane, l == 0 ? 8 : 0));
    P_(floatParam("analog",  "Analog", 0.0f, 100.0f, 40.0f, "%", 0));
    P_(floatParam("spread",  "Spread", 0.0f, 100.0f, 50.0f, "%", 0));
    P_(floatParam("glide",   "Glide", 0.0f, 2000.0f, 0.0f, "ms", 0, 0.35f));
    P_(boolParam ("legato",  "Legato", false));
    P_(intParam  ("bend",    "Bend Range", 0, 24, 2, "st"));
    P_(choiceParam("spmode", "Spread By", { "Key", "Voice" }, 0));
    P_(choiceParam("assign", "Assign", { "Rotate", "Reset" }, 0));    // free cards: next in turn (OB / UB-Xa) or from card 1
    P_(choiceParam("steal",  "Steal", { "Chirp", "Clean" }, 0));      // a stolen loop sweeps to the new pitch, or fades first
    P_(boolParam ("keeplow", "Keep Low", true));                      // never steal the lowest held note
    P_(floatParam("sendch",  "Chorus Send", 0.0f, 100.0f, 0.0f, "%", 0));
    P_(floatParam("senddl",  "Delay Send", 0.0f, 100.0f, 0.0f, "%", 0));
    const std::vector<std::string> divs(excite::kLfoDivNames, excite::kLfoDivNames + excite::kNumLfoDivs);
    P_(choiceParam("l1mode", "LFO 1 Mode", { "Free", "Retrig", "Sync" }, 0));
    P_(choiceParam("l1div",  "LFO 1 Div", divs, 5));
    P_(choiceParam("l2shape", "LFO 2 Shape", { "Sine", "Triangle", "Ramp", "Square", "S&H" }, 1));
    P_(logParam  ("l2rate",  "LFO 2 Rate", 0.02f, 30.0f, 0.3f, "Hz", 2));
    P_(choiceParam("l2mode", "LFO 2 Mode", { "Free", "Retrig", "Sync" }, 0));
    P_(choiceParam("l2div",  "LFO 2 Div", divs, 8));
    for (int m = 0; m < excite::kModSlots; ++m)
    {
        const std::string n = std::to_string(m + 1);
        P_(choiceParam(("m" + n + "src").c_str(), ("Mod " + n + " Source").c_str(), std::vector<std::string>(excite::kModSrcNames, excite::kModSrcNames + excite::kNumModSrc), 0));
        P_(intParam  (("m" + n + "dst").c_str(), ("Mod " + n + " Target").c_str(), -1, excite::kMaxLaneParams - 1, -1));   // room for params appended later
        P_(floatParam(("m" + n + "dep").c_str(), ("Mod " + n + " Depth").c_str(), -100.0f, 100.0f, 0.0f, "%", 1));
    }
    // FILTER (Sixteen04's eight) and its envelope, per exciter. Defaults: wide open, so it is bypassed
    auto filterParams = [&](const std::string& i, const std::string& n) {
        P_(logParam  ((i + "cut").c_str(), ("Cutoff " + n).c_str(), 20.0f, 20000.0f, 20000.0f, "Hz", 0));
        P_(floatParam((i + "res").c_str(), ("Resonance " + n).c_str(), 0.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam((i + "env").c_str(), ("Env Amt " + n).c_str(), -100.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam((i + "key").c_str(), ("Key Trk " + n).c_str(), 0.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam((i + "vel").c_str(), ("Vel>Flt " + n).c_str(), 0.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam((i + "mode").c_str(), ("Flt Mode " + n).c_str(), 0.0f, 100.0f, 0.0f, "", 0));   // LP 0 .. BP 50 .. HP 100
        P_(floatParam((i + "drv").c_str(), ("Flt Drive " + n).c_str(), 0.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam((i + "acc").c_str(), ("Accent " + n).c_str(), 0.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam((i + "dly").c_str(), ("F Delay " + n).c_str(), 0.0f, 2000.0f, 0.0f, "ms", 0, 0.45f));
        P_(floatParam((i + "att").c_str(), ("F Attack " + n).c_str(), 0.03f, 5000.0f, 0.32f, "ms", 2, 0.28f));
        P_(floatParam((i + "dec").c_str(), ("F Decay " + n).c_str(), 1.0f, 8000.0f, 300.0f, "ms", 0, 0.333f));
        P_(floatParam((i + "sus").c_str(), ("F Sustain " + n).c_str(), 0.0f, 100.0f, 0.0f, "%", 0));
        P_(floatParam((i + "rel").c_str(), ("F Release " + n).c_str(), 1.0f, 8000.0f, 300.0f, "ms", 0, 0.333f));
    };
    filterParams("f1", "1");
    filterParams("f2", "2");
    P_(floatParam("heat",    "Heat", 0.0f, 100.0f, 0.0f, "%", 0));
    P_(logParam  ("color",   "Color", 200.0f, 5000.0f, 1000.0f, "Hz", 0));
    P_(floatParam("detune",  "Detune", 0.0f, 50.0f, 0.0f, "ct", 0));
    P_(logParam  ("atramp",  "Pressure Ramp", 5.0f, 3000.0f, 300.0f, "ms", 0));
    filterParams("of", "Out");                                      // the OUTPUT FILTER (after the resonator)
    const std::vector<std::string> models(kModelNames, kModelNames + kNumModelNames);
    P_(choiceParam("f1model", "Model 1", models, 0));
    P_(choiceParam("f2model", "Model 2", models, 0));
    P_(choiceParam("ofmodel", "Model Out", models, 0));
    // UNISON: cards stacked on one note. DYNAMIC shares the lane's cards between the held notes (one note: all of them)
    P_(choiceParam("unison", "Unison", { "Off", "Dynamic", "2", "4", "8" }, 0));
    P_(floatParam("unidet",  "Uni Detune", 0.0f, 100.0f, 40.0f, "ct", 0));
    P_(floatParam("uniwid",  "Uni Width", 0.0f, 200.0f, 150.0f, "%", 0));   // Sixteen04's SPREAD law: 100 % first pair out, 200 % all
    // (v0.7) the exciter oscillators: WARP (pulse width / phase distortion), SYNC (hard sync 1x .. 8x), FOLD (folder).
    // All 0 = the original oscillator exactly; any > 0 runs it 4x oversampled (voice.h MorphOsc)
    P_(floatParam("exwarp",  "Warp", 0.0f, 100.0f, 0.0f, "%", 0));
    P_(floatParam("exsync",  "Sync", 0.0f, 100.0f, 0.0f, "%", 0));
    P_(floatParam("exfold",  "Fold", 0.0f, 100.0f, 0.0f, "%", 0));
    P_(floatParam("x2warp",  "Warp 2", 0.0f, 100.0f, 0.0f, "%", 0));
    P_(floatParam("x2sync",  "Sync 2", 0.0f, 100.0f, 0.0f, "%", 0));
    P_(floatParam("x2fold",  "Fold 2", 0.0f, 100.0f, 0.0f, "%", 0));
    // OUTPUT AMP envelope: off by default (every existing sound unchanged); on, a VCA on the finished voice
    // (hidden from hosts since 1.2: AMP AMOUNT replaced it in 0.9, and loading turns On into Amount 100 % / Off, so hosts showed
    // "Off" with the envelope fully on - GitHub issue 1. It still works when an old project's automation sets it)
    { Param p = choiceParam("ampon", "Amp Env", { "Off", "On" }, 0); p.automatable = false; P_(p); }
    P_(floatParam("adly",    "Amp Delay", 0.0f, 2000.0f, 0.0f, "ms", 0, 0.45f));
    P_(floatParam("aatt",    "Amp Attack", 0.03f, 5000.0f, 0.16f, "ms", 2, 0.28f));
    P_(floatParam("adec",    "Amp Decay", 1.0f, 8000.0f, 600.0f, "ms", 0, 0.333f));
    P_(floatParam("asus",    "Amp Sustain", 0.0f, 100.0f, 100.0f, "%", 0));
    P_(floatParam("arel",    "Amp Release", 1.0f, 8000.0f, 300.0f, "ms", 0, 0.333f));
    P_(floatParam("avel",    "Amp Velocity", 0.0f, 100.0f, 0.0f, "%", 0));
    P_(floatParam("aamt",    "Amp Amount", 0.0f, 100.0f, 0.0f, "%", 0));   // (v0.9) the AMP ENV on switch is now this
    P_(floatParam("sendca",  "Cauldron Mix", 0.0f, 100.0f, 0.0f, "%", 0));   // (v0.9: an insert now, 100 % = only the cauldron)
    // (v0.9) EXCITER 1 GRAIN: Grainology-style grains on exciter 1's sound, before the resonator (mix 0 = off)
    P_(floatParam("grmix",   "Grain Mix", 0.0f, 100.0f, 0.0f, "%", 0));
    P_(floatParam("grpos",   "Grain Position", 0.0f, 100.0f, 0.0f, "%", 0));
    P_(floatParam("grscan",  "Grain Scan", -100.0f, 100.0f, 0.0f, "%/s", 0));
    P_(logParam  ("grsize",  "Grain Size", 5.0f, 400.0f, 60.0f, "ms", 0));
    P_(logParam  ("grdens",  "Grain Density", 1.0f, 200.0f, 30.0f, "/s", 0));
    P_(floatParam("grspread","Grain Spread", 0.0f, 100.0f, 20.0f, "%", 0));
    P_(floatParam("grpitch", "Grain Pitch", 0.0f, 12.0f, 0.0f, "st", 1));
    P_(choiceParam("grfrz",  "Grain Freeze", { "Off", "On" }, 1));
    // (v0.9) EXCITER 2 GRAIN: the same on exciter 2
    P_(floatParam("gr2mix",   "Grain 2 Mix", 0.0f, 100.0f, 0.0f, "%", 0));
    P_(floatParam("gr2pos",   "Grain 2 Position", 0.0f, 100.0f, 0.0f, "%", 0));
    P_(floatParam("gr2scan",  "Grain 2 Scan", -100.0f, 100.0f, 0.0f, "%/s", 0));
    P_(logParam  ("gr2size",  "Grain 2 Size", 5.0f, 400.0f, 60.0f, "ms", 0));
    P_(logParam  ("gr2dens",  "Grain 2 Density", 1.0f, 200.0f, 30.0f, "/s", 0));
    P_(floatParam("gr2spread","Grain 2 Spread", 0.0f, 100.0f, 20.0f, "%", 0));
    P_(floatParam("gr2pitch", "Grain 2 Pitch", 0.0f, 12.0f, 0.0f, "st", 1));
    P_(choiceParam("gr2frz",  "Grain 2 Freeze", { "Off", "On" }, 1));
    // (v1.0) BBD RESONATOR chip bench: chip model, NE570 compander, clock bleed
    const std::vector<std::string> chips(bbd::kChipNames, bbd::kChipNames + bbd::kNumChips);
    P_(choiceParam("bbdchip", "BBD Chip",    chips, 0));
    P_(floatParam ("bbdcomp", "Compander",   0.0f, 100.0f, 0.0f, "%", 0));
    P_(floatParam ("bbdbl",   "Clock Bleed", 0.0f, 100.0f, 0.0f, "%", 0));
    // (v1.0) quick-mute controls (append-only; defaults keep all existing presets bit-identical)
    P_(boolParam  ("ex1on",   "Exciter 1",   true));
    P_(boolParam  ("lmute",   "Lane Mute",   false));
    // (v1.0) per-lane cascaded tube preamp -> Baxandall 3-band EQ -> power amp / Edison bulb filament
    const std::vector<std::string> preTubes(excite::kPreTubeNames, excite::kPreTubeNames + excite::kNumPreTubes);
    const std::vector<std::string> ampTubes(excite::kAmpTubeNames, excite::kAmpTubeNames + excite::kNumAmpTubes);
    P_(choiceParam("pretube", "Pre Tube",    preTubes, 0));
    P_(floatParam ("predrv",  "Pre Drive",   0.0f, 100.0f, 0.0f, "%", 0));
    P_(floatParam ("tbass",   "Bass",       -12.0f, 12.0f, 0.0f, "dB", 1));
    P_(floatParam ("tmid",    "Mid",        -12.0f, 12.0f, 0.0f, "dB", 1));
    P_(floatParam ("ttreb",   "Treble",     -12.0f, 12.0f, 0.0f, "dB", 1));
    P_(choiceParam("amptube", "Amp Tube",    ampTubes, 0));
    P_(floatParam ("ampdrv",  "Amp Drive",   0.0f, 100.0f, 0.0f, "%", 0));
    P_(floatParam ("tpres",   "Presence",    0.0f, 100.0f, 0.0f, "%", 0));
    P_(floatParam ("tsag",    "Sag",         0.0f, 100.0f, 35.0f, "%", 0));
    // (v1.1, Eugene 2026-12-13: proper layout over v1.0 automation compatibility - states load by id)
    P_(floatParam ("stiff",   "Stiffness",   0.0f, 100.0f, 0.0f, "%", 0));   // 50 % = a piano's stretch, 100 % = 4x
    P_(floatParam ("bright",  "Brightness",  0.0f, 100.0f, 0.0f, "%", 0));
    P_(floatParam ("hammix",  "Hammer",      0.0f, 100.0f, 0.0f, "%", 0));   // 0 = exciter 1 as before, 100 = only the hammer
    P_(floatParam ("hamhard", "Hardness",    0.0f, 100.0f, 30.0f, "%", 0));  // felt .. wood .. steel
    P_(floatParam ("hammass", "Mass",        0.0f, 100.0f, 40.0f, "%", 0));  // mallet .. hammer .. press
    P_(floatParam ("hampos",  "Strike Pos",  2.0f, 50.0f, 12.5f, "%", 1));   // of the string from its end
    P_(floatParam ("hamthud", "Thud",        0.0f, 100.0f, 0.0f, "%", 0));
    P_(logParam   ("hamthz",  "Thud Pitch",  25.0f, 400.0f, 80.0f, "Hz", 0));
    // SAMPLE exciter (Eugene 2026-12-13): the FILE list is the sample folder's .wav files, read once (voice/sample_player.h)
    {
        std::vector<std::string> names;
        for (const auto& d : excite::sampleBank().s) names.push_back(d.name);
        if (names.empty()) names.push_back("(no samples)");
        for (int x = 0; x < 2; ++x)
        {
            const char* sid[] = { "smpmix", "smpfile", "smpstart", "smplen", "smpkey", "smptune" };
            const char* sid2[] = { "smp2mix", "smp2file", "smp2start", "smp2len", "smp2key", "smp2tune" };
            const char* nm[] = { "Sample Mix", "Sample File", "Sample Start", "Sample Length", "Sample Key", "Sample Tune" };
            const char* nm2[] = { "Sample 2 Mix", "Sample 2 File", "Sample 2 Start", "Sample 2 Length", "Sample 2 Key", "Sample 2 Tune" };
            const char* const* id = x ? sid2 : sid; const char* const* n = x ? nm2 : nm;
            P_(floatParam (id[0], n[0], 0.0f, 100.0f, 0.0f, "%", 0));      // 0 = the oscillator / noise, 100 = only the sample
            P_(choiceParam(id[1], n[1], names, 0));
            P_(floatParam (id[2], n[2], 0.0f, 100.0f, 0.0f, "%", 1));      // where in the file it starts
            P_(logParam   (id[3], n[3], 5.0f, 2000.0f, 80.0f, "ms", 0));   // the top = "Full" (to the end of the file)
            P_(floatParam (id[4], n[4], 0.0f, 100.0f, 100.0f, "%", 0));    // 0 = fixed pitch, 100 = follows the keys (C4 = as recorded)
            P_(floatParam (id[5], n[5], -24.0f, 24.0f, 0.0f, "st", 1));
        }
    }
    // (v1.2) HARMONICS: an FM reader on the resonator's ring, after the loop (0 = off; voice/harmonics.h)
    P_(floatParam ("harm",    "Harmonics",   0.0f, 100.0f, 0.0f, "%", 0));
    P_(choiceParam("harmrt",  "Harm Ratio",  std::vector<std::string>(excite::kHarmRatioNames, excite::kHarmRatioNames + excite::kNumHarmRatios), 1));
    // (v1.2) SPILL: a second body behind the loop: odd harmonics > bell > gong > bar (0 = off; voice/spill.h)
    P_(floatParam ("spill",   "Spill",       0.0f, 100.0f, 0.0f, "%", 0));
    P_(floatParam ("spillamt","Spill Level", 0.0f, 150.0f, 100.0f, "%", 0));    // how much of it is added ("spilllv" was the first SPILL's, in dB)
    // (v1.2) EXCITER 1 FM: a two-operator source with its own DEPTH and RATIO; PUNCH = the hit heard directly (33 % = as it
    // goes into the loop), not one loop trip later
    P_(floatParam ("fmmix",   "FM Mix",      0.0f, 100.0f, 0.0f, "%", 0));
    P_(floatParam ("fmpunch", "FM Punch",    0.0f, 100.0f, 33.0f, "%", 0));
    P_(floatParam ("fmdepth", "FM Depth",    0.0f, 100.0f, 60.0f, "%", 0));
    P_(choiceParam("fmratio", "FM Ratio",    std::vector<std::string>(excite::kHarmRatioNames, excite::kHarmRatioNames + excite::kNumHarmRatios), 1));
    // ENVELOPE 1 > FM. The default is flat (release at its top = "Hold": the FM stays while the note rings out)
    P_(floatParam("fmdly",   "FM Delay", 0.0f, 2000.0f, 0.0f, "ms", 0, 0.45f));
    P_(floatParam("fmatt",   "FM Attack", 0.03f, 5000.0f, 0.03f, "ms", 2, 0.28f));
    P_(floatParam("fmdec",   "FM Decay", 1.0f, 8000.0f, 300.0f, "ms", 0, 0.333f));
    P_(floatParam("fmsus",   "FM Sustain", 0.0f, 100.0f, 100.0f, "%", 0));
    P_(floatParam("fmrel",   "FM Release", 1.0f, 8000.0f, 8000.0f, "ms", 0, 0.333f));
    P_(floatParam("fmamt",   "FM Amount", 0.0f, 100.0f, 100.0f, "%", 0));
    // (v1.2) EXCITER 2: HAMMER, FM and ENVELOPE 2 > FM, as exciter 1's (Eugene 2026-12-26)
    P_(floatParam ("ham2mix", "Hammer 2",      0.0f, 100.0f, 0.0f, "%", 0));
    P_(floatParam ("ham2hard", "Hardness 2",    0.0f, 100.0f, 30.0f, "%", 0));
    P_(floatParam ("ham2mass", "Mass 2",        0.0f, 100.0f, 40.0f, "%", 0));
    P_(floatParam ("ham2pos", "Strike Pos 2",  2.0f, 50.0f, 12.5f, "%", 1));
    P_(floatParam ("ham2thud", "Thud 2",        0.0f, 100.0f, 0.0f, "%", 0));
    P_(logParam   ("ham2thz", "Thud Pitch 2",  25.0f, 400.0f, 80.0f, "Hz", 0));
    P_(floatParam ("fm2mix", "FM 2 Mix",      0.0f, 100.0f, 0.0f, "%", 0));
    P_(floatParam ("fm2punch", "FM 2 Punch",    0.0f, 100.0f, 33.0f, "%", 0));
    P_(floatParam ("fm2depth", "FM 2 Depth",    0.0f, 100.0f, 60.0f, "%", 0));
    P_(choiceParam("fm2ratio", "FM 2 Ratio",    std::vector<std::string>(excite::kHarmRatioNames, excite::kHarmRatioNames + excite::kNumHarmRatios), 1));
    P_(floatParam("fm2dly", "FM 2 Delay", 0.0f, 2000.0f, 0.0f, "ms", 0, 0.45f));
    P_(floatParam("fm2att", "FM 2 Attack", 0.03f, 5000.0f, 0.03f, "ms", 2, 0.28f));
    P_(floatParam("fm2dec", "FM 2 Decay", 1.0f, 8000.0f, 300.0f, "ms", 0, 0.333f));
    P_(floatParam("fm2sus", "FM 2 Sustain", 0.0f, 100.0f, 100.0f, "%", 0));
    P_(floatParam("fm2rel", "FM 2 Release", 1.0f, 8000.0f, 8000.0f, "ms", 0, 0.333f));
    P_(floatParam("fm2amt", "FM 2 Amount", 0.0f, 100.0f, 100.0f, "%", 0));
    // (v1.2) MPC skin pages: the page a MORE tab shows on the MPC screen (UI state only; tools/mpc_grid_mockup.py)
    P_(pageParam("pgexc", "Exc More Page", { "Osc", "Filter 1", "Filter 2", "Grain", "Hammer", "Sample", "FM 1", "FM 2" }));
    P_(pageParam("pgout", "Out More Page", { "Filter", "Voice" }));
    P_(pageParam("pgmod", "Routing Page",  { "1-4", "5-8", "9-12", "13-16" }));
    P_(pageParam("pgres", "Reson More Page", { "Tubes", "Chip Lab" }));
}
