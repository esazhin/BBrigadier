# Vendored libraries (BBrigadier)
Run `git submodule update --init --recursive` and `sh external/apply_patches.sh` at the repository root.
The three patched dependencies normally show local edits in Git. Their patches live in `external/patches/`.

- inMusic MPC SDK (MIT) in `external/mpc-sdk`. The build patch reads C++20 and header paths from
  `mpc-build.json` so these settings stay out of the installed manifest.
- CLAP headers (MIT) in `external/clap`.
- Surge sst-effects, sst-filters and sst-basic-blocks (GPL-3.0) in `external/sst-*`.
- CloudSeedCore (MIT, Ghost Note Audio): https://github.com/GhostNoteAudio/CloudSeedCore, cloned 2026-12-09 (depth 1).
  LOCAL PATCHES: DelayBufferSize in DSP/ModulatedDelay.h and DSP/MultitapDelay.h 192000*2 -> 131072, and
  DSP/ModulatedAllpass.h 19200 -> 9600 (sized for <= 96 kHz; ~26 MB per instance instead of ~80 MB).
  Less work, same numbers (2026-12-26 / 29): no expf per tap, no sinf per allpass update, and ModulatedDelay / ModulatedAllpass run four
  samples at a time while nothing wraps; the modulation of the lines and allpass stages is worked out four at a time from state kept side
  by side (it sat behind each delay's own buffer: a cache miss per delay every 8 samples), the lines' filters run four lines at a time. All of it is in `patches/cloudseedcore-rt.patch`.
- simde (MIT): https://github.com/simd-everywhere/simde, cloned 2026-12-09 (depth 1). Lets Surge's SSE code build for
  the MPC's ARM CPUs (sst-basic-blocks simd/setup.h).
  DSP/ReverbChannel.h UpdateLines(): the delay-line seeds into a fixed array instead of RandomBuffer::Generate's
  std::vectors (no allocation on the audio thread when decay / size / modulation move). Same numbers.
- fmt 11.1.4 (MIT): https://github.com/fmtlib/fmt, cloned 2026-12-09. Header-only (FMT_HEADER_ONLY) for Surge's
  sst-basic-blocks ParamMetadata on the MPC build and desktop builds.
- clap-wrapper 0.18.0 (MIT): https://github.com/free-audio/clap-wrapper, cloned 2026-12-10 (depth 1). Wraps
  `desktop/clap_entry.cpp` into Linux and Windows VST3 + CLAP via `desktop/CMakeLists.txt`.
  LOCAL PATCH: `src/wrapasvst3.h` lines 257-301 use `_iid` instead of `iid` in `DEFINE_INTERFACES` to match
  Steinberg VST3 SDK 3.8.1's `DEFINE_INTERFACES` parameter name.
  LOCAL PATCH 2 (`patches/clap-wrapper-midi-names.patch`): `src/detail/vst3/parameter.cpp` names the VST3 MIDI controller
  parameters "Ch 1 CC 74", "Ch 1 Pitch Bend" ... (all 2,096 were called "MIDI/controller"). They are not flagged hidden: the SDK
  defines hidden as "cannot be changed from outside", and a host delivers controllers by changing them.
- vst3sdk 3.8.1 (MIT): https://github.com/steinbergmedia/vst3sdk, cloned 2026-12-10 (depth 1, shallow submodules).
  Steinberg relicensed VST3 SDK 3.8+ under MIT (`external/vst3sdk/LICENSE.txt`).
