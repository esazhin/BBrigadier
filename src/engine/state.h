// engine/state.h - ExciteBBD: state versions (older projects / presets converted on load)
// Included by ExciteBBD.cpp after the class (one translation unit: the MPC build compiles src/*.cpp only).
// SPDX-License-Identifier: MIT
#pragma once

inline void ExciteBBD::endStateLoad()
{
    if (stateVer_ < 1)
        for (int l = 0; l < kLanes; ++l)
            for (int k : { (int)kEnvAttack, (int)kEnv2Attack, (int)fp(0, excite::kFAtt), (int)fp(1, excite::kFAtt), (int)fp(2, excite::kFAtt), (int)kAmpAttack })
                set(laneIndex(l, k), get(laneIndex(l, k)) * kOldAttack);
    for (int l = 0; l < kLanes; ++l)   // (v0.9) AMP ENV On (the switch, now off screen) -> AMP AMOUNT 100 %
        if (get(laneIndex(l, kAmpOn)) >= 0.5f) { set(laneIndex(l, kAmpAmt), 100.0f); set(laneIndex(l, kAmpOn), 0.0f); }
    stateVer_ = 1;
}
