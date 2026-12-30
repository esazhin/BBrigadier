// preset_file.h - factory presets as text files, read when the plugin loads (no rebuild to change them).
//
// Where: <plugin folder>/Content/Presets (the MPC folder; build.py copies the project's Content/ there), else
// ~/.local/share/BBrigadier/Presets (desktop; the CLAP is copied loose into ~/.clap). A folder may hold sub-folders
// (categories later); files load in path order, so "01 Init Pluck.preset" sorts first.
//
// File: one "id = value" per line, plain values (as the knob shows), ids from the parameter list (lane B = "b_" + id).
// A parameter not listed keeps its default, so presets survive appended parameters. "name = ..." sets the shown name
// (else the file name without its number). '#' starts a comment. Unknown ids are skipped. "mpc = off" leaves it out of
// the MPC build (an MPC instrument gets no audio input: Ext In presets). "<id>.name = text" is a
// text value (the SAMPLE FILE's name: it wins over the index, which moves when the folder changes).
//
// NOT realtime: file I/O and allocation. Never from the audio thread.
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <charconv>
#include <string>
#include <vector>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

namespace presetfile {

struct Entry { std::string name; bool mpc = true; std::vector<std::pair<std::string, float>> values; std::vector<std::pair<std::string, std::string>> texts; };

inline std::string trim(const std::string& s)
{
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

// "07 Cello.preset" -> "Cello"
inline std::string nameFromFile(const std::string& path)
{
    const size_t sep = path.find_last_of("/\\");
    std::string f = sep == std::string::npos ? path : path.substr(sep + 1);
    const size_t dot = f.rfind('.'); if (dot != std::string::npos) f.erase(dot);
    size_t i = 0; while (i < f.size() && f[i] >= '0' && f[i] <= '9') ++i;
    if (i > 0 && i < f.size() && (f[i] == ' ' || f[i] == '_' || f[i] == '-')) f.erase(0, i + 1);
    return trim(f);
}

// numbers with a point whatever the host's locale says: strtof reads "0.5" as 0 (and printf writes "0,5") under a comma locale
inline bool number(const std::string& s, float& v)
{
#if defined(__cpp_lib_to_chars) && __cpp_lib_to_chars >= 201611L
    const char* a = s.c_str(); if (*a == '+') ++a;
    return std::from_chars(a, s.c_str() + s.size(), v).ec == std::errc();
#else
    char* end = nullptr; v = std::strtof(s.c_str(), &end); return end != s.c_str();
#endif
}

inline bool parse(const std::string& path, Entry& out)
{
    std::FILE* f = std::fopen(path.c_str(), "rb"); if (!f) return false;
    out = Entry(); out.name = nameFromFile(path);
    char line[512];
    while (std::fgets(line, sizeof line, f))
    {
        std::string s = line;
        {   // ('#' starts a comment - except in a "<id>.name" text: a sample may be called "Bell F#4")
            const size_t e0 = s.find('='), hash = s.find('#');
            const bool text = e0 != std::string::npos && (hash == std::string::npos || hash > e0) && e0 >= 5 && trim(s.substr(0, e0)).size() > 5
                              && trim(s.substr(0, e0)).compare(trim(s.substr(0, e0)).size() - 5, 5, ".name") == 0;
            if (!text && hash != std::string::npos) s.erase(hash);
        }
        const size_t eq = s.find('='); if (eq == std::string::npos) continue;
        const std::string key = trim(s.substr(0, eq)), val = trim(s.substr(eq + 1));
        if (key.empty() || val.empty()) continue;
        if (key == "name") { out.name = val; continue; }
        if (key == "mpc") { out.mpc = !(val == "off" || val == "0"); continue; }   // "mpc = off": not in the MPC build
        if (key.size() > 5 && key.compare(key.size() - 5, 5, ".name") == 0) { out.texts.emplace_back(key, val); continue; }
        float v = 0.0f; if (number(val, v)) out.values.emplace_back(key, v);
    }
    std::fclose(f);
    return true;
}

// file name ends with ext, case ignored (".wav" also finds ".WAV")
inline bool hasExt(const std::string& n, const char* ext)
{
    const size_t k = std::strlen(ext);
    if (n.size() <= k) return false;
    for (size_t i = 0; i < k; ++i)
        if (std::tolower((unsigned char)n[n.size() - k + i]) != std::tolower((unsigned char)ext[i])) return false;
    return true;
}

inline void listFiles(const std::string& dir, std::vector<std::string>& out, int depth = 0, const char* ext = ".preset")
{
#ifdef _WIN32
    WIN32_FIND_DATAA fd;
    const std::string pat = dir + "/*";
    HANDLE h = FindFirstFileA(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    std::vector<std::pair<std::string, bool>> entries;
    do
    {
        if (fd.cFileName[0] == '.') continue;
        entries.emplace_back(fd.cFileName, (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    std::sort(entries.begin(), entries.end());
    for (const auto& [n, isDir] : entries)
    {
        const std::string p = dir + "/" + n;
        if (isDir) { if (depth < 3) listFiles(p, out, depth + 1, ext); }
        else if (hasExt(n, ext)) out.push_back(p);
    }
#else
    DIR* d = opendir(dir.c_str()); if (!d) return;
    std::vector<std::string> names;
    while (dirent* e = readdir(d)) if (e->d_name[0] != '.') names.push_back(e->d_name);
    closedir(d);
    std::sort(names.begin(), names.end());
    for (const std::string& n : names)
    {
        const std::string p = dir + "/" + n; struct stat st;
        if (stat(p.c_str(), &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) { if (depth < 3) listFiles(p, out, depth + 1, ext); }
        else if (hasExt(n, ext)) out.push_back(p);
    }
#endif
}

// the first folder that holds at least one preset file
inline std::string findFolder(const std::string& pluginFolder)
{
    std::vector<std::string> tries;
    if (const char* env = std::getenv("BBRIGADIER_PRESETS")) if (env[0]) tries.push_back(env);
    if (!pluginFolder.empty())
    {
        tries.push_back(pluginFolder + "/Content/Presets");
        // VST3 bundle layout: BBrigadier.vst3/Contents/<arch>-<os>/BBrigadier.vst3 -> ../Resources/Content/Presets
        tries.push_back(pluginFolder + "/../Resources/Content/Presets");
        tries.push_back(pluginFolder + "/../Resources/Presets");
    }
#ifdef _WIN32
    if (const char* ad = std::getenv("APPDATA")) if (ad[0]) tries.push_back(std::string(ad) + "/BBrigadier/Presets");
    if (const char* lad = std::getenv("LOCALAPPDATA")) if (lad[0]) tries.push_back(std::string(lad) + "/BBrigadier/Presets");
#else
    if (const char* x = std::getenv("XDG_DATA_HOME")) if (x[0]) tries.push_back(std::string(x) + "/BBrigadier/Presets");
    if (const char* h = std::getenv("HOME")) if (h[0]) tries.push_back(std::string(h) + "/.local/share/BBrigadier/Presets");
#endif
    for (const std::string& t : tries) { std::vector<std::string> f; listFiles(t, f); if (!f.empty()) return t; }
    return std::string();
}

// SAMPLE EXCITER files (.wav): <plugin folder>/Content/Samples (MPC / VST3 Resources), $BBRIGADIER_SAMPLES, beside the
// preset folder (../Samples: the ~/.local/share symlink resolves to the project's Content/), ~/.local/share/BBrigadier/Samples
inline std::string findSampleFolder(const std::string& pluginFolder)
{
    std::vector<std::string> tries;
    if (const char* env = std::getenv("BBRIGADIER_SAMPLES")) if (env[0]) tries.push_back(env);
    if (!pluginFolder.empty())
    {
        tries.push_back(pluginFolder + "/Content/Samples");
        tries.push_back(pluginFolder + "/../Resources/Content/Samples");
    }
    const std::string pre = findFolder(pluginFolder);
    if (!pre.empty()) tries.push_back(pre + "/../Samples");
#ifdef _WIN32
    if (const char* ad = std::getenv("APPDATA")) if (ad[0]) tries.push_back(std::string(ad) + "/BBrigadier/Samples");
#else
    if (const char* h = std::getenv("HOME")) if (h[0]) tries.push_back(std::string(h) + "/.local/share/BBrigadier/Samples");
#endif
    for (const std::string& t : tries) { std::vector<std::string> f; listFiles(t, f, 0, ".wav"); if (!f.empty()) return t; }
    return std::string();
}

// value text that reads back as the same float
inline void write(std::FILE* f, const std::string& id, float v)
{
    char b[48]; std::snprintf(b, sizeof b, "%.9g", (double)v);
    for (char& c : b) if (c == ',') c = '.';
    std::fprintf(f, "%s = %s\n", id.c_str(), b);
}

} // namespace presetfile
