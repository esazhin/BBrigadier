# MPC skin v2: handoff for the generator agent

Status 2026-12-14: the layout is designed and signed off by Eugene in two clickable mockups. Nothing has been built for
the device yet. Your job is to turn the design into a working MPC skin (`skins/TUI.json`, `skins/Q-Links.json`, the
PNGs) generated from the layout spec, ready for Eugene to try on his MPC Live III.

Read first: `CLAUDE.md` (project rules), `external/mpc-sdk/docs/ui-reference.md` (the skin format: tabs, components,
handles, `IndexedEnabling`, overlays, Q-Links), `external/mpc-sdk/docs/ui-guide.md`, and the Sixteen04 skin lessons in
`../Sixteen04/CLAUDE.md` ("MPC skin rules learned (Live III)") and its generator `../Sixteen04/tools/make_skin04.py`
(working patterns for everything below that says "as Sixteen04").

## The design (what Eugene decided)

Mockups (claude.ai artifacts, private to Eugene; ask him if you need to see them):
- Steamworks (THE REFERENCE): "BBrigadier MPC skin layout: Steamworks", built by `tools/mpc_steam_mockup.py` into
  `tools/build/steam_mockup/index.html` (open it in a browser: it is fully clickable).
- Plain layout draft: "BBrigadier MPC skin layout", `tools/mpc_layout.py` -> `tools/build/mpc_layout_mockup.html`.
  OUTDATED in one respect: it still draws a card as one page; follow the Steamworks one.

Rules (Eugene, 2026-12-14):
1. F-keys follow the desktop editor's signal flow; 13 tabs on 6 F-keys:
   EXCITE (sub-tabs A1 A2 B1 B2) · RESON (A B) · OUTPUT (A B) · MOD (A B) · FX (BBD FX, CAULDRON) · MASTER.
   Lane A / B is chosen at MPC level (a sub-tab), so the Q-Links never turn the lane that is not on screen.
2. A tab has up to 4 vertical CARDS = the 4 Q-Link banks (Bank Direction "Column"). A 2-wide card (ROUTINGS, XY) owns
   two columns.
3. Each card has PAGES. Page MAIN = the card's Q-Link controls in the top part (+ a few close relatives, "extra");
   the other pages (the desktop box tabs, "views") use the whole card at the same full size. Page buttons wrap in
   rows of at most 3 (touch size). The Q-Links stay on MAIN's controls whatever page a card shows (the MPC cannot
   remap knobs at run time); the MAIN button carries a "Q" mark.
   ROUTINGS has no MAIN: pages 1-4 / 5-8 / 9-12 / 13-16, each slot = Depth valve, Source box, Target box (equal
   widths). Its Q-Links are depths 1-4 (bank 3) and 5-8 (bank 4); 1-4 and 5-8 carry the "Q" mark.
4. Keep the default STEAMWORKS look and each control's CURRENT widget: brass gauges, red valves, sight-glass faders
   (amber; Heat = heat glass, Color = colour glass), Edison-lamp segment buttons for short choices, ball valves for
   switches, brass-and-ruby XY puck. `widget_map()` in `tools/mpc_steam_mockup.py` reads this from the current
   generator's page definitions (+ a NEW table for params the old skin did not have).
5. Long choice lists (routing SOURCE, TARGET: 257 entries) are a readout box, NOT a MenuOverlay (it opened empty in
   Sixteen04's tests): Sixteen04's editable value box = a FilmStrip Image bound to Data + focus, Mouse Down / Enter ->
   the knob overlay; the data wheel / Q-Link steps through the list.
6. Per-card label overrides: BLENDER shows "Exc 1" / "Exc 2" for the two exciter levels (`labels` in the layout; on
   the device a `WithName[...]` handle so the overlay shows the same name).
7. EXT IN is hidden on the MPC: an MPC instrument gets no audio input (SDK `host-contract.md`: 0 inputs, or 2
   silenced). Factory preset "99 Drum Resonator - Ext In" is silent there: ask Eugene whether the MPC build keeps it.
8. XY MORPH: the X / Y valves stacked on the left, the pad fills the rest of the card (the current skin's brass
   "observatory" art), axis labels mid-edge: EXC 2 up, EXC 1 down, LANE A left, LANE B right (vertical text).
9. Lane Mode / Split Key / Overlap / Master / Quality / lane mutes stay on MASTER's GLOBAL card (Eugene: fine for now).

## Where things are

| File | What |
|---|---|
| `tools/mpc_layout.py` | THE LAYOUT SPEC: F-keys, tabs, cards (`box()`), main / extra / views, toggles, labels, `HIDDEN`. `build_data()` resolves ids to param indices and reports coverage (507 of 524 placed, the rest hidden on purpose). Single source of truth: the skin must be generated from it. |
| `tools/mpc_steam_mockup.py` | The Steamworks mockup builder: `widget_map()`, the card layout engine (`place()`, `layout_box()`: pixel positions of every control per page), page backgrounds (`render_bg()`, `draw_xy_housing()`), page-button art (`seg_base()`). Reuse this geometry in the generator rather than re-deriving it. |
| `tools/mpc_steam_mockup.html` | The mockup page template (how each widget is drawn and behaves). |
| `tools/param_dump.cpp` | Prints every engine param as JSON (built by `mpc_layout.py`). |
| `tools/make_mpc_skin.py` | The CURRENT generator (32 tabs, 4x4 slot grid): sprite loading from `desktop/skin_assets.h`, film strips, segment buttons, TUI.json / Q-Links.json assembly (`build_tui_and_qlinks`), the XYPad entry. Rebuild it (or a new `make_mpc_skin2.py`) on top of the layout spec. Its old page definitions are what `widget_map()` reads: keep them readable until the widget map is moved into the spec. |
| `skins/` | Generated output (never hand-edit). `build.py` copies it into the plugin folder. |

## The work

1. PAGE SWITCHING. The SDK has no page-switch handler (Sixteen04 lesson); a card's page must be a value the skin can
   read. DECIDED (Eugene 2026-12-14): APPENDED PLUGIN PARAMS (not `Local/` handles).
   - appended plugin params, one per card with pages, as Sixteen04 does (proven on the Live III):
     per lane ~10 (Exciter 1/2, Envelope 1/2, Filter 1/2, Tube, Out Filter, Voices, Routings) + 3 globals (Chorus,
     Delay, Delay Mode). Lane params append after the last lane param (kLaneParams 226 -> ~236, the limit is
     kMaxLaneParams 256); globals append at the end. PARAMS ARE APPEND-ONLY (CLAUDE.md). Mark them not automatable
     and keep them out of the DAW's lists: `desktop/clap_entry.cpp` sets CLAP_PARAM_IS_AUTOMATABLE on every param
     today (~lines 341 / 358): add CLAP_PARAM_IS_HIDDEN (or skip them) for these. Exclude them from DICE
     (`f.diceExcludeLane` / `diceExcludeGlobal` in `desktop/editor_bind.h`), from routing targets (`canMap`), and do
     not let them change the sound (bit-identical renders).
   - (rejected for now: `Local/<n>/<id>` UI-only handles, never tried on the device.)
   Visibility: `IndexedEnabling/<page>/<n>/<handle>` on every control of a non-MAIN page (n <= 6 here; on the Force
   > ~10 positions failed).
2. GENERATOR. From `mpc_layout.build_data()` + the mockup's layout engine, write per tab: the background PNG (as
   `render_bg()`), every control as the current skin's component for its widget (knob film strip, fader film strip
   with horizontal drag, ball-valve Button, segment radio with BAKED labels, readout box for long lists, XYPad),
   name / value labels (as the current skin does them: they work on the device), page buttons (lamp segment
   buttons with baked labels, one per page), the card on/off ball valve in the title (`toggle`), Q-Link focus
   rectangles (`qlinkBoundsData` = each card column), and `Mouse Down -> Q-Link` on every control and card area so a
   touch brings that card's bank under the knobs (Sixteen04: `tapsw_entry`, `qlink_area`). Q-Links.json: 4 banks
   per tab = the cards' MAIN ids in column order. "Program Mode Q-Links": pick 16 headline params (ask Eugene, or
   EXCITE A1's MAIN).
3. Text: labels that do not fit their box vanish on the MPC; ValueSlider / Text labels misbehaved in Sixteen04 (read
   its notes). Keep x > ~1025 free of anything vital (the Q-Link pop-up covers it). Film strips < ~4096 px tall
   (the current valve strips are 84 x 5460 and work: check before changing sizes).
4. Cleanup: the old 32-tab page definitions go once the widget map lives in the spec; old `skins/bg_*.png` and
   unused segment PNGs go (`build.py` ships the whole folder).

## Done when

- `python3 external/mpc-sdk/tools/build.py .` builds; `python3 external/mpc-sdk/tools/validate.py . --strict` has 0
  errors / 0 warnings; `external/mpc-sdk/.sdk-tools/host_sim build/native/bbrigadier.so test --seconds 4 --notes
  48,52,55,60 --block 32|128|512` PASS.
- Coverage: every param of `build_data()` reachable on screen except `HIDDEN`; all 13 tabs; 4 banks per tab as the
  spec says.
- If the engine changed (page params): `tools/build/render regress`, `pitch 2 0`, `stress`, `fltstress`,
  `unistress`, the same with `render_mpc`, ASan `regress`, `clap_play`, and every factory preset renders
  bit-identical (see CLAUDE.md for the commands; `pitch 2 1` already fails at notes 94 / 100 on main: not yours).
- Preview PNGs of every tab (and every card page) for Eugene, e.g. from `make_mpc_skin.py --preview`-style
  compositing, compared side by side with the Steamworks mockup.
- Work on a branch in your own worktree; commit there; do not push. No MPC install: that needs Eugene's yes for the
  install (`mpc_remote.py`, `--drive 1`, update / add then ONE restart, remind him to save his project first).

## Open questions for Eugene (collect, do not guess)
- Keep "99 Drum Resonator - Ext In" in the MPC build?
- Program Mode Q-Links: which 16.
- Anything that does not fit on the device as the mockup shows it: bring a preview, not a silent change.
