// engine/state.h - ExciteBBD: state versions (older projects / presets converted on load)
// Included by ExciteBBD.cpp after the class (one translation unit: the MPC build compiles src/*.cpp only).
// SPDX-License-Identifier: MIT
#pragma once

inline std::string ExciteBBD::sampleNameAt(float index)
{
    const auto& bank = excite::sampleBank().s;
    const int i = (int)std::lround(index);
    return i >= 0 && i < (int)bank.size() ? bank[(size_t)i].name : std::string();
}
// the bank index of a sample name: the current index if it already has that name (two files may share a shown name),
// else the first with it; -1 = not in this install's bank
inline int ExciteBBD::sampleIndexOf(const std::string& name, float current)
{
    if (name.empty()) return -1;
    if (sampleNameAt(current) == name) return (int)std::lround(current);
    const auto& bank = excite::sampleBank().s;
    for (size_t i = 0; i < bank.size(); ++i) if (bank[i].name == name) return (int)i;
    return -1;
}

// "EBX", version, then (v2) per SAMPLE FILE parameter: a length byte + the name (empty: no sample in the bank)
inline void ExciteBBD::saveExtraState(std::vector<uint8_t>& out)
{
    out = { 'E', 'B', 'X', 2 };
    for (int j = 0; j < kNumSmpFileParams; ++j)
    {
        const std::string n = sampleNameAt(get(smpFileParam(j)));
        const size_t len = std::min<size_t>(n.size(), 255);
        out.push_back((uint8_t)len);
        out.insert(out.end(), n.begin(), n.begin() + (std::ptrdiff_t)len);
    }
}
// (UI thread, after the parameters: a name found in the bank moves its FILE parameter to it; else the index stays)
inline void ExciteBBD::loadExtraState(const uint8_t* d, size_t n)
{
    convertAmpSwitch();                                        // (here too: the MPC's chunk path calls no endStateLoad(), GitHub issue 3)
    if (n < 4 || d[0] != 'E' || d[1] != 'B' || d[2] != 'X') return;
    stateVer_ = d[3];
    size_t pos = 4;
    for (int j = 0; j < kNumSmpFileParams && stateVer_ >= 2 && pos < n; ++j)
    {
        const size_t len = d[pos++];
        if (pos + len > n) break;
        const std::string name(reinterpret_cast<const char*>(d + pos), len); pos += len;
        const int p = smpFileParam(j), i = sampleIndexOf(name, get(p));
        if (i >= 0 && i != (int)std::lround(get(p))) set(p, (float)i);
    }
}

// (v0.9) AMP ENV On (the old switch, hidden from hosts) -> AMP AMOUNT 100 % / Off. Permanent: never remove it
inline void ExciteBBD::convertAmpSwitch()
{
    for (int l = 0; l < kLanes; ++l)
        if (get(laneIndex(l, kAmpOn)) >= 0.5f) { set(laneIndex(l, kAmpAmt), 100.0f); set(laneIndex(l, kAmpOn), 0.0f); }
}
inline void ExciteBBD::endStateLoad()
{
    if (stateVer_ < 1)
        for (int l = 0; l < kLanes; ++l)
            for (int k : { (int)kEnvAttack, (int)kEnv2Attack, (int)fp(0, excite::kFAtt), (int)fp(1, excite::kFAtt), (int)fp(2, excite::kFAtt), (int)kAmpAttack })
                set(laneIndex(l, k), get(laneIndex(l, k)) * kOldAttack);
    convertAmpSwitch();
    stateVer_ = 1;
}
