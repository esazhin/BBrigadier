# BBrigadier

![BBrigadier Steamworks skin main panel](docs/bbrigadier-clap.png)

An exciter / resonator synthesizer built around a **bucket-brigade delay line** (BBD) in a filtered feedback loop.
The ECHON 6 was used as an architectural reference; BBrigadier contains no code from it. Available as a desktop
CLAP/VST3 plugin and as a native Akai MPC plugin.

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
* **ANALOG** (per lane): every card has fixed tolerances (VCO tuning +-4 ct, BBD clock +-3 ct, loss per pass +-10 %,
  filter cutoffs +-0.12 oct, envelope times +-12 %, level +-1 dB, LFO rate +-8 % and its own LFO phase), a slow pitch
  drift (+-6 ct) and free-running oscillators, all scaled by ANALOG. **SPREAD** sets the stereo width, **SPREAD BY** how: Key (C0 left,
  C3 centre, C6 right: one key always in one place) or Voice (each card its own place, OB / UB-Xa: chords fan out,
  but a key lands wherever its card is, which depends on which tails still ring).
* **ASSIGN**: free cards are taken in turn (Rotate, OB / UB-Xa: repeated keys get different cards) or from card 1
  (Reset). **STEAL**: a stolen card's old ring sweeps to the new pitch (Chirp) or fades out in 5 ms first (Clean).
  **KEEP LOW**: the lowest held note is never stolen.
* CPU (desktop, 16 cards busy, both exciters): 7-25 % of one core at 512/1024 stages, up to 45 % at 2048 on high
  chords (`tools/build/render poly`).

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

## Release 1.0.0

Version 1.0.0 supports up to 32 voices (16 per lane), adds the BBD Chip Lab and Tube Lab, and includes updated skins
and refined factory presets. Builds are available for MPC, Linux CLAP/VST3, and Windows CLAP/VST3 in the
[GitHub release](https://github.com/esazhin/BBrigadier/releases/tag/v1.0.0).
