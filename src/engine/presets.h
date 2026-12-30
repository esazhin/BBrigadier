// engine/presets.h - ExciteBBD: factory presets (Content/Presets/*.preset)
// Included by ExciteBBD.cpp after the class (one translation unit: the MPC build compiles src/*.cpp only).
// SPDX-License-Identifier: MIT
#pragma once

// a preset file's values in parameter order: defaults, then what the file says
inline std::vector<float> ExciteBBD::presetValues(const presetfile::Entry& e) const
{
    std::vector<float> v((size_t)kNumParams);
    for (int i = 0; i < kNumParams; ++i) v[(size_t)i] = param(i).def;
    for (const auto& kv : e.values)
        for (int i = 0; i < kNumParams; ++i)
            if (param(i).id == kv.first) { v[(size_t)i] = std::clamp(kv.second, param(i).min, param(i).max); break; }
    // SAMPLE FILE by name ("smpfile.name = Piano Hit C2"): the index alone moves when a .wav is added to the folder
    for (const auto& kv : e.texts)
        for (int j = 0; j < kNumSmpFileParams; ++j)
        {
            const int p = smpFileParam(j);
            if (kv.first != param(p).id + ".name") continue;
            const int i = sampleIndexOf(kv.second, v[(size_t)p]);
            if (i >= 0) v[(size_t)p] = (float)i;
        }
    // Some factory patches use different filters on the desktop. An optional
    // trim overrides only the initial Master value, never recalled host state.
    if constexpr (kHasModels)
        for (const auto& kv : e.values)
            if (kv.first == "master_hq")
                v[kMaster] = std::clamp(kv.second, param(kMaster).min, param(kMaster).max);
    return v;
}

// the sound as a preset file: every value that is not the default. The screen's and the install's own settings (skin pages, SKIN,
// QUALITY) stay out. Returns the number of values, -1 = could not write
inline int ExciteBBD::writePreset(const char* path, const std::string& name) const
{
    std::FILE* f = std::fopen(path, "w"); if (!f) return -1;
    std::fprintf(f, "# BBrigadier preset: \"id = value\" (plain values); anything not listed = default\nname = %s\n", name.c_str());
    int n = 0;
    for (int i = 0; i < numParams(); ++i)
    {
        const auto& p = param(i); const float v = get(i);
        if (isPageParam(i) || i == kQuality || i == kSkin) continue;
        if (std::fabs(v - p.def) > 1e-6f * (p.max - p.min)) { presetfile::write(f, p.id, v); ++n; }
    }
    for (int j = 0; j < kNumSmpFileParams; ++j)       // the SAMPLE FILE by name too, when one is in use
    {
        const int pf = smpFileParam(j), pm = pf - (kSmpFile - kSmpMix);
        const std::string nm = sampleNameAt(get(pf));
        if (!nm.empty() && (get(pm) > 0.0f || get(pf) != param(pf).def)) std::fprintf(f, "%s.name = %s\n", param(pf).id.c_str(), nm.c_str());
    }
    const bool bad = std::ferror(f) != 0;
    return std::fclose(f) != 0 || bad ? -1 : n;
}

// a preset that is not in the program list (a user's file). Main thread; the voices start afresh, as with setProgram
inline void ExciteBBD::loadPresetValues(const std::vector<float>& v)
{
    for (int i = 0; i < numParams() && i < (int)v.size(); ++i)
        if (!isPageParam(i) && i != kQuality && i != kSkin) set(i, v[(size_t)i]);
    stateLoadPending_.store(true, std::memory_order_release);
}

// are the settings no longer the preset's (the editor's "*")? What a preset does not carry (skin pages, SKIN, QUALITY) does not
// count, and the old AMP ENV switch On is Amp Amount 100 % (loading a project turns one into the other)
inline bool ExciteBBD::differsFrom(const std::vector<float>& preset) const
{
    if ((int)preset.size() < kNumParams) return false;
    for (int i = 0; i < kNumParams; ++i)
    {
        if (isPageParam(i) || i == kQuality || i == kSkin) continue;
        float a = getNormalised(i), b = param(i).toNormalised(preset[(size_t)i]);
        if (i < kLanes * kLaneParams)
        {
            const int k = i % kLaneParams, on = i - k + kAmpOn;
            if (k == kAmpOn) continue;
            if (k == kAmpAmt) { if (get(on) >= 0.5f) a = 1.0f; if (preset[(size_t)on] >= 0.5f) b = 1.0f; }
        }
        if (std::fabs(a - b) > 2e-5f) return true;
    }
    return false;
}

// Factory presets: text files read at load time (preset_file.h: <plugin folder>/Content/Presets, else
// ~/.local/share/BBrigadier/Presets). Change them without a rebuild; reload the plugin to see them. No files: "Init".
inline void ExciteBBD::addPrograms()
{
    std::vector<float> def((size_t)kNumParams);
    for (int i = 0; i < kNumParams; ++i) def[(size_t)i] = param(i).def;
    const std::string dir = presetfile::findFolder(mpc::pluginFolder());
    std::vector<std::string> files;
    if (!dir.empty()) presetfile::listFiles(dir, files);
    for (const std::string& path : files)
    {
        presetfile::Entry e;
        if (!presetfile::parse(path, e)) continue;
#ifndef EXCITEBBD_DESKTOP
        if (!e.mpc) continue;   // (Eugene 2026-12-15: no Drum Resonator - Ext In on the MPC)
#endif
        addProgram(e.name.c_str(), presetValues(e));
    }
    if (numProgramsLoaded() == 0) addProgram("Init", def);
}
