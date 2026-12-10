# BBrigadier (ExciteBBD)

![BBrigadier CLAP main plugin page](docs/bbrigadier-clap.png)

An exciter / resonator synth voice whose resonator is a **bucket-brigade delay line** (BBD) in a filtered feedback
loop, the per-voice architecture of Morphor's ECHON 6 (used as the reference; ExciteBBD contains nothing from it).
CLAP on the desktop for fast iteration; the same engine is written against Akai's MPC plugin SDK for the port.

**v0.2: 2 lanes x 8 voice cards, 2 exciters per voice** (UB-Xa-style voice cards: one panel per lane, every card
its own components).

* **Lanes A / B**, each a full panel. **VOICES** (- 0..8 +; 1 = mono with legato / glide) per lane: what isn't added
  costs nothing, and cards that have died away sleep. **Lane Mode**: Layer (every note on both), Split (A below the
  split key, B from it), Channel (A = MIDI ch 1, B = ch 2). Sustain pedal (CC64).
* **Per voice**: EXCITER 1 (+ EXT IN) and EXCITER 2 (switch on to add it), each VCO shape morph + tune/fine + S&H
  noise + its own DADSR, mixed by BLEND into the voice's own BBD resonator.
* **ANALOG** (per lane): every card has fixed tolerances (VCO tuning +-4 ct, BBD clock +-3 ct, loss per pass +-10 %,
  filter cutoffs +-0.12 oct, envelope times +-12 %, level +-1 dB, LFO rate +-8 % and its own LFO phase), a slow pitch
  drift (+-6 ct) and free-running oscillators, all scaled by ANALOG. **SPREAD** sets the stereo width, **SPREAD BY** how: Key (C0 left,
  C3 centre, C6 right: one key always in one place) or Voice (each card its own place, OB / UB-Xa: chords fan out,
  but a key lands wherever its card is, which depends on which tails still ring).
* **ASSIGN**: free cards are taken in turn (Rotate, OB / UB-Xa: repeated keys get different cards) or from card 1
  (Reset). **STEAL**: a stolen card's old ring sweeps to the new pitch (Chirp) or fades out in 5 ms first (Clean).
  **KEEP LOW**: the lowest held note is never stolen.
* CPU (desktop, all 16 cards busy, both exciters): 7-25 % of one core at 512/1024 stages, up to 45 % at 2048 on high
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

Uses the inMusic SDK framework and the CLAP headers from the `../Sixteen04` checkout.

```sh
sh desktop/build.sh install                 # -> desktop/build/ExciteBBD.clap, copied to ~/.clap
sh tools/build_tools.sh                     # -> tools/build/render, render_asan, clap_play (tests)
tools/build/render pitch [stages 0-3] [pol 0-1]     # tuning across the keyboard
tools/build/render stress                           # extremes: bounded, finite
tools/build/render bench                            # CPU per stage count / note
tools/build/render render "Bowed BBD" out.wav 36 48 60
tools/build/render regress                          # pass / fail checks (block size, unison, modes, delay idle ...)
tools/build/render fltstress | unistress            # filters at random extremes / random playing with unison
tools/build/clap_play desktop/build/ExciteBBD.clap <preset#> out.wav [notes]   # through the CLAP API (EXTIN=1: saw on the input)
```

CPU (desktop, one voice): 0.4 % of a core at low notes, 0.8 % at C4, 5 % at C6 with 2048 stages.

## Editor

`desktop/editor.h` (X11 + cairo, resizable): preset browser (arrows, wheel, or click the name for the list) and every
parameter in signal-flow order: EXCITER -> ENVELOPE, INPUT FILTER -> BBD RESONATOR -> FEEDBACK, then MODULATION,
VOICE, OUTPUT. Knobs: drag (shift = fine), wheel, double-click / right-click = default. Selectors: click / right-click.
The parameter list the host shows follows the same order. Headless screenshots: `sh desktop/build.sh tools`, then
`desktop/build/editor_png out.png "c600,36"` (script: clicks, drags, wheel; see the tool).

## Presets

Init Pluck, Bowed BBD, Hollow Reed (inverted loop), Crunch Pluck (256 stages, hiss, drive), Wail Lead
(self-oscillating, glide), **Cello** (Eugene's: a self-oscillating loop, feedback 102.9 %, bowed by 8 kHz S&H noise),
**Cello Expressive** (the same with bow onset, vibrato, portamento), Clock Chirp (the envelope sweeps the clock).

## Next

* Listen-and-tune pass on the desktop (levels, ranges, defaults).
* Variants to explore: exciter types (impulse / mallet / bowed friction), two BBDs per voice (coupled or in series),
  compander (NE570) noise character, clock-noise bleed, 6-voice polyphony with per-voice drift, unison.
* MPC port: `plugin.json`, skin, measure CPU on the device (Cortex-A17 worst case), set the MPC clock ceiling.

## v0.3: shared BBD FX and modulation

* **FX tab** (shared, after the lanes; each lane has a Chorus Send and a Delay Send): **BBD CHORUS** (Juno-style,
  256 stages per side, triangle LFO in antiphase: Rate, Depth, Time, Fb, Return) and **BBD DELAY** (4096 stages per
  side, MN3005-like: Sync / Free time, 1/32..1/1 at the host tempo, Fb up to 110 % held by a saturator, Tone, Wow,
  Ping-Pong, Return). The delay time IS the clock: changing it repitches the repeats, long times are darker and
  grittier. CHORUS>DELAY feeds the chorus return into the delay. Idle (no CPU) while nothing is sent.
* **Modulation**: per card, 2 LFOs (Free = own phase per card, Retrig = from each note, Sync = host tempo / song
  position) and routings: source (LFO 1/2, Env 1/2, Velocity, Key, Mod Wheel, Aftertouch, Random per note) -> any
  continuous lane knob (+ the Tune knobs, in semitone steps), depth +-100 % of the knob's range, summed. 16 routing
  slots per lane, stored as parameters (presets, automation).
  * Bitwig-style mapping: click a source's **map** button (MODULATION, lane page): every target glows; drag a knob to
    set that source's depth, double / right click removes it, Esc or a click on empty space ends mapping. Coloured
    outer arcs show each routing.
  * **MOD tab** (per lane): LFO 1 / LFO 2 settings and the 16 routings as a list (the patchbay view: source, depth,
    target in the title).

## v0.4: a filter per exciter, the BLENDER, FX filters

* Each exciter: oscillator / noise -> **ENVELOPE** (amp, faders; AMP / FILTER pages) -> **FILTER** (Sixteen04's eight:
  Cutoff, Resonance, Env Amt +-5 oct, Mode LP > BP > HP, then Key Trk, Vel>Flt, Drive, Accent on hard notes; tabs
  MAIN / MORE). The amp envelope comes first, so a resonant filter rings on after a short envelope. -> **BLENDER**:
  Exc 1 / Exc 2 levels, **HEAT** (mid-band analog-style saturation, a little asymmetric) at **COLOR** (its centre).
  Input Cut moved to the resonator box. BLEND is hidden (50 % = both full; old presets that used it were folded into
  the two levels). A filter wide open, flat, LP, no drive is bypassed (once needed it stays on for the note).
* **FX**: Low Cut / High Cut in front of the chorus (default low cut 250 Hz: a BBD chorus fed lows is mud) and the
  delay (80 Hz). Sends have a square-root taper (shown in dB): 10 % ~ -10 dB, 50 % ~ -3 dB.

## v0.5: output filter, filter models, unison, analog VCOs

* **OUTPUT FILTER** after the resonator (the OUTPUT box: MIX / FILTER / MORE / ENV pages): the same eight controls and
  its own envelope, on the finished voice - the classic sweep. Its CLEAN mode loses some passband as resonance rises
  (as a ladder does) and has a soft ceiling, so a resonant peak on a harmonic cannot jump +20 dB.
* **FILTER MODELS** on all three filters (exciter 1, exciter 2, output): CLEAN and, on the desktop, the Surge team's
  sst-filters: OB 12, OB 24, LADDER, DIODE, K35, WARM, SURGE (levels matched to CLEAN). **QUALITY** (header): HQ runs
  the models, ECO plays CLEAN everywhere; it is kept when presets change. The models make the desktop binary
  **GPL-3.0** (the source stays MIT; the MPC build has CLEAN only). LADDER is the costly one (~0.8 % of a core each).
* **UNISON** (ASSIGN box, UNISON page): Off / Dynamic / 2 / 4 / 8 cards per note, **Uni Detune**, **Uni Width**.
  Dynamic shares the lane's cards between the held notes (one note: all 8; two: 4 each; ...; the bass gives cards up
  last with KEEP LOW). A released note's cards go to the next note, not back to the held ones.
* **ANALOG VCOs**: exciter 1, exciter 2 and the resonator clock of every card wander and jitter on their own (as VCOs
  that never quite agree), and **DETUNE** splits exciters and resonator around the note - the regular beating of
  chords becomes ensemble-like.
* **REL DAMP** is a decay time after note off (Off, 30 % ~1 s ... 100 % ~40 ms), and mutes the exciter's feed into
  the loop. **Aftertouch**: channel, polyphonic and CLAP note pressure, smoothed by **Pressure Ramp** (MOD page).
  Meters on the BLENDER (EXC 1 / EXC 2 / IN) and live bars on the Mod Wheel / Aftertouch buttons.
* **BBD delay**: clock-tracking filters (a long delay's slow clock no longer sings above the repeats), synced up to
  4 s, idles only after a whole delay time of silence.

## v0.6: BBD delay modes

All built from bucket-brigade lines (bbd.h); the BBD DELAY box has three pages: **ECHO** (as before), **MODE**,
**VCA**. Defaults keep every existing preset exactly as it was (Echo, Duck 0, Swell Off).

* **MODE: Echo / Multi-Tap / Pitch Ramp / Slap** (a change fades the return out and in over 5 ms).
  * **Multi-Tap**: several outputs tapped along ONE chain, each with its own reconstruction filter, as the MN3011
    (3328 stages, taps at 396, 662, 1194, 1726, 2790, 3328). **Tap Pattern**: MN3011, Even (1/4 .. 1), Dotted
    (3/8, 3/4, 1), Triplet (1/3, 2/3, 1) - fractions of the delay TIME, which is the last tap; each tap has its level
    and pan, **Tap Spread** (0-100 %, 80) scales the pans. Feedback from the last tap. Ping-Pong: the last tap stays on
    its side (repeats cross), the earlier taps are placed by the pattern. Measured: taps within 0.02 ms of the
    pattern, levels within 0.13 dB (`render taps`).
  * **Pitch Ramp** (-12 .. +7 st per repeat, default +5): an analog pitch shifter in the loop, two 2048-stage BBDs
    with ramping clocks crossfaded by VCAs; every repeat is shifted once more (pitch = the slope of the delay-time
    ramp). Up-shifts stop at a fifth: after each ramp reset a line must flush its old buckets before its VCA opens.
    Like every two-line shifter it is grainy on low, pure tones (sidebands 1/period apart) and the repeats can flam
    slightly. Measured: within ~15 ct per pass, on the beat within 7 ms, no clicks (`render ramp`).
  * **Slap** (**Slap Time** 40-180 ms, 90): one repeat, no feedback, from a 1024-stage chain - four times slower
    clock than the echo at the same time, so its clock-tracking filters darken it (high corner 6.3 / 4 / 2 kHz at 40 /
    90 / 180 ms vs the echo's 8 / 8 / 6.3 kHz). Ping-Pong puts the slap on the other side (`render slap`).
* **VCA**:
  * **Duck** (0-100 %, up to 30 dB) and **Duck Release** (50 ms - 3 s, 400 ms): the repeats are held down while the
    input plays and bloom when it stops; an NE570-style rectifier + log VCA on the return (`render duck`: -7.5 / -15 /
    -30 dB at 25 / 50 / 100 %, back within 1 dB about RELEASE after the input stops).
  * **Swell** (Off, 15 ms - 1.5 s): each repeat fades in instead of starting on its attack. A BBD cannot play
    backwards, so there is no Reverse; this is a Slow-Gear-style VCA on the return whose detector reads taps 10 ms
    before each output of the chain, so the VCA is shut before the repeat's front arrives (`render swell`).
* CPU (the delay alone, 48 kHz, `render dlbench`): Echo 0.4-0.5 %, Multi-Tap 0.8-1.1 %, Pitch Ramp 2-3 %, Slap 0.4 %,
  Swell adds 0.1-0.3 % (of one core).

## v0.7: WARP / SYNC / FOLD on the exciter oscillators

Each EXCITER box has two pages, **OSC** (as before) and **WAVE**: the SHAPE again (sine > triangle > saw > square) and
three amounts that work on any shape and combine, applied in this order (0-100 %, default 0 = the oscillator exactly
as before, every existing preset unchanged; all routable from the modulation slots):

* **Warp**: bends the phase - the first half of each cycle is squeezed into as little as 2 % of it. On the square it
  is pulse width (50 .. 2 %), on the triangle it skews towards a saw, on the sine it is CZ-style phase distortion.
* **Sync**: hard sync. The (warped) wave runs at x1 .. x8 the note (exponential: 33 % = x2, 67 % = x4; the value
  shows the ratio) and restarts on every cycle of the note, so the pitch stays the note's and a sweep moves a formant
  through its harmonics (at whole ratios the synced wave simply is that harmonic). Measured: the period within 1 ct.
* **Fold**: a sine wavefolder, gain 1 .. 7.5 (faded in over the first 20 %). A square has only two levels, so it hardly
  changes - its height dips through silence near 15 %, 46 % and 77 % - folding wants slopes (sine, triangle, saw).

Any amount above 0 runs that oscillator 4x oversampled (band-limited steps at 192 kHz, then two half-band
decimators): the original saw aliases at -34 dB at C7, the oversampled one at -75 dB; sync / warp alone stay at
-45 .. -78 dB, the extremes (everything at 100 % on a C7) about -40 dBFS. At the top of the keyboard with high SYNC the
warp cannot squeeze quite to 2 % and the fold gain is held lower (that is where 4x runs out). Back at 0 the oscillator
returns to the original path after 100 ms and a 5 ms crossfade, phase-aligned (no click). CPU: ~0.26 % of a core per
oscillator while it sounds (all 16 cards x 2 exciters held: +11 %); an exciter whose envelope has closed (a pluck)
costs nothing. `tools/build/render wave` measures it all, `render wavebench` the CPU.

* **OUTPUT AMP** (OUTPUT box, AMP page; switch AMP ENV on the MIX page): a DADSR volume envelope on the finished voice,
  after the resonator, with velocity. The exciter envelopes only decide how long the loop is fed; this one lets a
  ringing note fade on its own while held (sustain 0) without lowering FEEDBACK. OUTPUT tabs follow the signal:
  ENV | AMP | FILTER | MORE | MIX.
