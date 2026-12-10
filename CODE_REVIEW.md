# ExciteBBD Deep Code Review (Embedded / ARM Audio / AKAI MPC Target)

**Date:** 2026-12-08  
**Target Hardware:** AKAI MPC Live 3 (RK3588: Cortex-A76/A55) and siblings — MPC Live / Live II / One / X / Force (RK3288: 32-bit ARMv7 Cortex-A17) and MPC One+ / Key 37 / Key 61 / X SE (RK3568: in-order ARMv8 Cortex-A55).  
**Host Benchmark Machine:** AMD Ryzen 9 5950X (4.9 GHz, 32 KiB L1d / 512 KiB L2 / 32 MiB L3), GCC 16.2.1.

## Executive Summary

The **DSP engineering and musical design are genuinely strong**: the Holters–Parker BBD resonator loop tunes to **0.15 ct mean / 0.30 ct worst** across 6 octaves, the 4× polyBLEP wavefolder order-of-operations is right, in-place chunking (`kChunk = 256`) is safe by design, and the v0.5–v0.7 feature architecture is coherent.

However, **running on a 4.9 GHz Ryzen 9 5950X is masking severe embedded performance, cache, and real-time problems** that will cause xruns/dropouts on MPC hardware, alongside several real DSP/state bugs and major blind spots in the test suite.

---

## 1. Critical Performance & Hardware/Cache Issues (MPC Blockers)

### 1.1 Current CPU Budget Will Drop Out on MPC Hardware

Measured on Ryzen 9 5950X (`tools/build/render bench`, `poly`, `dlbench`, `modbench`, `wavebench`):
- `16 voices, 2048 stages, C4 chord`: **46.8% of one core**
- `16 voices, 1024 stages, C4 chord`: **26.2% of one core**
- `BBD Pad chord (factory preset, 16 voices)`: **29.3% (no mod) / 30.8% (4 routings/lane) of one core**
- `16 voices × 2 exciters, held, warp/sync/fold 30%, C4 chord`: **38.4% of one core**
- `Delay Pitch Ramp (+0.5 st, 375 ms)`: **3.0% of one core**

Hardware scaling reality check:
- **MPC Live 3 (Cortex-A76 @ ~2.4 GHz)**: ~2.5–3.5× slower single-core FP → `BBD Pad` = **75–105%**, 2048-stage chord = **120–160%** of one core.
- **MPC One+ / Key 37 / Key 61 (in-order Cortex-A55 @ ~1.8 GHz)** and **MPC Live II / One / X (32-bit Cortex-A17 @ ~1.8 GHz)**: **6–10× slower** → `BBD Pad` = **180–300%** of one core.
- At C4 (261.6 Hz) with 2048 stages at 48 kHz, the clock is `2 × 2048 × 261.6 / 48000 = 22.3 ticks/sample`, which is **already below MPC's `kMaxClock = 48.0`** (`src/voice.h:535-540`). Lowering `kMaxClock` only caps very high notes and does nothing for mid-register chords.

### 1.2 ~1.4 MB of Duplicated Constant Tables Thrashing ARM L1/L2 Cache

Measured struct and heap sizes of one `ExciteBBD` instance:
- `sizeof(ExciteBBD)` = **1,088,120 bytes (1.09 MB)** inline + **~885 KB** heap in 72 `std::vector`s ≈ **2.0 MB per instance**.
- `sizeof(bbd::Line)` = **40,016 bytes** inline + **36,864 bytes** heap = **77 KB per line**, instantiated **24 times** (16 voices + 2 chorus + 2 delay + 4 shifter):
  - `sizeof(excite::Voice)` = 42,616 B
  - `sizeof(excite::BbdChorus)` = 80,088 B
  - `sizeof(excite::BbdShifter)` = 80,112 B
  - `sizeof(excite::BbdDelay)` = 240,880 B

Root causes inside `src/bbd.h`:
1. **`double pd_[2401]` + `double mag_[2401]` (`src/bbd.h:237-254`) = 38.4 KB × 24 = 922 KB**: Computed from the **continuous-time analog** transfer functions `specIn_->transfer(hz) * specOut_->transfer(hz)` — they do **not even depend on sample rate `fs_`**. Yet `prepare()` recomputes `buildPhaseTable()` 24 times (48,020 complex transfer evaluations) and stores 24 identical copies, even in `BbdChorus`, `BbdDelay`, and `BbdShifter`, which **never call `filterPhaseDelay()` or `filterGain()`**.
2. **`FilterCoef::G` (`fin_` and `fout_`, `src/bbd.h:52-75`) = 20.5 KB × 24 = 491 KB**: 48 separate heap allocations, all identical for a given `fs_`. `prepare()` executes **30,720 `std::pow(complex)` calls** to compute the exact same table 24 times (causing load/sample-rate-change stalls on ARM).
3. **`tapMem_[12][5]`, `tapOld_[12]`, `tapSt_[12]` (`src/bbd.h:264-266`) = 1.1 KB**: Present in all 24 lines even though only `BbdDelay::line_[2]` uses taps.
4. **`mem_.assign(kMaxStages, 0.0f)` (`src/bbd.h:98`) = 16 KB**: Allocated to 4096 stages everywhere, even for `BbdChorus` (uses 256 = 1 KB, 16× waste) and `Voice`/`BbdShifter` (max 2048 = 8 KB, 2× waste).

**Impact on ARM**: With 32 KiB L1d and 256–512 KiB L2, iterating 16 voices streams **>1 MB of identical read-only tables** through cache on every 64-sample audio block.

**Fix**:
- Share one immutable per-sample-rate `BbdTables` object across all lines (in `float`, conjugate-reduced → **~7 KB total**, fits completely inside L1d).
- Template `bbd::Line<MaxStages, MaxTaps>` (fixed inline storage, zero `std::vector` heap allocations, right-sized per caller).
- Separate the analog phase/magnitude table into a static/shared constant table used only by `Voice`.

### 1.3 `bbd::Line::run()` Does ~3–5× Too Much Work in the Hottest Inner Loop

In `src/bbd.h:41-45` and `src/bbd.h:178-235`:
- **Complex conjugate symmetry is ignored**: `j60::Pin/Rin` and `Pout/Rout` consist of **1 real pole + 2 complex conjugate pairs** (`P[2] = conj(P[1])`, `P[4] = conj(P[3])`). Because audio is real, `Xin_[2] = conj(Xin_[1])` and `Xin_[4] = conj(Xin_[3])`. Computing all 5 as full `std::complex<double>` performs **2.5× redundant math** and computes imaginary parts of the output that are discarded via `.real()`. Reducing to `1 real + 2 complex` (5 scalars instead of 10) cuts table size in half and tick FLOPs by ~3×.
- **`double` complex hurts 32-bit ARMv7 (Cortex-A17) and blocks NEON SIMD**: All Juno-60 poles satisfy `|P| ∈ [0.025, 0.58]` at 44.1/48 kHz (well inside the unit circle). Single-precision `float` is unconditionally stable with >130 dB dynamic range, shrinks table rows from 80 B to 20 B, and packs the 2 complex poles `{re1, im1, re2, im2}` directly into **one 128-bit `float32x4_t` NEON register**.
- **Per-tick inner loop overhead (`for (int t = 0; t < ticks; ++t)`)**:
  - `ptick_` strictly alternates even/odd every tick, yet `if ((ptick_ & 1u) == 0)` branches every tick (expensive on in-order Cortex-A55). Unrolling write/read pairs eliminates the branch.
  - `interpolate()` computes `std::min` clamps on `r1`, `r2` every tick; padding the table with 1 guard row and precomputing `(G[i], G[i+1] - G[i])` removes clamps and turns lerp into a single FMA.
  - `imem_ = imem_ + 1 < ns_ ? imem_ + 1 : 0` can use `(imem_ + 1) & mask_` for all power-of-2 stage counts (all voices, chorus, shifter, echo, slap).
- **Duplicate reconstruction filter on the last tap in `BbdDelay::multiTap()`**: The last tap has `pos[n-1] == 1.0f` (`tapSt_[n-1] == ns_`), which reads `imem_` — the **exact same bucket** as `tickTaps()`'s return value `e` (`src/bbd.h:206-219`, `src/fx.h:401-412`), running the 5-pole reconstruction filter twice on identical samples.

### 1.4 `Voice::control()` Calls Millions of Transcendentals/Sec

`Voice::control()` (`src/voice.h:803-938`) runs every 16 samples (**3,000 Hz/voice = 48,000 Hz across 16 voices**) and executes **30–70 transcendentals (`exp`, `pow`, `log`, `tan`, `sin`, `cos`, `atan2`, `sqrt`) per call**, mostly redundantly:
1. **Modulation rebuild explosion (`src/voice.h:814-835`)**: With even **one** routing active (e.g., `LFO 1 -> Cutoff 1`), every 16 samples it `memcpy`s 696 bytes, runs `fillLane()` across all 174 parameters, and calls `envPan(mod_)`, which executes **18 `std::exp()`** (6 `DADSR::set()` × 3 `exp` each) + `equalPowerPan` (`sin`/`cos`) + `dbToGain` (`pow`) + `keyGain` (`sin`/`cos`) — even when zero envelope, pan, or level parameters are routed.
   - *Fix*: Precompute a target-group bitmask in `ModPlan`, patch only targeted fields from `base`, and cache `DADSR` parameters so unchanged envelopes skip `std::exp()`.
2. **Sample-rate constants recomputed every 16 samples (`src/voice.h:856-857`)**: `aw`, `aj`, and `jScale` (2 `std::exp` + 1 `std::sqrt`) depend **only on `sr_`** and belong in `prepare()`.
3. **`VoiceFilter::update()` × 3 (`src/voice.h:419-447`)**:
   - In pure Lowpass (`mode == 0`), it still calls `std::pow(10.0f, 1.0f) * std::pow(fc, 0.0f)` every 16 samples, runs `lo_.set(10 Hz, 0)` (`tan`), and runs a 10 Hz HPF per sample.
   - `svfResonance()` calls `std::pow(80, r)` + `std::sqrt` twice even when `r == 0`.
   - `comp_` calls nested `std::pow(0.7071f / (0.5f * std::pow(80.0f, f.res)), 0.3f)`, which is algebraically identical to `1.10957f * std::exp2(-1.89658f * f.res)`.
   - Zero dirty-checking: static filter settings recompute all `pow`/`tan`/`sqrt` 3,000 times/sec.
4. **Loop compensation & `BiquadCoeffs::peak` (`src/voice.h:887-935`)**:
   - Uses `std::exp(std::complex<double>(0, -w))` + 2 complex divisions for a 1-pole LP/HP whose magnitude and phase are trivial real trig (`atan2(al*sin(w), 1 - al*cos(w))`).
   - FB TRACK runs up to **8 double `log`/`pow`/`exp`** calls with no fast path for the two most common values (`fbTrack == 0` → bypass `eqFb_` per sample; `fbTrack == 1` → `eqGiveBack = 1`, `gNow = exp2(log2(fb) * kRefHz / f0)`).
   - Line 925 computes `-20.0 * std::log10(loss) * eqGiveBack` only for `BiquadCoeffs::peak()` (`../Sixteen04/sdk/framework/dsp/biquad.h:59-64`) to immediately undo it via `std::pow(10.0f, gainDb / 40.0f)` AND recompute `cos(w)`/`sin(w)` for the exact same `w` computed 38 lines earlier.
   - `REL DAMP` runs 3 double `std::pow(10.0, ...)` calls every 16 samples during release; `t60` and `muteK_` only depend on `s.relDamp`.
5. **Per-sample unnecessary work in `Voice::sample()` / `render()`**:
   - `HEAT` (`src/voice.h:973-975`): computes `std::sqrt(d)`, `fastTanh(bias)`, and `/ std::sqrt(d)` **every sample** instead of in `control()`.
   - Steal fade/rise (`src/voice.h:726`, `src/voice.h:741`): calls `std::cos()` **every sample** (replace with a 2-mul quadrature recurrence or cubic smoothstep `3t² - 2t³`).
   - `/ drive_` division per sample (`src/voice.h:990`) → precompute `invDrive_` in `control()`.

### 1.5 `BbdShifter::update()` Runs 384,000 `double sin/cos` Calls/Sec for a Closed-Form Integral

In `src/fx.h:107-151`:
- `BbdShifter::update()` runs every 16 samples on **both** L and R channels (`6,000 calls/sec`) even when `semiNow_ == semiWant_`.
- Lines 148–150 execute a **64-iteration Riemann sum calling `std::sin()`/`std::cos()`** to compute `mean_`. Because `window(p)` is symmetric around `p_c = 0.5 * (1.0 + d_)` and `tauAt(p)` is linear in `p`, the integral has an **exact analytical closed form**:
  ```cpp
  mean_ = tauAt(0.5 * (1.0 + d_)) * kt;
  ```
- `shift_[0]` and `shift_[1]` also compute identical `ph_`, `window(p)`, and `clock` separately on both channels.
- `BbdDelay::process()` runs:
  - 6–10 identical `SVF::set()` (`std::tan`) calls every 32 samples (`src/fx.h:266-272`) when all 6–10 SVFs share the same `(fc, 0.3f)` coefficients.
  - `std::log10()` + `dbToGain()` (`std::pow`) **every sample** when Duck > 0 (`src/fx.h:310-311`).
  - `std::sin()` in `double` every sample even when `mod_ == 0` (`src/fx.h:262`).

### 1.6 `MorphOsc` 4× Path: Real-Time Note-On Spike & Redundant Per-Crossing Math

- **Note-on CPU spike (`src/voice.h:175-186`)**: `start()` synchronously runs `kPrime = 32` full oversampled samples (128 sub-samples + 96 half-band decimator runs) on a single sample. If an 8-note layered chord (16 voices × 2 exciters) triggers simultaneously on a 64-sample MPC buffer, that produces **1,024 extra oversampled osc samples in one buffer** (~16× normal oscillator load → xrun spike).
- **Redundant work in `steps()` (`src/voice.h:269-292`)**: `F(W(0))`, `F(W(1))`, `F(W(b ± 1e-6f))`, and `k / r` divisions are recomputed on every crossing instead of cached in `setup()`. Also `W(b-)` and `W(b+)` are analytically `aTri + aSq` and `aTri - aSq` (exact, no `±1e-6f` float epsilon hack or `sinTurns` calls).

### 1.7 Heavy Coupling to Slow SDK Primitives on Every Audio Block

Inspecting `../Sixteen04/sdk/framework/mpc_plugin.h` reveals hidden per-block overhead (750 Hz on a 64-sample MPC buffer):
- `mpc::Plugin::values_` is `std::vector<std::atomic<float>*>` (`mpc_plugin.h:364, 620`): **381 separate heap allocations** scattered across the heap.
- `get(i)` invokes `params_[i].toPlain(getNormalised(i))`, calling **`std::pow()`** on every logarithmic or skewed parameter (`mpc_plugin.h:207-210`).
- `ExciteBBD::readLane()` (`src/ExciteBBD.cpp:654-679`) loops over all 348 lane params every block, loading each atomic **twice** (`get()` + `getNormalised()`), running ~60 `std::pow()` calls, rebuilding `LaneSet`, and calling `beginBlock()` (18 `exp()`/voice) **even when zero parameters changed and even on disabled Lane B (`voices == 0`)**.
- `process()` runs 7 `std::exp()` in `delay_.set/setDuck/setSwell` and 8 `std::tan()` in `fxLo_/fxHi_.set()` **every block even when both FX are idle** (`src/ExciteBBD.cpp:320-348`), and computes desktop GUI meters (`meter_`, `inMeter_`, `std::exp`) even on non-desktop MPC builds.
- `mpc::dsp::SVF` (`dsp/svf.h:37-62`) checks `if (drive_ > 1.0f)` and computes all 3 outputs (`lp, bp, hp`) per sample even when `drive` is unused and only `lp` is needed, and cannot share coefficients across stereo/cascaded stages.
- `mpc::dsp::midiToHz()` / `dbToGain()` (`dsp/math.h:55-64`) call general `std::pow(2.0f, ...)` / `std::pow(10.0f, ...)` instead of `std::exp2f` or a fast polynomial approximation.
- **Compiler flags (`desktop/build.sh:16`)**: `-O2` without `-fno-math-errno -fno-trapping-math`. On GCC/ARM, omitting `-fno-math-errno` prevents `std::sqrt` from lowering cleanly to a single `vsqrt.f32` instruction (inserting an errno check branch). *(Caution: do **not** enable `-ffast-math`, because `-ffinite-math-only` optimizes away `std::isfinite()` in `src/voice.h:991` and `src/voice.h:1004`.)*

---

## 2. Correctness, Real-Time & Thread-Safety Bugs

1. **Block-Size-Dependence Bug on Voice Steal, Retrigger, Dynamic Unison & Legato** (`src/ExciteBBD.cpp:771-774, 800-802, 875-887`; `src/voice.h:590-609, 669`):
   - `Voice::envPan()` computes `gLt_`/`gRt_` (Key pan, Split Overlap `keyGain(note_)`, and Unison `uniPan_`/`uniGain_`), and is **only** called in `beginBlock()` (start of host block) or in `control()` when `mc.plan->n > 0`.
   - When an **already-active** voice is stolen/retriggered (`wasActive == true`), when Dynamic Unison splits an existing stack (`setUnison(..., false)` on remaining cards), or on mono legato `slideTo()`, `beginBlock()` is skipped. With no modulation routings active, **pan, split-overlap gain, and unison gain (`1/sqrt(n)`) stay stuck at the old note's values for the entire remainder of the host block** (up to 4096 samples = 85 ms).
2. **Ring-Buffer Discontinuity / Silence Dropout on Auto Stage Halving & Regrowth** (`src/bbd.h:116-129`):
   - `setStagesKeep(ns)`: if `imem_ >= ns`, resetting `imem_ = 0` jumps the write/read pointer to an arbitrary non-contiguous position in the ring.
   - `growKeep(ns)`: zeroes `mem_[ns_..ns)` in-place; when `imem_` reaches `ns_`, the resonator reads **a full half-chain of dead silence** (`ns - ns_` zero buckets), punching an audible dropout hole into the ringing note on pitch-bend back down.
3. **Output Filter Resonant Tail Hard-Cut on Voice Sleep** (`src/voice.h:748, 992-1003`):
   - `peak_` is tracked on `out` **before** `flt_[2]` (Output Filter). If `flt_[2]` has high resonance, `out` drops below `1e-4` while `o` is still ringing loudly, and line 748 kills the voice mid-ring with a click. Track `peak_` on `o` (or `max(|out|, |o|)`).
4. **Steal Fade Un-Mutes `REL DAMP` Early & Ignores Re-Steal Mode** (`src/voice.h:628-639`):
   - Setting `relMute_ = 1.0f` at line 630 immediately un-mutes the **old** note's damped exciter during its 8 ms fade-out.
   - If a voice already mid-fade (`fadeLeft_ > 0`) is stolen again with a different `clean` flag, `pendChirp_` is not updated.
5. **Null-Pointer Crash Risk on VST2/MPC `inputs` / `outputs`** (`src/ExciteBBD.cpp:350-364`):
   - `ctx.inputs[0]` and `ctx.inputs[1]` are dereferenced without checking whether the channel pointers themselves are non-null (VST2 hosts can pass `inputs != nullptr` with null channel pointers for instruments), and `ctx.outputs` / `ctx.outputs[0]` aren't checked.
6. **`BbdDelay` Lookahead Tap Desync on Swell Enable & Mode Switch** (`src/fx.h:238-245, 325-340, 358-369`):
   - `applyMode()` never resets `nTaps_ = 0` when leaving Multi-Tap and doesn't re-call `lookahead()` when `swellMs_ > 0`. Enabling swell or switching modes mid-32-sample window reads stale Multi-Tap taps until `(trackCnt_ & 31) == 0`.
7. **C++ Data Races (UB) Between Audio Thread and GUI Thread** (`src/ExciteBBD.cpp:425-443`):
   - `liveWheel()`, `liveAftertouch()`, `liveAftertouchRamped()`, `liveMeter()`, and `activeVoices()` read plain non-atomic `float`/`bool` fields (and traverse `lanes_[l].v[v]`) from the X11 GUI thread while `process()` mutates them. Use `std::atomic<float>` / `std::atomic<int>` with `memory_order_relaxed` (zero cost on ARM/x86, TSan-clean).
8. **CLAP Wrapper RT-Safety & State-Load Window** (`desktop/clap_entry.cpp:125-159, 276-280, 437-445`):
   - `inCopy.assign()` can allocate on the audio thread if a host exceeds `maxFrames` (and `zeros` is completely dead/unused). Chunking directly into a 256-sample buffer removes both vectors.
   - `outQ` uses `std::mutex` + `std::vector::push_back` instead of a lock-free SPSC ring buffer.
   - `stLoad()` resets all 381 params to defaults on the main thread while `process()` is running, causing a brief hybrid-patch audio glitch before `stateLoadPending_` triggers `reset()`.
   - `kDesc.version` is stale (`"0.5.0"` while codebase is v0.7).
9. **Other Musical / Precision Issues**:
   - **0.5 Hz in-loop DC blocker in `float`** (`src/voice.h:558, 987-988`): `hpR_ = 0.999967f` at 96 kHz sits within ~500 ULPs of 1.0 in single precision → risk of DC limit-cycle drift. Keep `hpX_, hpY_, hpR_` in `double`.
   - **Chorus tail hard-cut & slow-clock imaging** (`src/ExciteBBD.cpp:398`; `src/fx.h:45`): `chTail_` hardcodes 0.5 s regardless of `kChFb` (at 90% fb / 20 ms, the tail is still -23 dB at 0.5 s → click on `chorus_.reset()`). At 20 ms + 100% depth (38 ms on 256 stages), the chorus clock drops to ~13.5 kHz with no clock-tracking filter.
   - **`DADSR` attack timing** (`src/voice.h:340, 348`): `att_` targets `1.3f` using `-4.6 / n`, reaching `1.0f` in **31.9%** of the displayed attack time (e.g., 1000 ms knob = 319 ms actual). *(Caution: fixing this changes existing presets' envelopes.)*
   - **Stale `sustained[v]` on voice reduction** (`src/ExciteBBD.cpp:674-675`) and **hardcoded velocity `100`** on mono note-off return (`src/ExciteBBD.cpp:899`).
   - **Parameter index 0**: `CLAUDE.md` warns *"Index 0 gets wiggled by the MPC host"*, and index 0 is currently `kExcShape` (audibly changes waveform if the host doesn't restore it cleanly — verify against target MPC host behavior).

---

## 3. Code Organization & Maintainability

- **`#include "ExciteBBD.cpp"` anti-pattern**: `desktop/clap_entry.cpp:22`, `tools/render.cpp:6`, and `tools/editor_png.cpp:8` all `#include` a 1,038-line `.cpp` file gated by `#define EXCITEBBD_DESKTOP 1`. This breaks incremental compilation, risks ODR violations, and mixes DSP, parameter schemas, presets, and VST2 entry point into one file.
- **Monolithic files**:
  - `src/voice.h` (1,053 lines): mixes `sinTurns`, `HalfbandDown`, `MorphOsc`, `DADSR`, `VoiceFilter`, `LaneSet`, `ModCtx`, and `Voice`.
  - `src/ExciteBBD.cpp` (1,038 lines): mixes param enums/declarations, `formatValue`, audio loop, voice/unison allocator, and factory presets.
  - `tools/render.cpp` (2,119 lines): one giant `main()` with copy-pasted WAV writers, DFT/wobble/RMS helpers, and a **duplicate `if (cmd == "chord")` handler** (`tools/render.cpp:602` vs `tools/render.cpp:675`).
- **Recommended module split** (pure DSP core with zero SDK/host dependency):
  - `src/dsp/bbd_tables.h` + `src/dsp/bbd_line.h` (pure C++20, zero SDK headers)
  - `src/dsp/osc.h` (`MorphOsc`, `HalfbandDown`, `sinTurns`)
  - `src/dsp/envelope.h` (`DADSR`)
  - `src/dsp/voice_filter.h` (`VoiceFilter`)
  - `src/dsp/voice.h` (`Voice`, `LaneSet`, `ModCtx`)
  - `src/dsp/fx.h` (`BbdChorus`, `BbdShifter`, `BbdDelay`)
  - `src/engine/params.h`, `src/engine/presets.h`, `src/engine/ExciteBBD.h`
  - `src/mpc_entry.cpp` (only `MPC_PLUGIN_ENTRY(ExciteBBD)`)
- **Portability / build hygiene**:
  - Replace non-standard POSIX `M_PI` (`bbd.h`, `fx.h`, `editor.h`) with a single `constexpr double kPi` / `kTwoPi` (currently 3 separate Pi definitions exist across `math.h`, `voice.h`, and `M_PI`).
  - Decouple from `../Sixteen04` relative paths once under git (submodules or CMake `FetchContent`), and add a cross-compilation build target/check for `arm-linux-gnueabihf` + `aarch64-linux-gnu`.

---

## 4. Test Suite Audit ("Testing What the Code Does vs. What It Is Supposed to Do")

### 4.1 Almost None of the "Tests" Can Actually Fail

Out of ~25 commands in `tools/render.cpp`, **only 4 return non-zero on failure** (`regress`, `stress`, `fltstress`, `unistress`):
- `render pitch` (`tools/render.cpp:614-638`) **always exits 0**, even if tuning is off by 500 cents.
- `render wave` (aliasing, harmonics), `fx`, `mod`, `filter`, `reldamp`, `aftertouch`, `fbtrack`, `outfilter`, `alloc`, `unison` all **always exit 0**.

### 4.2 Tautological Tests (Testing Implementation Internals, Not Behavior)

1. **`stages: halved up high, restored after` (`tools/render.cpp:1708-1721`)**: Only checks the private counter `debugStages()` (`2048 -> 512 -> 2048`) and `isfinite`. It never checks pitch accuracy or waveform continuity — which is why it missed the `setStagesKeep`/`growKeep` ring-buffer dropout bug.
2. **`split overlap` (`tools/render.cpp:1755-1783`)**: Mutes one lane at a time and checks `a / (a + b)` against the exact hardcoded `cos²(π/2 · (k + 0.5)/12)` formula from `LaneSet::keyGain()`. It never plays both lanes together to verify what split overlap is actually supposed to do: flat total loudness across the crossover without dips, boosts, or clicks.
3. **`wave: amounts 0 = the original oscillator` (`tools/render.cpp:1877-1893`)**: Copies `OldMorphOsc` verbatim and asserts `diff == 0` bit-for-bit. That locks the base oscillator to `std::sin()` forever (blocking optimization) instead of asserting audio specs (THD, frequency accuracy, continuity). Meanwhile, **`regress` has zero aliasing check** — if the half-band decimators break again, `regress` still passes.
4. **`delay multi-tap` (`tools/render.cpp:213-244`)**: Copies `fx.h`'s own rounding and pan math and reads `fx.h`'s own `kTapPatterns` table as the expected oracle.
5. **`block size: same sound` (`tools/render.cpp:1658-1677`)**: Only plays 2 non-stealing notes on 8 voices — missing Bug #1 (block-size dependence on voice steal, unison re-share, and legato).
6. **Right channel (`R[i]`) is ignored in loudness/stability checks**:
   - `stress` (`tools/render.cpp:2108`) and `wave` extremes (`tools/render.cpp:1949`) never check `R[i]` at all (neither `isfinite` nor peak).
   - `fltstress` (`tools/render.cpp:1456`), `unistress` (`tools/render.cpp:1547`), and `clap_play` (`tools/clap_play.cpp:122`) only measure `peak` on `L[i]`.

### 4.3 Critical Missing Tests for MPC Readiness

- **44.1 kHz sample rate (MPC's native rate)**: `regress`, `pitch`, `wave`, `taps`, `ramp`, `slap`, `swell`, `duck`, and `clap_play` all hardcode **48 kHz**. None verify tuning, delay timing, LFO sync, or filter stability at **44.1 kHz** (and 96 kHz).
- **MPC build configuration (`-UEXCITEBBD_DESKTOP -UEXCITEBBD_HQ`, `kMaxClock = 48.0`, `CLEAN` only)**: `render.cpp` hardcodes `#define EXCITEBBD_DESKTOP 1` at line 5, so the actual MPC DSP configuration is **never tested**.
- **In-place buffer aliasing (`inputs == outputs`)**: MPC VST2 passes aliased buffers; `Host` in `render.cpp` always passes separate buffers.
- **Real-time zero-allocation test**: No test overrides `operator new` / tracks heap allocations inside `process()` to prove hard RT safety.
- **Untested features in `regress`**: `OUTPUT AMP` envelope (v0.7), `EXT IN` (0..50% mix and 50..100% input-only + null channel pointers), filter audio frequency response (LP/BP/HP + output filter tail sleep), MIDI CC120/121/123 + sustain edge cases, backward-compatible state load of older chunks, and ThreadSanitizer (`-fsanitize=thread`) concurrent GUI + audio runs.

---

## 5. Prioritized Action Plan (Before Starting the MPC Port)

1. **P0 — Shared `float` Conjugate-Reduced BBD Tables & Loop (`src/bbd.h`)**
   - Move `FilterCoef` and `pd_`/`mag_` into one shared immutable table (~7 KB vs 1.4 MB), reduce 5 complex `double` poles to `1 real + 2 complex float` (NEON-ready), unroll even/odd ticks, template `Line<MaxStages, MaxTaps>` to eliminate 72 heap allocations and right-size chorus/voices. *(Expected: 3–5× BBD speedup on ARM, 7× smaller RAM footprint, 24× faster `prepare()`.)*
2. **P0 — Eliminate Redundant Transcendentals in `Voice::control()`, `ExciteBBD::readLane()`, and `BbdShifter::update()`**
   - Dirty-check `norm` before `toPlain()`; skip inactive lanes and idle FX; hoist VCO constants to `prepare()`; replace `BbdShifter`'s 64-step trig loop with `tauAt(0.5 * (1 + d_)) * kt`; dirty-group-patch modulated `LaneSet` + cache `DADSR`/`VoiceFilter`/`inLp_`/`relDamp`; fast-path `fbTrack == 0/1` and compute peak biquad directly from `loss` & existing `cos(w)/sin(w)`. *(Expected: 5–10× control-rate speedup.)*
3. **P1 — Fix Real DSP, RT & Thread-Safety Bugs**
   - Update `envPan()` on steal/retrigger/unison re-share/legato; fix `setStagesKeep`/`growKeep` ring continuity; track `peak_` after `flt_[2]`; guard null `inputs`/`outputs` channel pointers; fix `BbdDelay` swell lookahead on mode switch; make GUI-read live state `std::atomic` relaxed; add `-fno-math-errno -fno-trapping-math` (not `-ffast-math`).
4. **P1 — Upgrade Tests Into Real Spec-Driven Gatekeepers**
   - Split diagnostics from a fast pass/fail test runner that checks **44.1 kHz + 48 kHz**, **both desktop and MPC (`kMaxClock = 48`, no HQ) configs**, **both L & R channels**, **in-place buffers**, **zero allocations inside `process()`**, **pitch error thresholds**, **aliasing floor thresholds**, **voice-steal/unison block-size invariance**, **stage-switch continuity**, and **TSan**.
5. **P2 — Split Monolithic Headers Before Porting**
   - Separate pure DSP (`src/dsp/`), engine (`src/engine/`), and thin `src/mpc_entry.cpp` vs `desktop/clap_entry.cpp`, ready for an ARMv7/ARMv8 cross-compile build and MPC `plugin.json` / skin.
