"""Draw an MPC skin the way the MPC does: from TUI.json and its images, nothing else (component definitions, handles,
conditional visibility). The mockup (mpc_grid_mockup.py) and make_mpc_skin.py's previews both use it, so neither can
drift from the skin that ships (Eugene 2026-12-26: the mockups had fallen behind the real UI)."""
import json
import os
import re

from PIL import Image, ImageDraw

import make_mpc_skin as m


def _map(node):
    return {e["key"]: e["value"] for e in node["map"]}


class Skin:
    def __init__(self, folder, params):
        self.dir = folder
        self.tui = json.load(open(os.path.join(folder, "TUI.json"), encoding="utf-8"))["pageData"]
        self.qlinks = json.load(open(os.path.join(folder, "Q-Links.json"), encoding="utf-8"))
        self.defs = {d["key"]: d["value"] for d in self.tui["componentDefinitions"]["localComponentDefinitions"]}
        self.choices = {int(d["key"].split()[1]): d["value"] for d in self.tui["replacementStrings"]}
        self.params = {p["index"]: p for p in params}
        self.tabs = self.tui["tabs"]
        self._img = {}

    def img(self, name):
        if name not in self._img:
            self._img[name] = Image.open(os.path.join(self.dir, name)).convert("RGBA")
        return self._img[name]

    def norm(self, idx, state):
        return float(state.get(idx, self.params[idx].get("default", 0.0)))

    def step(self, idx, n, state):
        return int(round(self.norm(idx, state) * (n - 1))) if n > 1 else 0

    def visible(self, ent, state):
        for h in ent["bounds"].get("additionalInvalidatingHandles", []):
            k, n, idx = re.fullmatch(r"IndexedEnabling/(\d+)/(\d+)/Parameter (\d+)", h).groups()
            if self.step(int(idx), int(n), state) != int(k):
                return False
        return True

    @staticmethod
    def parse(handle):   # "WithName[Shape]/Parameter 0" -> (0, "Shape")
        g = re.fullmatch(r"(?:WithName\[(.*)\]/)?Parameter (\d+)", handle)
        return (int(g[2]), g[1]) if g else (None, None)

    def _draw(self, im, ent, ox, oy, handles, state):
        cd, d = ent["componentData"], ent["componentData"]["data"]
        x, y, w, h = (int(float(v)) for v in ent["bounds"]["bounds"].split())
        x, y, typ = x + ox, y + oy, cd["type"]
        if typ in ("Focus", "KnobOverlay") or not self.visible(ent, state):
            return
        if typ in self.defs:
            own = {k: handles.get(v, v) for k, v in _map(ent["handle remapping"]).items()}
            for c in self.defs[typ]["componentsData"]:
                self._draw(im, c, x, y, own, state)
            return
        if typ == "XYPad":
            pk = self.img(d["image"])
            vx, vy = (self.norm(self.parse(d[k])[0], state) for k in ("xPositionHandle", "yPositionHandle"))
            im.alpha_composite(pk, (round(x + vx * (w - pk.width)), round(y + (1 - vy) * (h - pk.height))))
            return
        idx, name = self.parse(handles.get(d.get("handleName"), d.get("handleName") or ""))
        if typ == "Image" and d["imageType"] == "Regular":
            im.alpha_composite(self.img(d["image"]), (x, y))
        elif typ in ("Knob", "Image"):   # a film strip, one frame under the other
            st, n = self.img(d.get("filmStrip") or d["image"]), d["numFrames"]
            fh = st.height // n
            assert (st.width, fh) == (w, h), f"{cd['name']}: strip frame {st.width} x {fh}, bounds {w} x {h}"
            k = min(n - 1, max(0, round(self.norm(idx, state) * (n - 1))))
            im.alpha_composite(st.crop((0, k * fh, w, (k + 1) * fh)), (x, y))
        elif typ == "Button":
            n, k = d["numButtonsInGroup"], d["buttonId"]
            on = self.norm(idx, state) >= 0.5 if n == 1 else self.step(idx, n, state) == k
            im.alpha_composite(self.img(d["onImage" if on else "offImage"]), (x, y))
        elif typ == "Label":
            p, ts = self.params[idx], d["textStyle"]
            text = (name or p["name"]) if d["type"] == "Name" else self.value(idx, state)
            c = ts["colour"]
            m.mpc_text(ImageDraw.Draw(im), (x, y, w, h), text, ts["font"]["height"], ts["font"]["style"],
                       tuple(int(c[i:i + 2], 16) for i in (2, 4, 6, 0)), right=ts["justification"].startswith("right"))
        else:
            raise ValueError(f"mpc_screen: unknown component type {typ!r}")

    def value(self, idx, state):
        p = self.params[idx]
        if idx in state and p.get("choices"):
            return p["choices"][self.step(idx, len(p["choices"]), state)]
        return str(p.get("display", ""))

    def draw(self, tab, state=None, bank=None):
        """one tab as a 1280 x 628 image; state: {param index: normalised value} over the defaults"""
        t, state = self.tabs[tab], state or {}
        im = self.img(t["componentDefinition"]["backgroundData"]["focussed"]["image"]).copy()
        for ent in t["componentDefinition"]["componentsData"]:
            self._draw(im, ent, 0, 0, {}, state)
        if bank is not None and bank < len(t["qlinkBoundsData"]):
            rects = t["qlinkBoundsData"]
            r = rects[bank] if isinstance(rects[bank], str) else ""
            if r:
                x, y, w, h = (int(float(v)) for v in r.split())
                ImageDraw.Draw(im).rounded_rectangle([x, y, x + w, y + h], 10, outline=(242, 180, 72, 175), width=2)
        return im

    def controls(self, tab, state=None):
        """the visible parameter controls: [(param index, shown name, [x, y, w, h])]"""
        out = []
        for ent in self.tabs[tab]["componentDefinition"]["componentsData"]:
            mp = _map(ent["handle remapping"])
            if "Row" not in mp or not self.visible(ent, state or {}):
                continue
            idx, name = self.parse(mp["Data"])
            out.append((idx, name or self.params[idx]["name"], [int(float(v)) for v in ent["bounds"]["bounds"].split()]))
        return out
