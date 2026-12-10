# Vendored libraries (BBrigadier)
- CloudSeedCore (MIT, Ghost Note Audio): https://github.com/GhostNoteAudio/CloudSeedCore, cloned 2026-12-09 (depth 1).
  LOCAL PATCHES: DelayBufferSize in DSP/ModulatedDelay.h and DSP/MultitapDelay.h 192000*2 -> 131072, and
  DSP/ModulatedAllpass.h 19200 -> 9600 (sized for <= 96 kHz; ~26 MB per instance instead of ~80 MB).
- simde (MIT): https://github.com/simd-everywhere/simde, cloned 2026-12-09 (depth 1). Lets Surge's SSE code build for
  the MPC's ARM CPUs (sst-basic-blocks simd/setup.h).
- Surge sst-* libraries (GPL-3.0) come from ../Sixteen04/desktop/external.
  DSP/ReverbChannel.h UpdateLines(): the delay-line seeds into a fixed array instead of RandomBuffer::Generate's
  std::vectors (no allocation on the audio thread when decay / size / modulation move). Same numbers.
- fmt 11.1.4 (MIT): https://github.com/fmtlib/fmt, cloned 2026-12-09. Header-only (FMT_HEADER_ONLY) for Surge's
  sst-basic-blocks ParamMetadata on the MPC build (the desktop uses the system's).
- clap-wrapper 0.18.0 (MIT): https://github.com/free-audio/clap-wrapper, cloned 2026-12-10 (depth 1). Wraps
  `desktop/clap_entry.cpp` into Linux and Windows VST3 + CLAP via `desktop/CMakeLists.txt`.
  LOCAL PATCH: `src/wrapasvst3.h` lines 257-301 use `_iid` instead of `iid` in `DEFINE_INTERFACES` to match
  Steinberg VST3 SDK 3.8.1's `DEFINE_INTERFACES` parameter name.
- vst3sdk 3.8.1 (MIT): https://github.com/steinbergmedia/vst3sdk, cloned 2026-12-10 (depth 1, shallow submodules).
  Steinberg relicensed VST3 SDK 3.8+ under MIT (`external/vst3sdk/LICENSE.txt`).
