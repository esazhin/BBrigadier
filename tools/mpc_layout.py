#!/usr/bin/env python3
"""mpc_layout.py - the MPC skin LAYOUT (v2 draft, 2026-12-14): which control sits on which F-key / sub-tab / box /
view, and which 16 controls the Q-Links take on each tab. One source of truth: the mockup below reads it now, the
skin generator (tools/make_mpc_skin.py) is to read it once Eugene has signed the layout off.

Rules (Eugene 2026-12-14):
  * F-keys follow the desktop editor's signal flow. Lane pages have two sub-tabs, A and B (press the F-key again).
    The lane is chosen at MPC level so the Q-Links can never turn lane A while lane B is on screen.
  * A page has up to 4 boxes = the 4 Q-Link banks (Bank Direction "Column"). A box's MAIN dials (4 per column) are
    the bank and are always on screen; touching a box brings its bank under the knobs.
  * A box has PAGES (Eugene 2026-12-14: one card was too cramped with everything on it): MAIN = the Q-Link dials
    (+ "extra": their close relatives), then one page per VIEW (the desktop box tabs), each using the whole card.
    The Q-Links stay on MAIN's dials whatever page a card shows. On the device: one appended page param per card +
    IndexedEnabling, as Sixteen04 does.

  * Long choice lists (routing SOURCE / TARGET: 257 targets) are a readout box, not a MenuOverlay (it opened empty in
    Sixteen04's tests): Sixteen04's editable value box = a FilmStrip Image bound to Data + focus, Mouse Down / Enter
    -> the knob overlay, data wheel / Q-Link steps through the list (Eugene 2026-12-14).

Ids are lane-local for lane pages (lane B = "b_" + id); "a:id" / "b:id" pin a lane on a global page.

  python3 tools/mpc_layout.py              builds tools/build/param_dump, dumps the params, writes
                                           tools/build/mpc_layout_mockup.html (a clickable MPC-style mockup)
  python3 tools/mpc_layout.py --check      only prints the coverage report
"""
import json, os, subprocess, sys

# ---- the layout ----------------------------------------------------------------------------------------------------
def box(title, main, views=None, toggle=None, span=1, kind=None, extra=None, nomain=False, labels=None):
    """nomain: the card shows only its view pages (its main ids still give the Q-Links); labels: {id: text} where
    the param's own name is unclear on this card (on the device: a WithName[...] handle)"""
    return {"title": title, "main": main, "views": views or [], "toggle": toggle, "span": span, "kind": kind,
            "extra": extra or [], "nomain": nomain, "labels": labels or {}}

def V(name, *ids): return {"name": name, "ids": list(ids)}

def exciter(x):
    s = "" if x == 0 else "2"
    if x == 0:
        views = [V("WAVE", "exwarp", "exsync", "exfold"),
                 V("GRAIN", "grmix", "grsize", "grdens", "grspread", "grpitch", "grfrz"),   # (no EXT: see HIDDEN)
                 V("HAMMER", "hammix", "hamhard", "hammass", "hampos", "hamthud", "hamthz"),
                 V("SAMPLE", "smpmix", "smpfile", "smpstart", "smplen", "smpkey", "smptune")]
        return box("EXCITER 1", ["exshape", "extune", "exnoise", "exlvl"], views, toggle="ex1on", extra=["exfine", "nrate"])
    views = [V("WAVE", "x2warp", "x2sync", "x2fold"),
             V("GRAIN", "gr2mix", "gr2size", "gr2dens", "gr2spread", "gr2pitch", "gr2frz"),
             V("SAMPLE", "smp2mix", "smp2file", "smp2start", "smp2len", "smp2key", "smp2tune")]
    return box("EXCITER 2", ["x2shape", "x2tune", "x2noise", "x2lvl"], views, toggle="x2on", extra=["x2fine", "x2nrate"])

def envelope(x):
    e = "e" if x == 0 else "x2"
    f = f"f{x + 1}"
    return box(f"ENVELOPE {x + 1}", [e + "att", e + "dec", e + "sus", e + "rel"],
               [V("AMP", e + "dly", e + "vel"), V("FILTER", f + "dly", f + "att", f + "dec", f + "sus", f + "rel")])

def filt(x):
    f = f"f{x + 1}"
    return box(f"FILTER {x + 1}", [f + "cut", f + "res", f + "env", f + "key"],
               [V("TYPE", f + "model", f + "mode"), V("MORE", f + "vel", f + "drv", f + "acc")])

BLENDER = box("BLENDER", ["exlvl", "x2lvl", "heat", "color"], labels={"exlvl": "Exc 1", "x2lvl": "Exc 2"})   # (Eugene)

def mtx_view(a, b):
    ids = []
    for m in range(a, b + 1):
        ids += [f"m{m}dep", f"m{m}src", f"m{m}dst"]   # a slot reads depth, source (on / off), target (Eugene)
    return V(f"{a}-{b}", *ids)

LAYOUT = [   # F1 EXCITE: one group, sub-tabs A1 A2 B1 B2 (Eugene 2026-12-14)
    {"fn": "EXCITE", "lane": lane, "sub": f"{lane}{x + 1}", "title": f"EXCITER {x + 1}",
     "subtitle": f"EXCITER {x + 1} > ENVELOPE > FILTER > BLENDER",
     "boxes": [exciter(x), envelope(x), filt(x), BLENDER]}
    for lane in "AB" for x in range(2)
] + [
    {"fn": "RESON", "lane": True, "title": "BBD RESONATOR", "subtitle": "BBD RESONATOR: LOOP · CHIP · TUBE · FEEDBACK",
     "boxes": [box("BBD LOOP", ["rtune", "rfine", "fb", "fbtrack"], extra=["pol"]),
               box("BBD CHIP", ["stages", "stiff", "bright", "hiss"], extra=["bbdchip", "bbdcomp", "bbdbl"]),
               box("TUBE", ["predrv", "ampdrv", "tpres", "tsag"],
                   [V("PRE", "pretube", "tbass", "tmid", "ttreb"), V("AMP", "amptube")]),
               box("FEEDBACK", ["fbcut", "drive", "incut", "rdamp"])]},
    {"fn": "OUTPUT", "lane": True, "title": "LANE OUTPUT", "subtitle": "OUTPUT FILTER > AMP > MIX · VOICES",
     "boxes": [box("OUT FILTER", ["ofcut", "ofres", "ofenv", "ofkey"],
                   [V("TYPE", "ofmodel", "ofmode"), V("MORE", "ofvel", "ofdrv", "ofacc"),
                    V("ENV", "ofdly", "ofatt", "ofdec", "ofsus", "ofrel")]),
               box("AMP", ["aatt", "adec", "asus", "arel"], extra=["adly", "aamt"]),
               box("MIX", ["level", "pan", "mix", "sendca"], toggle="lmute"),
               box("VOICES", ["voices", "analog", "detune", "glide"],
                   [V("PLAY", "spread", "spmode", "legato", "bend"), V("CARDS", "assign", "steal", "keeplow"),
                    V("UNISON", "unison", "unidet", "uniwid")])]},
    {"fn": "MOD", "lane": True, "title": "MODULATION", "subtitle": "LFOS · ENVELOPE / PRESSURE · ROUTINGS",
     "boxes": [box("LFO 1", ["lshape", "lrate", "l1mode", "l1div"], extra=["lpitch", "lfbcut"]),
               box("LFO 2", ["l2shape", "l2rate", "l2mode", "l2div"], extra=["epitch", "atramp"]),
               box("ROUTINGS", [f"m{m}dep" for m in range(1, 9)],
                   [mtx_view(1, 4), mtx_view(5, 8), mtx_view(9, 12), mtx_view(13, 16)], span=2, kind="matrix", nomain=True)]},
    {"fn": "FX", "lane": False, "sub": "BBD FX", "title": "BBD CHORUS & DELAY", "subtitle": "LANE SENDS > BBD CHORUS > BBD DELAY",
     "boxes": [box("LANE SENDS", ["a:sendch", "a:senddl", "b:sendch", "b:senddl"]),
               box("BBD CHORUS", ["chrate", "chdepth", "chtime", "chfb"],
                   [V("MIX", "chlow", "chhigh", "chret", "chtodl"), V("CHIP", "chchip", "chstages", "chcomp", "chbleed")],
                   toggle="chon"),
               box("BBD DELAY", ["dltime", "dlfb", "dltone", "dlmod"],
                   [V("ECHO", "dlsync", "dldiv", "dlping", "dlret"), V("TONE", "dllow", "dlhigh")], toggle="dlon"),
               box("DELAY MODE", ["dlmode", "dltaps", "dlspread", "dlramp"],
                   [V("SLAP", "dlslap"), V("VCA", "dlduck", "dlduckrel", "dlswell"),
                    V("CHIP", "dlchip", "dlstages", "dlcomp", "dlbleed")])]},
    {"fn": "FX", "lane": False, "sub": "CAULDRON", "title": "THE CAULDRON", "subtitle": "THE CAULDRON: POT · BUBBLES · HARMONY · ROUTES",
     "boxes": [box("POT", ["caflame", "cadepth", "casize", "carate"], extra=["calid", "casoft"], toggle="caon"),
               box("BUBBLES", ["capitch", "caspread", "cacolour", "caret"]),
               box("HARMONY", ["cav1", "cav2", "cav3", "caharm"], extra=["cahmode", "camotion"]),
               box("ROUTES", ["catoch", "catodl", "chtoca", "dltoca"])]},
    {"fn": "MASTER", "lane": False, "sub": "MASTER", "title": "MASTER", "subtitle": "MASTER REVERB · XY MORPH · LANES & GLOBALS",
     "boxes": [box("REVERB", ["rvsize", "rvdecay", "rvtone", "rvamt"], extra=["rveng", "rvpre"], toggle="rvon"),
               box("XY MORPH", ["xyx", "xyy"], span=2, kind="xy"),
               box("GLOBAL", ["mode", "split", "splitfade", "master"], extra=["quality", "a:lmute", "b:lmute"])]},
]
# not on the MPC screen: legacy / desktop-only / automation-only (Eugene 2026-12-10: grain position / scan)
HIDDEN = {"ampon", "avel", "blend", "skin", "grpos", "grscan", "gr2pos", "gr2scan",
          "exext"}   # EXT IN: an MPC instrument gets no audio input (SDK host-contract: 0 inputs, or 2 silenced)

# ---- expansion -----------------------------------------------------------------------------------------------------
def tabs():
    """the MPC tabs in F-key order: (fn index, sub index, tab name, lane or None, page)"""
    out, fn_names = [], []
    for page in LAYOUT:
        if page["fn"] not in fn_names: fn_names.append(page["fn"])
        fi = fn_names.index(page["fn"])
        subs = [t for t in out if t["fn"] == fi]
        if page["lane"] in ("A", "B"):
            out.append({"fn": fi, "sub": len(subs), "fnName": page["fn"], "name": page["sub"], "lane": page["lane"], "page": page})
        elif page["lane"]:
            for lane in "AB":
                out.append({"fn": fi, "sub": len([t for t in out if t["fn"] == fi]), "fnName": page["fn"],
                            "name": f"{page['fn']} {lane}", "lane": lane, "page": page})
        else:
            out.append({"fn": fi, "sub": len(subs), "fnName": page["fn"], "name": page.get("sub", page["fn"]),
                        "lane": None, "page": page})
    return out, fn_names

def resolve(pid, lane, by_id):
    if pid is None: return None
    if pid.startswith("a:"): pid = pid[2:]
    elif pid.startswith("b:"): pid = "b_" + pid[2:]
    elif lane == "B": pid = "b_" + pid
    if pid not in by_id: raise SystemExit(f"layout: unknown param id {pid}")
    return by_id[pid]

def coverage(params, lane_n):
    placed = set()
    t, _ = tabs()
    by_id = {p["id"]: p["i"] for p in params}
    for tab in t:
        for b in tab["page"]["boxes"]:
            ids = b["main"] + b["extra"] + [i for v in b["views"] for i in v["ids"]] + ([b["toggle"]] if b["toggle"] else [])
            for pid in ids: placed.add(resolve(pid, tab["lane"], by_id))
    missing = []
    for p in params:
        local = p["id"][2:] if p["i"] >= lane_n and p["i"] < 2 * lane_n else p["id"]
        if p["i"] not in placed and local not in HIDDEN: missing.append(p["id"])
    return placed, missing

# ---- build ---------------------------------------------------------------------------------------------------------
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

def dump_params():
    out = os.path.join(ROOT, "tools/build/param_dump")
    src = os.path.join(ROOT, "tools/param_dump.cpp")
    ext = os.path.join(ROOT, "external")
    deps = [src] + [os.path.join(dp, f) for dp, _, fs in os.walk(os.path.join(ROOT, "src")) for f in fs if f.endswith((".h", ".cpp"))]
    if not os.path.exists(out) or os.path.getmtime(out) < max(os.path.getmtime(f) for f in deps):
        cmd = ["g++", "-std=c++20", "-O1", "-w", "-DEXCITEBBD_HQ", "-I", os.path.join(ROOT, "desktop"),
               "-isystem", f"{ext}/sst-filters/include", "-isystem", f"{ext}/sst-basic-blocks/include",
               "-isystem", f"{ext}/sst-effects/include", "-isystem", f"{ext}/fmt/include", "-isystem", f"{ext}/CloudSeedCore",
               "-I", f"{ext}/mpc-sdk/framework", "-I", os.path.join(ROOT, "src"), src, "-o", out]
        r = subprocess.run(cmd)
        if r.returncode != 0:
            if not os.path.exists(out): raise SystemExit("param_dump: build failed")
            print("param_dump: build failed (src mid-edit?), using the previous binary", file=sys.stderr)
    return json.loads(subprocess.run([out], check=True, capture_output=True, text=True).stdout)

def build_data(quiet=False):
    """everything a mockup needs: tabs (ids resolved to param indices), the params with their value texts, coverage"""
    d = dump_params()
    params, lane_n = d["params"], d["laneParams"]
    placed, missing = coverage(params, lane_n)
    t, fn_names = tabs()
    print(f"{len(t)} tabs on {len(fn_names)} F-keys; {len(placed)} of {len(params)} params placed; "
          f"hidden by rule: {sorted(HIDDEN)}")
    if missing: print("NOT PLACED:", " ".join(missing))
    by_id = {p["id"]: p["i"] for p in params}
    tabs_out = []
    for tab in t:
        bx = []
        for b in tab["page"]["boxes"]:
            r = lambda pid: resolve(pid, tab["lane"], by_id)
            bx.append({"title": b["title"], "span": b["span"], "kind": b["kind"], "toggle": r(b["toggle"]), "nomain": b["nomain"],
                       "labels": {str(r(k)): v for k, v in b["labels"].items()},
                       "main": [r(x) for x in b["main"]], "extra": [r(x) for x in b["extra"]],
                       "views": [{"name": v["name"], "ids": [r(x) for x in v["ids"]]} for v in b["views"]]})
        tabs_out.append({"fn": tab["fn"], "sub": tab["sub"], "fnName": tab["fnName"], "name": tab["name"],
                         "lane": tab["lane"], "title": tab["page"].get("title", tab["name"]),
                         "label": tab["lane"] if tab["page"]["lane"] is True else tab["name"], "subtitle": tab["page"]["subtitle"], "boxes": bx})
    data = {"fnNames": fn_names, "tabs": tabs_out, "laneParams": lane_n,
            "params": [{"i": p["i"], "id": p["id"], "n": p["n"], "k": p["k"], "d": p["d"], "bi": p["bi"], "t": p["t"]} for p in params],
            "missing": missing, "hidden": sorted(HIDDEN), "placed": len(placed)}
    return data

def main():
    data = build_data()
    if "--check" in sys.argv: return
    tpl = open(os.path.join(ROOT, "tools/mpc_layout_mockup.html")).read()
    out = os.path.join(ROOT, "tools/build/mpc_layout_mockup.html")
    open(out, "w").write(tpl.replace("/*__DATA__*/null", json.dumps(data, separators=(",", ":"))))
    print("wrote", out)

if __name__ == "__main__":
    main()
