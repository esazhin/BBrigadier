# BBrigadier

![BBrigadier desktop editor (Steamworks skin): FM Chord Monster, exciter 1 FM with its envelope, exciter 2 HAMMER, resonator LAB with Spill / Harmonics](docs/bbrigadier-editor-1.2.png)

An exciter / resonator synthesizer built around a **bucket-brigade delay line** (BBD) in a filtered feedback loop.
The ECHON 6 was used as an architectural reference; BBrigadier contains no code from it. Available as a desktop
CLAP/VST3 plugin and as a native Akai MPC plugin.

**Download**: the latest builds (MPC, Linux and Windows CLAP / VST3) are on the
[GitHub releases page](https://github.com/esazhin/BBrigadier/releases/latest). Current version: **1.2.0**.

**Up to 32 voices: 2 lanes x 16 voice cards, 2 exciters per voice** (UB-Xa-style voice cards: one panel per lane, every card
its own components).

* **Lanes A / B**, each a full panel. **VOICES** (- 0..16 +; 1 = mono with legato / glide) per lane: what isn't added
  costs nothing, and cards that have died away sleep. **Lane Mode**: Layer (every note on both), Split (A below the
  split key, B from it), Channel (A = MIDI ch 1, B = ch 2). Sustain pedal (CC64).
* **Per voice**: EXCITER 1 (+ EXT IN) and EXCITER 2 (switch on to add it), each VCO shape morph + tune/fine + S&H
  noise + its own DADSR, mixed by BLEND into the voice's own BBD resonator.
* **BBD Chip Lab**: choose among the modeled BBD chips, then tune the compander and clock bleed for each lane's
  resonator. Stage count and clock controls shape the delay character and aliasing.
* **Tube Lab**: per-lane preamp and power-amp tube models, drive, Baxandall bass/mid/treble EQ, presence, and sag.
  The tube chain runs after the lane's voice mix and before the effects sends.
* **Exciter extras** (v1.1): a **HAMMER** on exciter 1 (felt to steel, mass, strike position, a body thud: the hammer
  and the string interact, so contact time and brightness follow velocity), a **SAMPLE** source on both exciters (a
  WAV file from `Content/Samples` played into the resonator; real piano hits included) and a **GRAIN** stage on both.
* **Resonator STIFFNESS / BRIGHTNESS** (v1.1): stretched, piano-like partials (allpasses in the loop) and a treble
  that survives the loop instead of dying first.
* **ANALOG** (per lane): every card has fixed tolerances (VCO tuning +-4 ct, BBD clock +-3 ct, loss per pass +-10 %,
  filter cutoffs +-0.12 oct, envelope times +-12 %, level +-1 dB, LFO rate +-8 % and its own LFO phase), a slow pitch
  drift (+-6 ct) and free-running oscillators, all scaled by ANALOG. **SPREAD** sets the stereo width, **SPREAD BY** how: Key (C0 left,
  C3 centre, C6 right: one key always in one place) or Voice (each card its own place, OB / UB-Xa: chords fan out,
  but a key lands wherever its card is, which depends on which tails still ring).
* **ASSIGN**: free cards are taken in turn (Rotate, OB / UB-Xa: repeated keys get different cards) or from card 1
  (Reset). **STEAL**: a stolen card's old ring sweeps to the new pitch (Chirp) or fades out in 5 ms first (Clean).
  **KEEP LOW**: the lowest held note is never stolen.
* **On the MPC** (the RESON A tab below): the touch screen follows the desktop editor's sections, one function key each, with a MORE tab of
  pages for the detail; the Q-Links follow the screen rows. A pressure tube under the top bar shows the plugin's own
  CPU load (green / amber / red). Some configurations are heavy on the MPC (Hi-Fi chip, 4096 stages, unison on two
  lanes): see the first-load notice for tips.
* CPU (desktop, 16 cards busy, both exciters): 7-25 % of one core at 512/1024 stages, up to 45 % at 2048 on high
  chords (`tools/build/render poly`).

![BBrigadier on the MPC: the RESON A tab](docs/screenshots/resonator.png)

## Signal flow

```
 VCO (sine>tri>saw>square morph, own tune) ┐
 S&H noise (rate 100 Hz .. white)          ├ x-fade ─ + EXT IN ─ DADSR VCA x velocity ─ EXC LEVEL ─┐
                                           ┘                                                       │
            ┌────────────────────────────────────────────────────────────────────────────────── 12 dB INPUT CUT
            ▼                                                                                      
   (+) ─► BBD: Juno-60 anti-alias filter ─ 256/512/1024/2048 buckets ─ reconstruction filter ──┬─► DRY/WET ─► out
    ▲      clock follows the key (pitch-compensated), LFO, env, glide, bend                     │
    │                                                                                           ▼
    └── x FEEDBACK x POLARITY ◄─ saturation (DRIVE) ◄─ FB TRACK peak EQ ◄─ 0.5 Hz DC block ◄─ 6 dB FB CUT
```

* **BBD model**: Holters & Parker (DAFx-18), via Jean Pierre Cimalando's implementation (Boost licence, see
  `LICENSE-bbd.txt`): the buckets are clocked at the real clock rate, with the input and output filters of a
  Juno-60 BBD discretised per clock tick. Aliasing, imaging and the dark top end are the model's, not added effects.
  Ported for use inside a per-sample feedback loop, realtime-safe (`src/bbd.h`).
* **Pitch**: the clock is solved so the whole loop (buckets + the BBD filters' phase delay + the feedback low-pass
  + one sample) lasts one period. Polarity `-` uses half a period, so the inverted (hollow, odd-harmonic) loop plays
  the same note. Measured: **mean 0.7 ct, worst 1.8 ct** from 41 Hz to 2.6 kHz, every stage count (`render pitch`).
* **Stages**: fewer buckets = slower clock for the same note = more aliasing / grit. If a note would need a clock
  over the ceiling (256 ticks/sample on the desktop), the chain is tapped shorter (halved) automatically.
* **FEEDBACK knob**: spread evenly over decay time (not loop gain): 50 % ~ 0.25 s, 75 % ~ 1 s, 90 % ~ 6 s, 100 % holds,
  above 100 % self-oscillation. The value shows the decay time at C3 (every note's, with FB TRACK 100 %).
* **FB TRACK**: a plain BBD loop loses more per pass at high notes (its filters) and passes more often per second,
  so high notes die fast and dark. FB TRACK 100 % puts a peak EQ at the fundamental that gives the loss back (a flat
  boost would also push the loop's lowest mode over unity) and scales the feedback so every note decays like C3.
  0 % = the raw loop.

## Build and test (Linux)

Run these commands from the repository root after cloning or updating dependencies.
Git pins the SDK and library revisions. The patch script is safe to run again.

```sh
git submodule update --init --recursive
sh external/apply_patches.sh
python3 external/mpc-sdk/tools/build.py .    # native simulator build, ARM32 and ARM64
sh desktop/build_vst3.sh                    # Linux CLAP and VST3
sh desktop/build_win.sh                     # cross-compile Windows CLAP and VST3
```

The MPC builder uses Zig and can install it in its own Python environment on first use.
Compiler settings live in `mpc-build.json`. The device receives the runtime `plugin.json`.
Use `python3 external/mpc-sdk/tools/mpc_remote.py --help` for device management.
See [dependencies](external/VENDORED.md) and [factory level measurements](docs/preset-levels.md).

For standalone CLAP development and offline tests, use a C++20 compiler, Cairo, FreeType and X11 development packages.

```sh
sh desktop/build.sh install                 # builds and installs the CLAP plugin
sh tools/build_tools.sh                     # -> tools/build/render, render_asan, clap_play (tests)
tools/build/render pitch [stages 0-6] [pol 0-1]     # tuning across the keyboard
tools/build/render stress                           # extremes: bounded, finite
tools/build/render bench                            # CPU per stage count / note
tools/build/render render "Bowed BBD" out.wav 36 48 60
tools/build/render regress                          # pass / fail checks (block size, unison, modes, delay idle ...)
tools/build/render fltstress | unistress            # filters at random extremes / random playing with unison
tools/build/clap_play <desktop-build-plugin.clap> <preset#> out.wav [notes]   # through the CLAP API (EXTIN=1: saw on the input)
```

CPU (desktop, one voice): 0.4 % of a core at low notes, 0.8 % at C4, 5 % at C6 with 2048 stages.

## Editor

`desktop/editor.h` (X11 + cairo, resizable): preset browser (arrows, wheel, or click the name for the list) and every
parameter in signal-flow order: EXCITER -> ENVELOPE, INPUT FILTER -> BBD RESONATOR -> FEEDBACK, then MODULATION,
VOICE, OUTPUT. Knobs: drag (shift = fine), wheel, double-click / right-click = default. Selectors: click / right-click.
The parameter list the host shows follows the same order. Headless screenshots: `sh desktop/build.sh tools`, then
`desktop/build/editor_png out.png "c600,36"` (script: clicks, drags, wheel; see the tool).

## Presets

The factory bank includes plucked, bowed, struck, and sustained instruments, including Harpsichord, BBroads, Brassiano,
Drum Resonator - Ext In, and Grand BBDiano. Crunchy Pluck uses the tube stages and is level-matched to the other factory
presets. Browse the complete bank from the plugin preset selector.

**Your own presets** (1.2): SAVE in the editor's header writes a text file to `~/.local/share/BBrigadier/User Presets` (Windows:
`%APPDATA%\BBrigadier\User Presets`), outside the plugin, so an update never touches it. They follow the factory presets in the list,
marked USER. A `*` after the name: the settings have changed since. [Content/Parameter Guide.md](<Content/Parameter Guide.md>) explains every parameter, the preset format and how to get a
darker / brighter / fuller sound; it is made by `python3 tools/make_param_guide.py`.

## Release 1.2.0

> **Automation from 1.1.x: check it once.** New controls moved the numbers of lane B's parameters, the global ones and Preset, so
> automation recorded on those in 1.1.x may move a different control and has to be drawn again. From 1.2 on the numbers are frozen.
> Saved projects and presets load as before.
>
> **If you automated A or B Amp Env, move that automation to Amp Amount (Off = 0%, On = 100%) BEFORE updating. In
> REAPER the old automation is dropped on opening and permanently lost when you save. Back up the project first.**

Already updated? Don't save the project. Go back to
[1.1.1](https://github.com/esazhin/BBrigadier/releases/tag/v1.1.1), open your backup and move the automation there.

New sounds
- **HARMONICS**: FM overtones on the ringing resonator, nine ratios; the note itself stays as it is.
- **SPILL**: a second, metallic body behind the loop, from odd harmonics through bell and gong to bar.
- **FM strike** as an exciter, with its own depth, ratio and envelope.
- **Exciter 2 can do what exciter 1 does** (Hammer, FM); only Ext In stays with exciter 1.
- Two factory presets: **FM Chord Monster** and **Reese Bass**.

Presets
- **SAVE** in the desktop editor keeps your own presets outside the plugin; a `*` marks a preset you have changed.
- A preset's number now changes together with its sound, and a project saved in between never holds a bit of both.

Lighter
- Heavy patches take less CPU on the MPC (FM Chord Monster, two notes: 36 -> 30 % of a core on a Live III). The CLOUD reverb alone
  costs up to 44 % less, on the desktop too.
- Released notes that can no longer be heard stop sooner in presets that use GRAIN.

Hosts
- **The old Amp Env switches are hidden from hosts.** Amp Amount replaced them, but hosts still listed them: after a
  reload they read Off with the envelope fully on, and turning them Off did nothing. Projects saved with Amp Env On
  still open with Amp Amount at 100 % and sound the same (now on the MPC too).
- MIDI controllers have names in the VST3 parameter list ("Ch 1 CC 74"), and the Windows files carry their version.
- The MPC has screens for all the new controls.
- A [parameter guide](<Content/Parameter Guide.md>) explains every control.

Thanks to Sam for the bug reports, the ideas and the Amp Env fix.

## Release 1.1.1

- **Fix: Bitwig and other hosts that run several instances in one process** no longer crash when an editor window
  closes (the editor now draws each frame in memory).
- **Fix: BBD clock bleed ends with the note.** At high settings it could hold itself open and whine forever.
- **DICE on the MPC**: DICE and BACK pills in the MASTER tab header; desktop and MPC share one algorithm.
- **DICE rolls stay audible**: it follows the signal through exciters, resonator and output filter and rerolls any
  stage that would silence the patch; exciter levels start at 50 %, XY is left alone, and the Cauldron is switched on
  whenever its mix is used.
- **Preset list** stays inside the plugin window and scrolls (wheel or scrollbar).
- **Four new factory presets**, all DICE rolls: Dark Side Breath, Near Race Track, Night Bees, Answering the Prayer.

One UI-only parameter (Dice) was appended; existing projects and automation are unaffected.

## Release 1.1.0

Version 1.1.0 adds new ways to excite the resonator and a reorganised MPC screen:

- **Resonator Stiffness and Brightness**: stretched, piano-like partials and a treble that survives the loop.
- **Hammer exciter** (exciter 1): a felt-to-steel hammer striking the loop, with strike position, mass and a body thud.
- **Sample exciter** (both exciters): play a WAV file into the resonator; factory samples include real piano hits.
- New factory presets, among them Hammer Piano, Layer Keys, Belle's Keys, Ample Sample and BBrandissiano.
- **MPC screen reorganised** to follow the desktop editor's flow, with MORE tabs whose page buttons hold the detailed
  settings, bigger text (SDK 1.2 rules), and a touch anywhere in a row selecting that row's Q-Link group.
- **CPU on the MPC**: effects (reverb, chorus, delay, cauldron, tube) now rest when they get silence; a pressure tube
  under the top bar shows the plugin's load, and a one-time notice gives tips for heavy patches.

Parameters were added in this release. Saved projects and presets load as before (by parameter id), but DAW
automation lanes on lane B and the global controls point at new indices.

Builds are available for MPC, Linux CLAP/VST3, and Windows CLAP/VST3 in the
[GitHub release](https://github.com/esazhin/BBrigadier/releases/tag/v1.1.0).

### Release 1.0.0

Version 1.0.0 supports up to 32 voices (16 per lane), adds the BBD Chip Lab and Tube Lab, and includes updated skins
and refined factory presets. See the [1.0.0 release](https://github.com/esazhin/BBrigadier/releases/tag/v1.0.0).
