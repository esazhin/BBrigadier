#!/usr/bin/env python3
"""mpc_steam_mockup.py - the MPC layout draft (tools/mpc_layout.py) dressed in the default STEAMWORKS skin: the page
backgrounds are drawn with tools/make_mpc_skin.py's own primitives (patina chassis, riveted copper plates, copper
pipes, brass frame and corner brackets, the apothecary logo), the controls use its film strips and buttons (valve
knobs, ball valves, Edison-lamp segment buttons, XY puck). Writes tools/build/steam_mockup/ (index.html + a/).

  python3 tools/mpc_steam_mockup.py
"""
import json, os, sys
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import make_mpc_skin as m
import mpc_layout as L

ROOT = os.path.dirname(HERE)
OUT = os.path.join(ROOT, "tools/build/steam_mockup")
A = os.path.join(OUT, "a")

# geometry (the page template reads it from the data: one place)
G = {"px": [24, 338, 652, 966], "pw": 290, "gap": 24, "y0": 78, "y1": 612, "title": 38}
# card rows (px): MAIN (the Q-Link half) and VIEW / EXTRA (compact)
ROW = {"main": {"half": 116, "fader": 60, "radio": 66, "knob": 68},
       "view": {"half": 90, "fader": 30, "radio": 58, "knob": 48, "per": 3}}
TABS_H = 36

def box_x(c, span):
    x0 = G["px"][c]
    return x0, x0 + G["pw"] * span + G["gap"] * (span - 1)


# ---- which widget each control is (the current skin's choice, read from make_mpc_skin.py's pages) ----------------
NEW = {   # v1.1 / later params the current skin has no slot for: the nearest kind of control it uses
    "Stiffness": "valve_uni", "Brightness": "valve_uni", "Hammer": "fader_amber", "Hardness": "gauge_uni",
    "Mass": "gauge_uni", "Strike Pos": "valve_uni", "Thud": "valve_uni", "Thud Pitch": "gauge_uni",
    "Sample Mix": "fader_amber", "Sample File": "gauge_uni", "Sample Start": "valve_uni", "Sample Length": "gauge_uni",
    "Sample Key": "valve_uni", "Sample Tune": "gauge_bi", "Model": "gauge_uni", "Quality": "radio2",
}

def widget_map(params, lane_n):
    old = {}
    for page in m.build_all_pages():
        for row in page.rows:
            for sl in row:
                if sl.param_name:
                    old[sl.param_name.lstrip("@")] = (sl.widget, sl.seg_labels)
    out = []
    for p in params:
        name = p["n"][2:] if p["i"] < 2 * lane_n and p["n"][:2] in ("A ", "B ") else p["n"]
        w, seg = old.get(name, (None, None))
        if w is None:
            base = name.replace(" 2 ", " ").replace("Sample 2", "Sample")
            base = base[:-2] if base.endswith(" 2") else base
            for k, v in NEW.items():
                if base == k or base.startswith(k + " ") or base.startswith("Model"):
                    w = v if not base.startswith("Model") else NEW["Model"]
                    break
        if w is None:
            if p["k"] == "b": w = "ball_toggle"
            elif p["k"] == "c" and 2 <= len(p["t"]) <= 4: w = f"radio{len(p['t'])}"
            elif p["k"] in ("c", "i"): w = "gauge_uni"
            else: w = "valve_bi" if p["bi"] else "valve_uni"
        if w == "fader_aqua": w = "fader_amber"
        if w.startswith("radio") and not seg: seg = p["t"]
        if w.startswith("radio") and int(w[5:]) != len(p["t"]): w = "gauge_uni"
        out.append({"w": w, "seg": seg})
    return out

def kind(w):
    return "fader" if w.startswith("fader") else "radio" if w.startswith("radio") else "half"

def place(ids, x0, x1, y, mode, W, per=None):
    """lays controls out in a card column: halves side by side (2 per row in MAIN, 3 in a view), faders and segment
    buttons across the card; returns (items, height)"""
    R = ROW[mode]
    per = per or (2 if mode == "main" else R["per"])
    if mode != "main":   # compact areas: knobs / gauges / ball valves in rows first, then faders and buttons
        ids = [i for i in ids if kind(W[i]["w"]) == "half"] + [i for i in ids if kind(W[i]["w"]) != "half"]
    items, row, y_start = [], [], y
    def flush():
        nonlocal y, row
        if row:
            cw = (x1 - x0) / per
            for k, i in enumerate(row):
                items.append({"i": i, "k": "half", "x": x0 + cw * k + cw / 2, "y": y, "w": cw - 6, "s": R["knob"], "m": mode})
            y += R["half"]
            row = []
    for i in ids:
        kd = kind(W[i]["w"])
        if kd == "half":
            row.append(i)
            if len(row) == per: flush()
            continue
        flush()
        items.append({"i": i, "k": kd, "x": x0, "y": y, "w": x1 - x0, "m": mode})
        y += R[kd]
    flush()
    return items, y - y_start

def layout_box(b, c0, W):
    """positions (screen px inside the 1280 x 628 tab) of one card's controls, page by page. Page 0 = MAIN (the
    Q-Link dials + extras), pages 1.. = the views, each using the whole card body; page buttons in rows of <= 3"""
    x0 = G["px"][c0]
    x1 = x0 + G["pw"] * b["span"] + G["gap"] * (b["span"] - 1)
    y = G["y0"] + G["title"]
    out = {"tabs": [], "pages": [], "tabsY": None}
    names = ([] if b["nomain"] else ["MAIN"]) + [v["name"] for v in b["views"]] if b["views"] else []
    if names:
        out["tabsY"] = y
        per = 3 if b["span"] == 1 else 5
        rows = [names[k:k + per] for k in range(0, len(names), per)]
        for r, row in enumerate(rows):
            w = (x1 - x0 - 20 - 4 * (len(row) - 1)) // len(row)
            for k, nm in enumerate(row):
                out["tabs"].append({"x": x0 + 10 + k * (w + 4), "y": y + r * (TABS_H + 4), "w": w, "n": nm,
                                    "p": r * per + k})
        y += len(rows) * (TABS_H + 4) + 2
    body = y
    # MAIN: the Q-Link dials (per column for a 2-wide card), then the extras
    main, mh = [], 0
    if b["kind"] == "xy":   # the X / Y valves stacked in a strip on the left; the pad takes the rest of the card
        main = []
        for k, i in enumerate(b["main"]):
            it, _ = place([i], x0 + 6, x0 + 146, body + 70 + k * 150, "main", W, per=1)
            main += it
        side = 30   # room for the rotated LANE A / LANE B labels
        avail_w = x1 - (x0 + 150) - 2 * side - 12
        avail_h = G["y1"] - body - 2 * 26 - 12
        sz = min(avail_w, avail_h)
        cx = (x0 + 150 + x1) // 2
        out["xy"] = {"x": cx - sz // 2, "y": body + 26 + (avail_h - sz) // 2 + 4, "s": sz}
        mh = 0
    for col in range(b["span"] if b["kind"] != "xy" else 0):
        ids = b["main"][col * 4:col * 4 + 4]
        if not ids: continue
        cx0 = G["px"][c0 + col] + 6
        it, h = place(ids, cx0, cx0 + G["pw"] - 12, body, "main", W)
        main += it
        mh = max(mh, h)
    ex, eh = place(b["extra"], x0 + 6, x1 - 6, body + mh, "main", W) if b["extra"] else ([], 0)
    if not b["nomain"]: out["pages"].append(main + ex)
    used = mh + eh

    for v in b["views"]:
        if b["kind"] == "matrix":
            out["pages"].append([]); continue
        it, h = place(v["ids"], x0 + 6, x1 - 6, body, "main", W)
        out["pages"].append(it)
        used = max(used, h)
    if body + used > G["y1"] - 4:
        print(f"  overflow: {b['title']} needs {body + used - G['y1'] + 4:.0f} px more", file=sys.stderr)
    for pg in out["pages"]:
        for it in pg:
            if str(it["i"]) in b["labels"]: it["l"] = b["labels"][str(it["i"])]
    out["bodyY"] = body
    return out

def draw_xy_housing(d, xy):
    """the current skin's XY observatory (make_mpc_skin.py, MASTER artwork): brass bezel, etched grid, compass rings,
    axis labels at the middle of each edge (EXC 2 up, EXC 1 down, LANE A left, LANE B right)"""
    S = m
    px, py, pw, ph = xy["x"], xy["y"], xy["s"], xy["s"]
    d.rounded_rectangle([px - 6, py - 6, px + pw + 6, py + ph + 6], 10, fill=(10, 8, 6, 220))
    d.rounded_rectangle([px - 4, py - 4, px + pw + 4, py + ph + 4], 8, fill=(158, 118, 62, 255), outline=(232, 188, 118, 240), width=2)
    d.rounded_rectangle([px, py, px + pw, py + ph], 6, fill=(18, 21, 23, 255), outline=(56, 42, 26, 255), width=2)
    cx, cy = px + pw // 2, py + ph // 2
    for i in range(1, 4):
        gx, gy = px + round(pw * i / 4), py + round(ph * i / 4)
        col = (196, 152, 84, 110) if i == 2 else (178, 138, 76, 48)
        d.line([(gx, py + 2), (gx, py + ph - 2)], fill=col, width=1)
        d.line([(px + 2, gy), (px + pw - 2, gy)], fill=col, width=1)
    for frac in (0.18, 0.34, 0.48):
        rr = round(pw * frac)
        d.ellipse([cx - rr, cy - rr, cx + rr, cy + rr], outline=(196, 152, 84, 52), width=1)
    d.ellipse([cx - 5, cy - 5, cx + 5, cy + 5], outline=(238, 184, 92, 145), width=2)
    for rx, ry in ((px - 2, py - 2), (px + pw + 2, py - 2), (px - 2, py + ph + 2), (px + pw + 2, py + ph + 2)):
        S.draw_rivet(d, rx, ry, r=2)
    f = S.get_font(13, "sans_bold")
    S.draw_text_shadow(d, (cx, py - 18), "EXC 2", f, S.RGB_CREAM + (245,), anchor="mm")
    S.draw_text_shadow(d, (cx, py + ph + 18), "EXC 1", f, S.RGB_CREAM + (245,), anchor="mm")
    for text, x, ang in (("LANE A", px - 18, 90), ("LANE B", px + pw + 18, -90)):   # rotated: the pad gets the width
        im = Image.new("RGBA", (90, 24), (0, 0, 0, 0))
        S.draw_text_shadow(ImageDraw.Draw(im), (45, 12), text, f, S.RGB_CREAM + (245,), anchor="mm")
        im = im.rotate(ang, expand=True)
        d._image.alpha_composite(im, (x - im.width // 2, cy - im.height // 2))

def render_bg(tab, tabs, sprites, path):
    S = m
    W, H = S.SCREEN_W, S.SCREEN_H
    bg = S.tile_image(sprites["patina_tile"], W, H, offset_x=tab["fn"] * 47, offset_y=tab["sub"] * 31)
    bg = S.tint_multiply(bg, (36, 52, 54), strength=0.72)
    bg = ImageEnhance.Brightness(bg).enhance(0.54)
    vig = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    vd = ImageDraw.Draw(vig)
    for k in range(18):
        vd.rectangle([k, k, W - 1 - k, H - 1 - k], outline=(6, 9, 10, int((18 - k) * 5)))
    bg = Image.alpha_composite(bg, vig)
    d = ImageDraw.Draw(bg)
    d.rounded_rectangle([4, 4, W - 5, H - 5], 10, outline=(138, 102, 56, 220), width=2)
    for x, y, sx, sy in ((5, 5, 1, 1), (W - 6, 5, -1, 1), (5, H - 6, 1, -1), (W - 6, H - 6, -1, -1)):
        S.draw_corner_ornament(d, x, y, sx, sy, 20)

    # header plate: logo, lane nameplate, engraved title, sibling pills (as the current skin)
    c1, c2 = sprites["copper_panel_tile"], sprites["copper_panel_tile2"]
    hy0, hy1 = S.HEADER_Y0, S.HEADER_Y1
    hmid = (hy0 + hy1) // 2
    S.draw_rounded_plate(bg, (G["px"][0], hy0, G["px"][3] + G["pw"], hy1), c1, offset=(tab["fn"] * 29, 0),
                         radius=8, darken=0.62, border_col=(176, 134, 78, 235))
    logo = sprites["logo_apothecary"]
    lh = 34
    lw = int(round(logo.width * lh / logo.height))
    bg.alpha_composite(logo.resize((lw, lh), Image.Resampling.LANCZOS), (G["px"][0] + 12, hmid - lh // 2))
    d = ImageDraw.Draw(bg)
    bx0 = G["px"][0] + 12 + lw + 14
    bx1 = bx0 + 104
    d.rounded_rectangle([bx0, hy0 + 8, bx1, hy1 - 8], 6, fill=(58, 40, 24, 245), outline=(192, 148, 86, 245), width=2)
    for rx, ry in ((bx0 + 6, hy0 + 14), (bx1 - 6, hy0 + 14), (bx0 + 6, hy1 - 14), (bx1 - 6, hy1 - 14)):
        S.draw_rivet(d, rx, ry, 1)
    S.draw_text_shadow(d, ((bx0 + bx1) // 2, hmid), f"LANE {tab['lane']}" if tab["lane"] else "GLOBAL",
                       S.get_font(15, "serif"), S.RGB_CREAM + (255,), anchor="mm")
    tx = bx1 + 18
    title = tab["title"]
    S.draw_text_shadow(d, (tx, hy0 + 6), title, S.get_font(17, "serif"), S.RGB_GOLD_LT + (255,))
    S.draw_text_shadow(d, (tx, hy0 + 27), tab["subtitle"], S.get_font(11, "sans_bold"), S.RGB_PARCHMENT + (210,))
    sibs = [t for t in tabs if t["fn"] == tab["fn"]]
    f_pill = S.get_font(11, "sans_bold")
    names = [("LANE " + t["label"]) if len(t["label"]) == 1 else t["label"] for t in sibs]
    ws = [max(56, int(d.textlength(n, font=f_pill)) + 18) for n in names]
    px = G["px"][3] + G["pw"] - 14 - (sum(ws) + 6 * (len(sibs) - 1))
    py = hmid - 13
    for t, n, w in zip(sibs, names, ws):
        if t is tab:
            d.rounded_rectangle([px, py, px + w, py + 26], 5, fill=(124, 84, 38, 225), outline=(228, 184, 114, 250), width=2)
            S.draw_text_shadow(d, (px + w // 2, py + 13), n, f_pill, S.RGB_CREAM + (255,), anchor="mm")
        else:
            d.rounded_rectangle([px, py, px + w, py + 26], 5, fill=(22, 16, 12, 195), outline=(108, 84, 54, 175), width=1)
            d.text((px + w // 2, py + 13), n, font=f_pill, fill=S.RGB_MUTED + (210,), anchor="mm")
        px += w + 6

    # boxes: riveted copper plates joined by copper pipes (signal flow), engraved titles, a recessed tab trough
    c = 0
    spans = []
    for b in tab["boxes"]:
        spans.append((c, b))
        c += b["span"]
    y0, y1 = G["y0"], G["y1"]
    for k in range(len(spans) - 1):
        _, xa = box_x(spans[k][0], spans[k][1]["span"])
        xb, _ = box_x(spans[k + 1][0], 1)
        for cy in (y0 + G["title"] + 62, y0 + G["title"] + 186):
            S.draw_copper_pipe_h(d, xa - 3, xb + 3, cy, thickness=8)
    for k, (c0, b) in enumerate(spans):
        x0, x1 = box_x(c0, b["span"])
        S.draw_rounded_plate(bg, (x0, y0, x1, y1), c1 if k % 2 == 0 else c2, offset=(x0 * 3, y0 * 2 + k * 37),
                             darken=0.58, border_col=(172, 130, 76, 230))
        d = ImageDraw.Draw(bg)
        S.draw_text_shadow(d, (x0 + 16, y0 + 11), b["title"], S.get_font(17, "serif"), S.RGB_GOLD_LT + (255,))
        if b["main"]:
            ql = f"Q-LINK {c0 + 1}" + (f"-{c0 + b['span']}" if b["span"] > 1 and len(b["main"]) > 4 else "")
            tw = d.textlength(b["title"], font=S.get_font(17, "serif"))
            S.draw_text_shadow(d, (x0 + 26 + tw, y0 + 16), ql, S.get_font(11, "sans_bold"), S.RGB_BRONZE_LT + (230,))
        d.line([(x0 + 14, y0 + G["title"] - 4), (x1 - 14, y0 + G["title"] - 4)], fill=(176, 134, 78, 120), width=1)
        if b["lay"]["tabs"]:
            ty = b["lay"]["tabsY"]
            nr = len({t["y"] for t in b["lay"]["tabs"]})
            S.draw_readout_well(d, (x0 + 6, ty - 3, x1 - 6, ty + nr * (TABS_H + 4) - 1), radius=8)
        if b["kind"] == "xy":
            draw_xy_housing(d, b["lay"]["xy"])
    bg.convert("RGB").save(path, quality=88)

def seg_base(sprites, w, h, state, n_off):
    """an Edison-lamp brass segment button (the skin's make_segment_buttons look), any width, no text"""
    S = m
    tile = sprites["copper_panel_tile"]
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    tex = S.tile_image(tile, w, h, offset_x=n_off * 37, offset_y=19)
    if state == "on":
        tex = S.tint_multiply(tex, (255, 206, 112), strength=0.62)
        tex = ImageEnhance.Brightness(tex).enhance(1.18)
        border = (252, 210, 118, 255)
    else:
        tex = S.tint_multiply(tex, (92, 74, 58), strength=0.72)
        tex = ImageEnhance.Brightness(tex).enhance(0.68)
        border = (118, 88, 54, 225)
    mask = Image.new("L", (w, h), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, w - 1, h - 1], 7, fill=255)
    im.paste(tex, (0, 0), mask)
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([0, 0, w - 1, h - 1], 7, outline=border, width=2)
    d.rounded_rectangle([2, 2, w - 3, h - 3], 5, outline=(255, 232, 168, 95) if state == "on" else (18, 12, 8, 160), width=1)
    for rx, ry in ((6, 6), (w - 7, 6), (6, h - 7), (w - 7, h - 7)):
        S.draw_rivet(d, rx, ry, r=1)
    lamp = sprites["lamp_on" if state == "on" else "lamp_off"].resize((12, 12), Image.Resampling.LANCZOS)
    if state == "on":
        gl = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        ImageDraw.Draw(gl).ellipse([w // 2 - 10, -1, w // 2 + 10, 18], fill=(255, 204, 78, 130))
        im = Image.alpha_composite(im, gl.filter(ImageFilter.GaussianBlur(4)))
    im.alpha_composite(lamp, (w // 2 - 6, 2))
    return im

def main():
    data = L.build_data()
    os.makedirs(A, exist_ok=True)
    sprites = m.load_desktop_sprites()
    t, _ = L.tabs()
    W = widget_map(data["params"], data["laneParams"])
    data["wid"] = W
    for tab in data["tabs"]:
        c = 0
        for b in tab["boxes"]:
            b["lay"] = layout_box(b, c, W)
            c += b["span"]
    for k, tab in enumerate(data["tabs"]):
        render_bg(tab, data["tabs"], sprites, os.path.join(A, f"bg{k}.jpg"))
        tab["bg"] = f"a/bg{k}.jpg"
    # widgets from the skin (its film strips are generated by make_mpc_skin.py into skins/)
    skins = os.path.join(ROOT, "skins")
    for f in ("valve_uni", "valve_bi", "gauge_uni", "gauge_bi", "fader_amber", "fader_heat", "fader_color",
              "ball_on", "ball_off", "xy_puck"):
        Image.open(os.path.join(skins, f + ".png")).save(os.path.join(A, f + ".webp"), lossless=False, quality=90)
    # view tab buttons: one width per (box span, view count)
    widths = {t["w"] for tab in data["tabs"] for bx in tab["boxes"] for t in bx["lay"]["tabs"]}
    for w in widths:
        for st in ("on", "off"):
            seg_base(sprites, w, TABS_H, st, w % 7).save(os.path.join(A, f"tab{w}_{st}.webp"), quality=92)
    for n, (bw, _xs) in m.SEG_SPECS.items():   # the skin's segment buttons (labels are live text here)
        for st in ("on", "off"):
            seg_base(sprites, bw, m.SEG_H, st, n).save(os.path.join(A, f"radio{n}_{st}.webp"), quality=92)
    data["geo"] = dict(G, tabsH=TABS_H, segs={str(n): v for n, v in m.SEG_SPECS.items()}, segH=m.SEG_H,
                       faderW=m.FADER_W, faderH=m.FADER_H, faderFrames=m.FADER_FRAMES)
    data["frames"] = m.KNOB_FRAMES
    tpl = open(os.path.join(HERE, "mpc_steam_mockup.html")).read()
    open(os.path.join(OUT, "index.html"), "w").write(tpl.replace("/*__DATA__*/null", json.dumps(data, separators=(",", ":"))))
    tot = sum(os.path.getsize(os.path.join(dp, f)) for dp, _, fs in os.walk(OUT) for f in fs)
    print(f"wrote {OUT} ({tot / 1e6:.1f} MB)")

if __name__ == "__main__":
    main()
