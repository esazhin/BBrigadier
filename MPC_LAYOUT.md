# ExciteBBD - MPC screen layout (spec for the skin agent)

Eugene's decisions (2026-12-08): lane B is a FULL MIRROR of lane A (as sub-pages), the MPC shows 8 of the 16 mod
slots, and the look is the skin agent's call (steampunk family; the SDK kit generator is fine for a first device test).

## MPC constraints (from ../Sixteen04/sdk/docs/ui-guide.md, ui-reference.md)
- Screen 1280 x 800; a page (tab) uses 1280 x 628. Pages sit on function keys; pressing the same key again cycles its
  sub-tabs. Limits: **32 tabs in total (sub-tabs count)**, **8 sub-tabs per key**, tab names <= 8 characters.
- 16 Q-Link knobs per tab, in blocks of 4. **Q-Links.json maps each knob to a fixed parameter per (Tab, SubTab)**: one
  tab cannot switch lanes with a toggle (visibleWhen swaps only the touch controls, not the knobs). So lane B has its own
  tabs - here the sub-tabs after lane A's on the same key.
- This spec uses `"qlinkGroups": "rows"` (Bank Direction "RowTopDown"): each row of 4 is one knob block / focus box.
- `tools/gen_ui.py` puts each page on its own function key (SubTab 1, no sub-tabs). For the key / sub-tab structure
  below either post-process its TUI.json (fnKeyIndex / fnKeySubIndex) and Q-Links.json (Tab / SubTab), or write the skin by
  hand in `ExciteBBD/skins/` (build.py then copies it verbatim and skips the generator) - as Sixteen04 does
  (`../Sixteen04/tools/make_skin04.py`).
- Parameters are referenced by NAME in ui.json. Every lane parameter is "A <name>" / "B <name>" (ids `x` / `b_x`), so
  lane B pages are lane A's with the prefix swapped. Globals have no prefix.

## Function keys (26 tabs of 32)
| Key | Sub-tabs, in order (press again = next) |
|---|---|
| F1 EXCITE | A EXC1, A EXC2, B EXC1, B EXC2 |
| F2 FILTER | A FLT1, A FLT2, A OUTF, B FLT1, B FLT2, B OUTF |
| F3 RESON | A RESON, A OUT, B RESON, B OUT |
| F4 MOD | A LFO, A MTX1, A MTX2, B LFO, B MTX1, B MTX2 |
| F5 VOICE | A VOICE, B VOICE, LANES |
| F6 FX | CHORUS, DELAY, DLY MODE |

The tab should say which lane it is (A / B in the name or the header): A and B pages look identical otherwise.

## Pages (rows of 4, reading order; names WITHOUT the "A "/"B " prefix on lane pages; - = empty slot)
Widget hints follow the SDK table: levels / sends / mixes = fader, envelope stages = a row of faders, 2-4-way choices =
switch, 5+ choices = knob with menu overlay, bipolar amounts (Tune, Fine, Env Amt, Mod Depth, Pan, Res Tune...) = bipolar.

**EXC1** (exciter 1 + its envelope)
1. Shape, Tune, Fine, Level
2. Noise Mix, Noise Rate, Ext In, Velocity
3. Warp, Sync, Fold, Delay
4. Attack, Decay, Sustain, Release

**EXC2**
1. Shape 2, Tune 2, Fine 2, Level 2
2. Noise Mix 2, Noise Rate 2, Exciter 2 (on/off switch), Velocity 2
3. Warp 2, Sync 2, Fold 2, Delay 2
4. Attack 2, Decay 2, Sustain 2, Release 2

**FLT1** (filter on exciter 1; FLT2 = the same with "2", OUTF = with "Out")
1. Cutoff 1, Resonance 1, Flt Mode 1 (LP 0 .. BP 50 .. HP 100: a knob), Flt Drive 1
2. Env Amt 1, Key Trk 1, Vel>Flt 1, Accent 1
3. F Delay 1, -, -, -
4. F Attack 1, F Decay 1, F Sustain 1, F Release 1

**RESON** (BBD resonator + feedback path + the Blender's Heat / Color)
1. Feedback, Fb Track, Res Tune, Res Fine
2. Input Cut, Fb Cut, Drive, Rel Damp
3. Polarity (switch), BBD Stages (switch: 256 / 512 / 1024 / 2048), BBD Hiss, Detune
4. Heat, Color, -, -

**OUT** (output + the OUTPUT AMP envelope)
1. Dry/Wet, Pan, Level Out, -
2. Chorus Send, Delay Send, -, -
3. Amp Env (switch), Amp Delay, Amp Velocity, -
4. Amp Attack, Amp Decay, Amp Sustain, Amp Release

**LFO**
1. LFO 1 Shape, LFO 1 Rate, LFO 1 Mode (Free / Retrig / Sync), LFO 1 Div (menu)
2. LFO 2 Shape, LFO 2 Rate, LFO 2 Mode, LFO 2 Div
3. LFO>Pitch, LFO>Fb Cut, Env>Pitch, Pressure Ramp
4. -, -, -, -
(Optional: Rate and Div may share a slot with visibleWhen on Mode = Sync.)

**MTX1** (routing slots 1-4; MTX2 = slots 5-8). Each row: Mod n Source (menu: Off, LFO 1, LFO 2, Env 1, Env 2,
Velocity, Key, Mod Wheel, Aftertouch, Random), Mod n Target, Mod n Depth (bipolar), -
- `Mod n Target` is an INT parameter (-1 .. 191) whose value text the engine formats as the target's name; it is a long
  list (any mappable lane parameter): knob with the big knob overlay, not a menu. Check on the device that the MPC
  shows the formatted name.

**VOICE** (lane)
1. Voices, Unison (Off / Dynamic / 2 / 4 / 8), Uni Detune, Uni Width
2. Assign (Rotate / Reset), Steal (Chirp / Clean), Keep Low, Legato
3. Glide, Bend Range, Spread, Spread By (Key / Voice)
4. Analog, -, -, -

**LANES** (global)
1. Lane Mode (Layer / Split / Channel), Split Key, Overlap, Master
2-4 empty (or a text panel explaining Layer / Split / Overlap)

**CHORUS** (global)
1. Chorus On, Chorus Rate, Chorus Depth, Chorus Time
2. Chorus Fb, Chorus Return, Chorus>Delay, -
3. Chorus Low Cut, Chorus High Cut, -, -

**DELAY** (global)
1. Delay On, Delay Sync, Delay Time, Delay Div (menu; Time and Div may share a slot via visibleWhen on Delay Sync)
2. Delay Fb, Delay Tone, Delay Wow, Ping-Pong
3. Delay Return, Delay Low Cut, Delay High Cut, -

**DLY MODE** (global)
1. Delay Mode (Echo / Multi-Tap / Pitch Ramp / Slap: switch or menu), Tap Pattern (MN3011 / Even / Dotted / Triplet),
   Tap Spread, Pitch Ramp
2. Slap Time, Delay Swell, Delay Duck, Duck Release
(The desktop dims settings that do not apply to the mode - Taps / Spread only Multi-Tap, Ramp only Pitch Ramp, Slap only
Slap; Sync / Time / Div / Fb / Tone not in Slap. On the MPC visibleWhen could hide them the same way.)

## Not on the MPC screen (still saved and automatable)
- `Skin`, `Quality` (desktop only), `Model 1` / `Model 2` / `Model Out` (the MPC build has the CLEAN filter only),
  `Blend` (hidden legacy), Mod slots 9-16, both lanes.

## Program Mode Q-Links (the 16 knobs when banked to the plugin, not the screen) - lane A:
Feedback, Fb Track, Res Tune, Drive / Cutoff Out, Resonance Out, Dry/Wet, Level Out / Shape, Noise Mix, Warp, Sync /
Attack, Decay, Release, Rel Damp

## Rules for whoever builds it
- Parameters are append-only: never rename ids or reorder. The MPC build must compile without EXCITEBBD_DESKTOP /
  EXCITEBBD_HQ, C++17 (build.py uses -std=c++17).
- Build + check from ../Sixteen04/sdk: `python3 tools/build.py "<ExciteBBD path>"` (0 errors, 0 warnings; it validates
  the skin: handles in range, Q-Link rectangles), then `.sdk-tools/host_sim "<ExciteBBD>/build/native/excitebbd.so" test
  --seconds 4 --notes 48,52,55,60 --block 128` (all PASS).
- Deploy only with Eugene's explicit yes (see CLAUDE.md "MPC BUILD").

## Plugin list image (browser image)
- `skins/browser_images/soundsmode.png`, PNG **270 x 110 px**, name exactly `soundsmode.png`. The build copies it to
  `Plugin Skins/browser_images/`, and the MPC shows it in the plugin browser. Nothing references it in TUI.json.
- Found in OpenMPC's Plugin Manager; confirmed 2026-12-09 (shows in the MPC browser). Details: `../Sixteen04/docs/MPC_BROWSER_IMAGE.md`.

## Change for the skin agent (2026-12-09): AMP AMOUNT replaces the AMP ENV switch
- New lane param `aamt` (E::kAmpAmt, "Amp Amount", 0..100 %), appended at the end of the lane block.
- Eugene: the AMP page shows AMOUNT in place of VELOCITY (`avel` leaves the screen); the On/Off switch (`ampon`,
  E::kAmpOn) leaves the MIX page. desktop/editor_bind.h still puts kAmpOn on MIX and uses it as the AMP page's
  enableId: the AMP faders would now always be dimmed. Dim them on kAmpAmt == 0 instead (or not at all).
- On the MPC skin: the same (Amount on the AMP tab, no On switch, no Velocity).

## New for the skin agent (2026-12-09): CAULDRON (Lane FX) + FX pages
- Eugene: FX becomes two pages, LANE FX (chorus, BBD delay, CAULDRON) and MASTER FX (XY morph + reverb, not built yet).
- CAULDRON globals: caflame "Flame" (the main knob), cadepth "Pot Depth", capitch "Bubble Pitch", caspread "Bubble
  Spread", caret "Cauldron Return", calid "Lid" (freeze), caon "Cauldron On", chtoca "Chorus>Cauldron",
  dltoca "Delay>Cauldron". Lane param sendca "Cauldron Send" (beside the chorus / delay sends).
- Lane params were appended again (aamt, sendca): regenerate the MPC skin (Q-Link indices) before any MPC install.
- MASTER FX reverb globals: rvon "Reverb On", rveng "Reverb Engine" (Cloud / Plate / Hall), rvsize "Reverb Size"
  (Spoon, Cup, Bowl, Bucket, Tank, Cistern, Silo), rvdecay "Reverb Decay" (50 % = the size's own), rvtone "Reverb
  Tone" (50 % = its own), rvpre "Reverb Pre-Delay" (ms added), rvamt "Reverb Amount". XY comes later on the same page.
- CAULDRON additions (Eugene 2026-12-09): casize "Bubble Size" (ms), carate "Intensity" (/s), casoft "Softness" (%).
  FLAME stays the main knob (it moves size and intensity together from these values).
- CAULDRON BBD stages (Eugene 2026-12-09): cahmode "Harmony Mode" (Still, Drip, Stream, Bucket, Steam, Waterfall,
  Tide, Geyser), cav1 / cav2 / cav3 "Voice 1/2/3" (semitones -12..+7), caharm "Harmony" (level), camotion "Motion"
  (Hz), cacolour "BBD Colour". The Cauldron now has ~20 controls: it needs pages (GRAINS | HARMONY | ROUTING).
- NOTE (2026-12-09): Claude edited desktop/editor_bind.h with Eugene's OK: EXCITER 1 got a third tab GRAIN
  (exPage(0, 2): grmix, grpos, grscan, grsize, grdens, grfrz; also lane params grspread, grpitch). A test feature.
- CAULDRON is an insert now (2026-12-09): lane "sendca" shows as "Cauldron Mix" (0 dry .. 100 % only the cauldron);
  new globals catoch "Cauldron>Chorus", catodl "Cauldron>Delay" (its own sends).
- FX PAGE ROUTING (2026-12-09, Claude with Eugene's OK, DIGITAL skin only): desktop/editor.h drawFxRouting() draws the
  real signal flow on the FX page - the reference for the Steamworks pipes:
  ORANGE = the CAULDRON INSERT (each lane's "Cauldron Mix" -> FLAME -> CAULDRON; lanes A and B join one bus);
  GREY = sends (each lane's Chorus / Delay sends reach both effects; CHORUS OUT -> delay);
  TEAL = the cauldron's own sends (MORE page "To Chorus" / "To Delay") up into the chorus and the delay;
  DASHED TEAL = returns INTO the cauldron (Chorus>Cauldron, Delay>Cauldron; they arrive one chunk late).
  Box titles / rows on the FX page are unchanged (the Steamworks layout keys on them). The CAULDRON box now has
  three pages, group 9: BOIL (On, Lid, Depth, Size, Intensity, Softness) | MORE (Pitch, Spread, BBD Colour, Return,
  To Chorus, To Delay) | HARMONY (Mode, Voice 1/2/3, Harmony, Motion). Steamworks currently draws the old pipes
  (lanes / chorus / delay into the cauldron as SENDS): they should follow the routes above.
