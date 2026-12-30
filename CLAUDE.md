# BBrigadier: working notes for Claude

Exciter / BBD-resonator synth (reference: Morphor ECHON 6). One engine on the MPC SDK's
`mpc::Plugin` (`src/ExciteBBD.cpp`), a CLAP wrapper for the desktop (`desktop/clap_entry.cpp`, `EXCITEBBD_DESKTOP`).
Read README.md for the design.
PRODUCT NAME (2026-12-09): BBrigadier (CLAP name, PluginInfo / plugin.json name). Historical code, file and ID names include
org.excitebbd.excitebbd / uid EBBD. On the MPC the name IS the folder ("esazhin - VST - BBrigadier"), native lib
build/native/bbrigadier.so, and skins / presets are looked up by it; mpc_remote export takes BBrigadier. SDK and CLAP are pinned under external/. See README.md for setup.

## Rules
- Parameters are APPEND-ONLY once anything is shared (ids and order). Index 0 gets wiggled by the MPC host.
- Once a parameter has shipped, its ID and meaning are permanent: never reuse, renumber or redefine it. If one has to be
  replaced, plan how its automation will carry over BEFORE release: hiding a parameter (automatable = false) makes
  REAPER drop its envelopes on opening, and the next save loses them. Amp Env (167, lane B 427) stays reserved and hidden;
  its conversion to Amp Amount in endStateLoad() is permanent.
- PARAMETER NUMBERS ARE FROZEN FROM 1.2 (Eugene 2026-12-29: 1.1.x automation may break once, never again). CLAP / VST3 id = engine
  index, so "appended" LANE params moved lane B + the globals in 1.0, 1.1 and 1.2. `regress` compares with tools/render/frozen_params.h
  (never edit it to pass; regenerate only before 1.2 ships). After 1.2: new params after the last global, or a CLAP id of their own.
  PRESET has the fixed id 100000 (clap_play checks). OPEN: whether MPC projects store automation by index (test on the Live III).
- Licence (Eugene 2026-12-08, as Sixteen04): GPL code (Surge sst filters) is allowed on both builds behind a QUALITY
  ECO / HQ switch; a release with it ships GPL-3.0 binaries (source MIT). The SDK is MIT + clean-room VST2 ABI.
- `src/bbd.h` is a port of jpcima/bbd-delay-experimental (BSL-1.0): keep LICENSE-bbd.txt alongside.
- After DSP changes run: `tools/build/render regress` (pass/fail: block-size invariance incl. steals / unison /
  legato, stage switching without dropouts, no allocation in process(), in-place and null buffers, aliasing at C6, ...),
  `pitch 2 0`, `pitch 2 1` (exit 1 past 2 ct; optional sample rate: `pitch 2 0 44100`), `stress`, `fltstress`,
  `unistress` (fail on a runaway: measured at master -24 dB, the soft clip linear, both channels), the same with
  `tools/build/render_mpc` (the MPC build's DSP: no Surge models, kMaxClock 48), under ASan
  (`env -u LD_PRELOAD ASAN_OPTIONS=verify_asan_link_order=0 tools/build/render_asan ...`), and `clap_play` for the CLAP
  layer (`EXTIN=1|side` turns lane A's Ext In up and feeds a saw, `OVERSIZE=1` sends more frames than promised).
  Threads: `TSAN=1 sh tools/build_tools.sh`, then `tools/build/render_tsan guirace` (no race may be reported).
  Test renders go to $RENDER_OUT / $TMPDIR / /tmp.

- Eugene's own presets: MorningDAW saves them as `~/.local/share/Morningdew Media/Morningdew MorningDAW/Settings/
  instruments/BBrigadier/*.mdpreset` (older ones in instruments/ExciteBBD/; JSON; `state.data` = base64 MPCP chunk + 1 byte preset index). Params map by id.
- SOURCE LAYOUT (split 2026-12-13, verbatim moves, all 164 preset / screenshot hashes identical). Still ONE translation
  unit everywhere (render / CLAP / MPC include ExciteBBD.cpp; the MPC build compiles src/*.cpp only: never put a .cpp in src/):
  * src/ExciteBBD.cpp = the class (param enum, members, declarations) + src/engine/: params.h (constructor = globals,
    addLaneParams), format.h (value text), state.h, presets.h, panel.h (fillLane / mappable / readLane), notes.h (MIDI,
    allocation, unison), process.h (prepare / reset / process / FX chain / live values).
  * src/voice.h = the card (class Voice) + src/voice/: settings.h (LaneSet & parts, mod consts), osc.h (MorphOsc),
    envelope.h (DADSR), filter.h (VoiceFilter), granulator.h, stiffness.h, hammer.h.
  * desktop/editor.h = includes only + desktop/editor/: model.h (EditorHost / Section / Frame), ui.h (class Ui decl),
    ui_input / ui_anim / ui_layout / ui_dice / ui_draw / ui_draw_ctl / ui_pipes .h, window_win32.h, window_x11.h, png.h.
  * tools/render.cpp = dispatcher + tools/render/: host.h, measure_delay.h, spectrum.h, cmd_*.h (command groups; each
    returns kNotMine for a command it does not own).
  Long member functions live out of the class as `inline Class::name(...)` in those files; add new ones the same way.
- Editor: `desktop/editor.h` (-> desktop/editor/) + `editor_bind.h` (sections). editor.h #undefs Xlib's Bool/None: include it AFTER the engine.

- Engine split: `src/voice.h` (one card: 2 exciters -> BBD loop, tolerances, drift), `src/ExciteBBD.cpp` (params per
  lane: lane A = v0 ids, lane B = "b_" + id; allocation; modes; presets). see the enum for counts (v0.9: 176 per lane + 50 globals = 402, 403 in CLAP with PRESET). Editor sections hold lane-LOCAL ids; CLAP pages/modules are generated from them.
- Count param indices from the enum (kLaneParams), don't guess: editor_png `v<id>` asserts on a bad index.

## Learned
- Gain staging: -6 dB per voice so a 4-note chord fits; BBD hiss must follow the voice (VCA) or released cards never
  sleep.
- Feedback as raw loop gain is useless on a knob (decay ~ 1/(1-g)): map the knob to loss per pass, (1-x)^2.
- Fb loop compensation must be frequency-selective (peak EQ at f0): a flat gain > 1 makes the loop's lowest mode
  (near DC / a few tens of Hz) grow and the saturator then chokes the real note.
- Don't compensate the in-loop DC blocker's phase: it moves only the fundamental and detunes the harmonics.
- Inverted polarity can't reach ~E7+: the BBD filters' own delay is longer than half a period.
- Stereo spread by voice slot (OB/UB-Xa style) makes one key wander L/R, since the free card depends on ringing
  tails. SPREAD BY (Key default / Voice, appended lane param); `render panlog <preset> [voice]` prints each note's L/R.
- Allocation: ASSIGN Rotate/Reset, STEAL Chirp/Clean (5 ms fade, then a cleared chain), KEEP LOW; `render alloc`
  checks them. tools/build_tools.sh also builds render_asan (it used to be built by hand and went stale).
- Editor is 1480 x 880; OUTPUT sits in the signal-flow row 2. Rows 0 and 3 are full: new controls go on pages
  (group / gpage / gtabs), not new cells.
- v0.3: src/fx.h (shared BBD chorus / delay, per-lane sends). Modulation: fillLane(LaneSet&, plain[]) is the ONE place
  the panel is built; a card with routings rebuilds its own copy from modulated plain values every 16 samples (ModCtx).
  Keep new voice randomness on separate generators (rnd_ hash, rng2_): drawing from rng_ changes every patch's noise.
- Editor pages: Frame::pages {name, lane}; lane pages hold lane-local ids. Pseudo ids kSrcId(src) / kSrcGrid are the
  map buttons. The test harness allocates the engine on the heap (it outgrew the ASan stack).
- Tests: `render fx`, `render mod`, `render modbench` besides pitch / stress / alloc. Delay modes (v0.6): `render duck`, `taps [ms]`,
  `ramp [st...]`, `slap`, `swell`, `dlbench` (CPU per mode); each has a pass / fail line in `regress`.
- v0.4: per-exciter filters (fp(x, FltParam), after the routing slots: kFlt0 = kModEnd). Anything indexing "after
  kMod0" must stop at kModEnd. Editor: Section.faders / group+gpage+gtabs (boxes with pages) / rowSpan (BLENDER).
  `render filter`, `render sends` (wet vs dry per send position).
- Routing TARGET param range is -1..kMaxLaneParams-1 (it once stopped at kMod0 and silently dropped every target
  appended after the slots: the filter cutoffs). `render lfocut` guards it; the routing fuzz targets anything canMap().
- BLEND semantics changed in v0.4: weight = min(1, 2(1-b)) / min(1, 2b) (50 % = both full). Factory presets folded.
- BBD delay at long times = slow clock (375 ms on 4096 stages: ~11 kHz): its images sang at 9-12 kHz. Fixed with
  clock-tracking filters (2-pole in, 4-pole out, ~Butterworth at 0.4 x clock Hz). Any BBD run at a slow clock needs
  them (`render artifacts` prints band energies of the repeats).
- Chord "beating" on sustained presets is equal temperament: near-coincident harmonics of very pure, long BBD tones
  (thirds ~2.5-2.8 dB wobble at Analog 0; fifth 0.5 Hz = theory). Not an engine fault.
- In-loop DC block is 0.5 Hz (was 3 Hz: low fundamentals sat 5-10 ct sharp of their own overtones; `render partials`).
  Pitch test now mean 0.15 ct.
- Low close chords (Am 2nd inv E2 A2 C3, `render amchord`): ~21 Hz roughness 2.5 dB vs 1.4 dB for plain saws. Cause:
  held tones are fundamental-heavy (2nd harmonic ~-13 dB vs a saw's -6). NOT the loop filters (Fb Cut 20k changes
  nothing): the in-loop tanh limits the level and favours the fundamental; Feedback 90..99 then sound the same while
  held (`render spec`). EXPERIMENT_AGC in voice.h (kAgcKnee, env AGC=0.15) restores a saw spectrum but only cuts the
  roughness 2.5 -> 1.9 dB, and loses resonance character. Off by default; undecided.
- REL DAMP (v0.5) = a T60 after note off, 4 s x 0.01^d (100 % ~40 ms), and it mutes the exciter's feed into the
  loop at the same rate (a long exciter release used to keep the string ringing). `render reldamp`.
- v0.5 VCO model (Eugene's ears, E2-A2-B2 test): per-card independent wander + jitter for exciter 1, exciter 2 and the
  resonator clock (rng3_, scaled by ANALOG), and DETUNE (appended lane param: exciters vs resonator split, side
  alternating by card). Regular beating between chord notes is what sounds "digital"; plain detuned saws beat too.
- Aftertouch arrives three ways: MIDI channel pressure (0xD0), polyphonic aftertouch (0xA0, per card: setPressure) and
  CLAP note expression PRESSURE (clap_entry turns it into 0xA0 / 0xD0). The editor's Mod Wheel / Aftertouch buttons
  show the live value (EditorHost::srcLevel). `render aftertouch`.
- FB TRACK, measured (`render fbtrack`, fb 90, -20 dB): 0 % lows ring ~3 s, E6 dies in 40 ms; 100 % evens it out
  (0.7-1.8 s). Inaudible on held, self-sustaining patches (Bowed BBD): it only shows on plucks across the keyboard.
- AFTERTOUCH is smoothed per card (PRESSURE RAMP, lane param kAtRamp, default 300 ms to ~95 %, atSm_; the editor bar shows the ramped value): keyboards send pressure a beat after the note and in a burst, which
  on a wide routing sounded like a second attack.
- Meters: Voice::takeMeters (exciter 1/2 after their levels, resonator input) -> ExciteBBD::liveMeter(lane, j), ~300 ms
  fall, the hardest-hit card. Editor: Frame::faderMeters (beside a fader) and Section::meterRight (box edge, BLENDER
  "IN"). editor_png `n<note>` plays a note so screenshots show them.
- v0.5 filters: three VoiceFilter per card (voice.h): exciter 1, exciter 2, OUTPUT (after the resonator, its own env).
  Params: fp(x, FltParam) with x 0/1 = kFlt0 blocks, x 2 = kOutFlt0; MODEL fm(x) = kFModel0 + x (appended); global
  QUALITY (ECO/HQ). Models = desktop/hq_filter.h (sst-filters, GPL-3.0), only with EXCITEBBD_HQ (CLAP + test tools;
  the MPC build is CLEAN only). Build flags use -isystem for sst (its own warnings). Filters update every 16 samples
  in control() (they used to update per host block unless modulated: zippered env sweeps); noteOn sets ctrl_ = 0 so
  a note's first sample runs a control step. `render outfilter` (levels per model, sweep, CPU), `render fltstress`.
- Model level trims re-measured at res 0 (DIODE, K35, WARM, SURGE). LADDER costs ~0.8 % of a core per instance
  (16 voices x 3 filters = +40 %); the others ~0.1-0.15 %.
- v0.5 UNISON (lane: kUnison Off/Dynamic/2/4/8, kUniDetune, kUniWidth; editor ASSIGN box page UNISON): engine
  noteOnUnison(); Voice::setUnison(idx, n, ...) fans a stack out (detune / pan, 1/sqrt(n) gain, glides when re-shared).
  DYNAMIC = voices / held notes each; takes free, then released, then cards from the biggest stacks (KEEP LOW: the
  bass last). Released notes' cards are not handed back to held notes (no attacks inside a sounding note).
  `render unison` (stacks as notes arrive), `render unistress` (random playing: a pressed key always sounds).
  Stack layout = Sixteen04's STACK SPREAD law (Eugene asked for it: pairs open from the middle, the first pair
  furthest): members pair off L/R (odd: member 1 centred), UNI WIDTH 0..200 % puts the first pair at w (cap 100 %),
  later pairs at w / (1 + j/(P-1)), all out at 200 %; the first pair is also the most detuned (left flat), inner
  pairs spaced unevenly (golden-angle offset). Spread around the KEY's place scaled to the room on each side;
  by-voice spread ignored for stacks. Defaults detune 40 ct (below ~30 it hides in the analog drift; Eugene heard it
  at 50), width 150 %. `render uniwidth <preset> <width> <detune> [key]`: L/R corr,
  side/mid, wobble (wobble sums L and R power: hard-panned members do not beat there).
- v0.5 review fixes (worth remembering): beginBlock must envPan from the card's MODULATED panel (cur_), else routed
  Level / Pan / env times depended on the host block size (`render regress` checks 16..4096 frames bit-identical);
  every note-on path must setUnison (mono too); auto stage halving grows back (hysteresis x4); FX idle waits a whole
  delay time and then clears; CLAP state load resets params to defaults first (older chunks); routing-slot sections
  are marked Section::slot (titleId alone means "a value in the title"); the filter models are all built at activate
  (no allocation on a switch); QUALITY survives preset changes; output filter: CLEAN passband compensation + a soft
  ceiling at 2 (a resonant peak on a harmonic was +23 dB).
- STEAL dip (Eugene's Cello, Dynamic unison, fb 102.9 %: "an obvious click when voice stealing happens"): a
  self-oscillating loop is at full level at once, so a card switched to a new key in place had no attack at all. Now a
  sounding card taken for a new pitch (no glide) dips out (8 ms cosine), switches pitch / pan / detune at the bottom
  on the same chain (CHIRP) or a cleared one (CLEAN), and rises back (10 ms). Re-shared stack members move at 40 ms
  (panSlow_). Eugene confirmed: click "pretty much gone". Sample-difference / band-energy click detectors are BLIND here (BBD hiss + a square-ish saturated loop
  hide a 0.3 step): reason from the mechanism, trace one card (Voice::dbgY_), and let Eugene listen.
  `render uniwidth <x.mdpreset>` etc. load MorningDAW preset files (usePreset / loadMdPreset).
- v0.6 globals: CHORUS ON / DELAY ON (off = no input: sends and chorus>delay zeroed, the tail rings out, then idle),
  OVERLAP (kSplitFade, semitones up from SPLIT KEY; Split mode only): A plays below split+overlap, B from split; on the
  shared keys LaneSet::keyGain (xfLo/xfN/xfSide, copied into the modulated panel like hq) fades A out / B in, equal
  power, the key's centre ((k + 0.5) / n: no shared key fully silent). Editor header boxes 96 px (5 boxes).
  `render regress` checks both.
- EXT IN (v0.6 law): 0..50 % adds the input (x2 gain law as before, so old presets <= 50 % unchanged), 50..100 % fades
  exciter 1's oscillator / noise out (100 % = input only; Eugene: there was no way to hear the input alone).
- CLAP audio inputs: port 0 "Exciter in" (main) + port 1 "Sidechain" (non-main: what hosts offer as an instrument
  sidechain), summed into EXT IN. `EXTIN=1 | side clap_play ...` feeds a saw on either. MorningDAW (2026-12-08) mixed a
  track-to-track audio route AROUND the plugin (heard dry, IN meter dead); its clap-scan-cache.txt was stale (v0).
- v0.6 DELAY MODES (fx.h; globals appended after kSplitFade: kDlDuck, kDlDuckRel, kDlMode, kDlTaps, kDlSpread, kDlRamp,
  kDlSlap, kDlSwell; editor BBD DELAY box pages ECHO|MODE|VCA). Echo with duck / swell off is bit-identical to before
  (checked by rendering all presets against a build with the old bbd.h / fx.h). bbd::Line taps: tick() is
  run<false>() of one template body, tickTaps() run<true>(); never edit one path without the other.
- DUCK: dB-domain gain computer (linear 1/(1+k env) was -15 dB at 25 % on a loud send and nothing on a quiet one).
- MULTI-TAP: taps read buckets k stages from the input (imem_ - k), each through its own copy of the output filter;
  the clock-tracking rc filters run once per output side on the tap mix (same clock = same images). MN3011 runs a
  3328-stage chain. Mode / pattern changes fade the return 5 ms, then clear the chain (`regress`: mode switch).
- PITCH RAMP cannot ramp the 4096 main chain: a BBD is a FIFO in clock ticks, so after a ramp reset the buckets hold
  samples written at the old clock that come out at a wrong pitch for a whole echo time (and the echo time would
  wander). It is an analog doppler shifter instead (BbdShifter: 2 x 2048-stage lines, sawtooth clocks, sin^2 VCAs) in
  the loop before the main chain. Linear delay ramp slope r -> ratio e^-r EXACTLY per pass (scratch test: 0.0 ct).
  Each line's VCA stays shut while its stale buckets flush (tau0 (e^r - 1) / r): flushing after an up-ramp happens at
  the long end, so up is limited to +7 st per pass; down to -12. A periodic shifter makes a sine into sidebands
  1 / period apart: measure pitch with the spectral CENTROID (render ramp), not the peak bin or autocorrelation. Span
  40 ms (period 80..600 ms) trades pitch definition (longer period) against the flam between the two lines.
- SLAP = 1024-stage chain (4x slower clock than the 4096 at the same time: its tracking filters make it dark), one
  repeat, fb ignored, ping = opposite side.
- REVERSE was not built: a BBD cannot run backwards (it needs random-access memory = digital). SWELL is the honest
  substitute: a VCA on the return, shut by an onset detector and swelling back (square law); the detector reads
  lookahead TAPS 10 ms before each output (same chain), so the VCA is shut before the front arrives.
- SEND law (v0.6): dB = 6 - 20 (1 - x)^1.6 (10 % -11, ~53 % unity, 100 % +6 dB). The sqrt law before it put the upper
  half into 3 dB and topped out with the echoes 4 dB under the dry (`render sends`). No factory preset uses sends.
- v0.7 WARP / SYNC / FOLD (lane params appended after kUniWidth: kExWarp, kExSync, kExFold, kEx2Warp, kEx2Sync,
  kEx2Fold; ExcSet warp/sync/fold 0..1; editor EXCITER boxes OSC|WAVE, groups 7 / 8). MorphOsc::process(morph) is the
  untouched original; process(morph, w, s, f) calls it while all three are 0 (all presets bit-identical: checked by
  rendering every preset against the old build, and `regress` compares with a verbatim copy, OldMorphOsc). Any
  amount > 0: 4x path = stateless slave phase r * master (sync = restart for free), naive wave -> folder -> 2-point
  polyBLEPs of the FOLDED jumps (wraps, square edge at the warp point, sync restarts) -> Hb19 + Hb47 half-band
  decimators. Its phase leads by kLatency (13.25 samples x inc) so both paths line up (-111 dB on a sine): kept 100 ms
  after 0, then a 5 ms crossfade. `render wave` measures, `render wavebench` CPU.
- Gotchas found: `d2.process(d1.process(a), d1.process(b))` - argument order is unspecified (GCC: right to left), the
  half-band stages ran on swapped pairs (-28 dB of aliasing). Folding a BLEP'd step aliases badly (the in-between
  samples run through the folder's turns): fold the naive wave, BLEP the folded jump. At 4x, two band limits are needed
  at the top (C6+ with sync): warp's squeezed half >= 3 sub-samples, fold gain capped so the folder turns <= 0.25
  cycle per sub-sample. Worst measured aliasing then -39 dBFS (C7, sine, all 100 %), i.e. the original saw's own.
- An exciter whose envelope is silent (idle, or sustain 0 held: every pluck) skips its oscillator (MorphOsc::skip moves
  the phase as process would; bit-identical). The 4x path costs ~0.26 % of a core per oscillator (all 32 busy: +11 %),
  nothing on plucks once their exciter envelope has closed.
- FB TRACK law (v0.7): the knob blends each note's decay RATE geometrically, r0^(1-t) r1^t (0 % raw loop, 100 % like
  C3; both ends unchanged). The flat feedback never exceeds the knob's gain (a first try that did made E6 ring forever:
  the loop's lowest mode): the peak EQ at f0 gives back the rest. 50 %: E5 0.36 s, E6 0.14 s (was 0.20 / 0.04).
- Editor Frame::activeIn {control, selector, value mask}: a global control dims unless its selector is in one of those
  values (the delay MODE's own settings; Slap rests Sync / Time / Div / Fb / Tone).
- OUTPUT AMP envelope (v0.7, lane kAmpOn..kAmpVel, LaneSet::amp): a DADSR VCA on the finished voice after the
  resonator (the exciter envelopes only set how long the loop is FED: Eugene's kalimba sustained while held). Off by
  default; runs always, applied when on; with it on a card sleeps once it has closed after note off. OUTPUT tabs in
  signal-flow order ENV | AMP | FILTER | MORE | MIX (kOrder in editor_bind out()); the on switch is on MIX.
- DEEP REVIEW (CODE_REVIEW.md, 2026-12-08), what came of it:
  * CPU: gprof says the BBD tick loop is ~80 % of an instance, control() ~1.5 % (the review's transcendental counts
    are real but small). bbd.h now: shared read-only Tables per (sample rate, filter pair) (Tables::get, cached, never
    freed), CONJUGATE-REDUCED filters (1 real + 2 complex terms, real parts only), a guard row (no clamps), write /
    read ticks in pairs. Bit-identical at 16 bits on every factory preset; 16-voice C4 chord 46.5 -> 24.5 %, BBD Pad
    30.6 -> 16.5 % of a 5950X core; an instance ~2 MB -> ~0.45 MB. BBD_REAL (default double) switches the running
    filters to float: -66..-87 dB from double, no faster on x86 - for ARM, decide once measured on an MPC.
  * The SDK's own rule of thumb is x15-25 desktop -> A17 (MPC Live / One / X): 16 voices of BBD Pad still do NOT fit
    there. MPC defaults will need fewer voices / stages (a decision for Eugene with device numbers).
  * readLane only rebuilds a lane's panel when a value moved; beginBlock only marks the card (panDirty_): envPan runs at
    the card's next control step. A steal's dip holds the old place until its bottom. Stolen / re-shared / legato
    cards used to keep the old note's pan and gain until the next host block (block-size dependent).
  * bbd::Line::resizeKeep resamples the chain on automatic stage switches (it cut the ring, then read zeroed buckets:
    a dropout on a bend back down). Regrowth at 80 % of kMaxClock (was 50 %: on the MPC a bent note never got its
    length back).
  * The editor's live values are relaxed atomics published at the end of process() (ExciteBBD::Live); TSan was
    reporting races. CLAP process chunks to the activate size instead of allocating; version 0.7.0.
  * Verified NOT problems: index 0 (kExcShape) - the MPC restores its value (SDK dsp-cookbook #9); the float 0.5 Hz DC
    blocker cannot limit-cycle (1 - r = 3e-5 >> float eps); the two `chord` handlers in render.cpp are different
    commands (with / without notes).
  * Open: state load resets params on the main thread while audio runs (a brief mixed patch); the file split
    (review section 3: Eugene OK'd it - wait until the parallel SKIN work in ExciteBBD.cpp / desktop/ is finished).
- ATTACK LAW (v0.8, Eugene OK 2026-12-08): DADSR attack reaches 1.0 AT the time shown (rate ln(1.3/0.3) per time; it
  used the decay law and got there at 31.9 %). The extra state is "EBX" + version (1); a state without it is older and
  ExciteBBD::endStateLoad() multiplies its 12 attack params by kOldAttack (0.3188): old projects / .mdpresets sound the
  same (checked -80 dB on Eugene's Cello). Wrappers call beginStateLoad() / endStateLoad() around internalLoadState
  (CLAP stLoad, render's loadMdPreset). Attack ranges now 0.03 .. 5000 ms; factory values and defaults converted.
- DADSR RETRIGGER (2026-12-09): an envelope retriggered while it still has a level (mono / legato-off note into a
  ringing one) attacks no faster than kRetrigMs (3 ms); from silence exactly as set. Eugene's Wail (Amp Env on, attack
  0.16 ms) clicked on every re-played note: the amp VCA stepped back up on a ringing loop (217 x the hiss in > 8 kHz).
  A sound that drops to silence exactly at C3 = an L-R (one channel inverted) monitoring chain: Spread By Key centres C3.
- MPC BUILD from project root after submodule setup and patching:
  `python3 external/mpc-sdk/tools/build.py .`, then `external/mpc-sdk/.sdk-tools/host_sim build/native/bbrigadier.so test --seconds 4 --notes 48,52,55,60 --block 128`.
  Use `external/mpc-sdk/tools/mpc_remote.py` for device commands.
  CPU on the device: src/cpu_log.h (MPC build only) writes excitebbd-cpu.txt in the plugin folder every 5 s (preset,
  cards, avg / peak % of the block); fetch with `mpc_remote.py <ip> export ExciteBBD --out <dir>`.
  Deployment target: MPC Live III internal drive, `--drive 1`, `update`/`add` then ONE
  `restart`, ONLY when Eugene says so for that build; his "push it" covers the restart too, no save warning (2026-12-29).
  Browser image: skins/browser_images/soundsmode.png (270 x 110, confirmed 2026-12-09). MEASURED on the Live III
  (2026-12-09, excitebbd-cpu.txt): Cello 8 cards avg 13.9 % / peak 20.3 % of the block (~1.7 % per card); 16 voices
  fit, no MPC voice / stage cuts needed. Eugene: Sixteen04 + 2 ExciteBBD tracks = 16 % on the MPC meter.
- FACTORY PRESETS ARE FILES (2026-12-09): Content/Presets/NN Name.preset ("id = value", plain values, only non-defaults;
  src/preset_file.h), read in the constructor, no rebuild: reload the plugin. Found at <plugin folder>/Content/Presets
  (MPC: build.py copies Content/; render / clap_play find the project's via plugin.json), else $BBRIGADIER_PRESETS, else
  ~/.local/share/BBrigadier/Presets (a symlink to the project's folder: the installed CLAP in ~/.clap uses it). No files
  = one "Init". Eugene's MorningDAW presets -> files: `render mdpreset <in.mdpreset> <out.preset> [name]` (reads back
  and prints the worst difference). The move was bit-identical on all 12 presets.
- AMP AMOUNT (v0.9, Eugene 2026-12-09): lane kAmpAmt ("aamt", appended) 0 = transparent .. 100 = the full AMP VCA
  (y *= 1 - a + a * env * vel; a = 1 is bit-identical to the old switch). kAmpOn leaves the screen but stays a param:
  fillLane treats On as 100 %, endStateLoad moves On -> Amount 100 / On 0 (Eugene's Wail converts). A card sleeps on a
  closed AMP only at 100 %. Velocity (avel) leaves the screen too (Eugene: no use for it here).
- CAULDRON (v0.9, src/cauldron.h; Eugene's "boiler" idea, named by him): shared granular FX. Lane send kSendCa,
  globals kCaFlame..kCaOn, kChToCa, kDlToCa, kCaSize/Rate/Soft, kCaHMode..kCaColour. Order chorus -> delay -> cauldron;
  DELAY>CAULDRON renders the delay wet into fxL_ first (only when > 0: else bit-identical).
  REBUILT 2026-12-09 (Eugene "not impressed" by the first, BBD-tap version: 12 taps + 3 big lines, Poisson timing, no
  per-grain pitch, everything dark / gritty). Now: 1) GRAINS the Grainology / Mini-Grain way (MIT, rewritten in float):
  the pot = a digital recording buffer (DEPTH), up to 48 grains with their own speed (linear interp; pitch, sometimes
  backwards), steady stream + jitter growing with FLAME, log-normal sizes, big bubbles pitched down (PITCH), output /
  sqrt(overlap). A grain never reads past the writer or wraps into new samples. 2) BBD COLOUR: the mix through a
  1024-stage chain per side (8..60 ms: more = darker) with clock-tracking filters. 3) HARMONY (Seabee Harmochorus idea,
  Eugene's modes Still / Drip / Stream / Bucket / Steam / Waterfall / Tide / Geyser): three fx.h BbdShifter voices,
  VOICE 1/2/3 semitones -12..+7 (one BBD ramp pass), L / R / centre, MOTION Hz for the moving modes, Bucket / Geyser
  react to big bubbles. CPU (desktop): grains 0.3 %, colour 0.5 %, harmony 2 %.
  FLAME scales INTENSITY (x200^(f-.5)) and BUBBLE SIZE (x6^(f-.5)) from their knob values. SOFTNESS (Eugene: 0 clicky,
  50 % no clicks, 100 % swells): rise = soft x 50 % of the bubble, at least 1.5 + soft x 8.5 ms, bubbles x (1 + soft^2).
  LESSON (first version): any BBD at a slow clock needs clock-tracking filters, or its staircase clicks; measure clicks
  with a 3rd difference of the WET (render minus a send-0 render) - softness not moving it pointed at the BBD.
- CAULDRON = AN INSERT (2026-12-09, Eugene): lane kSendCa is now CAULDRON MIX (linear, 0 dry .. 100 % only the
  cauldron; name "Cauldron Mix", id still "sendca"). Order: lanes -> cauldron -> chorus -> delay. Its output: RETURN
  into the mix + its own sends CAULDRON>CHORUS / >DELAY (globals kCaToCh, kCaToDl). CHORUS>CAULDRON / DELAY>CAULDRON
  come back ONE CHUNK LATE (prevCh/prevDl buffers) and the cauldron input is soft-clipped then: a loop that cannot
  run away (all routes 100 %, chorus fb 90, delay fb 105: -16..-24 dB, bounded). Lane FX sends take the DRY part.
  Mix is EQUAL POWER (cos / sin; 0 and 100 exact) and the cauldron is LEVEL-MATCHED to its input (power follower
  ~300 ms, x0.25..16, holds while the input is silent / lid closed); Return default 100 %. Measured vs dry (Bowed
  BBD chord): Flame 100 +0.1 dB, 50 -2.1, 20 -7.3 (sparse bubbles = gaps). Voice semitones show "0 st" (was "-0").
  Eugene's best sound so far: the cauldron as THE sound - lid closed, Tide, softness 100, motion 0.08 Hz, flame 100,
  lane A full, lots of delay into it.
- EXCITER 1 GRAIN (v0.9 TEST, Eugene 2026-12-09: the Cauldron as an effect sounded "noise, not musical"; try the
  Grainology method AS AN EXCITER): lane kGrMix..kGrFreeze (appended after kSendCa), voice.h GrainSet + Voice::grain():
  per card a ~0.7 s buffer of exciter 1 AFTER its envelope and filter, 16 Hann grains (steady stream + 30 % jitter,
  linear interp, random pitch +-, position + scan + spread, / sqrt(overlap)) replacing / blending exciter 1 before
  the BLENDER and resonator. FREEZE: the capture ends when the buffer is full or exciter 1's envelope goes silent (a
  pluck = its strike), then grains roam it while the key is held (a pluck sustains: -28 dB held vs dry dead by 0.5 s);
  the plain exciter plays until the first grain (the strike stays). 300 ms fade after note off. Editor: EXCITER 1 tab
  GRAIN (6 cells: Mix, Size, Density, Spread, Pitch, Freeze; Position / Scan automation only, Eugene 2026-12-10) - editor_bind.h edited
  by Claude with Eugene's OK (the skin agent's file).
- GRAIN ON EXCITER 2 (2026-12-10): voice.h struct Granulator (one per exciter per card, Voice::gran_[2]; exciter 1
  keeps its old seed: presets unchanged), LaneSet::gr[2], lane params kGr2Mix..kGr2Freeze ("gr2mix".."gr2frz",
  appended, 8 after kGrMix). EXCITER 2 has a GRAIN tab too. Cell labels inside an EXCITER box drop "Grain " /
  "Grain 2 " (editor.h label code: the tab says it). Memory: 2 x ~128 KB buffer per card at 48 kHz.
- MASTER REVERB (v0.9, src/master_reverb.h): globals kRvOn..kRvAmt (after kDlToCa), on the whole mix before MASTER.
  Engines CLOUD (CloudSeedCore, MIT, external/ - LOCAL PATCHES in external/VENDORED.md: smaller buffers, no
  allocation in UpdateLines), PLATE (Surge Reverb 2), HALL (Surge Reverb 1). SIZE Spoon..Silo = kRooms table (line ms,
  decay, diffusion, pre-delay, mod rate, brightness, line count); DECAY x0.25..x4, TONE +-2 oct, PRE adds ms. Size /
  engine change = 25 ms fade out, apply, 60 ms in; CloudSeed is never cleared on the audio thread (~26 MB memset).
  Trims to CLOUD: Plate x1.7, Hall x0.4 (wet energy). CPU (desktop): Cloud 1 % (Spoon, 4 lines) .. 4.8 % (Silo, 12),
  Surge ~0.2 %. Off by default (factory presets bit-identical). Cloud falls back to Plate above 96 kHz.
- MPC BUILD NOW C++20 + third-party includes: mpc-build.json "cxxStd" / "includeDirs" (external/patches/mpc-sdk-build-options.patch). Surge on ARM goes through external/simde; fmt header-only (external/fmt,
  FMT_HEADER_ONLY). Desktop scripts add -isystem sst-effects + external/CloudSeedCore. The old "MPC = C++17, CLEAN
  only" rule is lifted for the reverb (Eugene: the MPC build ships GPL anyway).
- ENVELOPE DELAY FIRST-NOTE FIX (2026-12-10): Voice::noteOn() now calls setEnvTimes(s) (extracted from envPan()) BEFORE
  env_[0..1].gateOn(), flt_[0..2].gateOn(), and ampEnv_.gateOn(), so DADSR::dly_ is populated before the first note
  picks Delay vs Attack (fixes 22 ms strum offset skipped on fresh cards, and 0.5 ms edly on Cello presets 06/07; all
  dly=0 factory presets remain bit-identical, block-size invariance stays 0). Covered in `render regress`.
- XY MORPH + MASTER FX SPLIT + < DICE > RANDOMIZER + STEAMWORKS FX PIPES (2026-12-10):
  - Globals kXyX ("xyx", "XY X") and kXyY ("xyy", "XY Y") appended after kCaToDl (0..100 %, default 50/50 = exact 1.0
    unity gain via excite::xyWeight(), presets bit-identical). X equal-power crossfades lane A <-> B outputs BEFORE
    Cauldron/Chorus/Delay sends (8 ms per-sample smoother, snapped on reset/first block); Y multiplies exciter 1 <-> 2
    blend weights in Voice::sample() (10 ms smoother, snapped on fresh noteOn). Covered in `render regress`.
  - Desktop editor splits FX into LANE FX (page 1) and MASTER (page 2: REVERB + Kind::XYPad), shifting MOD to page 3
    (all `page() == 2` MOD checks updated to `page() == 3`). Steamworks FX pipes (editor.h drawFrontPipesStaticSp)
    match Digital drawFxRouting(): furnace-orange Cauldron insert, hammered copper lane sends, teal verdigris Cauldron
    sends rising into Delay & Chorus from below, and ringed aqua-glass late returns into Cauldron Ports 3 & 4.
  - Header `< DICE >` randomizer rolls full-range values + ~50%-active mod matrix slots (using canMap() targets), keeps
    a 32-step roll history (`<` back, `>` new roll), writes via EditorHost::gesture/setNorm, and excludes Master,
    Quality, Skin, Split Key, Overlap, Voices, Keep Low, Ext In, plus hidden legacy kAmpOn/kBlend, and resets OUTPUT/MIX
    Level Out (`kLevel`) to its `-6.0 dB` default on every roll (`diceDefaultLane`). `render randomroll 200` checks
    200 full-range rolls (worst pre-clip peak 2.701, worst clipped 1.0000, 0 NaNs/Infs/runaways).
  - MPC skin regenerated (31 tabs <= 32 cap, 0 errors/warnings in `validate.py --strict`, PASS in `host_sim` 32/128/512):
    adds A/B GRAIN (F1), updates A/B OUT (`Cauldron Mix`), updates CAULDRON + adds CA HARM & MASTER (F6) with a
    touch-playable native MPC `XYPad` widget (`xy_puck.png`) alongside Q-Links for XY X/Y and Master Reverb.
- Known, not fixed: X11 BadWindow if a host destroys the parent before gui.destroy (Xlib's default handler would exit
  the host; a process-wide XSetErrorHandler would override the host's own); CLAP NOTE_CHOKE releases instead of cuts.
- VST3 + WINDOWS PORT (2026-12-10, clap-wrapper 0.18.0 + vst3sdk 3.8.1, both MIT in external/):
  * `desktop/CMakeLists.txt` builds Linux (`sh desktop/build_vst3.sh [install]`) and Windows x86_64
    (`sh desktop/build_win.sh [dist]` -> `dist/bbrigadier-0.9.0-win64.zip`) CLAP + VST3 bundles from the single
    `desktop/clap_entry.cpp` (compiled into `bbrigadier-impl` with `EXCITEBBD_NO_CLAP_EXPORT=1` + thin
    `desktop/clap_export.cpp`; `sh desktop/build.sh` still works unchanged). `SUPPORTS_ALL_NOTE_EXPRESSIONS TRUE`
    + `CLAP_PLUGIN_AS_VST3` forward VST3 note pressure to `CLAP_EVENT_NOTE_EXPRESSION`.
  * Local patch in `external/clap-wrapper/src/wrapasvst3.h` (`iid` -> `_iid` in `DEFINE_INTERFACES` for vst3sdk 3.8.1).
  * Windows editor: `ebui::Win32Window` in `desktop/editor.h` runs on the host GUI thread (`WM_TIMER` + `WM_PAINT`,
    zero-flicker 32-bit DIBSection + Cairo, HiDPI `guiScale`), statically linked against `desktop/build-win-deps`
    (zlib + libpng + freetype + pixman + cairo 1.18.2 with FreeType vector fonts, built by `desktop/build_win_cairo.sh` in a spaceless
    stage dir because `Claude projects` has a space that breaks pkg-config). Zero non-Windows DLL imports (UCRT +
    GDI32/USER32/KERNEL32/SHELL32/ole32 only; `-static -static-libgcc -static-libstdc++` without trailing `-Wl,-Bdynamic`).
  * `src/preset_file.h` uses `FindFirstFileA` on `_WIN32` and searches `../Resources/Content/Presets` (VST3 bundles) +
    `%APPDATA%/BBrigadier/Presets`. `src/master_reverb.h` guards `strcpy_s` with `!defined(_WIN32)` (MinGW declares it).
- BBD RESONATOR HIGH-NOTE INFINITE RESONANCE FIX (2026-12-10, Eugene report on MPC `Hollow Reed` B4..G7):
  * In `Voice::control()` (`src/voice.h`), when the BBD bucket chain clamps at its 4-sample floor or `kMaxClock` ceiling
    (`pol = -` starts around MIDI 94, or `B4` with `resTune > 0`), the loop's real resonant pitch drops below `f0`,
    while `eqFb_` (Q=1 peak boost) was still computed at the unreachable `f0` — over-boosting the real lower mode past
    unity (`|H| = 1.014..1.051`) and defeating `REL DAMP`.
  * Fix: once `clamped` is true, drop `eqFb_` to flat identity (`0 dB`, loop magnitude strictly `<= 1` everywhere) and
    compute `REL DAMP` against `actualChain + rest`. Unclamped notes (including all factory presets, `pitch 2 0/1`, and
    intentional `fb >= 100%` self-oscillation) stay 100% bit-identical; verified 0/4480 stuck cases + covered in `regress`.
- VERSION 1.0.0: 16 VOICES/LANE (32 CARDS) + BBD CHIP LAB ACROSS RESONATOR, CHORUS & DELAY (2026-12-10):
  * `ExciteBBD::kVoicesPerLane = 16` (`kVoices` 0..16, default 8; cards 0..7 per lane preserve their v0.9 Analog seeds
    and `kPos[16]` preserves slots 0..7; `kMaxLaneParams = 224`).
  * `src/bbd.h`: `kMaxStages = 8192`; 4 lock-free frequency-scaled 5th-order chip filter tables pre-cached in `prepare()`
    (`Juno-60` 1.00x, `MN3005` 0.62x, `SAD1024` 0.36x, `Hi-Fi` 1.65x with 2x `kMaxClock` ceiling); NE570-style 2:1 / 1:2
    `bbd::Compander` (steady-state round-trip gain <= 1.0, feedback-safe, 0% = exact bypass); filter-attenuated
    `Line::clockBleed()`.
  * Parameters (462 total): Resonator `kStages` expanded to 7 steps (`64..4096`, factory presets shifted +2) + lane
    `kBbdChip`, `kBbdComp`, `kBbdBleed`; globals `kChChip`, `kChStages` (`64..1024`), `kChComp`, `kChBleed` and
    `kDlChip`, `kDlStages` (`512..8192`), `kDlComp`, `kDlBleed` wired into `BbdChorus` & `BbdDelay` (`src/fx.h`).
  * Desktop UI: `MAIN | CHIP` tabs on `BBD RESONATOR` & `BBD CHORUS`, `ECHO | MODE | VCA | CHIP` on `BBD DELAY` (bucket
    conduits sized cleanly before tabs), adaptive 4–7 bucket mechanical stage counters, 2x8 Edison-lamp `VOICES` rack.
  * MPC UI: 32nd tab `BBD LAB` (`fnKeyIndex=2, fnKeySubIndex=4`, 4x4 grid: Lane A / Lane B / Chorus / Delay rows with
    baked `Juno/3005/1024/HiFi` radio labels) + rotary `BBD Stages` gauge on `A/B RESON`. All 11 unchanged baseline WAVs
    bit-identical; `regress`, `render_mpc regress`, ASan `regress`, `pitch`, `stress`, `randomroll 200`, `validate.py --strict`,
    and `host_sim 32/128/512` all pass with 0 failures.
- WINDOWS CUBASE 15 UI SCALING & STEAMWORKS PERFORMANCE FIX (2026-12-11, Eugene report on v0.9):
  * Embedded FreeType vector fonts (`desktop/font_assets.h`, Titillium Web Regular & Bold, SIL OFL 1.1, linked via
    static `libfreetype.a` on Windows and `freetype2` on Linux, `CAIRO_HINT_METRICS_OFF`) replace Win32 GDI `Sans`
    fallback (which used bitmap `MS Sans Serif` and clipped glyph tops under `cairo_scale > 1.0`). Verified under Wine
    at 1.0x and 2.0x (`2960x1916`) with zero text clipping and zero extra Windows DLL dependencies.
  * 5-6x Steamworks & Digital rendering speedup (`56 ms -> 9.1 ms` at 1x, `108 ms -> 21.1 ms` Linux / `23.2 ms` Wine at
    2x; Digital 2x `46.3 ms -> 8.3 ms`): tight-clipped `cairo_push_group` on dimmed controls (was allocating 15 full-window
    22.7 MB RGBA surfaces/frame), switched dynamic sprites from CPU Lanczos `CAIRO_FILTER_BEST` to SIMD `CAIRO_FILTER_BILINEAR`,
    cached static chassis `bgCache_` at native `(pixW, pixH)` (`CAIRO_FORMAT_RGB24`, 1:1 opaque `CAIRO_OPERATOR_SOURCE`
    blit with deferred 160 ms re-rasterization during live corner-resizing), and coalesced Win32 `WM_MOUSEMOVE` drag redraws
    to 60 fps + hover-change gating.
- v1.0.0 FINAL POLISH (2026-12-11, 484 engine params / 485 CLAP params, 25 factory presets):
  * Quick Mute & Symmetrical Exciters: appended lane `kEx1On` (`ex1on`, default On) & `kLaneMute` (`lmute`, default Off,
    8 ms smooth fade pre-FX sends). Clicking active `LANE A`/`B` tab or right-clicking toggles mute (crossed-out bronze
    bucket in Steamworks/Steampunk); `EXCITER 1` adds `EXT` tab so `OSC`/`WAVE` mirror `EXCITER 2` with the same ball valve.
  * BBD Stage Fidelity Ladder & Silicon Personalities (`src/bbd.h`, `src/voice.h`): pre-cached 4 chips x 7 stage bins
    (`64..4096`, `kStageScale = 0.24..1.85` < `0.43 * fs`) with exact analytical phase delay, clock-tracking Nyquist guard
    on `fbLp_` + stopband taper & `Q=2` on `eqFb_` (eliminates 64-stage resonance), per-chip pole/saturation voice (`Juno-60`,
    `MN3005`, `SAD1024`, `Hi-Fi`), and post-filter PCB-coupled `clockBleed()`.
  * Per-Lane Cascaded Modern Tube / Edison Bulb Amp (`src/tube.h`, 9 lane params `kPreTube..kTubeSag`): 2x oversampled +
    1st-order ADAA cascaded preamp (`12AX7`/`12AU7`/`EF86`/`6SN7`, Soldano/Bogner/Revv-inspired cold-clipper tight low end) ->
    Baxandall 3-band EQ -> push-pull power amp (`6L6`/`EL34`/`KT88` with shared-rail stereo Sag & Presence) or real thermal
    tungsten filament limiter (`Edison`); zero-CPU bypass when idle; desktop `BBD RESONATOR` `MAIN | CHIP | TUBE` with live
    red-zone VU gauges (`PRE`, `AMP`); duplicate `BBD Hiss` removed from `MAIN`.
  * Strict `Lane Mode = Channel`: Ch 1 -> Lane A, Ch 2 -> Lane B, Ch 3-16 ignored.
  * 16-Voice OB-Xa Dynamic Unison (`src/voice.h` `setUnison`/`envPan`): alternating detune polarity across L/R pairs,
    `n^-0.25` analog summing weight, wall-to-wall stereo fan, tamed key-spread on stacks, and subtle analog CV-offset linear
    Hz floor for immediate sub-bass A0 swell. `06 Cello - Go Low!.preset` updated to 16v Dynamic unison + subtle KT88 weight;
    `25 Busy Radio Space.preset` added; `< DICE >` excludes `kKeepLow`/`kEx1On`/`kLaneMute` and resets `kLevel` to `-6 dB`.
  * MPC 32-tab skin regenerated (`tools/make_mpc_skin.py`): dedicated `A TUBE` / `B TUBE` pages in F3 (with per-lane BBD
    chip bench on Row 4), Chorus/Delay chip benches moved onto Row 4 of `CHORUS`/`DELAY`, `Lane Mode`/`Split`/`Overlap` +
    `Lane Mute` on `A/B VOICE` & `A/B OUT`. All tests pass (`regress`, `render_mpc regress`, ASan `regress`, `pitch`,
    `stress`, `unistress`, `randomroll 200`, `clap_play`, `validate.py --strict`, `host_sim 32/128/512`).
- v1.1 RESONATOR STIFFNESS / BRIGHTNESS + EXCITER 1 HAMMER (2026-12-13, Eugene: proper layout over v1.0 automation
  compatibility; states load by param id so saved projects are fine, DAW automation lanes on lane B / globals move):
  lane params appended after kTubeSag: kStiff, kBright, kHamMix..kHamThudHz ("stiff", "bright", "hammix", "hamhard",
  "hammass", "hampos", "hamthud", "hamthz"). All 0 / mix 0 = bit-identical.
  * STIFFNESS: 4 first-order allpasses in the loop (after the FB TRACK EQ); coefficient from StiffTable (voice.h, per
    sample rate, shared): inharmonicity B = 4 s^2 x Bpiano(note), 50 % = Eugene's piano recording (8e-5 C2 .. 2e-3 C6),
    solved from the loop phase. Their delay at f0 comes out of the chain; capped at 35 % of the period and by the room
    the chain has (else the top notes died). The pitch test's estimator reads stretched tones sharp: check f0 by FFT.
  * BRIGHTNESS: a high shelf in the loop (corner 2.5 f0) giving back s x the loss at 4 f0 (max 18 dB), cut until no
    frequency up to 12 f0 keeps more loop gain than f0; normalised to unity at f0. Recomputed only when f0 / knob /
    FB CUT move. C5 at 100 %: h2 -20 -> -2 dB, h3 -44 -> -13 dB.
  * HAMMER (voice.h Hammer): a mass with a power-law tip (felt p 4 .. steel 1.4; contact 3 ms .. 0.08 ms at unit mass,
    x sqrt(mass)) hitting the loop; the string at the contact point moves with the loop's returning wave + F/2Z and the
    near-end reflection (STRIKE POS x period, inverted) - contact time, velocity brightness and bounces emerge.
    Velocity curve (vel/127)^1.5. HAMMER mix crossfades exciter 1's oscillator out. The wave it launches is also heard
    AT ONCE (with the loop output): at mix 100 the note otherwise started one loop trip late (5-8 ms of silence).
    THUD v2 (Eugene: "pitched noise, a complex sound", a sine was heard as a second event): noise x the hammer's force
    envelope (+ 12..45 ms tail with mass) through 4 body modes at THUD PITCH x 1 / 1.47 / 2.09 / 2.83 (Q 6), added
    after the dry/wet and 0.5 x into the loop (commuted: the knock drives the string). Dials show material / weight.
    Eugene's verdict on v1 (sine thud, gain 50): very quiet, still a pluck, thud a separate event; harmonics interesting.
    Measured then: a piano's C4 spectrum barely changes over the first 100 ms and the PLUCK proto's harmonic balance
    was closer to it than the hammer's (felt too flat: h3..h5 ~0 dB vs -13..-27): the hammer is not "more piano" by
    spectrum - judge by ear (A/B renders), not by these numbers alone.
  * Piano lesson (3 models failed with presets alone): a short exciter burst into a harmonic loop is a PLUCK whatever
    its filter; the piano needs the hammer interaction + stretched partials + treble that survives. `render chord`
    takes VEL=. Reference analysis scripts: scratchpad pn/an.py, cmp.py (not in the project). 38 Small Body Nylon is a
    by-product (Eugene liked it). Open: soft hits still too bright (velocity brightness 2.2x vs a piano's ~7x).
  * MPC: Q-Link / skin indices shift again: regenerate the MPC skin before any MPC build.
- KEYS / SAMPLE EXCITER (2026-12-13, Eugene): LAYERED keys work better than one plucked loop (the Ember Analog Keys way:
  lane A = a short HIT, lane B = a sustained saw shaped by AMP + output-filter envelopes, the resonator colouring it):
  presets 40 Layer Keys, 41 Layer Keys Bright (+ Hammer Piano's overtones), 42 Bell Keys (+ Church Bells' attack: a
  folded sine +19 st +37 ct through a 15 ms filter-envelope flash on lane A exciter 2; onset -10 -> -4 dB at 0 ms).
  Measured attacks: piano level holds ~80 ms, brightness 1.7 -> 0.8 kHz over 600 ms; Church Bells flashes 6-7 kHz for
  5-10 ms; short Hollow Reed notes drop 15 dB by 300 ms. Eugene's 42 Belle's Keys (made in Bitwig, bells + keys blended)
  replaced Bell Keys / Church Keys / Church Keys Hammer (removed 2026-12-13).
  Bitwig presets: <Bitwig library>/Presets/BBrigadier/*.bwpreset (on D: Music/Bitwig Studio Linux/Library) = a zip;
  its plugin-states/*.clap-preset is "clap" + id, then our CLAP state from "MPCP" (+ 1 program byte): wrap it as an
  .mdpreset JSON (state.data base64) and run `render mdpreset`.
- REL DAMP T60 = THE WHOLE LOOP (2026-12-13, Eugene: long damp times faded too fast): the flat gain used to take the
  full T60 loss per pass ON TOP of the loop filters' own loss at f0 (after the FB TRACK give-back); it now divides that
  out. `render relcurve [preset] [note] [fb]` prints dB after note off at fixed times (F0ONLY=1: the fundamental alone)
  and where the tail stops (the card sleeps ~-60..-80 dB below the held level). REL DAMP only SHORTENS: below the
  loop's own release (fb, FB TRACK; after note off the gain is capped at 0.999) small values do nothing.
  The HAMMER is not in exciter 1's envelope / filter / grain chain (only its level and BLENDER weight); exciter 1's
  BLENDER meter now includes it. Routing it through that chain: Eugene undecided.
- BBD FILTER CAP NEAR NYQUIST (2026-12-13, Eugene: Hammer Piano's middle C died faster than the octaves around it):
  the chip / stage filter tables' poles were capped at 0.43 fs and Hi-Fi widened its top poles (x1.30): Hi-Fi at 4096
  stages then sat right under Nyquist and the loop's loss per pass JUMPED from key to key at 48 kHz (2 s decay -10 ..
  -65 dB on neighbours; smooth at 96 kHz = a sampling artefact, not the design). Now cap 0.37 fs, no Hi-Fi damping:
  neighbours within ~3 dB, higher notes decay faster in order. Hi-Fi presets' loudness moved <= 0.3 dB. To check a
  preset: per-note decay at a fixed time over a run of semitones (scratchpad hp/dec2.sh did it with render chord SET=);
  compare with SR=96000. Eugene: changing preset sound is fine when it improves them.
- HALL REVERB (2026-12-13, Eugene: "not working" = too short / small, masked): at the size's nominal decay the Hall was
  the SHORTEST engine (impulse T60 at Bucket: Hall 1.7 s, Plate 2.4, Cloud 3.8). Now kHallLen x1.6 (Spoon..Bucket) ..
  x1.0 (Silo) and per-size level kHallTrim = the mean of Cloud and Plate +1 dB (darker) on a plucked chord.
  `render rvmeasure` (RV_PLUCK=1: chord input) prints T60 and wet energy per engine x size; `render rvswitch [seq]`
  switches engines while playing. Presets with Hall: 20, 21, 22, 28 (their reverb is longer now).
- DRUM RESONATOR - EXT IN IS ALWAYS THE LAST FACTORY PRESET (Eugene: the external-input example): file 99 ...; new
  presets take numbers below it.
- SAMPLE EXCITER (v1.1, 2026-12-13, Eugene's design "EXT IN with pre-loaded samples"): src/voice/sample_player.h.
  Lane params appended after kHamThudHz, per exciter: kSmpMix, kSmpFile, kSmpStart, kSmpLen, kSmpKey, kSmpTune, then
  kSmp2Mix.. ("smpmix".."smptune", "smp2mix"..; names "Sample [2] X": the EXCITER boxes drop the prefix; SAMPLE tab on
  both exciters). kMaxLaneParams 224 -> 256 (routing-target range; states store plain values, so they load).
  The sample replaces the oscillator / noise by MIX, BEFORE EXT IN, the exciter's envelope, filter and grain. FILE is a
  choice param listing the bank's names (built in the constructor: the list can differ per install; a preset stores the
  INDEX - files sort by name, factory ones numbered). Bank = every .wav in presetfile::findSampleFolder (Content/Samples;
  the installed CLAP via ~/.local/share/BBrigadier/Presets/../Samples), read once per process (call_once), mono, max
  20 s / 128 files, leading silence trimmed (0.1 % of peak, keeps 1 ms). ROOT KEY: a note name ending the file name
  ("Piano Hit C2"), else C4; KEY 0 = fixed pitch, 100 % = tracks (bend / drift / unison included). LENGTH 5..2000 ms in
  the file's own time (the top = "Full"); START 0..100 %; Hermite read, 0.5 ms fade in when starting inside, <= 4 ms out.
  Factory samples: 01 = Eugene's own piano hit (C2, from ~/Documents); 02..09 synthetic (tools/make_samples.py).
  Preset 43 Ample Sample = Eugene's (the piano hit +7.2 st), level-matched to Hammer Piano (Level Out -17.1);
  it replaced my 43 Sampled Piano.
  02 Piano Hit C6 (Eugene's, 0.74 s; he called it C5 - measured 1046.5 Hz; his "C4" name for the C2 hit = Bitwig's naming,
  which is 2 octaves under ours: 60 = C3 there, C4 here). 44 BBrandissiano (Eugene's idea + name): two lanes, SPLIT C4,
  OVERLAP 12, A = C2 hit, B = C6 hit. `render mkpreset <program> <out> <name>` with COPYAB=1 (lane A -> B) and SET=. Mix 0 = bit-identical (all presets). `render chord` takes SET=id=value,... ; `regress` checks block
  size / edges / allocation with samples. VST3 bundles + the Windows zip carry Content/Samples.
  VERDICT (Eugene 2026-12-13): "sample is working awesome" - the one piano hit through the resonator gives very
  believable, tasty, piano-flavoured sounds. Real recorded hits are worth more than synthetic ones: collect more.
- PRESET GAIN STAGING (2026-12-13, Eugene's rules): FACTORY PRESETS KEEP MASTER AT 0 (Level Out does the balancing;
  "+4.8 master with -9 level out makes no sense"). Per lane the louder BLENDER side (EXC 1 / EXC 2) is at 100 % and the
  other in proportion; then both used lanes' Level Out moved by one delta until the preset measures EXACTLY the
  loudness it had before (K-weighted, chord C3 G3 C4 E4 G4 at vel 100, 2 s + 1 s; = the MPC 1.0 presets). master_hq
  keeps its offset from master. A first pass normalising MASTER to a common -24.6 LUFS was rejected (Eugene). Scripts:
  scratchpad norm/blend.py, norm/unity.py; backup of the presets before: scratchpad presets_backup_1713.
  desktop (render) and MPC (render_mpc) engines measure identical on every preset (0.0 dB). SOLVED 2026-12-13: the
  ~14 dB Bitwig-vs-MPC gap was the Linux tray volume of the MPC output at 60 % (PipeWire's cubic curve: 0.6^3 =
  -13.3 dB). At 100 % they match. Check the system mixer before chasing level differences in the plugin. BLENDER = the drive
  into the BBD loop, not only a gain stage. Drum Resonator - Ext In untouched (needs input).
- HAMMER VERDICT (Eugene 2026-12-13, after the thud v2 timing fix + the hammer's direct wave + x2 level, heard at the
  right volume): 39 Hammer Piano is "super playable, some good sounds" - the timing (thud and strike as one event,
  the note starting at the strike instead of one loop trip later) made the big difference. Keep the HAMMER.

- ULTRAREVIEW FIXES (2026-12-14, all approved by Eugene): stiffness off when the loop has no room (a < -1 was an
  unstable allpass: NaN, a dead card); REL DAMP on a CLAMPED note uses netLoss 1 (it divided by the loss at f0, which
  the real lower mode does not have: Harpsichord's / Wail's ... top notes rang on after note off - only those release
  tails changed); brightness shelf keyed on chip + stage bin too, limiter checks every shelf; the HAMMER is weighted
  like exciter 1 (valve, XY Y, level - thud too); HAMMER / SAMPLE start at the note's FIRST CONTROL STEP from the
  routed panel (Voice::startPend_: noteOn only knows the lane's plain panel); SAMPLE FILE resolved by NAME first
  (EBX v2 extra state + "<id>.name = ..." preset lines), index as fallback; StiffTable build ~570 -> ~90 ms per rate.
  GOTCHA: render's findProgram falls back to atoi, so "16 12-String" loads program INDEX 16 (Harpsichord) and a
  renamed preset ("Crunchy Pluck", "Split Bass / Reed" are display names) silently plays Init Pluck: pass display
  names. `pitch 2 1` fails at notes 94 / 100 (inverted, silent) on ef8d657 already: open, not from these fixes.
- MPC SKIN v1.1 ("draft 3", Eugene 2026-12-15): the old 4x4 grid and widgets in the DESKTOP's flow. The plan (tabs, rows,
  pages, short names) is tools/mpc_grid_mockup.py (also writes the clickable mockup: tools/build/grid_mockup/);
  tools/make_mpc_skin.py builds the skin from it (build_all_pages -> G.resolve). 23 tabs; each F-key has a MORE tab whose
  header page buttons drive a UI-only page param (kPgExc / kPgOut / kPgMod lane, kPgFx global: isPageParam, not
  automatable, no sound). Q-Links follow a MORE tab's first page only. Eugene's rules: same control kind in the same
  spot (Return last in its row, MORE pages start with their On switch, GRAIN / HAMMER / SAMPLE start with Mix, BBD chip
  rows at the bottom).
  * Text: the MPC draws Titillium Web; a TUI font height = ascent + descent (em 0.657 x height). MEASURE with
    mpc_font() (Noto Bold is ~1.8x wider: names came out tiny on the device). Names 34, values 34, fader values 30.
  * A slot with visible_when (every MORE-page slot) carries its own card image: one per widget kind (knob well right,
    toggle well left, fader / radio plain), else the switch sat on the knob's value well.
  * A touch's Q-Link handler picked the wrong bank (or none) for any control outside the row's first column on the
    device: each control's Mouse Down "Q-Link" uses handle "Row", remapped to the row's first parameter.
  * SHARED_SLOTS: one slot, two params by a switch (BBD FX: Delay Div when Sync, Time when Free; the Q-Link turns Div).
    Pitch Ramp default 0 (was +5; no preset relied on it).
  * The MPC draws the Q-Link group frame ON TOP of every component (also over the notice): cannot be hidden.
  * The tab name has no "switch tab" handler: main-tab pills are painted (same size as MORE page buttons).
- IDLE CPU (2026-12-15, Belle's Keys idled at 21.6 % on the MPC): reverb / chorus / delay / cauldron (lid open) / tube
  judged "on" by their knobs and ran on silence. Now each rests once its INPUT is silent (1e-8) and its tail has rung
  out; the tube after 0.5 s of exact zeros. Device idle 21.6 -> 0.6 %. All presets: 66 / 72 renders bit-identical, the
  rest differ only from the moment an effect wakes (chorus LFO restarts), largest sample step unchanged (no click).
  `render cpucase <preset>` (SET= works) times idle / two quick chords / tails per phase.
- MPC CPU per card (device log): Cello ~1.7 %, Belle's Keys ~4 % (lane B Hi-Fi at 4096 = up to 2x clock; fold = 4x
  oscillator path; unison 2 doubles cards). Eugene's fix for the preset: A MN3005, B Juno, both 2048, stiffness /
  brightness 0 (-20 % CPU, -1.2 dB).
- CPU NOTICE + PRESSURE TUBE (v1.1, MPC only): globals kNotice (Hidden / Shown / Dismissed) and kCpuLoad (0..100 % in
  5 % steps), UI-only like the page params. cpu_log.h's worker calls ExciteBBD::uiTick() every 100 ms (never the audio
  thread): load = worst block of 100 ms falling 7 points per tick; the notice is Shown until GOT IT (Dismissed), then
  <plugin folder>/notice-seen.txt keeps it Hidden. Changes go out with notifyHostParameterChanged (as Sixteen01's
  playhead). mpc_remote `update` replaces the plugin folder: the flag goes with it (the notice shows again).
- X11 EDITOR CRASH (2026-12-18, Bitwig 6.2: closing one editor killed every instance in the shared plugin host):
  each editor has its own Display, but cairo's scaled-font glyph cache is process-wide; glyphs drawn on an xlib
  surface live on the X server per connection and one editor's close freed them through the wrong one
  (RenderBadGlyph / RenderFreeGlyphs -> Xlib's default handler exits). window_x11.h now draws each frame into an
  image surface and blits it: never draw text straight onto an xlib surface.
- BBD BLEED NEVER ENDED (2026-12-19, Eugene's Night Bees: a high whine that never stops): the bleed's gate after note off
  followed the card's peak, which INCLUDED the bleed, at a loop gain > 1 (30 x the bleed's level): it held itself open, at
  44.1 kHz for every key from ~D#4 up (-48 dB each; which keys depends on the clock divider, so on the sample rate).
  Now the gate follows the voice without the bleed (Voice::sigPk_); in chorus / delay the bleed goes to the output only,
  never into the feedback. Anything gated by a level must not be part of that level. Test tails at 44100 too.
- HARMONICS (v1.2, 2026-12-24, Eugene: FM "more musical" than a staircase of separate harmonics): src/voice/harmonics.h,
  lane params kHarm / kHarmRatio ("harm", "harmrt": 0.5 1 2 3 5, then 7 1.41 2.76 3.5) appended before the page params, RESONATOR > CHIP tab. An
  FM reader on the loop's OUTPUT, never fed back (0 = bit-identical, all 40 presets, both engines). Swung head - resting
  head through a notch at f0: the note's own level never moves. FM INSIDE the loop at ratio 1 made the ring die ~12 dB
  sooner (prototype); not built.
  The operator follows the ring's phase (lock-in), else each key press had another tone. GOTCHA: the lock-in's ripple read
  every 16 samples folds down on high notes (tones 140 Hz beside each harmonic, -27 dB at C6): two poles + a slow slew.
  Ratios 7 / 1.41 / 2.76 / 3.5 (same day, his OK): the operator has its OWN running phase (ratio x a wrapped carrier
  clicks at 1.41) and lower ceilings (11 kHz, 0.32 fs: they folded at -40 dB); the first five as tuned by ear.
  Measure levels with MASTER at -18: its soft clip moved the note by 1 dB. Costs ~0.2 % of a desktop core per voice.
  BRIGHTNESS left the panel the same day (Eugene: "just not needed"): it only gives back what the loop loses, so held
  notes and everything below C4 hardly change. Still a param (10 factory presets use it); DICE sets it to 0. Off the
  MPC grid too (2026-12-26).
- SPILL (v1.2; REBUILT 2026-12-25, his design round by round, by ear): voice/spill.h = a second body BEHIND the loop, added to the full
  voice: ringing combs + 4 tones that follow the voice's level. SPILL walks odd harmonics (3 5 7 9) > bell > gong > bar (his: "only
  odd metallic comb stuff", no octaves, "enriching ... not thin it out", no slide, an even knob); SPILL LEVEL = how much, 0..150 %,
  100 = the approved prototype. Ids "spill", "spillamt" ("spilllv" was the first one's, in dB: ignored). Each body alone: knob 24 / 52 / 77 / 100.
  LESSONS: a phaser or an in-loop change THINS (a loop rings only where the exciter feeds it: the first SPILL, c993571, had hot spots at
  51 / 78 % and gaps); ratios must be FIXED and crossfaded (moving ones = "the pitch goes down"); generated tones on a harmonic must lock to
  its phase or they cancel it; a notch at f0 keeps the note; even knob = kWarp, from measured loudness-spectrum steps.
  CLICKS found with his FM Chord Monster (same day): an odd tone's phase flipped at once when its harmonic faded through nothing (now
  eased over ~4 ms), and a card taken for another key kept the old key's ring (Spill::jump: starts empty, 12 ms later). Also the TUBE
  ticked once after every reset (ADAA started from 0, not its bias: LaneTube seed_). To hunt clicks: MASTER -24, drives to 0 (AMP TUBE 0
  is a tube type, NOT off), then > 10 kHz bursts against note times; a tube turns bright tones into bursts that are not clicks.
  Two slots per card (neighbours never share one); at 0 or LEVEL 0 nothing runs. ~0.15 % of a desktop core per voice; MPC not measured.
- FM (v1.2, same day): EXCITER 1 tab FM (kFmMix / kFmPunch, voice/fm_strike.h) = a two-operator source BEFORE exciter 1's envelope and
  filter, with its OWN kFmDepth / kFmRatio (sharing the ring's knobs was "weird", Eugene); ENVELOPE 1 page FM (DLY..REL, AMT; REL top = "Hold") moves the depth of both,
  AMT mixes the overtones (0 = bypass; the note itself never thins: Eugene's choice of mix over depth). LESSONS (his ears):
  an FM strike's share of the note (J0 + the folded sideband) flips sign as the index falls = a DOUBLE STRIKE, so it is topped
  up; FM of an FM tone = "overdriven attack", so the ring's operator opens as exciter 1's envelope closes (~40 ms); a strike
  heard only through the loop is a trip late, so PUNCH adds it directly.
  CHORDS "in overdrive territory" (Eugene): not clipping. The HARMONICS reader bent the whole ring, so every overtone of every
  note grew sidebands. It now reads through 4 poles at 1.6 x the note (Harmonics::own): BBD Pad chord, 80 %, ratio 3.5: 598 -> 262
  tones, roughness 0.67 -> 0.24 (plain 0.19). The FM strike WAS too hot for the master's soft clip (a sine is all note):
  FmStrike::kGain 0.6 = as loud as the saw.
  New RESONATOR tab LAB = Stiffness, Spill, Spill Level, Harmonics, Harm Ratio (Eugene: "chip lab"). A new page of a box must
  also be added to the section list in editor_bind.h (resPage(3)), or its tab shows an empty hole.
  Next ideas (Korg opsix manual): Ring / Filter FM modes for the operator, velocity > ratio in whole steps.
- EXCITER 2 = EXCITER 1 (v1.2, 2026-12-26, Eugene: "same capabilities except the Ext in"): lane params kHam2Mix.. / kFm2Mix.. / kFm2Dly..
  ("ham2mix".., "fm2mix".., names "Hammer 2", "FM 2 Mix"), in exciter 1's order (panel.h reads them by offset: keep the two blocks
  alike). LaneSet::ham[2], fm[2]. HARMONICS still follows ENVELOPE 1 > FM only; its operator waits for BOTH exciters' FM strikes.
  All 40 presets bit-identical; `regress` compares the two exciters. kMaxLaneParams 256 -> 320. A failed build leaves the OLD binaries
  in tools/build: check build_tools.sh's exit code.
- MPC SKIN v1.2 (2026-12-26): RESON row 2 = Stages, Spill, Harmonics, Harm Ratio;
  RESON MORE = pages TUBES / CHIP LAB (chip row first, Spill & Harmonics, Stiffness / Hiss / Polarity: one page, Eugene) (lane param kPgRes "pgres"; Eugene: EVERY MORE tab opens pages, and one row holds one thing:
  on a single page Stiffness beside Amp Tube read as the tube's). Order by signal path and impact, rarely touched controls never at Q1-1;
  "not overhaul everything": small moves; EXC MORE pages FM 1 / FM 2, Hammer 2. More than 7 page buttons: the lamp goes above the name.
  THE MOCKUP IS THE SKIN (Eugene: "the actual UI went a bit forward"): tools/mpc_screen.py draws from TUI.json + images; the mockup and
  the previews use it. Order: build.py (params.json) -> make_mpc_skin.py -> mpc_grid_mockup.py -> build.py. Not yet seen on the device.
- PRESETS 49 FM Chord Monster, 50 Reese Bass (his, from Bitwig). 49: his file has MASTER 0 and clips; here both Level Outs are 8 dB lower
  (peak 2.05 -> 1.09 hard two-handed, tone within 0.3 dB). Tests load a preset by its display name or .mdpreset, NEVER a .preset path
  (findProgram falls back to Init Pluck without a word).
- CPU (2026-12-26, Eugene: FM Chord Monster 60 % on the MPC, "20 % for playing out reverb tail - something is fishy here"; he was right):
  * CLOUD ran an expf per tap per sample (~100 per sample) and a sinf per allpass every 8 samples: now per setting / a polynomial, in
    blocks (external/patches/cloudseedcore-rt.patch, regenerate it with `git -C external/CloudSeedCore diff`). Half the cost on the desktop.
  * Released cards waited for the exciter envelopes' very end (-100 dB, 2.5 x the time shown). Now: envelope past -40 dB and the card
    below -80 dB, or -94 dB in the mix (LEVEL OUT counts).
  * The reverb stopped a FIXED time after its input: CLOUD's tail was cut at -53 dB (Belle's Keys). Now it follows its own output.
  * HARMONICS / SPILL / FM: ~8 % less in total (4 tones at once in SIMD, filters reset only past 0.2 ct, Bessel table, an oscillator fully covered
    by FM or SAMPLE is skipped).
  * Measuring: desktop time is noisy and flatters libm and memory use; count cycles (perf_event_open) and trust the device log
    (excitebbd-cpu.txt; "cards 0" lines show the effects alone). MPC per card ~3.4 % for this preset.
- 1.2 FEEDBACK ROUND (2026-12-29, from a user's list):
  * USER PRESETS: desktop/user_presets.h, SAVE in the header. Listed after the factory ones in the EDITOR only, never in the host's
    PRESET parameter: its range is the number of factory presets and VST3 automation is a share of that range. (So a new FACTORY preset
    moves PRESET automation in VST3 projects.) The name travels in the CLAP state as a trailer (name, length byte, "UPRE") before the
    last byte; older versions skip it. Linux types into the editor's own field; Windows asks in a modal dialog, because hosts take
    the keys of a plugin window (REAPER). Test: editor_png k / K items with $BBRIGADIER_USER_PRESETS set.
  * HIDDEN from hosts: AMP ENV (still works when automation sets it; checked through VST3) and SKIN. CPU LOAD is read-only.
  * VST3 MIDI controllers are named ("Ch 1 CC 74"), NOT flagged kIsHidden: the SDK defines hidden as "cannot be changed from outside".
  * PARAMETER GUIDE: a new parameter needs a line in tools/param_notes.txt, then `python3 tools/make_param_guide.py` (package_dist.sh
    refuses to pack a stale guide).
  * VERSION: plugin.json, and clap_entry.cpp's copy (CMake stops when they differ). The .rc, moduleinfo.json and zip names follow.
  * The VST3 bundle's Content is made afresh on every build (1.1.1 shipped 8 renamed samples twice). BUILD_DIR=<dir> builds elsewhere.
  * VST3 TEST: `/usr/bin/cmake --build desktop/build-linux --target bb_vst3_play`, then bb_vst3_play <BBrigadier.vst3> (Windows: wine).
    A wrapper interface such as IMidiMapping exists only after initialize().
  * CHANGED MARK: the editor writes "Name *" when the settings differ from the preset's own values (ExciteBBD::differsFrom: skin pages,
    SKIN, QUALITY do not count), so turning a knob back or saving clears it. A new CLAP / VST3 instance now loads preset 1 at start
    (it had the bare defaults under preset 1's name).
- CPU ROUND 2 (2026-12-29, Eugene: "are we using the voices in an efficient way?", FM Chord Monster 2 notes = 8 cards = ~30 % on the Live III):
  * The Live III has 4 slow + 4 fast (2.4 GHz) cores; a card costs about the same CYCLES there as on the desktop, so desktop cycle counts
    predict it. Cost of that preset: BBD + basic card half, CLOUD 18 %, HARMONICS 12 %, SPILL 8 %.
  * BBD_SIMD (bbd.h, the MPC's DSP only; the desktop keeps the double reference): Line::runFast = run<false, 3> with the terms side by side in
    floats. All presets within -83 dB of before; FM Chord Monster (feedback > 100 %) drifts in phase, same level and spectrum.
  * CLOUD's delays four at a time (bit-identical, in the CloudSeed patch).
  * NOTHING IS WORKED OUT AGAIN UNLESS IT MOVED: envelope times, filter settings, tube power curve (bit-identical). Keep it so: a card with
    routings runs control() every 16 samples. Remembered inputs must be cleared in prepare() (sample rate).
  * MEASURED on the Live III, two notes held, % of one fast core, before -> after: FM Chord Monster 35.8 -> 30.1, its reverb tail
    6.6 -> 5.0, Belle's Keys 31.6 -> 26.4, BBD Pad 10.0 -> 8.0, Cello 5.2 -> 4.3 (a slow core needs 3 x as long). The worked-out-per-card
    rest is 9.5 % of the load, most of it each note's own (pitch, clock, drift). The device has no `nice`: a test sets SCHED_IDLE itself.
  * Not done, the next big step: cards run one after another; four cards side by side would be a rewrite of Voice::sample.
- SAM'S PR 2 AND ISSUES 3 / 6 (2026-12-29): Amp Env was already hidden here; the PR's test, rule and README warning came in (lane B's numbers
  are 1.2's). The MPC's chunk path calls no endStateLoad(), so convertAmpSwitch() also runs in loadExtraState(). PRESET's number changes
  only once its sound is loaded (clap_entry applyPending / applyProgram); a save loads a waiting preset first (clap_play checks).
- CPU ROUND 3 (2026-12-29, Eugene: "why is the reverb so expensive", then "the load stays up after release with Hall too"):
  * CLOUD alone 1650 -> 1000 cycles per sample at Bucket, bit-identical: ~100 delays each worked out its modulation alone, from fields behind
    its own big buffer. State that is read together must sit together (AllpassDiffuser::Bank, DelayLine::Bank: Scatter() before a setting moves).
  * The load after release is the CARDS ringing on (FM Chord Monster: 8 cards at ~90 % of the held load until 0.75 s, at -60 dB and less, under
    the reverb), not the reverb, which only sees the finished mix. A card costs the same loud or quiet.
  * Cards with GRAIN never used the quiet rule and judged the voice before its output filter: 1 to 2 s of silence per release. Fixed. The exciter
    envelopes now count only as far as REL DAMP lets them through (his rule: REL DAMP has priority); no factory preset changes by it.
  * One held note of FM Chord Monster = 4 cards = 13-14 % on the Live III: a card ~1150 cycles per sample (bare BBD + filters ~630); the two lane
    tubes ~800 together, chorus ~370, HALL ~120.
