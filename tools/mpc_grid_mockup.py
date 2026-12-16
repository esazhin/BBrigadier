#!/usr/bin/env python3
"""MPC skin layout draft 3 (Eugene 2026-12-15): the OLD skin's 4 x 4 slot grid, widgets and sizes (already close to
SDK 1.2's design rules), re-ordered to follow the desktop flow.

  * F-keys in signal-flow order: EXCITE, RESON, OUTPUT, MOD, FX, MASTER. Lane = sub-tab.
  * A MAIN tab = 4 rows = the 4 Q-Link banks (Bank Direction RowTopDown, as the old skin); each row is one desktop
    box's first four controls, in the desktop's order.
  * Detail lives on a MORE sub-tab at the end of each F-key. A MORE tab may have several pages, switched by buttons
    in its header (one page param per such tab on the device); the Q-Links follow its first page.

Writes tools/build/grid_mockup/ (index.html + composited screens), drawn with make_mpc_skin.py's own art.

  python3 tools/mpc_grid_mockup.py
"""
import json
import os
import sys

from PIL import Image, ImageDraw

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
         ["BBD Stages", "Stiffness", "Brightness", "BBD Hiss"],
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


EXC_MORE = [
    ("OSC", [["Exciter 1", "Noise Rate", "Velocity", "Delay"], ["Warp", "Sync", "Fold", E],
             ["Exciter 2", "Noise Rate 2", "Velocity 2", "Delay 2"], ["Warp 2", "Sync 2", "Fold 2", E]]),
    ("FILTER 1", flt_more("1")),
    ("FILTER 2", flt_more("2")),
    ("GRAIN", [["Grain Mix", "Grain Size", "Grain Density", "Grain Freeze"], ["Grain Spread", "Grain Pitch", E, E],
               ["Grain 2 Mix", "Grain 2 Size", "Grain 2 Density", "Grain 2 Freeze"], ["Grain 2 Spread", "Grain 2 Pitch", E, E]]),
    ("HAMMER", [["Hammer", "Hardness", "Mass", "Strike Pos"], ["Thud", "Thud Pitch", E, E], [E, E, E, E], [E, E, E, E]]),
    ("SAMPLE", [["Sample Mix", "Sample File", "Sample Start", "Sample Length"], ["Sample Key", "Sample Tune", E, E],
                ["Sample 2 Mix", "Sample 2 File", "Sample 2 Start", "Sample 2 Length"], ["Sample 2 Key", "Sample 2 Tune", E, E]]),
]
RESON_MORE = [("LOOP", [["Polarity", "Pre Tube", "Amp Tube", E], ["Bass", "Mid", "Treble", E],
                        [E, E, E, E], ["BBD Chip", "BBD Stages", "Compander", "Clock Bleed"]])]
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
        T.append(("EXCITE", f"{lane} MORE", lane, "EXCITERS: MORE", "OSC · FILTERS · GRAIN · HAMMER · SAMPLE", EXC_MORE, None))
    for lane in "AB":
        T.append(("RESON", lane, lane, "BBD RESONATOR", "BBD LOOP · CHIP · TUBE · FEEDBACK", [("", RESON)], "reson"))
    for lane in "AB":
        T.append(("RESON", f"{lane} MORE", lane, "RESONATOR: MORE", "POLARITY · TUBES · EQ · BBD CHIP", RESON_MORE, None))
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
for x in ("", " 2"):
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
    pj = json.load(open(os.path.join(ROOT, "build", "params.json")))["params"]
    by_name = {p["name"]: p for p in pj}
    sprites = m.load_desktop_sprites()
    os.makedirs(os.path.join(OUT, "s"), exist_ok=True)
    assets = os.path.join(ROOT, "tools", "build", "grid_mockup_assets")
    os.makedirs(assets, exist_ok=True)

    tabs, pages_all = resolve(by_name)

    # assets: strips, balls, segment buttons (with this plan's captions)
    print("rendering widget art ...")
    for nm, spr, kind, bi in (("valve_uni", "valve_red", "valve", False), ("valve_bi", "valve_red", "valve", True),
                              ("gauge_uni", "gauge_brass", "gauge", False), ("gauge_bi", "gauge_brass", "gauge", True)):
        if not os.path.exists(os.path.join(assets, nm + ".png")):
            m.make_knob_strip(os.path.join(assets, nm + ".png"), sprites[spr], kind, bipolar=bi)
    for st in ("amber", "heat", "color"):
        if not os.path.exists(os.path.join(assets, f"fader_{st}.png")):
            m.make_fader_strip(os.path.join(assets, f"fader_{st}.png"), style=st)
    m.make_ball_toggle_images(assets, sprites)
    pbn = {pg_full: by_name[pg_full] for pg_full in by_name}
    for pg in pages_all:   # make_segment_buttons resolves names through resolve_param_name(page, ...)
        pass
    m.make_segment_buttons(assets, sprites, sprites["copper_panel_tile"], pages_all, pbn)
    m.make_xy_puck_png(os.path.join(assets, "xy_puck.png"))

    imgs = {}
    def img(fn):
        if fn not in imgs:
            imgs[fn] = Image.open(os.path.join(assets, fn)).convert("RGBA")
        return imgs[fn]

    f_name = m.get_font(22, "sans_bold")
    f_val = m.get_font(24, "sans_bold")
    f_btn = m.get_font(15, "sans_bold")
    data = {"fns": FNS, "tabs": []}
    for ti, (fn, sub, lane, title, subtitle, pages, art) in enumerate(tabs):
        data["tabs"].append({"fn": FNS.index(fn), "sub": sub, "lane": lane, "title": title, "pages": []})
    for pg in pages_all:
        main_tabs = [p for p in pages_all if p.fn_idx == pg.fn_idx and p.page_index == 0]
        bgp = os.path.join(assets, f"bg_{pg.slug}.png")
        multi = len(pg.page_names) > 1
        m.render_page_background(bgp, pg, [] if multi else main_tabs, sprites)
        im = Image.open(bgp).convert("RGBA")
        d = ImageDraw.Draw(im)
        hot = []
        if multi:   # page buttons in the header: 48 px tall touch areas (SDK 1.2 floor)
            n = len(pg.page_names)
            bw = min(118, (m.SLOT_X[3] + m.SLOT_W - 10 - 516) // n - 6)
            x = m.SLOT_X[3] + m.SLOT_W - 10 - n * (bw + 6) + 6
            for k, name in enumerate(pg.page_names):
                on = k == pg.page_index
                y0, y1 = m.HEADER_Y0 + 4, m.HEADER_Y1 - 4
                d.rounded_rectangle([x, y0, x + bw, y1], 6, fill=(124, 84, 38, 235) if on else (22, 16, 12, 215),
                                    outline=(236, 190, 118, 255) if on else (120, 92, 58, 210), width=2)
                lamp = sprites["lamp_on" if on else "lamp_off"].resize((12, 12))
                im.alpha_composite(lamp, (x + 8, (y0 + y1) // 2 - 6))
                d = ImageDraw.Draw(im)
                m.draw_text_shadow(d, (x + 24 + (bw - 28) // 2, (y0 + y1) // 2), name, f_btn,
                                   (m.RGB_CREAM if on else m.RGB_MUTED) + (255,), anchor="mm")
                hot.append({"k": "page", "p": k, "r": [x, m.HEADER_Y0, bw, m.HEADER_Y1 - m.HEADER_Y0]})
                x += bw + 6
        cells = []
        for r in range(4):
            for c in range(4):
                s = pg.rows[r][c]
                if s.param_name is None:
                    continue
                p = by_name[s.full]
                vn = float(p.get("default", 0.0))
                disp = str(p.get("display", ""))
                sx, sy = m.SLOT_X[c], m.SLOT_Y[r]
                w = s.widget
                room = {"f": 262 - d.textlength(disp, font=f_val) - 12, "b": 172}.get(w[0], 176 if not w.startswith("radio") else 262)
                name = fit(s.label, f_name, room, d, pg.slug)
                if w in ("valve_uni", "valve_bi", "gauge_uni", "gauge_bi"):
                    fi_ = max(0, min(m.KNOB_FRAMES - 1, round(vn * (m.KNOB_FRAMES - 1))))
                    im.alpha_composite(img(w + ".png").crop((0, fi_ * m.KNOB_SIZE, m.KNOB_SIZE, (fi_ + 1) * m.KNOB_SIZE)),
                                       (sx + 12, sy + (m.SLOT_H - m.KNOB_SIZE) // 2))
                    d = ImageDraw.Draw(im)
                    d.text((sx + 106, sy + 16), name, font=f_name, fill=m.RGB_PARCHMENT)
                    d.text((sx + 114, sy + 58), disp[:12], font=f_val, fill=m.RGB_CREAM)
                elif w.startswith("fader_"):
                    fi_ = max(0, min(m.FADER_FRAMES - 1, round(vn * (m.FADER_FRAMES - 1))))
                    im.alpha_composite(img(w + ".png").crop((0, fi_ * m.FADER_H, m.FADER_W, (fi_ + 1) * m.FADER_H)), (sx + 14, sy + 56))
                    d = ImageDraw.Draw(im)
                    d.text((sx + 14, sy + 14), name, font=f_name, fill=m.RGB_PARCHMENT)
                    d.text((sx + 276, sy + 14), disp, font=f_val, fill=m.RGB_CREAM, anchor="ra")
                elif w == "ball_toggle":
                    im.alpha_composite(img("ball_on.png" if vn >= 0.5 else "ball_off.png"), (sx + 192, sy + (m.SLOT_H - m.BALL_H) // 2))
                    d = ImageDraw.Draw(im)
                    d.text((sx + 16, sy + 16), name, font=f_name, fill=m.RGB_PARCHMENT)
                    d.text((sx + 24, sy + 58), disp, font=f_val, fill=m.RGB_CREAM)
                elif w.startswith("radio"):
                    n = int(w[5:])
                    bw_, xs = m.SEG_SPECS[n]
                    ch = p.get("choices") or []
                    act = round(vn * (len(ch) - 1)) if ch else 0
                    caps = s.seg_labels or ch
                    d.text((sx + 14, sy + 12), name, font=f_name, fill=m.RGB_PARCHMENT)
                    for ci, (cap, bx) in enumerate(zip(caps, xs)):
                        fnp = f"seg{n}_{m.seg_cap_slug(cap)}_{'on' if ci == act else 'off'}.png"
                        if os.path.exists(os.path.join(assets, fnp)):
                            im.alpha_composite(img(fnp), (sx + bx, sy + 54))
                    d = ImageDraw.Draw(im)
                cells.append({"r": [sx, sy, m.SLOT_W, m.SLOT_H], "row": r, "n": name, "v": disp, "id": p["index"]})
        if pg.artwork == "master":
            px, py, pw, ph = m.XY_PAD_BOX
            puck = img("xy_puck.png")
            im.alpha_composite(puck, (px + (pw - puck.width) // 2, py + (ph - puck.height) // 2))
        fn_ = f"s/{pg.slug}.jpg"
        im.convert("RGB").save(os.path.join(OUT, fn_), quality=86)
        banks = [[(pg.rows[r][c].label if pg.rows[r][c].param_name else None) for c in range(4)] for r in range(4)]
        data["tabs"][pg.tab_index]["pages"].append({"name": pg.page_names[pg.page_index], "img": fn_, "cells": cells,
                                                    "hot": hot, "banks": banks})
    placed = {c["id"] for t in data["tabs"] for p in t["pages"] for c in p["cells"]}
    miss = [p["name"] for p in pj if p["index"] not in placed]
    lane_miss = sorted({n[2:] for n in miss if n[:2] in ("A ", "B ")})
    glob_miss = [n for n in miss if n[:2] not in ("A ", "B ")]
    data["miss"] = (f"<p>Per lane: {', '.join(lane_miss) or 'none'}.</p><p>Global: {', '.join(glob_miss) or 'none'}.</p>"
                    "<p>Ext In: an MPC instrument gets no audio input. Blend / Amp Env / Amp Velocity: hidden on the desktop too. "
                    "Grain Position / Scan: automation only (Eugene). Skin: desktop only. Mod 9-16 depth: on ROUTINGS only.</p>")
    tpl = open(os.path.join(HERE, "mpc_grid_mockup.html"), encoding="utf-8").read()
    with open(os.path.join(OUT, "index.html"), "w", encoding="utf-8") as f:
        f.write(tpl.replace("/*DATA*/null", json.dumps(data)))
    n_pages = sum(len(t["pages"]) for t in data["tabs"])
    print(f"wrote {OUT}: {len(data['tabs'])} tabs, {n_pages} screens")
    print(f"placed {len(placed)} of {len(pj)} params; not placed: {miss}")


if __name__ == "__main__":
    main()
