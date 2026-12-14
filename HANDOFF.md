# HANDOFF (2026-12-10): Randomizer, Master FX page with XY, Steamworks FX routing

For the next agent. Read CLAUDE.md first (rules, tests, everything learned), then this. Owner: Eugene. Plugin shown as
BBrigadier; internal code identifiers retain their historical names. Not a git repo: back up a file to your scratch folder before big edits.

## Ground rules (from CLAUDE.md, the ones that bite)
- Parameters are APPEND-ONLY (ids and order). New globals go after `kCaToCh, kCaToDl` (just before `kNumParams` in the
  enum, src/ExciteBBD.cpp ~line 116); new lane params after `kGr2Freeze` (lane count must stay <= kMaxLaneParams 192,
  src/voice.h). Lane B ids = "b_" + lane A id.
- Every DSP change: `sh tools/build_tools.sh`, then `tools/build/render regress`, `tools/build/render_mpc regress`,
  `render stress`, plus the ASan / TSan runs listed in CLAUDE.md. A new feature OFF by default must leave every factory
  preset bit-identical: render each (`tools/build/render render <i> out.wav`, i = 0..N-1) before and after and `cmp`.
- Desktop plugin: `sh desktop/build.sh install tools` (installs ~/.clap atomically; `tools` builds editor_png).
  Screenshots: `desktop/build/editor_png <out.png> "c<x>,<y> ..."` (clicks; c1311,44 twice = Skin Digital; c380,38 =
  FX tab). Look at every UI change in a screenshot.
- Skin files (desktop/editor.h, editor_bind.h, skin_*.h, tools/editor_png.cpp, skins/) belong to the skin agent.
  Eugene OKs edits there case by case; this handoff IS that OK for the items below. Steampunk / Steamworks drawing
  code keys on section TITLES on the FX page ("LANE A SENDS", "BBD CHORUS", "CHORUS OUT", "LANE B SENDS",
  "BBD DELAY", "DELAY OUT", "FLAME", "CAULDRON"): don't rename them.
- MPC: never install / restart without Eugene's explicit yes for that install (remind him to save his project). The
  MPC skin must be REGENERATED before any MPC install (Q-Link indices shifted with the new params).
- Eugene is near his weekly budget: be economical, ask only real decisions.

## State now (v0.9)
- Cauldron is an INSERT per lane ("Cauldron Mix", id sendca, equal-power, level-matched), with its own sends
  To Chorus / To Delay (catoch / catodl); Chorus>Cauldron and Delay>Cauldron come back one chunk late (safe loop).
  Order in ExciteBBD::process: lanes -> cauldron -> chorus -> delay -> MASTER REVERB -> master / soft clip.
- Master reverb backend DONE (src/master_reverb.h): globals kRvOn, kRvEngine (Cloud / Plate / Hall), kRvSize (Spoon,
  Cup, Bowl, Bucket, Tank, Cistern, Silo), kRvDecay, kRvTone, kRvPre, kRvAmt. NO editor page yet (host list only).
- Grain on both exciters (GRAIN tab, 6 cells each). 14 factory presets; an agent may have added 15..24 (instrument
  first takes) in Content/Presets.

## 0. BUG first (found by the preset agent, not fixed): envelope DELAY skipped on a card's first note
Voice::noteOn calls env_[k].gateOn() (both exciters, filters, AMP) BEFORE the card's panel values reach the envelopes:
dly_ is only set by envPan() at the next control step. A card that never played starts with no delay; a reused card
uses the PREVIOUS preset's delay. Measured: lane B edly 22 ms -> notes 1-8 at 0 ms, notes 9-10 (reused cards) 22-29 ms.
Fix: set the envelopes' times (envPan(s) or env_.set(...)) before the gateOn calls in noteOn; then check `regress`
(block-size invariance!) and that presets 01..14 stay bit-identical (none uses a delay, as far as known). Presets
15 Guitar Duet, 16 12-String, 18 Harpsichord, 23 Brass Section rely on lane B's delay for their strum offset.

Preset agent's engine findings worth an idea list for Eugene (not decided): the BBD's own filters lose -3.7 dB per
pass at 6 kHz, so ringing sounds lose treble fast - a treble give-back in the loop (shelf / tilt, like FB TRACK)
would help piano / harpsichord / 12-string / brass; low plucks ~10 dB quieter than high (key-tracked exciter level
would be cleaner than Key -> Level routings, Level Out caps at +6 dB).

## 1. FX pages: LANE FX + MASTER FX
Eugene's decision: the FX tab splits into two pages, LANE FX (today's FX page: lane sends, cauldron, chorus, delay)
and MASTER FX (XY + the reverb). Editor pages are `Frame::pages` in desktop/editor_bind.h excFrame()
(`{ "FX", false }, { "MOD", true }`): add `{ "MASTER", false }` (or rename to "LANE FX" / "MASTER FX" if the header
fits - check the screenshot; header buttons are narrow). Sections have a `page` field (the 6th Section initializer):
FX = 1, MOD = 2 today; a new page shifts MOD to 3 - check every place that tests `page() == 1/2` in editor.h
(grep "page() ==") and the Steampunk layout code (editor.h ~line 503-540 `if (pg == 1)`).
MASTER page boxes: REVERB (kRvOn, kRvEngine, kRvSize, kRvDecay, kRvTone, kRvPre, kRvAmt) and XY (below).

## 2. XY morph (backend + UI) - "XY" for screen space
Decided with Eugene:
- On the MASTER FX page. An XY pad (a new editor control kind: a square, drag a puck, two params).
- X = crossfade between the LANE OUTPUTS (lane A <-> lane B) BEFORE the sends; Y = the EXCITER blend (exciter 1 <->
  exciter 2) on both lanes. Equal-power, centre = both full (like BLEND: weight = min(1, 2(1-b)) / min(1, 2b)).
- It morphs whatever the preset has: an empty exciter / lane just morphs to silence (Eugene: fine, no special case).
- No extra CPU: everything already runs (2 lanes x 2 exciters).
- Params: append globals kXyX, kXyY (0..100 %, default 50 / 50 = no change: presets bit-identical - make sure 50 is
  EXACTLY 1.0 gain on both sides). Both must be mappable / automatable (mod wheel, aftertouch...: the global params
  are not in the per-lane routing matrix; at least host automation; ask Eugene whether lane routings should be able
  to target them).
- Y: simplest is to multiply into each lane's existing exciter BLEND weights in fillLane / the card (find `s.blend`
  in voice.h sample(): `w = k == 0 ? min(1, 2-2b) : min(1, 2b)`); X: lane gain before the dry/send split in process().

## 3. RANDOMIZER (Wavestate-style)
Decided with Eugene:
- One control like the filter MODEL selector: a "<  DICE  >" style box. RIGHT = roll a NEW random patch, LEFT = go
  back to the previous roll (keep a history, ~16-32 patches, in the editor/engine; not saved with the project unless
  trivial).
- FULL ranges, no "musical" limits: the point is to land on something completely weird (Korg Wavestate's way).
- EXCLUDED from randomizing: master level, QUALITY, EXT IN (both exciters' ext / input levels), voice count, skin,
  lane mode / split (ask if unsure), the PRESET param. Probably also keep: delay / cauldron / reverb ON switches as
  they are? - ask Eugene. Routing slots: randomize too (sources, targets via canMap, depths) - that's "everything".
- Where it lives: header area or MASTER FX page - ask Eugene (one box; header row has 6 boxes and is full-ish).
- It writes params through the host path (EditorHost::setNorm with gesture begin/end) so the DAW records it and
  undo works; never write params from the audio thread.
- Safety: a random patch can be loud (feedback > 100 %, delay fb 110, resonant filters): the soft clip catches
  peaks, but run `render stress`-style checks on ~200 random rolls (write a `render randomroll` command in
  tools/render.cpp) and look for NaN / runaway / > 0 dBFS before soft clip; cap anything that breaks.

## 4. FX page routing, Steamworks skin
Engine routing changed (section "State now"). The DIGITAL skin already draws it: desktop/editor.h drawFxRouting()
(orange = cauldron insert from each lane's Cauldron Mix via FLAME; grey = lane sends to chorus / delay and
Chorus Out -> delay; teal = the cauldron's own sends up into chorus and delay; dashed teal = chorus / delay
returns INTO the cauldron). The legend and the note in MPC_LAYOUT.md (end) describe it. Use it as the reference.
STEAMWORKS (default skin) still draws the OLD pipes (lanes / chorus / delay into the cauldron as sends: editor.h
~line 905-1000, "Pipe 1..4", Ports into the vessel). Redo those pipes to match: lanes' Cauldron Mix -> vessel
(insert), vessel -> chorus and delay (new pipes from the cauldron), chorus / delay -> vessel (returns). The
CAULDRON box now has 3 tabs (BOIL | MORE | HARMONY; MORE holds To Chorus / To Delay). Check screenshots in both skins.

## 5. Also open (not for this handoff unless Eugene asks)
MPC skin regenerate (before any MPC install); Steamworks pages for Cauldron tabs / AMP Amount / GRAIN tabs; Windows
VST3 port (PORTING_PLAN.md); Ramp idea (memory idea-chorus-ramp); exciter compressor idea; grain silence-hold fix
(stop recording when the exciter is silent even with Freeze off: offered, not decided); cauldron harmony per-voice
pitch modes (paused).

When done: update CLAUDE.md "Learned" (short, what's non-obvious) and tell Eugene what to listen for.

## 6. Presets against real recordings
See PRESET_MATCHING.md (Eugene: the first takes all have the same soft nylon-pluck attack). Do item 0 (the envelope
delay bug) before it.

## 7. Investigate later: steal clicks with Dynamic unison (Eugene 2026-12-10)
23 Brass Section with UNISON Dynamic on BOTH lanes (now in the factory file too): voice stealing clicks
sometimes. Strings / Brass otherwise "not bad". Start from CLAUDE.md "STEAL dip" (8 ms dip / 10 ms rise, re-shared stack
members at 40 ms): a brass attack (filter env + amp) may expose a re-shared member or a dip that does not reach
silence. Use the factory preset 23 and trace one card (Voice::dbgY_); sample-difference detectors
are blind here (see CLAUDE.md).

## 8. COPY / PASTE MODULE PARAMETERS (Eugene 2026-12-13, feature request)
Copy a module's (section's) parameter values and paste them into another module of the same kind: e.g. EXCITER 1 ->
EXCITER 2, ENVELOPE 1 -> ENVELOPE 2, FILTER 1 -> FILTER 2, a whole lane's resonator / output -> the other lane, lane A
-> lane B. Editor: a small copy / paste affordance per box (right-click menu or two tiny icons in the title bar);
paste maps by role (exciter 1's Shape -> exciter 2's Shape: needs a per-section id mapping table, the lane-local ids of
the two exciters / filters differ), writes through EditorHost::setNorm with gesture begin/end (one undo step in the
host), and works across lanes (lane-local ids + "b_"). Clipboard: in the editor (process-wide is fine), not the OS.
Ask Eugene: also paste between instances? whole-lane copy (A <-> B) as its own button?

## 9. FACTORY PRESET LOUDNESS (Eugene 2026-12-13)
RESOLVED (Eugene 2026-12-13): the "quiet" was a Bitwig track volume; with it at 0 dB the plugin through Bitwig is
exactly as loud as the preset played on the MPC. Preset levels stay as they are. (Earlier note: he is testing his listening chain first (MPC Live III
as the audio interface, headphones in corded mode). Do NOT change any master / level values until he says so.)
Eugene: "all of the presets are too quiet". They sit around -24 LUFS (he believes they were normalised there); he
wants factory presets to come out hotter, peaks around -6 dBFS. Do: measure every Content/Presets file the same way
(a held chord and a few single notes at velocity 100, LUFS-I and peak, through `render`), then set each preset's
MASTER (or both lanes' Level Out) so a typical chord peaks near -6 dBFS (and note the resulting LUFS, likely
-14..-18); check nothing hits the soft clip hard (`render stress` limits). Keep relative balance sensible for
plucks vs pads (peak-normalise plucks, LUFS-guide pads). Ask Eugene whether -6 dBFS peak or a LUFS target is the rule.
Measured 2026-12-13 (44 Church Keys Hammer, both Level Out + MASTER at 0 dB, via `render`): single C4 vel 100 peak
-6.6 dBFS / RMS ~-20, vel 64 -8.7 dBFS peak; 5-note chord peak -1.2 dBFS, RMS -14 dBFS. So the engine is not weak, but
these presets are attack-heavy (hammer / bell flash ~12-14 dB over the body): a PEAK target leaves them sounding
quiet (Eugene saw ~a quarter of Bitwig's master meter). Recommendation: normalise by LOUDNESS (~-14..-16 LUFS-I on a
typical phrase) with a true-peak ceiling (~-1 dBFS), not -6 dBFS peak. Also check the Bitwig path itself (CLAP vs
VST3 / yabridge, Bitwig's meter scale) if a preset measures hot in `render` but reads low there.
FOUND 2026-12-13: the quietness is the per-preset MASTER trims (an earlier -24 LUFS normalisation wrote `master =` into
each file: Hollow Reed -16.2, Cello -16.5, A0 Persuader -17.6, Harpsichord -13.8, Slice no Dice -14.7, ... most -4..-12;
some also `master_hq =` for HQ). Harpsichord at MASTER 0 (lanes -2 / -5.5): single note peak -2 dBFS / RMS -19,
5-note chord peak 0 dBFS (soft clip) / RMS -12 - Eugene's "-14 in Bitwig" matches the RMS, so Bitwig's readout is
an average, not the peak. Plan: shift every preset's master (and master_hq) by one common offset (~+10 dB -> ~-14
LUFS), then cap per preset so a 5-note chord at vel 100 peaks <= -1 dBFS before the soft clip; re-render all, report.
