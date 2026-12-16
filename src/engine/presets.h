// engine/presets.h - ExciteBBD: factory presets (Content/Presets/*.preset)
// Included by ExciteBBD.cpp after the class (one translation unit: the MPC build compiles src/*.cpp only).
// SPDX-License-Identifier: MIT
#pragma once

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
        std::vector<float> v = def;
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
        addProgram(e.name.c_str(), std::move(v));
    }
    if (numProgramsLoaded() == 0) addProgram("Init", def);
}
