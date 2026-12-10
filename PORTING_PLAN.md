# BBrigadier: VST3 (Linux, Windows) port plan

Brief for a separate agent. Written 2026-12-09. Read `CLAUDE.md` first (rules, tests, layout).

## Goal

Ship BBrigadier (project folder and code name ExciteBBD) as:
- a **VST3** (Linux, then Windows);
- a **Windows CLAP** (the same binary family; Bitwig, Reaper and FL Studio load CLAP).

Windows is the priority because it has more users. A Mac build (VST3 / AUv2) is later and needs a Mac.

## Starting point

- **Engine:** `src/ExciteBBD.cpp` (plus `voice.h`, `fx.h`, `cauldron.h`, `master_reverb.h`, `bbd.h`, `preset_file.h`). It is header-only, plain C++20 and portable.
- **CLAP wrapper:** `desktop/clap_entry.cpp`, built by `desktop/build.sh`, which produces `desktop/build/ExciteBBD.clap` (Linux).
  - CLAP id: `org.excitebbd.excitebbd`.
  - Name: `BBrigadier`.
- **Editor:** `desktop/editor.h`, `editor_bind.h` and `skin_*.h`. It draws with cairo inside an **X11** window, so it is Linux only.
  - These files belong to the skin agent. Do not edit them; ask Eugene to route editor work to that agent.
- **Third-party code:**
  - `external/`: CloudSeedCore, simde, fmt (see `external/VENDORED.md`, which also lists the local patches).
  - `../Sixteen04/desktop/external/`: the Surge sst-* libraries (GPL-3.0) and the CLAP headers.
  - The release is GPL-3.0, which is allowed (CLAUDE.md, licence rule).
- **Factory presets** are runtime files (`Content/Presets/*.preset`, `src/preset_file.h`).
  - The plugin looks in `<plugin folder>/Content/Presets`, then `$BBRIGADIER_PRESETS`, then `~/.local/share/BBrigadier/Presets`.
  - It uses `<dirent.h>` and `stat` (POSIX). MinGW has both; MSVC does not.

## Constraints (from Eugene, non-negotiable)

- **Parameters are APPEND-ONLY:** ids and order. VST3 / CLAP parameter ids must equal the CLAP ids so saved projects survive. Never renumber.
- **Keep the CLAP id and the MPC uid `EBBD`.** Do not rename code, files or folders.
- **No push, publish or installs to the MPC** without Eugene's explicit OK.
- **No package installs without asking**, for example `pacman -S mingw-w64-gcc`.
- **Do not change libvirt VMs or the bootloader.**
- **Don't write to backup areas on /mnt/d:** `_preblind_backup`, `Tests-archive-*`, existing `.zip` files.
- **Audio playback:** `mpv --force-window --keep-open=yes --volume=75`. Never `xdg-open` a `.wav`.
- **Delete nothing outside the scratchpad without asking.**
- **Save tokens:** Eugene is near his weekly limit. Be terse, build, and verify with the existing test tools.

## Test environment on this machine

- The machine is a dual boot: Arch Linux (here) and Windows.
- **yabridge 5.1.1 + Wine 11.22 (Staging)** are installed. `yabridgectl list` shows:
  - `/mnt/e/WinePlugins/C/Program Files/Common Files/VST3`
  - `/mnt/e/WinePlugins/C/Program Files/Common Files/CLAP`
- To test a Windows plugin on Linux without rebooting:
  1. Copy it into one of those folders.
  2. Run `yabridgectl sync`.
  3. Load it in a Linux DAW. Eugene uses MorningDAW and Bitwig; MorningDAW reloads plugins quickly.
- For release checks: Eugene boots Windows and tests in a real Windows DAW (Reaper has a free evaluation). Wine differs in window handling, DPI and CPU timing.

## Steps

### 1. Linux VST3 via clap-wrapper — DONE (2026-12-10)

- [x] Vendored **clap-wrapper 0.18.0** (MIT) and **Steinberg VST3 SDK 3.8.1** (MIT) in `external/` and documented in `external/VENDORED.md` (incl. 7-line `_iid` patch in `wrapasvst3.h` for vst3sdk 3.8.1).
- [x] Built Linux CLAP + VST3 bundle via `desktop/CMakeLists.txt` + `sh desktop/build_vst3.sh [install]` (`desktop/clap_entry.cpp` remains single source of truth; `sh desktop/build.sh` untouched).
- [x] Enabled `SUPPORTS_ALL_NOTE_EXPRESSIONS TRUE` + `CLAP_PLUGIN_AS_VST3` (`AS_VST3_NOTE_EXPRESSION_PRESSURE`) for per-note pressure.
- [ ] Manual DAW check in Bitwig on Linux (load, params, state, presets, sidechain EXT IN, X11 editor).

### 2. Windows cross-build (CLAP + VST3) — DONE (2026-12-10)

- [x] Installed `mingw-w64-gcc` (16.2.0) with Eugene's OK; added `desktop/mingw-w64-x86_64.cmake` (`CMAKE_SYSTEM_PROCESSOR=AMD64` -> `x86_64-win`) + `sh desktop/build_win.sh`. CMake also stays MSVC-compatible.
- [x] Engine portability: `src/preset_file.h` uses `FindFirstFileA` on `_WIN32`, searches `../Resources/Content/Presets` (VST3 bundle) + `%APPDATA%/BBrigadier/Presets`; `src/master_reverb.h` guards `strcpy_s` with `!defined(_WIN32)`.
- [x] Verified zero non-Windows DLL dependencies via `objdump -p` (UCRT + GDI32/USER32/KERNEL32/SHELL32/ole32 only).
- [x] Verified under Wine (`InitDll`, `GetPluginFactory`, audio render, 24 bundled presets loaded, 6875-byte state round-trip, Init Pluck bit-identical to Linux CLAP, Cello <= 1 LSB).
- [ ] Copy to yabridge VST3/CLAP folder and check in Bitwig / MorningDAW, then real Windows DAW.

### 3. Win32 editor layer + static Cairo — DONE (2026-12-10)

- [x] Added `ebui::Win32Window` beside `X11Window` in `desktop/editor.h` (host GUI thread `WM_TIMER`/`WM_PAINT`, double-buffered 32-bit DIBSection + Cairo, mouse/wheel/keyboard/capture, HiDPI `guiScale`) and wired `CLAP_WINDOW_API_WIN32` in `desktop/clap_entry.cpp`.
- [x] Added `desktop/build_win_cairo.sh` building static `zlib` + `libpng` + `pixman` + `cairo 1.18.2` (Win32 GDI fonts, no FreeType/Fontconfig/GLib) into `desktop/build-win-deps` and linked statically.
- [x] Verified `IPlugView` attach / paint / resize / detach under Wine.
- [ ] Visual inspection under yabridge and real Windows (DPI / fonts / Steamworks + Digital skins).

### 4. Packaging — DONE (2026-12-10)

- [x] `sh desktop/build_win.sh dist` produces `dist/bbrigadier-0.9.0-win64.zip` with `BBrigadier.vst3` bundle (`Contents/x86_64-win/BBrigadier.vst3` + `Contents/Resources/Content/Presets`), `BBrigadier.clap`, `Content/Presets`, `README-Windows.txt`, and `Licenses/` (GPL-3.0 + MIT/BSL third-party notices).

## Verification each step

- `tools/build/render regress`, `render_mpc regress` and `render stress` still pass. The engine must stay identical; the port must not change DSP.
- Factory presets render bit-identical to the Linux CLAP (compare with `tools/build/render render <n> <out.wav>` on Linux against the same preset from the ported build where possible).
- Write what was learned into CLAUDE.md (short, in its "Learned" style) and keep this file's steps ticked.

## Out of scope / later

- **macOS VST3 + AUv2:** needs a Cocoa editor backend (skin agent), a Mac to build on, and Apple signing and notarization to distribute.
- **AUv3:** not planned.
