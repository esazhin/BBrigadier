#!/usr/bin/env python3
"""MPC skin layout draft 3 (Eugene 2026-12-15): the OLD skin's 4 x 4 slot grid, widgets and sizes (already close to
SDK 1.2's design rules), re-ordered to follow the desktop flow.

  * F-keys in signal-flow order: EXCITE, RESON, OUTPUT, MOD, FX, MASTER. Lane = sub-tab.
  * A MAIN tab = 4 rows = the 4 Q-Link banks (Bank Direction RowTopDown, as the old skin); each row is one desktop
    box's first four controls, in the desktop's order.
  * Detail lives on a MORE sub-tab at the end of each F-key. A MORE tab may have several pages, switched by buttons
    in its header (one page param per such tab on the device); the Q-Links follow its first page.

The plan is here; make_mpc_skin.py builds the skin from it. Run as a script, this file writes the clickable mockup
tools/build/grid_mockup/ (index.html + screens), drawn from the finished skin itself (mpc_screen.py):

  python3 tools/make_mpc_skin.py && python3 tools/mpc_grid_mockup.py [skin folder]
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import make_mpc_skin as m  # noqa: E402

OUT = os.path.join(ROOT, "tools", "build", "grid_mockup")
E = None   # an empty slot

# ---------------------------------------------------------------------------
# The plan. Slot = param name (lane pages: without the lane letter; "@Name" = a global on a lane page) or
# (name, label) for a per-page label. Rows are Q-Link banks.
# ---------------------------------------------------------------------------
def exc_main(x):
    s = "" if x == 1 else " 2"
    f = str(x)
    return [["Shape" + s, "Tune" + s, "Fine" + s, "Noise Mix" + s],
            ["Attack" + s, "Decay" + s, "Sustain" + s, "Release" + s],
            ["Cutoff " + f, "Resonance " + f, "Env Amt " + f, "Key Trk " + f],
            [("Level", "Exc 1"), ("Level 2", "Exc 2"), "Heat", "Color"]]


RESON = [["Res Tune", "Res Fine", "Feedback", "Fb Track"],
         ["BBD Stages", "Spill", "Harmonics", "Harm Ratio"],             # v1.2 (Eugene: Stiffness is a nuance > MORE; Brightness off the panel)
         ["Pre Drive", "Amp Drive", "Presence", "Sag"],
         ["Fb Cut", "Drive", "Input Cut", "Rel Damp"]]
OUTPUT = [["Voices", "Analog", "Detune", "Glide"],                  # rows as EXCITE: voice, envelope, filter, levels
          ["Amp Attack", "Amp Decay", "Amp Sustain", "Amp Release"],
          ["Cutoff Out", "Resonance Out", "Env Amt Out", "Key Trk Out"],
          ["Level Out", "Pan", "Dry/Wet", "Lane Mute"]]           # (Cauldron Mix: on CAULDRON, Eugene)
MOD = [["LFO 1 Shape", "LFO 1 Rate", "LFO 1 Mode", "LFO 1 Div"],
       ["LFO 2 Shape", "LFO 2 Rate", "LFO 2 Mode", "LFO 2 Div"],
       ["LFO>Pitch", "LFO>Fb Cut", "Env>Pitch", "Pressure Ramp"],
       ["Mod 1 Depth", "Mod 2 Depth", "Mod 3 Depth", "Mod 4 Depth"]]

# CONSISTENT SPOTS (Eugene 2026-12-15): an on / off switch is the first control of a MORE page; an exciter's
# MIX (Grain, Hammer, Sample) is the first control of its page; filter pages share one
# layout (type / envelope / velocity & delay); BBD chip rows are row 4 (chip, stages, compander, bleed); every effect's
# RETURN is the last control of its row on the main tab.
def flt_more(x):
    return [[f"Model {x}", f"Flt Mode {x}", f"Flt Drive {x}", f"Accent {x}"],
            [f"F Attack {x}", f"F Decay {x}", f"F Sustain {x}", f"F Release {x}"],
            [f"Vel>Flt {x}", f"F Delay {x}", E, E], [E, E, E, E]]


def fm_more(x):
    return [[f"{x} Mix", f"{x} Punch", f"{x} Depth", f"{x} Ratio"],
            [f"{x} Attack", f"{x} Decay", f"{x} Sustain", f"{x} Release"],
            [f"{x} Amount", f"{x} Delay", E, E], [E, E, E, E]]


EXC_MORE = [
    ("OSC", [["Exciter 1", "Noise Rate", "Velocity", "Delay"], ["Warp", "Sync", "Fold", E],
             ["Exciter 2", "Noise Rate 2", "Velocity 2", "Delay 2"], ["Warp 2", "Sync 2", "Fold 2", E]]),
    ("FILTER 1", flt_more("1")),
    ("FILTER 2", flt_more("2")),
    ("GRAIN", [["Grain Mix", "Grain Size", "Grain Density", "Grain Freeze"], ["Grain Spread", "Grain Pitch", E, E],
               ["Grain 2 Mix", "Grain 2 Size", "Grain 2 Density", "Grain 2 Freeze"], ["Grain 2 Spread", "Grain 2 Pitch", E, E]]),
    ("HAMMER", [["Hammer", "Hardness", "Mass", "Strike Pos"], ["Thud", "Thud Pitch", E, E],
                ["Hammer 2", "Hardness 2", "Mass 2", "Strike Pos 2"], ["Thud 2", "Thud Pitch 2", E, E]]),   # (v1.2: exciter 2 = exciter 1, Eugene)
    ("SAMPLE", [["Sample Mix", "Sample File", "Sample Start", "Sample Length"], ["Sample Key", "Sample Tune", E, E],
                ["Sample 2 Mix", "Sample 2 File", "Sample 2 Start", "Sample 2 Length"], ["Sample 2 Key", "Sample 2 Tune", E, E]]),
    ("FM 1", fm_more("FM")),                                                                                   # one page per exciter, as the filters
    ("FM 2", fm_more("FM 2")),
]
# pages as every MORE tab (Eugene 2026-12-26: on one page Stiffness beside Amp Tube read as the tube's); a row = one thing
RESON_MORE = [
    ("TUBES", [["Pre Tube", "Pre Drive", E, E], [("Bass", "Pre Bass"), ("Mid", "Pre Mid"), ("Treble", "Pre Treble"), E],
               ["Amp Tube", "Amp Drive", "Presence", "Sag"], [E, E, E, E]]),
    ("CHIP LAB", [["BBD Chip", "BBD Stages", "Compander", "Clock Bleed"], ["Spill", "Spill Level", "Harmonics", "Harm Ratio"],
                  ["Stiffness", "BBD Hiss", "Polarity", E], [E, E, E, E]]),   # (one page with BBD, Eugene: 11 params, lined up)
]
OUT_MORE = [
    ("FILTER", flt_more("Out")),
    ("VOICE", [["Unison", "Uni Detune", "Uni Width", "Spread"],    # Unison first: the biggest change (Eugene)
               ["Assign", "Steal", "Keep Low", "Legato"], ["Bend Range", "Spread By", E, E],
               ["Amp Amount", "Amp Delay", E, E]]),
]
MOD_MORE = [(f"{a}-{a + 3}", [[f"Mod {n} Source", f"Mod {n} Target", f"Mod {n} Depth", E] for n in range(a, a + 4)])
            for a in (1, 5, 9, 13)]

BBD_FX = [["@A Chorus Send", "@A Delay Send", "@B Chorus Send", "@B Delay Send"],
          ["Chorus Rate", "Chorus Depth", "Chorus Fb", "Chorus Return"],
          ["Delay Time", "Delay Fb", "Delay Tone", "Delay Return"],
          ["Delay Mode", "Delay Sync", "Tap Pattern", "Tap Spread"]]   # Eugene 2026-12-15: Sync beside Time (Time / Div share a slot)
CAULDRON = [["@A Cauldron Mix", "@B Cauldron Mix", "Lid", "Cauldron On"],   # inputs, as BBD FX's row 1 = the lane sends
            ["Flame", "Pot Depth", "Bubble Size", "Intensity"],
            ["Bubble Pitch", "Bubble Spread", "Softness", "Cauldron Return"],   # Softness in place of BBD Colour (Eugene)
            ["Voice 1", "Voice 2", "Voice 3", "Harmony"]]
FX_MORE = [
    ("CHORUS", [["Chorus On", "Chorus Time", "Chorus>Delay", E], ["Chorus Low Cut", "Chorus High Cut", E, E],
                [E, E, E, E], ["Chorus Chip", "Chorus Stages", "Chorus Compander", "Chorus Bleed"]]),
    ("DELAY", [["Delay On", "Delay Wow", "Ping-Pong", E], ["Delay Low Cut", "Delay High Cut", "Pitch Ramp", "Slap Time"],
               ["Delay Duck", "Duck Release", "Delay Swell", E], ["Delay Chip", "Delay Stages", "Delay Compander", "Delay Bleed"]]),
    ("CAULDRON", [["Cauldron>Chorus", "Cauldron>Delay", "Chorus>Cauldron", "Delay>Cauldron"],   # routes (Eugene: MORE)
                  ["Harmony Mode", "Motion", "BBD Colour", E], [E, E, E, E], [E, E, E, E]]),
]
REVERB = [["Reverb On", "Reverb Engine", "Reverb Size", "Reverb Amount"],   # on / engine first, the return last
          ["Reverb Decay", "Reverb Tone", "Reverb Pre-Delay", E],
          [E, E, E, E], [E, E, E, E]]
MASTER = [["Lane Mode", "Split Key", "Overlap", "Master"],          # (Eugene 2026-12-15: reverb moved to FX)
          ["XY X", "XY Y", E, E],
          ["Quality", E, E, E],
          ["@A Lane Mute", "@B Lane Mute", E, E]]

# (fn, sub label, lane, title, subtitle, pages [(page name, rows)], artwork)
def plan():
    T = []
    for lane in "AB":
        for x in (1, 2):
            T.append(("EXCITE", f"{lane}{x}", lane, f"EXCITER {x}", "EXCITER · ENVELOPE · FILTER · BLENDER",
                      [("", exc_main(x))], None))
    for lane in "AB":
        T.append(("EXCITE", f"{lane} MORE", lane, "EXCITERS: MORE", "SOURCES · FILTERS · FM", EXC_MORE, None))
    for lane in "AB":
        T.append(("RESON", lane, lane, "BBD RESONATOR", "BBD LOOP · CHIP LAB · TUBE · FEEDBACK", [("", RESON)], "reson"))
    for lane in "AB":
        T.append(("RESON", f"{lane} MORE", lane, "RESONATOR: MORE", "TUBES & EQ · CHIP LAB", RESON_MORE, None))
    for lane in "AB":
        T.append(("OUTPUT", lane, lane, "LANE OUTPUT", "VOICES · AMP · OUT FILTER · MIX", [("", OUTPUT)], "out"))
    for lane in "AB":
        T.append(("OUTPUT", f"{lane} MORE", lane, "OUTPUT: MORE", "FILTER TYPE & ENVELOPE · UNISON & VOICE · AMP", OUT_MORE, None))
    for lane in "AB":
        T.append(("MOD", lane, lane, "MODULATION", "LFO 1 · LFO 2 · DIRECT · ROUTING DEPTH 1-4", [("", MOD)], "lfo"))
    for lane in "AB":
        T.append(("MOD", f"{lane} MORE", lane, "ROUTINGS", "SOURCE · TARGET · DEPTH", MOD_MORE, None))
    T.append(("FX", "BBD FX", "GLOBAL", "BBD CHORUS & DELAY", "LANE SENDS · CHORUS · DELAY · DELAY MODE", [("", BBD_FX)], "chorus"))
    T.append(("FX", "CAULDRON", "GLOBAL", "THE CAULDRON", "LANE INPUTS · POT · BUBBLES · HARMONY", [("", CAULDRON)], "cauldron"))
    T.append(("FX", "REVERB", "GLOBAL", "MASTER REVERB", "ON & ENGINE · SIZE · DECAY · TONE", [("", REVERB)], None))
    T.append(("FX", "FX MORE", "GLOBAL", "FX: MORE", "CHORUS · DELAY · CAULDRON ROUTES", FX_MORE, None))
    T.append(("MASTER", "MASTER", "GLOBAL", "MASTER", "LANES · XY MORPH · QUALITY · LANE MUTES", [("", MASTER)], "master"))
    return T


FNS = ["EXCITE", "RESON", "OUTPUT", "MOD", "FX", "MASTER"]

# widgets the old skin did not have (v1.1); the rest come from the old page definitions
NEW_W = {"Stiffness": "valve_uni", "Brightness": "valve_uni", "Hammer": "fader_amber", "Hardness": "gauge_uni",
         "Mass": "gauge_uni", "Strike Pos": "valve_uni", "Thud": "valve_uni", "Thud Pitch": "gauge_uni",
         "Model 1": "gauge_uni", "Model 2": "gauge_uni", "Model Out": "gauge_uni", "Quality": "radio2",
         "Velocity": "valve_uni", "Velocity 2": "valve_uni"}
NEW_W.update({"Spill": "valve_uni", "Spill Level": "valve_uni", "Harmonics": "valve_uni", "Harm Ratio": "gauge_uni"})
for x in ("", " 2"):
    NEW_W.update({f"Hammer{x}": "fader_amber", f"Hardness{x}": "gauge_uni", f"Mass{x}": "gauge_uni", f"Strike Pos{x}": "valve_uni",
                  f"Thud{x}": "valve_uni", f"Thud Pitch{x}": "gauge_uni"})
    NEW_W.update({f"FM{x} Mix": "fader_amber", f"FM{x} Punch": "valve_uni", f"FM{x} Depth": "valve_uni", f"FM{x} Ratio": "gauge_uni"})
    NEW_W.update({f"FM{x} {k}": "fader_amber" for k in ("Attack", "Decay", "Sustain", "Release")})   # (as the other envelopes)
    NEW_W.update({f"FM{x} Amount": "valve_uni", f"FM{x} Delay": "gauge_uni"})
    NEW_W.update({f"Sample{x} Mix": "fader_amber", f"Sample{x} File": "gauge_uni", f"Sample{x} Start": "valve_uni",
                  f"Sample{x} Length": "gauge_uni", f"Sample{x} Key": "valve_uni", f"Sample{x} Tune": "gauge_bi"})


def old_widgets():
    w = {}
    for pg in m.build_old_pages():
        for row in pg.rows:
            for s in row:
                if s.param_name:
                    w.setdefault(s.param_name.lstrip("@"), (s.widget, s.seg_labels))
    return w


ABBR = [("Sample 2 ", "Smp 2 "), ("Sample ", "Smp "), ("Length", "Len"), ("Compander", "Comp"), ("Resonance", "Res"),
        ("Cauldron", "Cauld"), ("Release", "Rel"), ("Density", "Dens"), ("Pre-Delay", "Pre"), ("High Cut", "Hi Cut"), ("Low Cut", "Lo Cut")]


# one short name per control everywhere (so siblings read alike, e.g. both cut filters "Hi Cut")
ALIAS = {"Chorus High Cut": "Chorus Hi Cut", "Chorus Low Cut": "Chorus Lo Cut", "Delay High Cut": "Delay Hi Cut",
         "Delay Low Cut": "Delay Lo Cut", "Sample Length": "Sample Len", "Sample 2 Length": "Sample 2 Len",
         "Compander": "Comp", "Chorus Compander": "Chorus Comp", "Delay Compander": "Delay Comp", "Reverb Pre-Delay": "Pre-Delay"}


def fit(text, font, room, d, where):
    text = ALIAS.get(text, text)
    """the name as it fits its slot at the SDK's 22 px floor: abbreviate, never shrink"""
    for a, b in [(None, None)] + ABBR:
        if a and a in text:
            text = text.replace(a, b)
        if d.textlength(text, font=font) <= room:
            return text
    print(f"  {where}: '{text}' still {d.textlength(text, font=font):.0f} > {room:.0f} px", file=sys.stderr)
    return text


class Page:   # what make_mpc_skin's background / segment code reads
    def __init__(self, fn_idx, sub_idx, tab_name, slug, lane, title, subtitle, rows, artwork):
        self.fn_idx, self.sub_idx, self.tab_name, self.slug, self.lane = fn_idx, sub_idx, tab_name, slug, lane
        self.title, self.subtitle, self.rows, self.artwork = title, subtitle, rows, artwork


def resolve(by_name):
    """the plan with widgets and full param names: (tabs, one Page per tab page); make_mpc_skin.py builds from it"""
    OW = old_widgets()
    tabs = plan()
    # count subs per fn key
    sub_of = {}
    pages_all = []
    for ti, (fn, sub, lane, title, subtitle, pages, art) in enumerate(tabs):
        fi = FNS.index(fn)
        si = sub_of.get(fn, 0)
        sub_of[fn] = si + 1
        for pi, (pname, rows) in enumerate(pages):
            slots, labels = [], []
            for r in range(4):
                row = []
                for c in range(4):
                    v = rows[r][c]
                    lab = None
                    if isinstance(v, tuple):
                        v, lab = v
                    if v is None:
                        row.append(m.EMPTY)
                        continue
                    key = v.lstrip("@")
                    widget, segl = OW.get(key, OW.get(key[2:] if key[:2] in ("A ", "B ") else key, (None, None)))
                    widget = NEW_W.get(key, widget)
                    full = key if (v.startswith("@") or lane == "GLOBAL") else f"{lane} {key}"
                    p = by_name[full]
                    if widget is None:
                        ch = p.get("choices") or []
                        widget = "ball_toggle" if ch == ["Off", "On"] else (f"radio{len(ch)}" if 2 <= len(ch) <= 4 else "gauge_uni")
                    if widget.startswith("radio") and not segl:
                        segl = [c_[:6] for c_ in p.get("choices")]
                    s = m.S(v if not v.startswith("@") else v, widget, segl)
                    s.full, s.label = full, lab or (full if v.startswith("@") else key)
                    row.append(s)
                slots.append(row)
            pg = Page(fi, si, sub, f"t{ti}_p{pi}", lane, title, subtitle, slots, art if (pi == 0 and art == "master") else None)   # the old artwork assumed the old slots
            pg.tab_index, pg.page_index, pg.page_names = ti, pi, [n for n, _ in pages]
            pages_all.append(pg)

    return tabs, pages_all


def main():
    """the clickable mockup, drawn from the real skin (skins/, or the folder given): run make_mpc_skin.py first"""
    import mpc_screen
    skins = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "skins")
    pj = json.load(open(os.path.join(ROOT, "build", "params.json")))["params"]
    by_name = {p["name"]: p for p in pj}
    sk = mpc_screen.Skin(skins, pj)
    specs = m.build_all_pages(by_name)
    os.makedirs(os.path.join(OUT, "s"), exist_ok=True)
    data = {"fns": FNS, "tabs": []}
    n_pages = 0
    for ti, (t, spec) in enumerate(zip(sk.tabs, specs)):
        assert t["tabName"] == spec.tab_name, f"the skin's tab {ti} is {t['tabName']}, the plan's {spec.tab_name}: run make_mpc_skin.py"
        qm = next(q["Q-Links"] for q in sk.qlinks["Screen Mode Q-Links"]["map"]
                  if (q["Tab"], q["SubTab"]) == (t["fnKeyIndex"] + 1, t["fnKeySubIndex"] + 1))
        shown0 = {i: n for i, n, _ in sk.controls(ti)}
        banks = [[(shown0.get(qm[f"Q-Link {13 + c - 4 * r}"]) if qm[f"Q-Link {13 + c - 4 * r}"] >= 0 else None) for c in range(4)] for r in range(4)]
        tab = {"fn": t["fnKeyIndex"], "sub": t["tabName"], "lane": spec.lane, "title": spec.title, "pages": []}
        pp = by_name[m.resolve_param_name(spec, spec.page_param)]["index"] if spec.page_param else None
        bw, xs = m.page_button_geometry(len(spec.page_names))
        hot = [{"k": "page", "p": k, "r": [x, m.HEADER_Y0, bw, m.HEADER_Y1 - m.HEADER_Y0]} for k, x in enumerate(xs)] if pp is not None else []
        for k, nm in enumerate(spec.page_names if pp is not None else [""]):
            state = {pp: k / (len(spec.page_names) - 1)} if pp is not None else {}
            fn_ = f"s/t{ti}_p{k}.jpg"
            sk.draw(ti, state).convert("RGB").save(os.path.join(OUT, fn_), quality=88)
            cells = [{"r": r, "row": m.SLOT_Y.index(r[1]), "n": n, "v": sk.value(i, state), "id": i} for i, n, r in sk.controls(ti, state)]
            tab["pages"].append({"name": nm, "img": fn_, "cells": cells, "hot": hot, "banks": banks})
            n_pages += 1
        data["tabs"].append(tab)
    # every parameter some layer of some tab holds (a hidden half of a shared slot, as Delay Div / Time, counts)
    placed = {by_name[sl.full]["index"] for sp in specs for lay in sp.layers for row in lay for sl in row if sl.param_name is not None}
    placed |= {by_name["XY X"]["index"], by_name["XY Y"]["index"]}
    miss = [p["name"] for p in pj if p["index"] not in placed]
    lane_miss = sorted({n[2:] for n in miss if n[:2] in ("A ", "B ")})
    glob_miss = [n for n in miss if n[:2] not in ("A ", "B ")]
    data["miss"] = (f"<p>Per lane: {', '.join(lane_miss) or 'none'}.</p><p>Global: {', '.join(glob_miss) or 'none'}.</p>"
                    "<p>Ext In: an MPC instrument gets no audio input. Blend / Amp Env / Amp Velocity: hidden on the desktop too. "
                    "Brightness: off the panel (Eugene). Grain Position / Scan: automation only (Eugene). Skin: desktop only. "
                    "The page params, CPU Notice / Load and Dice are the screen's own (page buttons, load tube, DICE pills).</p>")
    tpl = open(os.path.join(HERE, "mpc_grid_mockup.html"), encoding="utf-8").read()
    with open(os.path.join(OUT, "index.html"), "w", encoding="utf-8") as f:
        f.write(tpl.replace("/*DATA*/null", json.dumps(data)))
    print(f"wrote {OUT}: {len(data['tabs'])} tabs, {n_pages} screens, drawn from {skins}")
    print(f"not on screen: {miss}")


if __name__ == "__main__":
    main()
