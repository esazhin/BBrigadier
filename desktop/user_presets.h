// user_presets.h - the user's own presets (v1.2, asked for by a user): saved from the editor's SAVE button into a folder outside
// the plugin, so an update never touches them, and listed after the factory ones.
//
// Folder: $BBRIGADIER_USER_PRESETS, else ~/.local/share/BBrigadier/User Presets (Linux: $XDG_DATA_HOME first) or
// %APPDATA%\BBrigadier\User Presets (Windows). The files are the factory format (src/preset_file.h): a file dropped in there shows
// up when the list is next opened. Desktop only.
//
// They are NOT in the host's PRESET parameter: its range is the number of factory presets, and hosts store automation as a share
// of that range, so a preset saved today would move every PRESET change in older projects.
//
// Called from the editor's thread and the main thread: everything is behind one mutex. Never from the audio thread.
// SPDX-License-Identifier: MIT
#pragma once
#include <mutex>
#include <string>
#include <vector>
#include <cstdio>
#include <cstdlib>

class UserPresets
{
public:
    enum Result { kSaved, kExists, kBadName, kFailed };
    struct Item { std::string name, path; };

    static std::string folder()
    {
        auto env = [](const char* n) { const char* v = std::getenv(n); return std::string(v ? v : ""); };
        if (const std::string o = env("BBRIGADIER_USER_PRESETS"); !o.empty()) return o;
#ifdef _WIN32
        const std::string a = env("APPDATA");
        return a.empty() ? a : a + "\\BBrigadier\\User Presets";
#else
        std::string d = env("XDG_DATA_HOME");
        if (d.empty()) { d = env("HOME"); if (d.empty()) return d; d += "/.local/share"; }
        return d + "/BBrigadier/User Presets";
#endif
    }

    void scan()
    {
        std::vector<std::string> files; std::vector<Item> items;
        const std::string dir = folder();
        if (!dir.empty()) presetfile::listFiles(dir, files);
        for (const std::string& f : files) { presetfile::Entry e; if (presetfile::parse(f, e)) items.push_back({ e.name, f }); }
        std::lock_guard<std::mutex> l(mx_); items_ = std::move(items);
    }
    int count() const { std::lock_guard<std::mutex> l(mx_); return (int)items_.size(); }
    Item item(int i) const { std::lock_guard<std::mutex> l(mx_); return i >= 0 && i < (int)items_.size() ? items_[(size_t)i] : Item{}; }

    // the user preset in use (none: a factory one is). It keeps its name when its file has gone
    Item current() const { std::lock_guard<std::mutex> l(mx_); return cur_; }
    void setCurrent(const Item& i) { std::lock_guard<std::mutex> l(mx_); cur_ = i; ref_.clear(); }
    void clear() { setCurrent({}); }
    int currentIndex() const
    {
        std::lock_guard<std::mutex> l(mx_);
        for (size_t i = 0; i < items_.size() && !cur_.path.empty(); ++i) if (items_[i].path == cur_.path) return (int)i;
        return -1;
    }
    // (a project knows it by name)
    void selectByName(const std::string& n)
    {
        std::lock_guard<std::mutex> l(mx_); cur_ = { n, "" }; ref_.clear();
        for (const Item& i : items_) if (i.name == n) { cur_ = i; return; }
    }

    // have the settings moved away from the preset in use? (program: the factory one, when no user preset is.) The preset's own values
    // are the measure, so turning a knob back, or saving, ends it, and a reopened project knows it too
    bool modified(const ExciteBBD& e, int program)
    {
        std::lock_guard<std::mutex> l(mx_);
        if (cur_.name.empty())
        {
            if (refProgram_ != program || ref_.empty()) { ref_ = e.programValues(program); refProgram_ = program; }
        }
        else if (ref_.empty())
        {
            presetfile::Entry en;
            if (cur_.path.empty() || !presetfile::parse(cur_.path, en)) return false;   // (its file has gone: nothing to compare with)
            ref_ = e.presetValues(en);
        }
        return e.differsFrom(ref_);
    }

    static constexpr size_t kMaxName = 40;
    // printable ASCII; '#' would start a comment in the file
    static bool nameChar(int c) { return c >= 32 && c < 127 && c != '#'; }
    static std::string cleanName(const std::string& s)
    {
        std::string o; for (unsigned char c : s) if (nameChar(c) && o.size() < kMaxName) o += (char)c;
        return presetfile::trim(o);
    }

    Result save(ExciteBBD& e, const std::string& wanted, bool replace)
    {
        const std::string name = cleanName(wanted), dir = folder();
        if (name.empty()) return kBadName;
        if (dir.empty() || !makeFolders(dir)) return kFailed;
        // (the path as presetfile::listFiles writes it)
        const std::string file = dir + "/" + fileName(name) + ".preset", tmp = dir + "/.saving";
        if (!replace) if (std::FILE* f = std::fopen(file.c_str(), "rb")) { std::fclose(f); return kExists; }
        // a new file, then a rename: a full disk never costs the old preset
        if (e.writePreset(tmp.c_str(), name) < 0 || !moveOver(tmp, file)) { std::remove(tmp.c_str()); return kFailed; }
        scan();
        setCurrent({ name, file });
        return kSaved;
    }

    // a name that is free: "Cello" -> "Cello 2", "Cello 3" ... (a user preset in use keeps its own: saving again replaces it, after a question)
    std::string suggest(const std::string& shown) const
    {
        const std::string cur = current().name;
        if (!cur.empty()) return cur;
        std::lock_guard<std::mutex> l(mx_);
        for (int n = 2; n < 1000; ++n)
        {
            const std::string tail = " " + std::to_string(n), s = cleanName(shown.substr(0, kMaxName - tail.size()) + tail);
            bool used = false; for (const Item& i : items_) used |= i.name == s;
            if (!used) return s;
        }
        return cleanName(shown);
    }

private:
#ifdef _WIN32
    static bool makeFolders(const std::string& d)
    {
        for (size_t p = d.find_first_of("\\/", 3); ; p = d.find_first_of("\\/", p + 1))
        {
            CreateDirectoryA(d.substr(0, p).c_str(), nullptr);
            if (p == std::string::npos) break;
        }
        const DWORD a = GetFileAttributesA(d.c_str());
        return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
    }
    static bool moveOver(const std::string& a, const std::string& b) { return MoveFileExA(a.c_str(), b.c_str(), MOVEFILE_REPLACE_EXISTING) != 0; }
#else
    static bool makeFolders(const std::string& d)
    {
        for (size_t p = d.find('/', 1); ; p = d.find('/', p + 1))
        {
            ::mkdir(d.substr(0, p).c_str(), 0755);
            if (p == std::string::npos) break;
        }
        struct stat st; return stat(d.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
    }
    static bool moveOver(const std::string& a, const std::string& b) { return std::rename(a.c_str(), b.c_str()) == 0; }
#endif
    // a file name both systems take
    static std::string fileName(const std::string& name)
    {
        std::string s = name;
        for (char& c : s) if (!std::isalnum((unsigned char)c) && !std::strchr(" -_()+',&", c)) c = '_';
        std::string up; for (char c : s.substr(0, s.find(' '))) up += (char)std::toupper((unsigned char)c);
        const bool dev = up == "CON" || up == "PRN" || up == "AUX" || up == "NUL" || (up.size() == 4 && (up.rfind("COM", 0) == 0 || up.rfind("LPT", 0) == 0));
        return dev ? "_" + s : s;
    }

    mutable std::mutex mx_;
    std::vector<Item> items_;
    Item cur_;
    std::vector<float> ref_;                  // the preset in use, as saved (empty: read it when asked)
    int refProgram_ = -1;
};
