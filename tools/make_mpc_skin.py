#!/usr/bin/env python3
"""
Generate the Steampunk Akai MPC skin for ExciteBBD into ExciteBBD/skins/.

Reads parameter indices/names/choices from build/params.json and extracts the
photorealistic Steampunk sprites & weathered copper textures directly from
desktop/skin_assets.h (so this script is 100% self-contained in the repo).

Outputs:
  skins/TUI.json
  skins/Q-Links.json
  skins/*.png  (film-strips, toggle/radio buttons, 26 bespoke 1280x628 page BGs)

Optional:
  --preview <dir>   Render composited 1280x628 MPC preview PNGs with widgets
                    and default values for visual QA.
"""

import argparse
import io
import json
import math
import os
import re
import sys
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter, ImageFont, ImageChops

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SDK_TOOLS = os.path.normpath(os.path.join(ROOT, "external", "mpc-sdk", "tools"))
if SDK_TOOLS not in sys.path:
    sys.path.insert(0, SDK_TOOLS)

from gen_ui import Obj, dump_json  # preserves exact key order & duplicate overlay version keys

# ---------------------------------------------------------------------------
# Screen & 4x4 grid constants (exact 1280 x 628 MPC tab geometry)
# ---------------------------------------------------------------------------
SCREEN_W, SCREEN_H = 1280, 628
SLOT_W, SLOT_H = 290, 114
SLOT_X = [24, 338, 652, 966]       # 24 + 4*290 + 3*24 + 24 = 1280
HEADER_Y0, HEADER_Y1 = 16, 64      # 16 px top margin (matches 16 px bottom margin!)
SLOT_Y = [87, 224, 361, 498]       # 23 px uniform gaps; 498 + 114 = 612 -> 16 px bottom margin!
QLINK_PAD = 8                      # uniform gap on all 4 sides -> 0 px asymmetry

KNOB_SIZE = 84
KNOB_FRAMES = 65
FADER_W, FADER_H, FADER_FRAMES = 262, 48, 65   # (48: SDK 1.2 touch floor)
BALL_W, BALL_H = 86, 72

SEG_SPECS = {
    2: (127, [14, 149]),            # 14..141, 149..276
    3: (82,  [14, 104, 194]),       # 14..96, 104..186, 194..276
    4: (61,  [14, 81, 148, 215]),   # 14..75, 81..142, 148..209, 215..276
}
SEG_H = 48   # (SDK 1.2: touch targets >= 48 px)

# MPC built-in font name (Titillium Web is installed on every MPC)
MPC_FONT = "Titillium Web"
# The MPC draws every label in Titillium Web; a label's "height" is ascent + descent (em = 0.657 x height).
# Measure and preview with that font, not the system sans (Noto Bold is ~1.8x wider: names came out tiny).
TITILLIUM = {st: os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "external", "mpc-sdk", "tools", "fonts",
                              f"TitilliumWeb-{st}.ttf") for st in ("SemiBold", "Bold", "Regular")}
NAME_H = 34      # control names (Eugene 2026-12-15: 22 looked small on the device)
VALUE_H = 34     # values in the wells (knob / toggle)
FVALUE_H = 30    # a fader's value, beside its name


def mpc_font(height, style="SemiBold"):
    key = ("mpc", style, height)
    if key not in _FONT_CACHE:
        f = ImageFont.truetype(TITILLIUM[style], 1000)
        a, dsc = f.getmetrics()
        _FONT_CACHE[key] = ImageFont.truetype(TITILLIUM[style], max(1, round(height * 1000 / (a + dsc))))
    return _FONT_CACHE[key]


def mpc_text(d, box, text, height, style="SemiBold", fill=(255, 255, 255, 255), right=False):
    """a TUI Label as the MPC lays it out: vertically centred in its box, left or right justified"""
    x, y, w, h = box
    d.text((x + w if right else x, y + h / 2), text, font=mpc_font(height, style), fill=fill, anchor="rm" if right else "lm")

# Palette (Steampunk Apothecary)
COL_BG_HEX     = "ff141b1c"
COL_FOCUS_A    = "fff2b448"  # warm antique amber-gold
COL_FOCUS_B    = "ff48d0dc"  # cool verdigris aqua
COL_FOCUS_G    = "ffe48e44"  # burnished copper
COL_NAME       = "ffe4d0ab"  # warm parchment
COL_VALUE      = "fffff4d8"  # luminous cream
COL_SEG_TEXT   = "fffff0d0"

RGB_GOLD       = (238, 182, 74)
RGB_GOLD_LT    = (255, 232, 170)
RGB_AQUA       = (74, 210, 224)
RGB_AQUA_LT    = (196, 248, 255)
RGB_COPPER     = (224, 138, 66)
RGB_VIOLET     = (186, 120, 236)
RGB_CRIMSON    = (226, 78, 56)
RGB_BRONZE_DK  = (42, 30, 22)
RGB_BRONZE_MID = (118, 86, 52)
RGB_BRONZE_LT  = (196, 152, 92)
RGB_PARCHMENT  = (232, 212, 174)
RGB_CREAM      = (255, 244, 216)
RGB_MUTED      = (164, 146, 118)


def obj(*pairs):
    return Obj(pairs)


# ---------------------------------------------------------------------------
# Font helpers (for baked background artwork & preview rendering)
# ---------------------------------------------------------------------------
_FONT_CACHE = {}

def _find_font(candidates):
    for p in candidates:
        if os.path.isfile(p):
            return p
    return None

SERIF_BOLD = _find_font([
    "/usr/share/fonts/noto/NotoSerif-Bold.ttf",
    "/usr/share/fonts/liberation/LiberationSerif-Bold.ttf",
    "/usr/share/fonts/TTF/DejaVuSerif-Bold.ttf",
])
SANS_BOLD = _find_font([
    "/usr/share/fonts/noto/NotoSans-Bold.ttf",
    "/usr/share/fonts/liberation/LiberationSans-Bold.ttf",
    "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
])
SANS_REG = _find_font([
    "/usr/share/fonts/liberation/LiberationSans-Regular.ttf",
    "/usr/share/fonts/TTF/DejaVuSans.ttf",
])

def get_font(size, style="sans_bold"):
    key = (style, size)
    if key not in _FONT_CACHE:
        path = {
            "serif": SERIF_BOLD,
            "sans_bold": SANS_BOLD,
            "sans": SANS_REG,
        }.get(style, SANS_BOLD)
        _FONT_CACHE[key] = ImageFont.truetype(path, size) if path else ImageFont.load_default()
    return _FONT_CACHE[key]


# ---------------------------------------------------------------------------
# Sprite loader directly from desktop/skin_assets.h
# ---------------------------------------------------------------------------
def load_desktop_sprites():
    header_path = os.path.join(ROOT, "desktop", "skin_assets.h")
    with open(header_path, "r", encoding="utf-8") as f:
        text = f.read()
    sprites = {}
    pat = re.compile(r"static const unsigned char kPng_(\w+)\[\d+\]\s*=\s*\{([^}]+)\};", re.S)
    for m in pat.finditer(text):
        name = m.group(1)
        raw = bytes(int(tok, 0) for tok in re.findall(r"0x[0-9a-fA-F]+|\d+", m.group(2)))
        sprites[name] = Image.open(io.BytesIO(raw)).convert("RGBA")
    if not sprites:
        raise RuntimeError(f"Failed to load any sprites from {header_path}")
    return sprites


# ---------------------------------------------------------------------------
# Procedural Steampunk drawing primitives
# ---------------------------------------------------------------------------
def tile_image(tile, w, h, offset_x=0, offset_y=0):
    tw, th = tile.size
    out = Image.new("RGBA", (w, h))
    ox = -(offset_x % tw)
    oy = -(offset_y % th)
    for y in range(oy, h, th):
        for x in range(ox, w, tw):
            out.paste(tile, (x, y))
    return out


def tint_multiply(img, color_rgb, strength=1.0):
    overlay = Image.new("RGBA", img.size, color_rgb + (255,))
    mult = ImageChops.multiply(img.convert("RGB"), overlay.convert("RGB")).convert("RGBA")
    if strength < 1.0:
        mult = Image.blend(img.convert("RGBA"), mult, strength)
    mult.putalpha(img.getchannel("A"))
    return mult


def draw_rivet(draw, cx, cy, r=3):
    draw.ellipse([cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1], fill=(16, 12, 8, 210))
    draw.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(168, 128, 72, 255), outline=(66, 46, 26, 255))
    draw.ellipse([cx - r + 1, cy - r + 1, cx, cy], fill=(246, 216, 154, 240))


def draw_flange(draw, cx, cy, w=12, h=22):
    x0, y0, x1, y1 = cx - w // 2, cy - h // 2, cx + w // 2, cy + h // 2
    draw.rounded_rectangle([x0 - 1, y0 - 1, x1 + 1, y1 + 1], 3, fill=(14, 10, 8, 220))
    draw.rounded_rectangle([x0, y0, x1, y1], 3, fill=(142, 102, 56, 255), outline=(214, 170, 102, 230))
    draw.line([(x0 + 2, y0 + 2), (x1 - 2, y0 + 2)], fill=(244, 212, 148, 180), width=1)
    for bx in (x0 + 3, x1 - 3):
        for by in (y0 + 4, y1 - 4):
            draw.ellipse([bx - 1, by - 1, bx + 1, by + 1], fill=(54, 38, 22, 255))


def draw_copper_pipe_h(draw, x0, x1, cy, thickness=10):
    r = thickness // 2
    draw.rectangle([x0, cy - r - 1, x1, cy + r + 2], fill=(12, 9, 7, 190))
    for dy in range(-r, r + 1):
        t = (dy + r) / max(1, 2 * r)
        # cylindrical metallic highlight at t ~ 0.3
        lum = max(0.22, 1.0 - abs(t - 0.30) * 1.45)
        col = (int(196 * lum), int(124 * lum), int(64 * lum), 255)
        draw.line([(x0, cy + dy), (x1, cy + dy)], fill=col)
    draw_flange(draw, x0 + 4, cy, w=10, h=thickness + 10)
    draw_flange(draw, x1 - 4, cy, w=10, h=thickness + 10)


def draw_corner_ornament(draw, x, y, sx, sy, size=22):
    # Victorian bronze L-bracket with curved inner flourish and pin
    pts = [
        (x, y),
        (x + sx * size, y),
        (x + sx * size, y + sy * 5),
        (x + sx * 10, y + sy * 6),
        (x + sx * 6, y + sy * 10),
        (x + sx * 5, y + sy * size),
        (x, y + sy * size),
    ]
    draw.polygon(pts, fill=(148, 108, 58, 240), outline=(228, 184, 114, 230))
    draw_rivet(draw, x + sx * 6, y + sy * 6, r=2)


def draw_rounded_plate(base, box, copper_tile, offset=(0, 0), radius=9,
                       border_col=(186, 140, 82, 235), darken=0.62,
                       rivets=True, inner_shadow=True, accent_bar=None):
    x0, y0, x1, y1 = box
    w, h = x1 - x0, y1 - y0
    # Outer drop shadow
    sh = Image.new("RGBA", (w + 10, h + 10), (0, 0, 0, 0))
    sd = ImageDraw.Draw(sh)
    sd.rounded_rectangle([4, 5, w + 5, h + 6], radius + 1, fill=(0, 0, 0, 150))
    sh = sh.filter(ImageFilter.GaussianBlur(3))
    base.alpha_composite(sh, (x0 - 3, y0 - 2))

    # Textured copper fill masked to rounded rect
    tex = tile_image(copper_tile, w, h, offset[0], offset[1])
    tex = ImageEnhance.Brightness(tex).enhance(darken)
    tex = ImageEnhance.Contrast(tex).enhance(1.12)

    # Subtle vertical sheen + bottom shade for metal depth
    grad = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    gd = ImageDraw.Draw(grad)
    for yy in range(h):
        t = yy / max(1, h - 1)
        if t < 0.18:
            a = int((0.18 - t) / 0.18 * 48)
            gd.line([(0, yy), (w, yy)], fill=(255, 224, 174, a))
        elif t > 0.72:
            a = int((t - 0.72) / 0.28 * 76)
            gd.line([(0, yy), (w, yy)], fill=(12, 8, 5, a))
    tex = Image.alpha_composite(tex, grad)

    mask = Image.new("L", (w, h), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, w - 1, h - 1], radius, fill=255)
    card = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    card.paste(tex, (0, 0), mask)

    cd = ImageDraw.Draw(card)
    if inner_shadow:
        cd.rounded_rectangle([2, 2, w - 3, h - 3], radius - 1, outline=(20, 14, 9, 175), width=2)
    cd.rounded_rectangle([0, 0, w - 1, h - 1], radius, outline=border_col, width=2)
    cd.line([(radius, 2), (w - radius, 2)], fill=(248, 214, 150, 110), width=1)

    if accent_bar is not None:
        ar, ag, ab = accent_bar
        cd.rounded_rectangle([radius, 2, w - radius, 5], 1, fill=(ar, ag, ab, 215))

    if rivets:
        for rx, ry in ((9, 9), (w - 10, 9), (9, h - 10), (w - 10, h - 10)):
            draw_rivet(cd, rx, ry, r=2)

    base.alpha_composite(card, (x0, y0))


def draw_readout_well(base_or_draw, box, radius=5, opaque=False):
    x0, y0, x1, y1 = box
    a = 255 if opaque else 215
    d = base_or_draw
    d.rounded_rectangle([x0, y0, x1, y1], radius, fill=(14, 11, 9, a), outline=(108, 80, 48, 255 if opaque else 200), width=1)
    d.line([(x0 + radius, y0 + 1), (x1 - radius, y0 + 1)], fill=(6, 4, 3, 255 if opaque else 170), width=1)
    d.line([(x0 + radius, y1 - 1), (x1 - radius, y1 - 1)], fill=(96, 74, 46, 255 if opaque else 90), width=1)


def draw_text_shadow(draw, xy, text, font, fill, anchor=None, shadow=(0, 0, 0, 200)):
    x, y = xy
    if anchor:
        draw.text((x + 1, y + 2), text, font=font, fill=shadow, anchor=anchor)
        draw.text((x, y), text, font=font, fill=fill, anchor=anchor)
    else:
        draw.text((x + 1, y + 2), text, font=font, fill=shadow)
        draw.text((x, y), text, font=font, fill=fill)


# ---------------------------------------------------------------------------
# Film-strip & widget artwork generators
# ---------------------------------------------------------------------------
def draw_arc_aa(size, start_deg, end_deg, radius, width, color_rgba):
    """Draw a smooth anti-aliased circular arc at 2x resolution.
    Angles: 0 = 12 o'clock, positive clockwise (so -135 = 7:30, +135 = 4:30)."""
    S = size * 2
    im = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    cx = cy = S / 2.0
    r = radius * 2.0
    # PIL arc uses 0 at 3 o'clock, clockwise; our 0 = 12 o'clock -> pil = deg - 90
    a0 = start_deg - 90.0
    a1 = end_deg - 90.0
    if a1 < a0:
        a0, a1 = a1, a0
    if abs(a1 - a0) < 0.5:
        return im.resize((size, size), Image.Resampling.LANCZOS)
    box = [cx - r, cy - r, cx + r, cy + r]
    d.arc(box, a0, a1, fill=color_rgba, width=int(round(width * 2)))
    # Round end caps
    for deg in (start_deg, end_deg):
        rad = math.radians(deg - 90.0)
        ex = cx + (r - width) * math.cos(rad)
        ey = cy + (r - width) * math.sin(rad)
        cr = width
        d.ellipse([ex - cr, ey - cr, ex + cr, ey + cr], fill=color_rgba)
    return im.resize((size, size), Image.Resampling.LANCZOS)


def make_knob_strip(out_path, sprite, kind="valve", bipolar=False,
                    arc_col=RGB_GOLD, neg_col=RGB_AQUA, frames=KNOB_FRAMES, size=KNOB_SIZE):
    """Build a vertical film-strip (size x size*frames) for valve or gauge knobs."""
    # Pre-render static dark bezel + tick ring at 2x
    S = size * 2
    base_ring = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    bd = ImageDraw.Draw(base_ring)
    cx = cy = S / 2.0
    r_outer = S * 0.48
    bd.ellipse([cx - r_outer, cy - r_outer, cx + r_outer, cy + r_outer],
               fill=(16, 13, 10, 230), outline=(126, 94, 54, 230), width=3)
    # Recessed track ring
    r_arc = S * 0.445
    bd.arc([cx - r_arc, cy - r_arc, cx + r_arc, cy + r_arc],
           -135 - 90, 135 - 90, fill=(46, 36, 26, 255), width=8)
    # Subtle ticks around 270 deg
    for ti in range(11):
        deg = -135.0 + ti * 27.0
        rad = math.radians(deg - 90.0)
        r0 = S * (0.46 if ti in (0, 5, 10) else 0.455)
        r1 = S * 0.49
        bd.line([(cx + r0 * math.cos(rad), cy + r0 * math.sin(rad)),
                 (cx + r1 * math.cos(rad), cy + r1 * math.sin(rad))],
                fill=(196, 158, 98, 210 if ti in (0, 5, 10) else 120), width=2)
    base_ring_1x = base_ring.resize((size, size), Image.Resampling.LANCZOS)

    # Prepare centered inner sprite
    inner_sz = int(round(size * (0.78 if kind == "valve" else 0.79)))
    sp_hi = sprite.resize((inner_sz * 2, inner_sz * 2), Image.Resampling.LANCZOS)
    sp_1x = sprite.resize((inner_sz, inner_sz), Image.Resampling.LANCZOS)
    off = (size - inner_sz) // 2

    strip = Image.new("RGBA", (size, size * frames), (0, 0, 0, 0))

    for f in range(frames):
        t = f / max(1, frames - 1)
        deg = -135.0 + t * 270.0
        fr = base_ring_1x.copy()

        # Luminous outer value arc
        if bipolar:
            if abs(t - 0.5) > 0.012:
                col = arc_col if t >= 0.5 else neg_col
                glow_arc = draw_arc_aa(size, 0.0, deg, size * 0.445, 5.2, col + (100,))
                glow_arc = glow_arc.filter(ImageFilter.GaussianBlur(1.5))
                main_arc = draw_arc_aa(size, 0.0, deg, size * 0.445, 3.4, col + (245,))
                fr = Image.alpha_composite(fr, glow_arc)
                fr = Image.alpha_composite(fr, main_arc)
        else:
            if t > 0.008:
                glow_arc = draw_arc_aa(size, -135.0, deg, size * 0.445, 5.2, arc_col + (100,))
                glow_arc = glow_arc.filter(ImageFilter.GaussianBlur(1.5))
                main_arc = draw_arc_aa(size, -135.0, deg, size * 0.445, 3.4, arc_col + (245,))
                fr = Image.alpha_composite(fr, glow_arc)
                fr = Image.alpha_composite(fr, main_arc)

        if kind == "valve":
            # Rotate spoked red gate valve smoothly (PIL rotate is CCW, so negate deg)
            rot = sp_hi.rotate(-deg, resample=Image.Resampling.BICUBIC, expand=False)
            rot_1x = rot.resize((inner_sz, inner_sz), Image.Resampling.LANCZOS)
            fr.alpha_composite(rot_1x, (off, off))
            # Crisp glowing brass pointer pip on rim
            pip = Image.new("RGBA", (S, S), (0, 0, 0, 0))
            pd = ImageDraw.Draw(pip)
            rad = math.radians(deg - 90.0)
            px = cx + S * 0.31 * math.cos(rad)
            py = cy + S * 0.31 * math.sin(rad)
            pd.ellipse([px - 7, py - 7, px + 7, py + 7], fill=(24, 16, 10, 220))
            pd.ellipse([px - 5, py - 5, px + 5, py + 5], fill=(255, 232, 156, 255))
            fr = Image.alpha_composite(fr, pip.resize((size, size), Image.Resampling.LANCZOS))
        else:
            # Static brass pressure gauge face + rotating high-contrast needle
            fr.alpha_composite(sp_1x, (off, off))
            ndl = Image.new("RGBA", (S, S), (0, 0, 0, 0))
            nd = ImageDraw.Draw(ndl)
            rad = math.radians(deg - 90.0)
            ca, sa = math.cos(rad), math.sin(rad)
            # Perpendicular for tapered needle
            px, py = -sa, ca
            tip_x, tip_y = cx + S * 0.285 * ca, cy + S * 0.285 * sa
            tail_x, tail_y = cx - S * 0.10 * ca, cy - S * 0.10 * sa
            w_base = 4.2
            poly = [
                (tip_x, tip_y),
                (cx + px * w_base, cy + py * w_base),
                (tail_x, tail_y),
                (cx - px * w_base, cy - py * w_base),
            ]
            # Drop shadow
            poly_sh = [(x + 2, y + 3) for x, y in poly]
            nd.polygon(poly_sh, fill=(0, 0, 0, 120))
            nd.polygon(poly, fill=(34, 24, 18, 255))
            # Crimson-tipped needle point
            mid_x, mid_y = cx + S * 0.15 * ca, cy + S * 0.15 * sa
            nd.line([(mid_x, mid_y), (tip_x, tip_y)], fill=(224, 58, 38, 255), width=4)
            # Center brass cap
            nd.ellipse([cx - 8, cy - 8, cx + 8, cy + 8], fill=(176, 132, 68, 255), outline=(44, 30, 16, 255), width=2)
            nd.ellipse([cx - 3, cy - 3, cx + 3, cy + 3], fill=(252, 224, 156, 255))
            fr = Image.alpha_composite(fr, ndl.resize((size, size), Image.Resampling.LANCZOS))

        strip.paste(fr, (0, f * size))

    strip.save(out_path, optimize=True)


def lerp_rgb(c0, c1, t):
    t = max(0.0, min(1.0, t))
    return (
        int(c0[0] + (c1[0] - c0[0]) * t),
        int(c0[1] + (c1[1] - c0[1]) * t),
        int(c0[2] + (c1[2] - c0[2]) * t),
    )


def make_fader_strip(out_path, style="amber", frames=FADER_FRAMES, w=FADER_W, h=FADER_H):
    """Build a horizontal smoked apothecary sight-glass liquid tube film-strip."""
    # Tube geometry inside (w x h)
    flange_w = 14
    tx0, tx1 = flange_w - 2, w - flange_w + 2
    ty0, ty1 = 8, h - 8
    tw = tx1 - tx0
    th = ty1 - ty0

    # Static tube housing (smoked glass + brass end-flanges + tick marks)
    housing = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    hd = ImageDraw.Draw(housing)
    # Recessed dark trough shadow
    hd.rounded_rectangle([tx0 - 1, ty0 - 2, tx1 + 1, ty1 + 2], 6, fill=(10, 8, 6, 235))
    # Smoked glass interior gradient
    for yy in range(ty0, ty1):
        u = (yy - ty0) / max(1, th - 1)
        v = int(18 + 20 * (1.0 - abs(u - 0.35)))
        hd.line([(tx0, yy), (tx1, yy)], fill=(v, int(v * 0.96), int(v * 0.90), 245))
    hd.rounded_rectangle([tx0, ty0, tx1, ty1], 5, outline=(136, 102, 58, 220), width=1)

    # Graduated brass calibration ticks
    for ti in range(1, 10):
        tx = tx0 + int(round(tw * ti / 10.0))
        th_tick = 6 if ti == 5 else 4
        hd.line([(tx, ty0 + 1), (tx, ty0 + th_tick)], fill=(214, 174, 110, 130), width=1)
        hd.line([(tx, ty1 - th_tick), (tx, ty1 - 1)], fill=(214, 174, 110, 110), width=1)

    # End mounting flanges (4 bolts each)
    draw_flange(hd, flange_w // 2, h // 2, w=flange_w - 2, h=h - 4)
    draw_flange(hd, w - flange_w // 2 - 1, h // 2, w=flange_w - 2, h=h - 4)

    # Brass sliding ring collar sprite (14 x h-6)
    collar = Image.new("RGBA", (14, h - 6), (0, 0, 0, 0))
    cd = ImageDraw.Draw(collar)
    cd.rounded_rectangle([0, 0, 13, h - 7], 4, fill=(184, 138, 72, 255), outline=(44, 30, 16, 255), width=1)
    cd.line([(3, 2), (3, h - 9)], fill=(252, 224, 158, 220), width=2)
    cd.line([(10, 2), (10, h - 9)], fill=(86, 58, 30, 220), width=2)
    cd.line([(7, 4), (7, h - 11)], fill=(255, 244, 210, 240), width=2)

    strip = Image.new("RGBA", (w, h * frames), (0, 0, 0, 0))

    for f in range(frames):
        t = f / max(1, frames - 1)
        fr = housing.copy()
        fill_x0 = tx0 + 3
        fill_x1 = tx0 + 3 + int(round((tw - 6) * t))

        if fill_x1 > fill_x0:
            liq = Image.new("RGBA", (w, h), (0, 0, 0, 0))
            ld = ImageDraw.Draw(liq)
            if style == "heat":
                # Smoothly shifts from amber -> blazing orange -> molten crimson
                c_tip = lerp_rgb((238, 172, 52), (242, 66, 32), t)
                c_hot = lerp_rgb((255, 214, 108), (255, 138, 56), t)
                for xx in range(fill_x0, fill_x1):
                    u = (xx - fill_x0) / max(1, (tw - 6))
                    base_c = lerp_rgb((228, 158, 48), c_tip, u)
                    hi_c = lerp_rgb((255, 220, 128), c_hot, u)
                    ld.line([(xx, ty0 + 3), (xx, ty1 - 3)], fill=base_c + (235,))
                    ld.line([(xx, ty0 + 5), (xx, ty0 + 9)], fill=hi_c + (245,))
            elif style == "color":
                # Burnished gold -> vibrant amethyst purple gradient (visible even at 50%)
                for xx in range(fill_x0, fill_x1):
                    u = (xx - fill_x0) / max(1, (tw - 6))
                    if u < 0.45:
                        k = u / 0.45
                        base_c = lerp_rgb((242, 188, 56), (206, 110, 174), k)
                        hi_c   = lerp_rgb((255, 234, 146), (242, 172, 222), k)
                    else:
                        k = (u - 0.45) / 0.55
                        base_c = lerp_rgb((206, 110, 174), (138, 62, 226), k)
                        hi_c   = lerp_rgb((242, 172, 222), (204, 146, 255), k)
                    ld.line([(xx, ty0 + 3), (xx, ty1 - 3)], fill=base_c + (235,))
                    ld.line([(xx, ty0 + 5), (xx, ty0 + 9)], fill=hi_c + (240,))
            elif style == "aqua":
                for yy in range(ty0 + 3, ty1 - 2):
                    u = (yy - (ty0 + 3)) / max(1, (ty1 - ty0 - 6))
                    lum = max(0.45, 1.0 - abs(u - 0.30) * 0.95)
                    c = (int(82 * lum), int(226 * lum), int(238 * lum), 235)
                    ld.line([(fill_x0, yy), (fill_x1, yy)], fill=c)
            else:  # amber
                for yy in range(ty0 + 3, ty1 - 2):
                    u = (yy - (ty0 + 3)) / max(1, (ty1 - ty0 - 6))
                    lum = max(0.45, 1.0 - abs(u - 0.30) * 0.95)
                    c = (int(248 * lum), int(184 * lum), int(64 * lum), 235)
                    ld.line([(fill_x0, yy), (fill_x1, yy)], fill=c)

            # Soft outer glow on liquid
            liq_glow = liq.filter(ImageFilter.GaussianBlur(2.2))
            fr = Image.alpha_composite(fr, liq_glow)
            fr = Image.alpha_composite(fr, liq)

        # Specular glass reflection streak across entire glass tube
        gl = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        gld = ImageDraw.Draw(gl)
        gld.line([(tx0 + 4, ty0 + 4), (tx1 - 4, ty0 + 4)], fill=(255, 248, 230, 120), width=2)
        gld.line([(tx0 + 6, ty1 - 4), (tx1 - 6, ty1 - 4)], fill=(255, 224, 174, 45), width=1)
        fr = Image.alpha_composite(fr, gl)

        # Sliding brass collar at current value position
        cx = max(tx0 + 2, min(tx1 - 16, fill_x1 - 7))
        fr.alpha_composite(collar, (cx, 3))

        strip.paste(fr, (0, f * h))

    strip.save(out_path, optimize=True)


def make_ball_toggle_images(out_dir, sprites):
    """Build native-size (86x72) ball_on.png and ball_off.png toggle buttons."""
    for state, sp_name in (("on", "ball_on"), ("off", "ball_off")):
        im = Image.new("RGBA", (BALL_W, BALL_H), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        # Mounting plate
        fill = (38, 32, 20, 235) if state == "on" else (24, 20, 16, 225)
        edge = (232, 182, 86, 245) if state == "on" else (112, 86, 52, 220)
        d.rounded_rectangle([1, 1, BALL_W - 2, BALL_H - 2], 8, fill=fill, outline=edge, width=2)
        for rx, ry in ((7, 7), (BALL_W - 8, 7), (7, BALL_H - 8), (BALL_W - 8, BALL_H - 8)):
            draw_rivet(d, rx, ry, r=2)
        sp = sprites[sp_name]
        # Scale proportionally to fit nicely inside plate
        scale = min((BALL_W - 10) / sp.width, (BALL_H - 8) / sp.height)
        nw, nh = int(round(sp.width * scale)), int(round(sp.height * scale))
        sp_r = sp.resize((nw, nh), Image.Resampling.LANCZOS)
        if state == "on":
            # Subtle warm aura behind lit ball valve
            glow = Image.new("RGBA", (BALL_W, BALL_H), (0, 0, 0, 0))
            ImageDraw.Draw(glow).ellipse([14, 10, BALL_W - 14, BALL_H - 10], fill=(248, 192, 68, 70))
            glow = glow.filter(ImageFilter.GaussianBlur(6))
            im = Image.alpha_composite(im, glow)
        im.alpha_composite(sp_r, ((BALL_W - nw) // 2, (BALL_H - nh) // 2))
        im.save(os.path.join(out_dir, f"ball_{state}.png"), optimize=True)


def seg_cap_slug(cap):
    """Filesystem-safe slug for a radio segment caption ('+' -> 'plus', '-' -> 'minus', etc.)."""
    special = {"+": "plus", "-": "minus"}
    if cap in special:
        return special[cap]
    return re.sub(r"[^a-z0-9]+", "_", cap.lower()).strip("_")


def collect_radio_groups(pages, params_by_name):
    """Collect every unique (n, tuple(captions), with_card_bg) radio group across all pages."""
    groups = {}
    for page in pages:
        for r in range(4):
            for c in range(4):
                slot = page.rows[r][c]
                if slot.param_name is None or not slot.widget.startswith("radio"):
                    continue
                n = int(slot.widget[5:])
                full_name = resolve_param_name(page, slot.param_name)
                p = params_by_name[full_name]
                captions = tuple(slot.seg_labels or list(p.get("choices") or []))
                if len(captions) != n:
                    raise ValueError(f"Tab {page.tab_name} {full_name}: expected {n} captions, got {captions}")
                cond = slot.visible_when is not None
                key = (n, captions, cond)
                if key not in groups:
                    slug = "_".join(seg_cap_slug(x) for x in captions)
                    comp_name = f"radio{n}_{slug}" + ("_cond" if cond else "")
                    groups[key] = comp_name
    return groups


def make_segment_buttons(out_dir, sprites, copper_tile, pages, params_by_name):
    """Build riveted patinated brass segment buttons (2, 3, 4 way) with glowing Edison bulb
    AND crisp baked-in button labels (100% reliable on real MPC hardware, zero Label quirks!)."""
    lamp_on = sprites["lamp_on"].resize((14, 14), Image.Resampling.LANCZOS)
    lamp_off = sprites["lamp_off"].resize((14, 14), Image.Resampling.LANCZOS)

    # Pre-render the 6 blank riveted patina-brass bases (2/3/4 way x on/off)
    bases = {}
    for n, (bw, _xs) in SEG_SPECS.items():
        for state in ("on", "off"):
            im = Image.new("RGBA", (bw, SEG_H), (0, 0, 0, 0))
            tex = tile_image(copper_tile, bw, SEG_H, offset_x=n * 37, offset_y=19)
            if state == "on":
                tex = tint_multiply(tex, (255, 206, 112), strength=0.62)
                tex = ImageEnhance.Brightness(tex).enhance(1.18)
                border = (252, 210, 118, 255)
            else:
                tex = tint_multiply(tex, (92, 74, 58), strength=0.72)
                tex = ImageEnhance.Brightness(tex).enhance(0.68)
                border = (118, 88, 54, 225)
            mask = Image.new("L", (bw, SEG_H), 0)
            ImageDraw.Draw(mask).rounded_rectangle([0, 0, bw - 1, SEG_H - 1], 7, fill=255)
            im.paste(tex, (0, 0), mask)
            d = ImageDraw.Draw(im)
            d.rounded_rectangle([0, 0, bw - 1, SEG_H - 1], 7, outline=border, width=2)
            d.rounded_rectangle([2, 2, bw - 3, SEG_H - 3], 5,
                                outline=(255, 232, 168, 95) if state == "on" else (18, 12, 8, 160), width=1)
            for rx, ry in ((6, 6), (bw - 7, 6), (6, SEG_H - 7), (bw - 7, SEG_H - 7)):
                draw_rivet(d, rx, ry, r=1)
            if state == "on":
                gl = Image.new("RGBA", (bw, SEG_H), (0, 0, 0, 0))
                ImageDraw.Draw(gl).ellipse([bw // 2 - 11, -1, bw // 2 + 11, 21], fill=(255, 204, 78, 130))
                gl = gl.filter(ImageFilter.GaussianBlur(4))
                im = Image.alpha_composite(im, gl)
            im.alpha_composite(lamp_on if state == "on" else lamp_off, (bw // 2 - 7, 3))
            bases[(n, state)] = im

    # Stamp crisp centered labels directly onto each unique (n, caption) button pair!
    groups = collect_radio_groups(pages, params_by_name)
    seen = set()
    for (n, captions, _cond) in groups:
        bw, _xs = SEG_SPECS[n]
        for cap in captions:
            key = (n, cap)
            if key in seen:
                continue
            seen.add(key)
            slug = seg_cap_slug(cap)
            base_fs = 18 if cap in ("+", "-") else (15 if n == 4 else (16 if n == 3 else 17))
            font = get_font(base_fs, "sans_bold")
            # Auto-shrink slightly if a label is wide for its button
            tmp_d = ImageDraw.Draw(bases[(n, "on")])
            while base_fs > 11 and tmp_d.textlength(cap, font=font) > bw - 14:
                base_fs -= 1
                font = get_font(base_fs, "sans_bold")
            for state in ("on", "off"):
                im = bases[(n, state)].copy()
                d = ImageDraw.Draw(im)
                col = (255, 248, 224, 255) if state == "on" else (228, 208, 170, 235)
                draw_text_shadow(d, (bw // 2, 30), cap, font, col, anchor="mm",
                                 shadow=(10, 7, 4, 225))
                im.save(os.path.join(out_dir, f"seg{n}_{slug}_{state}.png"), optimize=True)


def page_button_geometry(n):
    """MORE tab page buttons: width and x of each, right-aligned in the header (48 px tall touch targets)"""
    right = SLOT_X[3] + SLOT_W - 22      # clear of the header plate's rounded right edge (10 touched it on the device)
    bw = min(118, (right - 516) // n - 6)
    x0 = right - n * (bw + 6) + 6
    return bw, [x0 + k * (bw + 6) for k in range(n)]


def header_pill(sprites, bw, nm, on):
    """one header pill: a MORE tab's page button, and the same pill for the F-key breadcrumbs of the other tabs"""
    h = HEADER_Y1 - HEADER_Y0
    f = get_font(17, "sans_bold")
    while f.size > 11 and ImageDraw.Draw(Image.new("RGBA", (8, 8))).textlength(nm, font=f) > bw - 30:
        f = get_font(f.size - 1, "sans_bold")
    im = Image.new("RGBA", (bw, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([0, 4, bw - 1, h - 5], 6, fill=(124, 84, 38, 240) if on else (22, 16, 12, 225),
                        outline=(236, 190, 118, 255) if on else (120, 92, 58, 215), width=2)
    lamp = sprites["lamp_on" if on else "lamp_off"].resize((12, 12), Image.Resampling.LANCZOS)
    im.alpha_composite(lamp, (8, h // 2 - 6))
    draw_text_shadow(d, (24 + (bw - 28) // 2, h // 2), nm, f, (RGB_CREAM if on else RGB_MUTED) + (255,), anchor="mm")
    return im


# < DICE > on the MASTER tab's header (Eugene 2026-12-18): BACK / DICE set the Dice param to Back / Roll; the plugin
# rolls (src/engine/dice.h, the desktop editor's algorithm) and puts it back to Ready, so a pill lights for one tick
DICE_PILLS = (("BACK", 2), ("DICE", 1))      # (label, Dice param value)


def make_dice_pills(out_dir, sprites):
    bw, _xs = page_button_geometry(len(DICE_PILLS))
    for nm, _v in DICE_PILLS:
        for on in (True, False):
            header_pill(sprites, bw, nm, on).save(os.path.join(out_dir, f"dice_{nm.lower()}_{'on' if on else 'off'}.png"), optimize=True)


def make_page_buttons(out_dir, sprites, pages):
    """lamp buttons with the page names baked in, one pair per (width, name)"""
    for pg in pages:
        if not getattr(pg, "page_param", None):
            continue
        bw, _xs = page_button_geometry(len(pg.page_names))
        for nm in pg.page_names:
            for on in (True, False):
                im = header_pill(sprites, bw, nm, on)
                im.save(os.path.join(out_dir, f"pgb{bw}_{seg_cap_slug(nm)}_{'on' if on else 'off'}.png"), optimize=True)


# ---------------------------------------------------------------------------
# Pressure tube (live CPU load) and the first-load CPU notice (Eugene 2026-12-15)
# ---------------------------------------------------------------------------
TUBE_BOX = (SLOT_X[0], HEADER_Y1 + 3, SLOT_X[3] + SLOT_W - SLOT_X[0], 10)   # in the gap under the header bar
TUBE_FRAMES = 21                                                           # 0, 5 .. 100 % (the CPU Load choices)
TUBE_ZONES = ((0.60, (110, 214, 96)), (0.85, (246, 176, 58)), (1.01, (236, 66, 42)))   # green / amber / red by position


def make_load_tube(out_path):
    """the sight glass under the header: dark glass, a glowing fill up to the load, coloured by zone"""
    w, h = TUBE_BOX[2], TUBE_BOX[3]
    strip = Image.new("RGBA", (w, h * TUBE_FRAMES), (0, 0, 0, 0))
    for k in range(TUBE_FRAMES):
        fr = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        d = ImageDraw.Draw(fr)
        d.rounded_rectangle([0, 0, w - 1, h - 1], h // 2, fill=(14, 10, 8, 235), outline=(150, 112, 64, 230), width=1)
        for z, _c in TUBE_ZONES[:2]:                       # zone marks etched on the glass
            x = int(z * (w - 1)); d.line([x, 2, x, h - 3], fill=(150, 112, 64, 200), width=1)
        fill_w = int(round((w - 4) * k / (TUBE_FRAMES - 1)))
        x0 = 2
        for z, col in TUBE_ZONES:
            x1 = min(2 + fill_w, 2 + int(z * (w - 4)))
            if x1 > x0:
                d.rounded_rectangle([x0, 2, x1, h - 3], 3, fill=col + (255,))
                d.line([x0 + 2, 3, x1 - 2, 3], fill=tuple(min(255, c + 70) for c in col) + (255,), width=1)   # glass highlight
            x0 = max(x0, x1)
        strip.alpha_composite(fr, (0, k * h))
    strip.save(out_path, optimize=True)


NOTICE_TITLE = "BBRIGADIER WARNING: PIPES UNDER PRESSURE"
NOTICE_BODY = [
    ("p", "BBrigadier emulates analog bucket-brigade circuits, and it sounds majestic. But some configurations need a lot of CPU."),
    ("h", "If you hear crackles, you can try the following:"),
    ("b", "Use fewer voices or reduce the Unison parameters."),
    ("b", "Switch to the Juno or MN3005 BBD chip models (the Hi-Fi model is the heaviest)."),
    ("b", "Reduce the BBD stages count to 2048 or lower."),
    ("p", "The pressure tube under the top bar shows the load: green is fine, amber is close to the limit, red means too much."),
    ("p", "For the full experience, try the CLAP / VST3 version on your computer."),
]
NOTICE_PANEL = (60, 24, 1160, 580)      # x y w h inside the 1280 x 628 tab
NOTICE_BTN = (60 + 1160 - 40 - 260, 24 + 580 - 30 - 64, 260, 64)


def wrap_text(d, text, font, width):
    words, lines, cur = text.split(), [], ""
    for w_ in words:
        t = (cur + " " + w_).strip()
        if d.textlength(t, font=font) <= width or not cur:
            cur = t
        else:
            lines.append(cur); cur = w_
    if cur:
        lines.append(cur)
    return lines


def make_notice(out_dir, sprites):
    """the full-tab notice (dimmed screen + a copper panel with the text) and its GOT IT button"""
    im = Image.new("RGBA", (SCREEN_W, 628), (6, 4, 3, 215))
    px, py, pw, ph = NOTICE_PANEL
    draw_rounded_plate(im, (px, py, px + pw, py + ph), sprites["copper_panel_tile"], offset=(31, 17), radius=12,
                       darken=0.50, border_col=(236, 190, 118, 255), accent_bar=None)
    d = ImageDraw.Draw(im)
    for rx, ry in ((px + 12, py + 12), (px + pw - 12, py + 12), (px + 12, py + ph - 12), (px + pw - 12, py + ph - 12)):
        draw_rivet(d, rx, ry, 2)
    x, y, tw = px + 40, py + 30, pw - 80
    ft = mpc_font(44, "Bold")
    draw_text_shadow(d, (x, y), NOTICE_TITLE, ft, RGB_GOLD_LT + (255,))
    y += 62
    fb, fh = mpc_font(32, "Regular"), mpc_font(32, "Bold")
    for kind, text in NOTICE_BODY:
        f = fh if kind == "h" else fb
        indent = 34 if kind == "b" else 0
        if kind == "p" and y > py + 100:
            y += 10
        for ln in wrap_text(d, text, f, tw - indent):
            if kind == "b":
                d.ellipse([x + 10, y + 13, x + 20, y + 23], fill=RGB_GOLD + (255,))
            draw_text_shadow(d, (x + indent, y), ln, f, (RGB_GOLD if kind == "h" else RGB_CREAM) + (255,))
            y += 41
    draw_text_shadow(d, (x, py + ph - 30 - 32), "Shown once on this MPC.", mpc_font(26, "Regular"), RGB_MUTED + (255,))
    if y > NOTICE_BTN[1] - 6:
        print(f"  notice: text ends at {y}, the button starts at {NOTICE_BTN[1]}", file=sys.stderr)
    im.save(os.path.join(out_dir, "notice_panel.png"), optimize=True)
    bw, bh = NOTICE_BTN[2], NOTICE_BTN[3]
    for on in (True, False):
        b = Image.new("RGBA", (bw, bh), (0, 0, 0, 0))
        db = ImageDraw.Draw(b)
        db.rounded_rectangle([0, 0, bw - 1, bh - 1], 10, fill=(150, 100, 44, 255) if on else (124, 84, 38, 250),
                             outline=(250, 214, 140, 255), width=3)
        draw_text_shadow(db, (bw // 2, bh // 2), "GOT IT", mpc_font(34, "Bold"), RGB_CREAM + (255,), anchor="mm")
        b.save(os.path.join(out_dir, f"notice_btn_{'on' if on else 'off'}.png"), optimize=True)


def make_browser_image(out_path, sprites):
    """Render the 270 x 110 px MPC Sounds Browser image (skins/browser_images/soundsmode.png)
    at 4x supersampling (1080 x 440) for razor-sharp steampunk detail and prominent ExciteBBD title."""
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    S = 4
    W, H = 270 * S, 110 * S   # 1080 x 440

    # 1. Weathered copper chassis base with warm foundry glow + deep vignette
    copper = sprites["copper_panel_tile"]
    bg = tile_image(copper, W, H, offset_x=64, offset_y=28)
    bg = ImageEnhance.Brightness(bg).enhance(0.56)
    bg = ImageEnhance.Contrast(bg).enhance(1.18)

    # Warm central lantern aura so title and brass fittings pop
    glow = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    gd.ellipse([W * 0.14, -H * 0.18, W * 0.86, H * 0.88], fill=(236, 152, 54, 78))
    gd.ellipse([W * 0.25, H * 0.02, W * 0.75, H * 0.65], fill=(255, 204, 112, 48))
    glow = glow.filter(ImageFilter.GaussianBlur(58))
    bg = Image.alpha_composite(bg, glow)

    # Edge vignette for dramatic depth
    vig = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    vd = ImageDraw.Draw(vig)
    for k in range(44):
        a = int((44 - k) * 4.2)
        vd.rectangle([k, k, W - 1 - k, H - 1 - k], outline=(8, 6, 4, a))
    bg = Image.alpha_composite(bg, vig)

    # Subtle background copper pipes anchoring the left valve & right faucet to the chassis walls
    d = ImageDraw.Draw(bg)
    draw_copper_pipe_h(d, 0, 145, 148, thickness=24)
    draw_copper_pipe_h(d, W - 95, W, 142, thickness=24)

    # 2. Bottom BBD Bucket Brigade Pipe bolted directly to the copper plate with 4-bolt floor flanges
    cy = 352
    tx0, tx1 = 84, W - 84

    # Cast drop shadow of the glass bucket pipe directly on the copper plate
    pipe_sh = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    ImageDraw.Draw(pipe_sh).rounded_rectangle([tx0, cy - 34, tx1, cy + 44], 16, fill=(0, 0, 0, 175))
    bg = Image.alpha_composite(bg, pipe_sh.filter(ImageFilter.GaussianBlur(10)))

    # Dark smoked-glass pipe interior behind buckets
    d = ImageDraw.Draw(bg)
    d.rounded_rectangle([tx0 + 20, cy - 36, tx1 - 20, cy + 36], 12,
                        fill=(10, 18, 20, 238), outline=(146, 114, 72, 225), width=3)

    # Glowing turquoise water glow inside conduit
    wg = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    ImageDraw.Draw(wg).rounded_rectangle([tx0 + 28, cy - 26, tx1 - 28, cy + 26], 10, fill=(56, 214, 226, 95))
    wg = wg.filter(ImageFilter.GaussianBlur(12))
    bg = Image.alpha_composite(bg, wg)

    # Tile an exact integer number of whole BBD bucket cells symmetrically across the conduit
    cell = sprites["bbd_bucket_cell"]
    cell_h = 68
    inner_l = tx0 + 38
    inner_r = tx1 - 38
    span = inner_r - inner_l
    n_cells = 16
    cell_w = int(round(span / n_cells)) + 1
    cell_r = cell.resize((cell_w, cell_h), Image.Resampling.LANCZOS)
    for i in range(n_cells):
        cx = inner_l + int(round(i * span / n_cells))
        bg.alpha_composite(cell_r, (cx, cy - cell_h // 2))

    # Crisp glass reflection streaks across the top & bottom rims of the bucket pipe
    gl_pipe = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    gpd = ImageDraw.Draw(gl_pipe)
    gpd.line([(inner_l, cy - 31), (inner_r, cy - 31)], fill=(230, 250, 255, 115), width=4)
    gpd.line([(inner_l, cy + 32), (inner_r, cy + 32)], fill=(186, 152, 98, 120), width=3)
    bg = Image.alpha_composite(bg, gl_pipe)

    # Heavy 4-bolt circular floor/wall flanges bolted flat to the copper plate on BOTH ends of the bucket pipe!
    def draw_pipe_floor_flange(base_im, cx_flange, cy_flange, side):
        """Draw a real cast-bronze circular 4-bolt floor flange bolted to the copper body,
        with a 90-deg brass elbow + stepped collar gripping the horizontal glass bucket pipe.
        side: -1 = left end (pipe goes right), +1 = right end (pipe goes left)."""
        fl = Image.new("RGBA", (180, 180), (0, 0, 0, 0))
        fd = ImageDraw.Draw(fl)
        fcx, fcy = 90, 90
        R = 54  # circular flange disc radius (sits flat against copper background!)

        # Outer drop shadow of circular floor flange
        fd.ellipse([fcx - R - 4, fcy - R - 2, fcx + R + 4, fcy + R + 8], fill=(0, 0, 0, 180))
        fl = fl.filter(ImageFilter.GaussianBlur(6))
        fd = ImageDraw.Draw(fl)

        # Circular cast-bronze flange plate
        fd.ellipse([fcx - R, fcy - R, fcx + R, fcy + R],
                   fill=(136, 98, 52, 255), outline=(232, 190, 120, 255), width=4)
        fd.ellipse([fcx - R + 6, fcy - R + 6, fcx + R - 6, fcy + R - 6],
                   fill=(98, 68, 34, 255), outline=(44, 28, 16, 225), width=3)
        fd.arc([fcx - R + 5, fcy - R + 5, fcx + R - 5, fcy + R - 5],
               205, 335, fill=(255, 228, 168, 175), width=3)

        # 4 UNMISTAKABLE recessed bolt/screw holes at the 4 diagonal corners (outside the elbow!)
        bd = 35
        for dx, dy in ((-bd, -bd), (bd, -bd), (-bd, bd), (bd, bd)):
            bx, by = fcx + dx, fcy + dy
            fd.ellipse([bx - 10, by - 10, bx + 10, by + 10], fill=(18, 12, 8, 250))
            fd.ellipse([bx - 7, by - 7, bx + 7, by + 7],
                       fill=(210, 166, 96, 255), outline=(52, 34, 16, 255), width=2)
            fd.line([(bx - 4, by - 2), (bx + 4, by + 2)], fill=(42, 26, 12, 245), width=2)
            fd.ellipse([bx - 4, by - 4, bx - 1, by - 1], fill=(255, 240, 194, 235))

        # Raised circular elbow boss emerging from center of floor flange
        er = 28
        fd.ellipse([fcx - er - 4, fcy - er - 4, fcx + er + 4, fcy + er + 4],
                   fill=(36, 24, 14, 220))
        fd.ellipse([fcx - er, fcy - er, fcx + er, fcy + er],
                   fill=(166, 122, 64, 255), outline=(242, 202, 134, 245), width=3)
        fd.ellipse([fcx - 16, fcy - 18, fcx + 12, fcy + 10], fill=(232, 188, 114, 145))

        # Horizontal brass pipe collar connecting elbow hub cleanly onto the glass bucket pipe!
        sl_x0 = fcx + 12 if side == -1 else fcx - 56
        sl_x1 = fcx + 56 if side == -1 else fcx - 12
        for yy in range(fcy - 38, fcy + 39):
            t = (yy - (fcy - 38)) / 76.0
            lum = max(0.32, 1.0 - abs(t - 0.28) * 1.35)
            col = (int(214 * lum), int(162 * lum), int(86 * lum), 255)
            fd.line([(sl_x0, yy), (sl_x1, yy)], fill=col)
        fd.rounded_rectangle([sl_x0, fcy - 38, sl_x1, fcy + 38], 6, outline=(48, 32, 16, 245), width=3)
        # Stepped brass lip ring where collar grips the glass tube
        lip_x = sl_x1 - 5 if side == -1 else sl_x0 + 5
        fd.line([(lip_x, fcy - 36), (lip_x, fcy + 36)], fill=(255, 234, 174, 230), width=4)

        base_im.alpha_composite(fl, (cx_flange - fcx, cy_flange - fcy))

    draw_pipe_floor_flange(bg, tx0, cy, side=-1)
    draw_pipe_floor_flange(bg, tx1, cy, side=+1)

    # 3. Left foreground: Iconic Red Spoked Gate Valve (clean clearance from title)
    v_sz = 184
    valve = sprites["valve_red"].resize((v_sz, v_sz), Image.Resampling.LANCZOS)
    v_sh = Image.new("RGBA", (v_sz + 32, v_sz + 32), (0, 0, 0, 0))
    ImageDraw.Draw(v_sh).ellipse([16, 20, v_sz + 16, v_sz + 20], fill=(0, 0, 0, 175))
    v_sh = v_sh.filter(ImageFilter.GaussianBlur(12))
    vx, vy = 26, 56
    bg.alpha_composite(v_sh, (vx - 12, vy - 8))
    bg.alpha_composite(valve, (vx, vy))

    # 4. Right foreground: Master Brass Faucet pouring shimmering translucent stream into the conduit!
    fau = sprites["out_faucet"]
    fau_f = fau.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
    fh = 176
    fw = int(round(fau_f.width * fh / fau_f.height))
    fau_r = fau_f.resize((fw, fh), Image.Resampling.LANCZOS)
    fx = W - fw - 26
    fy = 44

    # Translucent shimmering water stream emerging cleanly from underneath spout lip
    nozzle_x = fx + int(fw * 0.175)
    nozzle_y = fy + int(fh * 0.80)
    splash_y = cy - 10
    stream_glow = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    sgd = ImageDraw.Draw(stream_glow)
    sgd.polygon([
        (nozzle_x - 11, nozzle_y),
        (nozzle_x + 11, nozzle_y),
        (nozzle_x + 18, splash_y),
        (nozzle_x - 18, splash_y),
    ], fill=(54, 212, 232, 130))
    sgd.ellipse([nozzle_x - 36, splash_y - 14, nozzle_x + 36, splash_y + 16], fill=(82, 236, 248, 150))
    bg = Image.alpha_composite(bg, stream_glow.filter(ImageFilter.GaussianBlur(9)))

    stream_core = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    scd = ImageDraw.Draw(stream_core)
    # Outer liquid body (translucent aqua)
    scd.polygon([
        (nozzle_x - 9, nozzle_y),
        (nozzle_x + 9, nozzle_y),
        (nozzle_x + 13, splash_y),
        (nozzle_x - 13, splash_y),
    ], fill=(86, 226, 242, 185))
    # Bright vertical specular highlight filament
    scd.polygon([
        (nozzle_x - 4, nozzle_y + 2),
        (nozzle_x + 1, nozzle_y + 2),
        (nozzle_x + 2, splash_y - 2),
        (nozzle_x - 6, splash_y - 2),
    ], fill=(224, 252, 255, 225))
    # Tiny sparkling splash droplets around impact
    for dx, dy, dr in ((-22, -8, 4), (20, -10, 4), (-14, -18, 3), (15, -20, 3), (0, -4, 7)):
        scd.ellipse([nozzle_x + dx - dr, splash_y + dy - dr,
                     nozzle_x + dx + dr, splash_y + dy + dr], fill=(210, 250, 255, 210))
    bg = Image.alpha_composite(bg, stream_core.filter(ImageFilter.GaussianBlur(1.2)))

    # Faucet drop shadow + faucet itself (drawn over top of stream start so spout lip cleanly overlaps water!)
    f_sh = Image.new("RGBA", (fw + 24, fh + 24), (0, 0, 0, 0))
    f_sh.paste((0, 0, 0, 155), (14, 16), fau_r.getchannel("A"))
    bg.alpha_composite(f_sh.filter(ImageFilter.GaussianBlur(10)), (fx - 10, fy - 8))
    bg.alpha_composite(fau_r, (fx, fy))

    # Brass Waterwheel centered prominently on the BBD conduit (drawn on top of buckets)
    ww_sz = 128
    ww = sprites["bbd_waterwheel"].resize((ww_sz, ww_sz), Image.Resampling.LANCZOS)
    ww_sh = Image.new("RGBA", (ww_sz + 24, ww_sz + 24), (0, 0, 0, 0))
    ImageDraw.Draw(ww_sh).ellipse([12, 16, ww_sz + 12, ww_sz + 16], fill=(0, 0, 0, 180))
    bg.alpha_composite(ww_sh.filter(ImageFilter.GaussianBlur(8)), (W // 2 - ww_sz // 2 - 12, cy - ww_sz // 2 - 10))
    bg.alpha_composite(ww, (W // 2 - ww_sz // 2, cy - ww_sz // 2))

    # 5. Prominent Embossed Gold-Cream "ExciteBBD" Wordmark + Subtitle (generous clearance on both sides!)
    tb = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    ImageDraw.Draw(tb).rounded_rectangle([244, 52, 836, 260], 26, fill=(14, 10, 8, 138))
    tb = tb.filter(ImageFilter.GaussianBlur(16))
    bg = Image.alpha_composite(bg, tb)

    f_title = get_font(104, "serif")
    f_sub   = get_font(33, "sans_bold")
    title_str = "BBrigadier"
    sub_str   = "BUCKET BRIGADE SYNTH"

    tx_c = W // 2 - 2
    ty_title = 120
    ty_sub   = 222

    # Heavy cast shadow for crisp 270px legibility
    sh_txt = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    sd = ImageDraw.Draw(sh_txt)
    for ox, oy in ((0, 8), (4, 8), (-4, 8), (0, 4)):
        sd.text((tx_c + ox, ty_title + oy), title_str, font=f_title, fill=(0, 0, 0, 225), anchor="mm")
    bg = Image.alpha_composite(bg, sh_txt.filter(ImageFilter.GaussianBlur(6)))

    # Gold-to-cream vertical gradient mask for the title letters
    txt_mask = Image.new("L", (W, H), 0)
    ImageDraw.Draw(txt_mask).text((tx_c, ty_title), title_str, font=f_title, fill=255, anchor="mm")
    grad_img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    gd = ImageDraw.Draw(grad_img)
    for yy in range(50, 210):
        t = max(0.0, min(1.0, (yy - 74) / 106.0))
        if t < 0.45:
            col = lerp_rgb((255, 248, 222), (250, 210, 118), t / 0.45)
        else:
            col = lerp_rgb((250, 210, 118), (196, 134, 52), (t - 0.45) / 0.55)
        gd.line([(200, yy), (880, yy)], fill=col + (255,))
    title_layer = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    title_layer.paste(grad_img, (0, 0), txt_mask)
    bg = Image.alpha_composite(bg, title_layer)

    # Subtle bronze rule + clean subtitle
    d = ImageDraw.Draw(bg)
    d.line([(296, 196), (780, 196)], fill=(214, 166, 92, 165), width=3)
    draw_text_shadow(d, (tx_c, ty_sub), sub_str, f_sub, (244, 226, 186, 250),
                     anchor="mm", shadow=(0, 0, 0, 235))

    # 6. Outer beveled antique-brass chassis frame + corner rivets (crisp at 270x110)
    d.rounded_rectangle([6, 6, W - 7, H - 7], 18, outline=(194, 148, 86, 245), width=6)
    d.rounded_rectangle([14, 14, W - 15, H - 15], 12, outline=(42, 28, 16, 200), width=4)
    for rx, ry in ((26, 26), (W - 27, 26), (26, H - 27), (W - 27, H - 27)):
        draw_rivet(d, rx, ry, r=9)

    # Downsample 4x -> exact 270 x 110 px with LANCZOS + subtle unsharp crispness
    final = bg.convert("RGB").resize((270, 110), Image.Resampling.LANCZOS)
    final = final.filter(ImageFilter.UnsharpMask(radius=0.8, percent=70, threshold=2))
    final.save(out_path, optimize=True)


# ---------------------------------------------------------------------------
# Page definitions (100% faithful to MPC_LAYOUT.md — 26 tabs across F1..F6)
# ---------------------------------------------------------------------------
class Slot:
    """One cell in the 4x4 grid."""
    def __init__(self, param_name=None, widget="valve_uni", seg_labels=None,
                 visible_when=None, blank_hint=None):
        self.param_name = param_name      # unprefixed for lane pages; full name for globals
        self.widget = widget              # valve_uni, valve_bi, gauge_uni, gauge_bi,
                                          # fader_amber, fader_aqua, fader_heat, fader_color,
                                          # ball_toggle, radio2, radio3, radio4
        self.seg_labels = seg_labels      # optional short captions for segment buttons
        self.visible_when = visible_when  # optional (param_name, choice_index)
        self.blank_hint = blank_hint      # etched hint on blanking plate when hidden


def S(name, widget="valve_uni", seg_labels=None, visible_when=None, blank_hint=None):
    return Slot(name, widget, seg_labels, visible_when, blank_hint)

EMPTY = Slot(None)


def make_exc_rows(suffix, is_b):
    fader = "fader_amber"
    s = f" {suffix}" if suffix else ""
    slot_2_2 = S("Exciter 2", "ball_toggle") if suffix == "2" else S("Exciter 1", "ball_toggle")
    return [
        [S(f"Shape{s}", "gauge_uni"),     S(f"Tune{s}", "gauge_bi"),       S(f"Fine{s}", "gauge_bi"),   S(f"Level{s}", fader)],
        [S(f"Noise Mix{s}", fader),       S(f"Noise Rate{s}", "gauge_uni"), slot_2_2,                   S(f"Velocity{s}", "valve_uni")],
        [S(f"Warp{s}", "valve_uni"),      S(f"Sync{s}", "valve_uni"),      S(f"Fold{s}", "valve_uni"),  S(f"Delay{s}", "gauge_uni")],
        [S(f"Attack{s}", fader),          S(f"Decay{s}", fader),           S(f"Sustain{s}", fader),     S(f"Release{s}", fader)],
    ]


def make_flt_rows(sfx, is_b):
    fader = "fader_amber"
    return [
        [S(f"Cutoff {sfx}", "gauge_uni"),   S(f"Resonance {sfx}", "valve_uni"), S(f"Flt Mode {sfx}", "gauge_uni"), S(f"Flt Drive {sfx}", "valve_uni")],
        [S(f"Env Amt {sfx}", "valve_bi"),   S(f"Key Trk {sfx}", "valve_uni"),   S(f"Vel>Flt {sfx}", "valve_uni"),  S(f"Accent {sfx}", "valve_uni")],
        [S(f"F Delay {sfx}", "gauge_uni"),  EMPTY,                              EMPTY,                             EMPTY],
        [S(f"F Attack {sfx}", fader),       S(f"F Decay {sfx}", fader),         S(f"F Sustain {sfx}", fader),      S(f"F Release {sfx}", fader)],
    ]


def make_reson_rows():
    return [
        [S("Feedback", "valve_uni"), S("Fb Track", "valve_uni"), S("Res Tune", "gauge_bi"),   S("Res Fine", "gauge_bi")],
        [S("Input Cut", "gauge_uni"), S("Fb Cut", "gauge_uni"),  S("Drive", "valve_uni"),     S("Rel Damp", "gauge_uni")],
        [S("Polarity", "radio2", ["+", "-"]), S("BBD Stages", "gauge_uni"),
         S("BBD Hiss", "valve_uni"), S("Detune", "valve_uni")],
        [S("Heat", "fader_heat"), S("Color", "fader_color"), EMPTY, EMPTY],
    ]


def make_tube_rows():
    pre_tubes = ["12AX7", "12AU7", "EF86", "6SN7"]
    amp_tubes = ["6L6", "EL34", "KT88", "Edis"]
    chips = ["Juno", "3005", "1024", "HiFi"]
    return [
        [S("Pre Tube", "radio4", pre_tubes), S("Pre Drive", "gauge_uni"),  S("Amp Tube", "radio4", amp_tubes), S("Amp Drive", "gauge_uni")],
        [S("Bass", "valve_bi"),              S("Mid", "valve_bi"),         S("Treble", "valve_bi"),            S("Presence", "valve_uni")],
        [S("Sag", "valve_uni"),              S("Lane Mute", "ball_toggle"), S("Ext In", "gauge_uni"),          EMPTY],
        [S("BBD Chip", "radio4", chips),     S("BBD Stages", "gauge_uni"), S("Compander", "valve_uni"),        S("Clock Bleed", "valve_uni")],
    ]


def make_out_rows(is_b):
    fader = "fader_amber"
    return [
        [S("Dry/Wet", fader),            S("Pan", "valve_bi"),         S("Level Out", fader),       EMPTY],
        [S("Chorus Send", fader),        S("Delay Send", fader),       S("Cauldron Mix", fader),    EMPTY],
        [S("Amp Amount", "valve_uni"),   S("Amp Delay", "gauge_uni"),  S("Lane Mute", "ball_toggle"), EMPTY],
        [S("Amp Attack", fader),         S("Amp Decay", fader),        S("Amp Sustain", fader),     S("Amp Release", fader)],
    ]


def make_grain_rows():
    fader = "fader_amber"
    return [
        [S("Grain Mix", fader),         S("Grain Size", "gauge_uni"),  S("Grain Density", "gauge_uni"), S("Grain Freeze", "ball_toggle")],
        [S("Grain Spread", "valve_uni"), S("Grain Pitch", "gauge_uni"), S("Grain Position", "valve_uni"), S("Grain Scan", "valve_bi")],
        [S("Grain 2 Mix", fader),       S("Grain 2 Size", "gauge_uni"), S("Grain 2 Density", "gauge_uni"), S("Grain 2 Freeze", "ball_toggle")],
        [S("Grain 2 Spread", "valve_uni"), S("Grain 2 Pitch", "gauge_uni"), S("Grain 2 Position", "valve_uni"), S("Grain 2 Scan", "valve_bi")],
    ]


def make_lfo_rows():
    return [
        [S("LFO 1 Shape", "gauge_uni"), S("LFO 1 Rate", "gauge_uni"),
         S("LFO 1 Mode", "radio3", ["Free", "Retrig", "Sync"]),
         S("LFO 1 Div", "gauge_uni", visible_when=("LFO 1 Mode", 2), blank_hint="LFO 1 MODE = SYNC")],
        [S("LFO 2 Shape", "gauge_uni"), S("LFO 2 Rate", "gauge_uni"),
         S("LFO 2 Mode", "radio3", ["Free", "Retrig", "Sync"]),
         S("LFO 2 Div", "gauge_uni", visible_when=("LFO 2 Mode", 2), blank_hint="LFO 2 MODE = SYNC")],
        [S("LFO>Pitch", "valve_uni"), S("LFO>Fb Cut", "valve_uni"),
         S("Env>Pitch", "valve_bi"),  S("Pressure Ramp", "gauge_uni")],
        [EMPTY, EMPTY, EMPTY, EMPTY],
    ]


def make_mtx_rows(start_slot):
    rows = []
    for k in range(4):
        n = start_slot + k
        rows.append([
            S(f"Mod {n} Source", "gauge_uni"),
            S(f"Mod {n} Target", "gauge_uni"),
            S(f"Mod {n} Depth", "valve_bi"),
            EMPTY,
        ])
    return rows


def make_voice_rows(is_b=False):
    row4 = (
        [S("Analog", "valve_uni"), S("@A Lane Mute", "ball_toggle"), S("@B Lane Mute", "ball_toggle"), S("@Master", "fader_amber")]
        if is_b else
        [S("Analog", "valve_uni"), S("@Lane Mode", "radio3", ["Layer", "Split", "Channel"]), S("@Split Key", "gauge_uni"), S("@Overlap", "gauge_uni")]
    )
    return [
        [S("Voices", "gauge_uni"), S("Unison", "gauge_uni"), S("Uni Detune", "valve_uni"), S("Uni Width", "valve_uni")],
        [S("Assign", "radio2", ["Rotate", "Reset"]), S("Steal", "radio2", ["Chirp", "Clean"]),
         S("Keep Low", "ball_toggle"), S("Legato", "ball_toggle")],
        [S("Glide", "gauge_uni"), S("Bend Range", "gauge_uni"), S("Spread", "valve_uni"),
         S("Spread By", "radio2", ["Key", "Voice"])],
        row4,
    ]


def make_chorus_rows():
    chips = ["Juno", "3005", "1024", "HiFi"]
    return [
        [S("Chorus On", "ball_toggle"), S("Chorus Rate", "gauge_uni"), S("Chorus Depth", "valve_uni"), S("Chorus Time", "gauge_uni")],
        [S("Chorus Fb", "valve_uni"),   S("Chorus Return", "fader_amber"), S("Chorus>Delay", "fader_amber"), EMPTY],
        [S("Chorus Low Cut", "gauge_uni"), S("Chorus High Cut", "gauge_uni"), EMPTY, EMPTY],
        [S("Chorus Chip", "radio4", chips), S("Chorus Stages", "gauge_uni"), S("Chorus Compander", "valve_uni"), S("Chorus Bleed", "valve_uni")],
    ]


def make_delay_rows():
    chips = ["Juno", "3005", "1024", "HiFi"]
    return [
        [S("Delay On", "ball_toggle"), S("Delay Sync", "radio2", ["Free", "Sync"]),
         S("Delay Time", "gauge_uni", visible_when=("Delay Sync", 0), blank_hint="DELAY SYNC = FREE"),
         S("Delay Div", "gauge_uni", visible_when=("Delay Sync", 1), blank_hint="DELAY SYNC = SYNC")],
        [S("Delay Fb", "valve_uni"), S("Delay Tone", "gauge_uni"), S("Delay Wow", "valve_uni"), S("Ping-Pong", "ball_toggle")],
        [S("Delay Return", "fader_amber"), S("Delay Low Cut", "gauge_uni"), S("Delay High Cut", "gauge_uni"), EMPTY],
        [S("Delay Chip", "radio4", chips), S("Delay Stages", "gauge_uni"), S("Delay Compander", "valve_uni"), S("Delay Bleed", "valve_uni")],
    ]


def make_dlymode_rows():
    return [
        [S("Delay Mode", "radio4", ["Echo", "M-Tap", "Ramp", "Slap"]),
         S("Tap Pattern", "radio4", ["3011", "Even", "Dot", "Trip"], visible_when=("Delay Mode", 1), blank_hint="MODE = MULTI-TAP"),
         S("Tap Spread", "valve_uni", visible_when=("Delay Mode", 1), blank_hint="MODE = MULTI-TAP"),
         S("Pitch Ramp", "gauge_bi", visible_when=("Delay Mode", 2), blank_hint="MODE = PITCH RAMP")],
        [S("Slap Time", "gauge_uni", visible_when=("Delay Mode", 3), blank_hint="MODE = SLAP"),
         S("Delay Swell", "valve_uni"), S("Delay Duck", "valve_uni"), S("Duck Release", "gauge_uni")],
        [EMPTY, EMPTY, EMPTY, EMPTY],
        [EMPTY, EMPTY, EMPTY, EMPTY],
    ]


def make_cauldron_rows():
    return [
        [S("Cauldron On", "ball_toggle"), S("Flame", "valve_uni"),            S("Lid", "ball_toggle"),          S("Cauldron Return", "fader_amber")],
        [S("Pot Depth", "gauge_uni"),     S("Bubble Size", "gauge_uni"),      S("Intensity", "gauge_uni"),      S("Softness", "valve_uni")],
        [S("Bubble Pitch", "valve_uni"),  S("Bubble Spread", "valve_uni"),    S("BBD Colour", "valve_uni"),     S("Cauldron>Chorus", "fader_amber")],
        [S("Cauldron>Delay", "fader_amber"), S("Chorus>Cauldron", "fader_amber"), S("Delay>Cauldron", "fader_amber"), EMPTY],
    ]


def make_ca_harm_rows():
    return [
        [S("Harmony Mode", "gauge_uni"),  S("Harmony", "valve_uni"),          S("Motion", "gauge_uni"),         S("BBD Colour", "valve_uni")],
        [S("Voice 1", "gauge_bi"),        S("Voice 2", "gauge_bi"),           S("Voice 3", "gauge_bi"),         EMPTY],
        [EMPTY, EMPTY, EMPTY, EMPTY],
        [EMPTY, EMPTY, EMPTY, EMPTY],
    ]


def make_master_rows():
    return [
        [S("Reverb On", "ball_toggle"),   S("Reverb Engine", "radio3", ["Cloud", "Plate", "Hall"]),
         S("Reverb Size", "gauge_uni"),   S("Reverb Amount", "valve_uni")],
        [S("Reverb Decay", "valve_uni"),  S("Reverb Tone", "valve_uni"),      EMPTY,                            EMPTY],
        [S("Reverb Pre-Delay", "gauge_uni"), S("Master", "fader_amber"),      EMPTY,                            EMPTY],
        [S("XY X", "valve_uni"),          S("XY Y", "valve_uni"),             EMPTY,                            EMPTY],
    ]


XY_PAD_BOX = (796, 262, 316, 316)  # (x, y, w, h) native touch XYPad inside right half of MASTER page!


class PageSpec:
    def __init__(self, fn_idx, sub_idx, tab_name, slug, lane, title, subtitle, rows, artwork=None):
        self.fn_idx = fn_idx        # 0..5
        self.sub_idx = sub_idx      # 0..n
        self.tab_name = tab_name    # <= 8 chars
        self.slug = slug
        self.lane = lane            # "A", "B", or "GLOBAL"
        self.title = title
        self.subtitle = subtitle
        self.rows = rows            # 4x4 list of Slot
        self.artwork = artwork      # optional decoration tag


def build_old_pages():
    """the v1.0 32-tab plan: no longer built, read only for its widget per control (tools/mpc_grid_mockup.py)"""
    pages = [
        # F1 EXCITE (fnKeyIndex 0)
        PageSpec(0, 0, "A EXC1",   "a_exc1",   "A", "EXCITER 1",        "OSCILLATOR · NOISE · SHAPER · ENVELOPE",   make_exc_rows("", False)),
        PageSpec(0, 1, "A EXC2",   "a_exc2",   "A", "EXCITER 2",        "SECONDARY OSCILLATOR · NOISE · ENVELOPE",  make_exc_rows("2", False)),
        PageSpec(0, 2, "A GRAIN",  "a_grain",  "A", "EXCITER GRAIN",    "EXCITER 1 & 2 GRANULAR STAGE · FREEZE",    make_grain_rows()),
        PageSpec(0, 3, "B EXC1",   "b_exc1",   "B", "EXCITER 1",        "OSCILLATOR · NOISE · SHAPER · ENVELOPE",   make_exc_rows("", True)),
        PageSpec(0, 4, "B EXC2",   "b_exc2",   "B", "EXCITER 2",        "SECONDARY OSCILLATOR · NOISE · ENVELOPE",  make_exc_rows("2", True)),
        PageSpec(0, 5, "B GRAIN",  "b_grain",  "B", "EXCITER GRAIN",    "EXCITER 1 & 2 GRANULAR STAGE · FREEZE",    make_grain_rows()),
        # F2 FILTER (fnKeyIndex 1)
        PageSpec(1, 0, "A FLT1",   "a_flt1",   "A", "EXCITER 1 FILTER", "STATE-VARIABLE LP / BP / HP · ENVELOPE",   make_flt_rows("1", False),   "flt"),
        PageSpec(1, 1, "A FLT2",   "a_flt2",   "A", "EXCITER 2 FILTER", "STATE-VARIABLE LP / BP / HP · ENVELOPE",   make_flt_rows("2", False),   "flt"),
        PageSpec(1, 2, "A OUTF",   "a_outf",   "A", "OUTPUT FILTER",    "POST-RESONATOR FILTER · ENVELOPE",         make_flt_rows("Out", False), "flt"),
        PageSpec(1, 3, "B FLT1",   "b_flt1",   "B", "EXCITER 1 FILTER", "STATE-VARIABLE LP / BP / HP · ENVELOPE",   make_flt_rows("1", True),    "flt"),
        PageSpec(1, 4, "B FLT2",   "b_flt2",   "B", "EXCITER 2 FILTER", "STATE-VARIABLE LP / BP / HP · ENVELOPE",   make_flt_rows("2", True),    "flt"),
        PageSpec(1, 5, "B OUTF",   "b_outf",   "B", "OUTPUT FILTER",    "POST-RESONATOR FILTER · ENVELOPE",         make_flt_rows("Out", True),  "flt"),
        # F3 RESON (fnKeyIndex 2) — signal flow: RESON -> TUBE & BBD CHIP -> OUT
        PageSpec(2, 0, "A RESON",  "a_reson",  "A", "BBD RESONATOR",    "BUCKET BRIGADE LOOP · DAMPING · BLENDER",  make_reson_rows(),           "reson"),
        PageSpec(2, 1, "A TUBE",   "a_tube",   "A", "TUBE AMP & CHIP",  "CASCADED PREAMP · EQ · POWER AMP · SILICON", make_tube_rows(),          "tube"),
        PageSpec(2, 2, "A OUT",    "a_out",    "A", "LANE OUTPUT",      "MIX · FX SENDS · OUTPUT AMP ENVELOPE",     make_out_rows(False),        "out"),
        PageSpec(2, 3, "B RESON",  "b_reson",  "B", "BBD RESONATOR",    "BUCKET BRIGADE LOOP · DAMPING · BLENDER",  make_reson_rows(),           "reson"),
        PageSpec(2, 4, "B TUBE",   "b_tube",   "B", "TUBE AMP & CHIP",  "CASCADED PREAMP · EQ · POWER AMP · SILICON", make_tube_rows(),          "tube"),
        PageSpec(2, 5, "B OUT",    "b_out",    "B", "LANE OUTPUT",      "MIX · FX SENDS · OUTPUT AMP ENVELOPE",     make_out_rows(True),         "out"),
        # F4 MOD (fnKeyIndex 3)
        PageSpec(3, 0, "A LFO",    "a_lfo",    "A", "LFO & DIRECT MOD", "DUAL LFOS · PITCH / FILTER · AFTERTOUCH",  make_lfo_rows(),             "lfo"),
        PageSpec(3, 1, "A MTX1",   "a_mtx1",   "A", "MOD MATRIX 1-4",   "SOURCE  >  TARGET  x  DEPTH ROUTING",      make_mtx_rows(1),            "mtx1"),
        PageSpec(3, 2, "A MTX2",   "a_mtx2",   "A", "MOD MATRIX 5-8",   "SOURCE  >  TARGET  x  DEPTH ROUTING",      make_mtx_rows(5),            "mtx2"),
        PageSpec(3, 3, "B LFO",    "b_lfo",    "B", "LFO & DIRECT MOD", "DUAL LFOS · PITCH / FILTER · AFTERTOUCH",  make_lfo_rows(),             "lfo"),
        PageSpec(3, 4, "B MTX1",   "b_mtx1",   "B", "MOD MATRIX 1-4",   "SOURCE  >  TARGET  x  DEPTH ROUTING",      make_mtx_rows(1),            "mtx1"),
        PageSpec(3, 5, "B MTX2",   "b_mtx2",   "B", "MOD MATRIX 5-8",   "SOURCE  >  TARGET  x  DEPTH ROUTING",      make_mtx_rows(5),            "mtx2"),
        # F5 VOICE (fnKeyIndex 4) — 16 voices per lane + dual-lane routing & quick mute
        PageSpec(4, 0, "A VOICE",  "a_voice",  "A", "VOICE & LANES",    "16-VOICE POLY · UNISON · LAYER / SPLIT / CH", make_voice_rows(False)),
        PageSpec(4, 1, "B VOICE",  "b_voice",  "B", "VOICE & MUTE",     "16-VOICE POLY · UNISON · LANE MUTE · MASTER", make_voice_rows(True)),
        # F6 FX (fnKeyIndex 5)
        PageSpec(5, 0, "CHORUS",   "chorus",   "GLOBAL", "BBD CHORUS",       "GLOBAL BUCKET-BRIGADE MODULATED CHORUS", make_chorus_rows(),         "chorus"),
        PageSpec(5, 1, "DELAY",    "delay",    "GLOBAL", "BBD DELAY",        "GLOBAL BUCKET-BRIGADE ECHO · TONE · WOW", make_delay_rows(),         "delay"),
        PageSpec(5, 2, "DLY MODE", "dly_mode", "GLOBAL", "DELAY MODES",      "ECHO · MULTI-TAP · PITCH RAMP · SLAPBACK", make_dlymode_rows(),     "dlymode"),
        PageSpec(5, 3, "CAULDRON", "cauldron", "GLOBAL", "THE CAULDRON",     "GRANULAR BBD INSERT · BOIL · SENDS/RET",   make_cauldron_rows(),      "cauldron"),
        PageSpec(5, 4, "CA HARM",  "ca_harm",  "GLOBAL", "CAULDRON HARMONY", "3-VOICE BBD PITCH SHIFTERS · MOTION",      make_ca_harm_rows(),       "ca_harm"),
        PageSpec(5, 5, "MASTER",   "master",   "GLOBAL", "MASTER FX & XY",   "MASTER REVERB · TOUCH XY MORPH PAD",       make_master_rows(),        "master"),
    ]
    return pages


# ---------------------------------------------------------------------------
# THE PLAN (draft 3, Eugene 2026-12-15): tools/mpc_grid_mockup.py plan() - the old 4 x 4 grid in the desktop's order.
# A MORE tab has pages: its slots show through IndexedEnabling on a lane / global page param (UI state only).
# ---------------------------------------------------------------------------
PAGE_PARAM = {"EXCITE": "Exc More Page", "OUTPUT": "Out More Page", "MOD": "Routing Page", "FX": "FX More Page"}
TAB_PREFIX = {"EXCITE": "EXC ", "RESON": "RESON ", "OUTPUT": "OUTPUT ", "MOD": "MOD "}


def build_all_pages(params_by_name):
    import mpc_grid_mockup as G
    tabs, pgs = G.resolve(params_by_name)
    out = []
    for ti, (fn, sub, lane, title, subtitle, pages, art) in enumerate(tabs):
        layers = [p for p in pgs if p.tab_index == ti]
        first = layers[0]
        name = sub if ("MORE" in sub or fn not in TAB_PREFIX) else TAB_PREFIX[fn] + sub
        spec = PageSpec(first.fn_idx, first.sub_idx, name[:8] if len(name) > 8 else name, f"t{ti}", lane, title, subtitle,
                        first.rows, "master" if art == "master" else None)
        spec.layers = [l.rows for l in layers]
        spec.page_names = first.page_names
        spec.page_param = None
        if len(layers) > 1:
            spec.page_param = PAGE_PARAM[fn]
            for k, rows in enumerate(spec.layers):
                for row in rows:
                    for sl in row:
                        if sl.param_name is not None:
                            sl.visible_when = (spec.page_param, k)
        add_shared_slots(spec, params_by_name)
        out.append(spec)
    return out


# One slot, two parameters, picked by a mode switch: (tab, shown param, (switch, its value), other param, (switch, value)).
# The first is the tab's first layer, so it holds the Q-Link (Eugene 2026-12-15: Delay Sync is on by default and then
# the delay follows Div; Time did nothing).
SHARED_SLOTS = [("BBD FX", "Delay Div", ("Delay Sync", 1), "Delay Time", ("Delay Sync", 0))]


def add_shared_slots(spec, params_by_name):
    import copy
    for tab, first, w1, other, w2 in SHARED_SLOTS:
        if spec.tab_name != tab:
            continue
        for r, row in enumerate(spec.layers[0]):
            for c, sl in enumerate(row):
                if sl.param_name not in (first, other):
                    continue
                a = copy.copy(sl); a.param_name, a.full, a.label, a.widget = first, first, first, "gauge_uni"
                b = copy.copy(sl); b.param_name, b.full, b.label, b.widget = other, other, other, "gauge_uni"
                a.visible_when, b.visible_when = w1, w2
                row[c] = a
                extra = [[EMPTY] * 4 for _ in range(4)]
                extra[r][c] = b
                spec.layers.append(extra)
                spec.rows = spec.layers[0]


def layer_pages(pages):
    """one pseudo page per layer (MORE tabs have several), for code that walks page.rows"""
    import copy
    res = []
    for pg in pages:
        for rows in getattr(pg, "layers", [pg.rows]):
            q = copy.copy(pg)
            q.rows = rows
            res.append(q)
    return res


def resolve_param_name(page, raw_name):
    if raw_name is None:
        return None
    if raw_name.startswith("@"):
        return raw_name[1:]
    if page.lane in ("A", "B"):
        return f"{page.lane} {raw_name}"
    return raw_name


# ---------------------------------------------------------------------------
# Decorative Steampunk Artwork Panels (baked cleanly into empty page areas)
# ---------------------------------------------------------------------------
def draw_bbd_conduit_banner(base, sprites, box, label_text="BUCKET BRIGADE CONDUIT"):
    x0, y0, x1, y1 = box
    w, h = x1 - x0, y1 - y0
    draw_rounded_plate(base, box, sprites["copper_panel_tile2"], offset=(x0, y0),
                       darken=0.52, border_col=(168, 126, 72, 230))
    d = ImageDraw.Draw(base)
    # Recessed dark pipe trough
    ty = y0 + h // 2 + 6
    draw_readout_well(d, (x0 + 18, ty - 26, x1 - 18, ty + 26), radius=10)

    # Tile bucket cells across trough between left/right floor flanges
    cell = sprites["bbd_bucket_cell"]
    cell_h = 36
    cell_w = max(24, int(round(cell.width * cell_h / cell.height)))
    cell_r = cell.resize((cell_w, cell_h), Image.Resampling.LANCZOS)

    col_l = sprites["bbd_collar_l"]
    col_r = sprites["bbd_collar_r"]
    ch = 44
    cl_w = int(round(col_l.width * ch / col_l.height))
    cr_w = int(round(col_r.width * ch / col_r.height))
    col_lr = col_l.resize((cl_w, ch), Image.Resampling.LANCZOS)
    col_rr = col_r.resize((cr_w, ch), Image.Resampling.LANCZOS)

    inner_l = x0 + 26 + cl_w - 6
    inner_r = x1 - 26 - cr_w + 6
    cx = inner_l
    while cx < inner_r:
        crop_w = min(cell_w, inner_r - cx)
        piece = cell_r.crop((0, 0, crop_w, cell_h)) if crop_w < cell_w else cell_r
        base.alpha_composite(piece, (cx, ty - cell_h // 2))
        cx += cell_w - 2

    # 4-bolt floor flanges capping left & right ends
    base.alpha_composite(col_lr, (x0 + 22, ty - ch // 2))
    base.alpha_composite(col_rr, (x1 - 22 - cr_w, ty - ch // 2))

    # Centered rotating brass waterwheel medallion
    ww = sprites["bbd_waterwheel"].resize((54, 54), Image.Resampling.LANCZOS)
    base.alpha_composite(ww, (x0 + w // 2 - 27, ty - 27))

    # Engraved top brass caption
    d = ImageDraw.Draw(base)
    draw_text_shadow(d, (x0 + w // 2, y0 + 15), label_text, get_font(12, "serif"),
                     RGB_GOLD_LT + (235,), anchor="mm")


def draw_info_plaque(base, copper_tile, box, title, lines, accent=RGB_BRONZE_LT):
    x0, y0, x1, y1 = box
    draw_rounded_plate(base, box, copper_tile, offset=(x0 + 17, y0 + 11),
                       darken=0.48, border_col=(156, 118, 68, 220), accent_bar=None)
    d = ImageDraw.Draw(base)
    draw_text_shadow(d, (x0 + 20, y0 + 16), title, get_font(14, "serif"), RGB_GOLD_LT + (245,))
    d.line([(x0 + 20, y0 + 36), (x1 - 20, y0 + 36)], fill=(176, 134, 78, 120), width=1)
    yy = y0 + 44
    f_lbl = get_font(13, "sans_bold")
    f_txt = get_font(13, "sans")
    line_h = min(24, max(18, (y1 - yy - 12) // max(1, len(lines))))
    for head, body in lines:
        if head:
            draw_text_shadow(d, (x0 + 20, yy), head, f_lbl, RGB_BRONZE_LT + (255,))
            hw = int(d.textlength(head + "  ", font=f_lbl))
            draw_text_shadow(d, (x0 + 20 + hw, yy), body, f_txt, RGB_PARCHMENT + (235,))
        else:
            draw_text_shadow(d, (x0 + 20, yy), body, f_txt, RGB_PARCHMENT + (235,))
        yy += line_h


def draw_page_artwork(base, page, sprites, lane_accent):
    d = ImageDraw.Draw(base)
    copper2 = sprites["copper_panel_tile2"]

    if page.artwork == "reson":
        # Row 3 cols 2-3: BBD Bucket Conduit + Waterwheel
        box = (SLOT_X[2], SLOT_Y[3], SLOT_X[3] + SLOT_W, SLOT_Y[3] + SLOT_H)
        draw_bbd_conduit_banner(base, sprites, box, "BUCKET BRIGADE DEVICE")

    elif page.artwork == "out":
        # Row 0 col 3: Master Brass Output Faucet plaque
        box0 = (SLOT_X[3], SLOT_Y[0], SLOT_X[3] + SLOT_W, SLOT_Y[0] + SLOT_H)
        draw_rounded_plate(base, box0, copper2, offset=(100, 20), darken=0.48,
                           border_col=(168, 126, 72, 225), accent_bar=None)
        fau = sprites["out_faucet"]
        fh = 76
        fw = int(round(fau.width * fh / fau.height))
        fau_r = fau.resize((fw, fh), Image.Resampling.LANCZOS)
        base.alpha_composite(fau_r, (box0[0] + 18, box0[1] + 22))
        d = ImageDraw.Draw(base)
        tx = box0[0] + 28 + fw
        draw_text_shadow(d, (tx, box0[1] + 26), f"LANE {page.lane} OUT", get_font(15, "serif"), RGB_GOLD_LT + (245,))
        draw_text_shadow(d, (tx, box0[1] + 50), "Dry/Wet blends Exciter", get_font(12, "sans"), RGB_PARCHMENT + (220,))
        draw_text_shadow(d, (tx, box0[1] + 68), "and BBD Resonator", get_font(12, "sans"), RGB_PARCHMENT + (220,))
        draw_text_shadow(d, (tx, box0[1] + 86), "into Main + FX Bus", get_font(12, "sans"), RGB_MUTED + (220,))

        # Row 1 col 3: Compact FX Send Pipe Routing plaque (fits cleanly beside Chorus/Delay/Cauldron Mix!)
        box1 = (SLOT_X[3], SLOT_Y[1], SLOT_X[3] + SLOT_W, SLOT_Y[1] + SLOT_H)
        draw_info_plaque(base, copper2, box1, "FX BUS PIPING", [
            ("FX TAB :", "Chorus · Delay · Cauldron"),
            ("AMP    :", "Amount 0% = off, 100% = full"),
        ], accent=lane_accent)

    elif page.artwork == "flt":
        box = (SLOT_X[1], SLOT_Y[2], SLOT_X[3] + SLOT_W, SLOT_Y[2] + SLOT_H)
        draw_info_plaque(base, copper2, box, "STATE-VARIABLE FILTER & ENVELOPE", [
            ("FLT MODE  :", "Continuous morph  0% Lowpass  >  50% Bandpass  >  100% Highpass"),
            ("ENV AMT   :", "Bipolar envelope depth (-100% inverted to +100% positive) driven by Row 4 ADSR"),
            ("F DELAY   :", "Pre-delay before the Filter Envelope attacks (Row 4)"),
        ], accent=lane_accent)

    elif page.artwork == "lfo":
        box = (SLOT_X[0], SLOT_Y[3], SLOT_X[3] + SLOT_W, SLOT_Y[3] + SLOT_H)
        draw_info_plaque(base, copper2, box, "MODULATION ARCHITECTURE  ·  DUAL LFOS · DIRECT ROUTES · MOD MATRIX", [
            ("LFO 1 / LFO 2 :", "Independent modulators (Free, Key Retrig, or Tempo Sync with musical Divisions)"),
            ("DIRECT ROUTES :", "Row 3 patches LFO 1 > Pitch / Fb Cut, Env > Pitch, and Aftertouch Pressure Ramp"),
            ("MOD MATRIX    :", "Tap MOD tab again for MTX1 (Slots 1-4) & MTX2 (Slots 5-8) - route any source to any lane param"),
        ], accent=lane_accent)

    elif page.artwork in ("mtx1", "mtx2"):
        start = 1 if page.artwork == "mtx1" else 5
        for r in range(4):
            n = start + r
            box = (SLOT_X[3], SLOT_Y[r], SLOT_X[3] + SLOT_W, SLOT_Y[r] + SLOT_H)
            draw_rounded_plate(base, box, copper2, offset=(r * 41, 70), darken=0.46,
                               border_col=(154, 114, 66, 215), accent_bar=None)
            d = ImageDraw.Draw(base)
            draw_text_shadow(d, (box[0] + 22, box[1] + 22), f"MOD SLOT {n:02d}",
                             get_font(18, "serif"), RGB_GOLD_LT + (245,))
            draw_text_shadow(d, (box[0] + 22, box[1] + 50), "SOURCE  >  TARGET  x  DEPTH",
                             get_font(12, "sans_bold"), RGB_BRONZE_LT + (235,))
            draw_text_shadow(d, (box[0] + 22, box[1] + 74), "Double-tap or turn Q-Link knob",
                             get_font(12, "sans"), RGB_MUTED + (225,))
            draw_text_shadow(d, (box[0] + 22, box[1] + 90), "to pick target & bipolar depth",
                             get_font(12, "sans"), RGB_MUTED + (225,))

    elif page.artwork == "voice":
        box = (SLOT_X[1], SLOT_Y[3], SLOT_X[3] + SLOT_W, SLOT_Y[3] + SLOT_H)
        draw_info_plaque(base, copper2, box, "VOICE ALLOCATION & ANALOG COMPONENT TOLERANCE", [
            ("VOICES / UNISON :", "Up to 8 polyphonic voices per lane; Unison stacks detuned stereo voices"),
            ("STEAL / KEEP LOW:", "Chirp re-excites stolen BBD lines cleanly; Keep Low protects bass fundamentals"),
            ("ANALOG          :", "Adds subtle per-voice BBD clock, cutoff, and pitch component tolerances"),
        ], accent=lane_accent)

    elif page.artwork == "lanes":
        # Full dual-lane schematic across Rows 1-3!
        box_top = (SLOT_X[0], SLOT_Y[1], SLOT_X[3] + SLOT_W, SLOT_Y[2] + SLOT_H)
        draw_rounded_plate(base, box_top, copper2, offset=(30, 50), darken=0.46,
                           border_col=(172, 130, 76, 230), accent_bar=None)
        d = ImageDraw.Draw(base)
        draw_text_shadow(d, (box_top[0] + 24, box_top[1] + 18),
                         "DUAL-LANE SIGNAL FLOW  &  KEYBOARD MAPPING",
                         get_font(16, "serif"), RGB_GOLD_LT + (250,))
        d.line([(box_top[0] + 24, box_top[1] + 42), (box_top[2] - 24, box_top[1] + 42)],
               fill=(176, 134, 78, 130), width=1)

        # Draw mini schematic boxes: LANE A & LANE B -> FX -> MASTER
        la_box = (box_top[0] + 30, box_top[1] + 62, box_top[0] + 350, box_top[1] + 132)
        lb_box = (box_top[0] + 30, box_top[1] + 156, box_top[0] + 350, box_top[1] + 226)
        fx_box = (box_top[0] + 430, box_top[1] + 104, box_top[0] + 790, box_top[1] + 184)
        ms_box = (box_top[0] + 870, box_top[1] + 104, box_top[2] - 30, box_top[1] + 184)

        draw_copper_pipe_h(d, la_box[2] - 2, fx_box[0] + 2, (la_box[1] + la_box[3]) // 2 + 12, 8)
        draw_copper_pipe_h(d, lb_box[2] - 2, fx_box[0] + 2, (lb_box[1] + lb_box[3]) // 2 - 12, 8)
        draw_copper_pipe_h(d, fx_box[2] - 2, ms_box[0] + 2, (fx_box[1] + fx_box[3]) // 2, 10)

        for bx, title, sub in (
            (la_box, "LANE A",         "Exc 1/2 > Flt > BBD Reson > Out"),
            (lb_box, "LANE B",         "Independent 8-Voice Mirror"),
            (fx_box, "GLOBAL BBD FX",  "Shared Chorus + Multi-Mode Delay"),
            (ms_box, "MASTER OUTPUT",  "Stereo Sum + Master Reverb / XY"),
        ):
            draw_rounded_plate(base, bx, sprites["copper_panel_tile"], offset=(bx[0], bx[1]),
                               darken=0.58, border_col=(182, 138, 80, 235), accent_bar=None)
            d = ImageDraw.Draw(base)
            draw_text_shadow(d, (bx[0] + 18, bx[1] + 16), title, get_font(14, "serif"), RGB_GOLD_LT + (255,))
            draw_text_shadow(d, (bx[0] + 18, bx[1] + 40), sub, get_font(12, "sans"), RGB_PARCHMENT + (235,))

        box_bot = (SLOT_X[0], SLOT_Y[3], SLOT_X[3] + SLOT_W, SLOT_Y[3] + SLOT_H)
        draw_info_plaque(base, copper2, box_bot, "LANE MODE REFERENCE", [
            ("LAYER   :", "Both Lane A and Lane B play every incoming MIDI note simultaneously"),
            ("SPLIT   :", "Notes below Split Key trigger Lane A; Split Key and above trigger Lane B (Overlap adds crossfade zone)"),
            ("CHANNEL :", "MIDI Channel 1 plays Lane A, MIDI Channel 2 plays Lane B (for dual-track sequencing)"),
        ], accent=RGB_COPPER)

    elif page.artwork == "tube":
        box = (SLOT_X[3], SLOT_Y[2], SLOT_X[3] + SLOT_W, SLOT_Y[2] + SLOT_H)
        draw_info_plaque(base, copper2, box, "TUBE & BBD SILICON", [
            ("PRE/AMP :", "2x ADAA + Edison bulb"),
            ("ROW 4   :", "Chip · Stages · NE570"),
        ], accent=lane_accent)

    elif page.artwork == "chorus":
        box = (SLOT_X[2], SLOT_Y[2], SLOT_X[3] + SLOT_W, SLOT_Y[2] + SLOT_H)
        draw_bbd_conduit_banner(base, sprites, box, "BBD STEREO CHORUS")

    elif page.artwork == "delay":
        box = (SLOT_X[3], SLOT_Y[2], SLOT_X[3] + SLOT_W, SLOT_Y[2] + SLOT_H)
        draw_info_plaque(base, copper2, box, "BBD DELAY LINE", [
            ("ROW 4 :", "Silicon chip · Stages · Bleed"),
            ("MODES :", "Tap FX again for DLY MODE"),
        ], accent=RGB_COPPER)

    elif page.artwork == "dlymode":
        box = (SLOT_X[0], SLOT_Y[2], SLOT_X[3] + SLOT_W, SLOT_Y[3] + SLOT_H)
        draw_info_plaque(base, copper2, box, "BBD DELAY MODES  ·  MODE-SPECIFIC CONTROLS AUTO-REVEAL ABOVE", [
            ("ECHO (CLASSIC) :", "Classic dual BBD delay line with tempo sync, feedback tone, wow & ping-pong (on DELAY tab)"),
            ("MULTI-TAP      :", "MN3011-style 4-tap bucket brigade with selectable Tap Pattern (3011 / Even / Dotted / Triplet) & Tap Spread"),
            ("PITCH RAMP     :", "Harmonic pitch-shifting BBD feedback spiral controlled by Pitch Ramp (-12 to +12 semitones)"),
            ("SLAPBACK       :", "Tight analog tape/BBD single-repeat slapback controlled by Slap Time (15–160 ms)"),
            ("SWELL / DUCK   :", "Delay Swell blooms echo tails smoothly; Delay Duck & Release pull echoes back while notes play"),
        ], accent=RGB_COPPER)

    elif page.artwork == "cauldron":
        # Compact Cauldron mini vessel emblem + LID function guide in Row 3 Col 3
        box_pot = (SLOT_X[3], SLOT_Y[3], SLOT_X[3] + SLOT_W, SLOT_Y[3] + SLOT_H)
        draw_rounded_plate(base, box_pot, copper2, offset=(60, 40), darken=0.46,
                           border_col=(172, 130, 76, 230), accent_bar=None)
        cage = sprites.get("cauldron_cage")
        if cage is not None:
            ch = 92
            cw = int(round(cage.width * ch / cage.height))
            ox = box_pot[0] + 12
            oy = box_pot[1] + (SLOT_H - ch) // 2 + 2
            base.alpha_composite(cage.resize((cw, ch), Image.Resampling.LANCZOS), (ox, oy))
            d = ImageDraw.Draw(base)
            tx = ox + cw + 10
            draw_text_shadow(d, (tx, box_pot[1] + 20), "CAULDRON LID", get_font(14, "serif"), RGB_GOLD_LT + (245,))
            draw_text_shadow(d, (tx, box_pot[1] + 44), "On = Clamps lid shut", get_font(12, "sans_bold"), RGB_BRONZE_LT + (245,))
            draw_text_shadow(d, (tx, box_pot[1] + 64), "Freezes the brew &", get_font(12, "sans"), RGB_PARCHMENT + (230,))
            draw_text_shadow(d, (tx, box_pot[1] + 82), "holds grain buffer", get_font(12, "sans"), RGB_PARCHMENT + (230,))

    elif page.artwork == "ca_harm":
        # Full Glass-Bronze Cauldron + Harmony guide across Rows 2-3!
        box_pot = (SLOT_X[0], SLOT_Y[2], SLOT_X[3] + SLOT_W, SLOT_Y[3] + SLOT_H)
        draw_rounded_plate(base, box_pot, copper2, offset=(60, 40), darken=0.46,
                           border_col=(172, 130, 76, 230), accent_bar=None)
        cage = sprites.get("cauldron_cage")
        lid  = sprites.get("cauldron_lid")
        vr   = sprites.get("valve_red")
        if cage is not None:
            ch = 216
            cw = int(round(cage.width * ch / cage.height))
            ox = box_pot[0] + 36
            oy = box_pot[1] + (box_pot[3] - box_pot[1] - ch) // 2 + 6
            cx_p, cy_p = ox + cw // 2, oy + int(ch * 0.47)
            gl = Image.new("RGBA", base.size, (0, 0, 0, 0))
            gd = ImageDraw.Draw(gl)
            gd.ellipse([cx_p - 34, cy_p + 44, cx_p + 34, cy_p + 82], fill=(255, 132, 26, 200))
            gd.ellipse([cx_p - 18, cy_p + 52, cx_p + 18, cy_p + 76], fill=(255, 226, 98, 225))
            base.alpha_composite(gl.filter(ImageFilter.GaussianBlur(7)))
            lq = Image.new("RGBA", base.size, (0, 0, 0, 0))
            ld = ImageDraw.Draw(lq)
            ld.chord([cx_p - 60, cy_p - 54, cx_p + 60, cy_p + 54], 16, 164, fill=(52, 202, 210, 185))
            ld.ellipse([cx_p - 52, cy_p - 2, cx_p + 52, cy_p + 18], fill=(144, 242, 246, 210))
            base.alpha_composite(lq)
            base.alpha_composite(cage.resize((cw, ch), Image.Resampling.LANCZOS), (ox, oy))
            if vr is not None:
                vs = 46
                base.alpha_composite(vr.resize((vs, vs), Image.Resampling.LANCZOS), (cx_p - vs // 2, cy_p + 12 - vs // 2))
            if lid is not None:
                ol = lid.resize((cw, int(round(lid.height * cw / lid.width))), Image.Resampling.LANCZOS)
                ol = ol.rotate(-32, resample=Image.Resampling.BICUBIC, expand=True)
                base.alpha_composite(ol, (ox + 54, oy - 24))
            d = ImageDraw.Draw(base)
            tx = ox + cw + 34
            draw_text_shadow(d, (tx, box_pot[1] + 24), "CAULDRON HARMONY  ·  3-VOICE BBD PITCH SHIFTER BANK",
                             get_font(16, "serif"), RGB_GOLD_LT + (245,))
            d.line([(tx, box_pot[1] + 48), (box_pot[2] - 28, box_pot[1] + 48)], fill=(176, 134, 78, 120), width=1)
            notes = [
                ("MODES      :", "Still · Drip · Stream · Bucket · Steam · Waterfall · Tide · Geyser"),
                ("VOICES 1-3 :", "Three independent BBD pitch shifters (-12 to +7 semitones each)"),
                ("HARMONY    :", "Blends the 3-voice harmony bank into the Cauldron granular brew"),
                ("MOTION     :", "Modulation rate driving voice movement and stereo cascade"),
                ("ROUTING    :", "Cauldron sends into Chorus / Delay (CAULDRON tab Row 3-4)"),
            ]
            yy = box_pot[1] + 64
            f_h = get_font(13, "sans_bold"); f_b = get_font(13, "sans")
            for hd, bd in notes:
                draw_text_shadow(d, (tx, yy), hd, f_h, RGB_BRONZE_LT + (255,))
                hw = int(d.textlength(hd + " ", font=f_h))
                draw_text_shadow(d, (tx + hw, yy), bd, f_b, RGB_PARCHMENT + (235,))
                yy += 28

    elif page.artwork == "master":
        # Right half (Cols 2-3, Rows 1-3): Steampunk Brass & Smoked-Glass XY Morph Observatory Housing!
        box_xy = (SLOT_X[2], SLOT_Y[1], SLOT_X[3] + SLOT_W, SLOT_Y[3] + SLOT_H)
        draw_rounded_plate(base, box_xy, copper2, offset=(80, 30), darken=0.52,
                           border_col=(186, 142, 82, 238), accent_bar=None)
        px, py, pw, ph = XY_PAD_BOX
        d = ImageDraw.Draw(base)
        # Beveled brass recess around the touch pad
        d.rounded_rectangle([px - 6, py - 6, px + pw + 6, py + ph + 6], 10, fill=(10, 8, 6, 220))
        d.rounded_rectangle([px - 4, py - 4, px + pw + 4, py + ph + 4], 8,
                            fill=(158, 118, 62, 255), outline=(232, 188, 118, 240), width=2)
        d.rounded_rectangle([px, py, px + pw, py + ph], 6, fill=(18, 21, 23, 255), outline=(56, 42, 26, 255), width=2)
        # Etched brass 4x4 grid + concentric compass target rings + center bullseye
        cx_xy, cy_xy = px + pw // 2, py + ph // 2
        for i in range(1, 4):
            gx = px + int(round(pw * i / 4.0))
            gy = py + int(round(ph * i / 4.0))
            col_g = (196, 152, 84, 110) if i == 2 else (178, 138, 76, 48)
            d.line([(gx, py + 2), (gx, py + ph - 2)], fill=col_g, width=1)
            d.line([(px + 2, gy), (px + pw - 2, gy)], fill=col_g, width=1)
        for frac in (0.18, 0.34, 0.48):
            rr = int(round(pw * frac))
            d.ellipse([cx_xy - rr, cy_xy - rr, cx_xy + rr, cy_xy + rr], outline=(196, 152, 84, 52), width=1)
        d.ellipse([cx_xy - 5, cy_xy - 5, cx_xy + 5, cy_xy + 5], outline=(238, 184, 92, 145), width=2)
        # 4 corner brass pins on the pad bezel
        for rx, ry in ((px - 2, py - 2), (px + pw + 2, py - 2), (px - 2, py + ph + 2), (px + pw + 2, py + ph + 2)):
            draw_rivet(d, rx, ry, r=2)
        # Engraved axis labels & header title
        draw_text_shadow(d, (box_xy[0] + 20, box_xy[1] + 14), "XY MORPH", get_font(15, "serif"), RGB_GOLD_LT + (245,))
        draw_text_shadow(d, (box_xy[2] - 20, box_xy[1] + 17), "TOUCH OR Q-LINK 5-6", get_font(11, "sans_bold"), RGB_MUTED + (220,), anchor="ra")
        draw_text_shadow(d, (cx_xy, py - 18), "EXC 2", get_font(13, "sans_bold"), RGB_CREAM + (245,), anchor="mm")
        draw_text_shadow(d, (cx_xy, py + ph + 18), "EXC 1", get_font(13, "sans_bold"), RGB_CREAM + (245,), anchor="mm")
        draw_text_shadow(d, (px - 16, cy_xy), "LANE A", get_font(13, "sans_bold"), RGB_CREAM + (245,), anchor="rm")
        draw_text_shadow(d, (px + pw + 16, cy_xy), "LANE B", get_font(13, "sans_bold"), RGB_CREAM + (245,), anchor="lm")


# ---------------------------------------------------------------------------
# 1280 x 628 Steampunk Page Background Generator
# ---------------------------------------------------------------------------
def render_page_background(out_path, page, all_pages, sprites):
    # 1. Deep verdigris-patina chassis background
    pat = sprites["patina_tile"]
    bg = tile_image(pat, SCREEN_W, SCREEN_H, offset_x=page.fn_idx * 47, offset_y=page.sub_idx * 31)
    bg = tint_multiply(bg, (36, 52, 54), strength=0.72)
    bg = ImageEnhance.Brightness(bg).enhance(0.54)

    # Subtle vignette around edges
    vig = Image.new("RGBA", (SCREEN_W, SCREEN_H), (0, 0, 0, 0))
    vd = ImageDraw.Draw(vig)
    for k in range(18):
        a = int((18 - k) * 5)
        vd.rectangle([k, k, SCREEN_W - 1 - k, SCREEN_H - 1 - k], outline=(6, 9, 10, a))
    bg = Image.alpha_composite(bg, vig)

    # Unified antique brass/bronze styling (rely cleanly on LANE A / LANE B / GLOBAL letters)
    lane_accent = RGB_BRONZE_LT
    badge_bg = (58, 40, 24)
    badge_txt = f"LANE {page.lane}" if page.lane in ("A", "B") else "GLOBAL"

    # 2. Outer antique-brass perimeter frame + Victorian corner brackets
    d = ImageDraw.Draw(bg)
    d.rounded_rectangle([4, 4, SCREEN_W - 5, SCREEN_H - 5], 10, outline=(138, 102, 56, 220), width=2)
    draw_corner_ornament(d, 5, 5, +1, +1, 20)
    draw_corner_ornament(d, SCREEN_W - 6, 5, -1, +1, 20)
    draw_corner_ornament(d, 5, SCREEN_H - 6, +1, -1, 20)
    draw_corner_ornament(d, SCREEN_W - 6, SCREEN_H - 6, -1, -1, 20)

    # 3. Top Header Bar (weathered copper plate, flush with card grid x=24..1256, y=16..64 -> 16px top margin)
    copper1 = sprites["copper_panel_tile"]
    copper2 = sprites["copper_panel_tile2"]
    hy0, hy1 = HEADER_Y0, HEADER_Y1
    hmid = (hy0 + hy1) // 2
    draw_rounded_plate(bg, (SLOT_X[0], hy0, SLOT_X[3] + SLOT_W, hy1), copper1, offset=(page.fn_idx * 29, 0),
                       radius=8, darken=0.62, border_col=(176, 134, 78, 235), accent_bar=None)

    # Apothecary ExciteBBD logo on left
    logo = sprites["logo_apothecary"]
    lh = 34
    lw = int(round(logo.width * lh / logo.height))
    bg.alpha_composite(logo.resize((lw, lh), Image.Resampling.LANCZOS), (SLOT_X[0] + 12, hmid - lh // 2))

    d = ImageDraw.Draw(bg)
    # Riveted antique-bronze Lane / Global Nameplate (letter-driven identity, no neon tint)
    bx0 = SLOT_X[0] + 12 + lw + 14
    # the lane as big bold lettering, no plate (Eugene 2026-12-15: it lost out to the page pills)
    f_badge = get_font(28, "serif")
    bx1 = bx0 + int(d.textlength(badge_txt, font=f_badge))
    draw_text_shadow(d, (bx0, hmid), badge_txt, f_badge, RGB_CREAM + (255,), anchor="lm")

    # Engraved Page Title & Subtitle
    tx = bx1 + 20
    draw_text_shadow(d, (tx, hy0 + 6), page.title, get_font(17, "serif"), RGB_GOLD_LT + (255,))
    draw_text_shadow(d, (tx, hy0 + 27), page.subtitle, get_font(11, "sans_bold"), RGB_PARCHMENT + (210,))
    n_pills = len(page.page_names) if getattr(page, "page_param", None) else len([p for p in all_pages if p.fn_idx == page.fn_idx])
    text_end = tx + max(d.textlength(page.title, font=get_font(17, "serif")), d.textlength(page.subtitle, font=get_font(11, "sans_bold")))
    if n_pills > 1 and text_end > page_button_geometry(n_pills)[1][0] - 8:
        print(f"  header of {page.tab_name}: title ends at {text_end:.0f}, pills start at {page_button_geometry(n_pills)[1][0]}", file=sys.stderr)

    # Right-side Sub-Tab Breadcrumb Pills (cohesive antique-bronze patina)
    siblings = [p for p in all_pages if p.fn_idx == page.fn_idx]
    # (the same pills, size and place as a MORE tab's page buttons; drawn, since a tap cannot switch tabs)
    if len(siblings) > 1:
        bw, xs = page_button_geometry(len(siblings))
        for sib, x in zip(siblings, xs):
            bg.alpha_composite(header_pill(sprites, bw, sib.tab_name, sib.sub_idx == page.sub_idx), (x, hy0))
        d = ImageDraw.Draw(bg)

    # 4. Horizontal copper pipes connecting active neighboring slots in each row
    for r in range(4):
        for c in range(3):
            if page.rows[r][c].param_name is not None and page.rows[r][c + 1].param_name is not None:
                x0 = SLOT_X[c] + SLOT_W - 3
                x1 = SLOT_X[c + 1] + 3
                cy = SLOT_Y[r] + SLOT_H // 2
                draw_copper_pipe_h(d, x0, x1, cy, thickness=8)

    # 5. Riveted weathered-copper slot cards for every occupied slot (no neon top bars)
    for r in range(4):
        for c in range(4):
            slot = page.rows[r][c]
            if slot.param_name is None:
                continue
            sx, sy = SLOT_X[c], SLOT_Y[r]
            box = (sx, sy, sx + SLOT_W, sy + SLOT_H)

            tile = copper1 if ((r + c) % 2 == 0) else copper2
            if slot.visible_when is not None:
                # Subtle cast-iron blanking plate behind conditional control: visible when MPC hides the widget!
                draw_rounded_plate(bg, box, copper2, offset=(sx, sy), darken=0.34,
                                   border_col=(104, 80, 52, 195), accent_bar=None)
                d = ImageDraw.Draw(bg)
                draw_readout_well(d, (sx + 20, sy + 28, sx + SLOT_W - 20, sy + SLOT_H - 28), radius=6)
                draw_text_shadow(d, (sx + SLOT_W // 2, sy + 47), "INACTIVE IN CURRENT MODE",
                                 get_font(12, "serif"), RGB_MUTED + (210,), anchor="mm")
                if slot.blank_hint:
                    draw_text_shadow(d, (sx + SLOT_W // 2, sy + 70), slot.blank_hint,
                                     get_font(12, "sans_bold"), RGB_BRONZE_LT + (225,), anchor="mm")
            else:
                draw_rounded_plate(bg, box, tile, offset=(sx * 3 + r * 53, sy * 2 + c * 37),
                                   darken=0.58, border_col=(172, 130, 76, 230), accent_bar=None)
                d = ImageDraw.Draw(bg)
                # Recessed dark enamel readout well behind value text for knobs & toggles
                if slot.widget in ("valve_uni", "valve_bi", "gauge_uni", "gauge_bi"):
                    draw_readout_well(d, (sx + 104, sy + 52, sx + 278, sy + 96), radius=5)
                elif slot.widget == "ball_toggle":
                    draw_readout_well(d, (sx + 14, sy + 52, sx + 184, sy + 96), radius=5)

    # 6. Feature Steampunk artwork in unused page regions
    draw_page_artwork(bg, page, sprites, lane_accent)

    bg.convert("RGB").save(out_path, optimize=True)


# ---------------------------------------------------------------------------
# TUI.json & Q-Links.json assembly
# ---------------------------------------------------------------------------
def action(on_action, handler, handle_name, additional=""):
    return obj(("version", 1), ("onAction", on_action), ("handler", handler),
               ("handleName", handle_name), ("additionalData", additional))


def background_data(colour, image=""):
    def side():
        return obj(("version", 1), ("colour", colour), ("image", image))
    return obj(("version", 1), ("focussed", side()), ("unfocussed", side()))


def component_definition(actions, children, bg_colour="00000000", ignore_mouse=False, bg_image=""):
    return obj(("version", 2), ("actions", actions),
               ("backgroundData", background_data(bg_colour, bg_image)),
               ("ignoreMousePresses", ignore_mouse),
               ("disableCoarseDataWheel", False),
               ("componentsData", children))


def entry(name, type_name, data, bounds, accepts_focus, show_invalid, when_visible, remap=(), invalidating=None):
    bp = [
        ("version", 2 if invalidating else 1),
        ("acceptsHWFocus", accepts_focus),
        ("showWhenDataModelInvalid", show_invalid),
        ("whenVisible", when_visible),
        ("boundsType", "Absolute"),
        ("bounds", bounds),
    ]
    if invalidating:
        bp.append(("additionalInvalidatingHandles", list(invalidating)))
    return obj(
        ("version", 2),
        ("componentData", obj(("version", 1), ("name", name), ("type", type_name), ("data", data))),
        ("handle remapping", obj(("version", 1), ("map", [obj(("key", k), ("value", v)) for k, v in remap]))),
        ("bounds", Obj(bp)),
    )


def label_data(label_type, colour, height=22.0, style="Regular", justification="left",
               handle_name="Data", text=None, case="Original"):
    pairs = [
        ("version", 1),
        ("textStyle", obj(
            ("version", 1),
            ("font", obj(("version", 1), ("name", MPC_FONT), ("style", style), ("height", float(height)))),
            ("colour", colour),
            ("justification", justification),
            ("case", case),
        )),
        ("type", label_type),
        ("handleName", handle_name),
    ]
    if text is not None:
        pairs.append(("text", text))
    return Obj(pairs)


def focus_child(outline_colour):
    data = obj(("version", 1), ("backgroundColour", "18ffe2a8"), ("outlineColour", outline_colour),
               ("backgroundInset", 3.0), ("outlineThickness", 2.0))
    return entry("focus", "Focus", data, f"0 0 {SLOT_W} {SLOT_H}", "No", "Show", "WhenFocussed")


def knob_filmstrip_data(image, frames, drag=None):
    pairs = [("version", 3 if drag else 2), ("knobType", "FilmStrip"), ("filmStrip", image),
             ("numFrames", frames), ("invert", False)]
    if drag:
        pairs.append(("dragOrientation", drag))
    pairs.append(("handleName", "Data"))
    return Obj(pairs)


def button_data(on_image, off_image, button_id, group_size):
    return obj(("version", 2), ("onImage", on_image), ("offImage", off_image),
               ("buttonId", button_id), ("numButtonsInGroup", group_size),
               ("handleName", "Data"), ("gestureBehaviour", "Instant"))


def control_actions(overlay_name, double_click=True):
    # A touch selects the Q-Link bank of its ROW: "Row" is remapped per entry to the row's first parameter
    # (Eugene 2026-12-15 on the device: by its own parameter only the first column picked the right bank)
    acts = [action("Mouse Down", "Q-Link", "Row", "")]
    if double_click:
        acts.append(action("Double Click", "Show Overlay", "Data", overlay_name))
    acts.append(action("Enter Pressed", "Show Overlay", "Data", overlay_name))
    return acts


def make_knob_component(image, bipolar=False, focus_col=COL_FOCUS_A, with_card_bg=False):
    overlay = "knob overlay bipolar" if bipolar else "knob overlay"
    ky = (SLOT_H - KNOB_SIZE) // 2
    children = []
    if with_card_bg:
        # Conditional slot brings its own opaque card so when hidden it reveals the dark blanking plate!
        children.append(entry("card_bg", "Image",
                              obj(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", "cond_card.png")),
                              f"0 0 {SLOT_W} {SLOT_H}", "No", "Show", "Always"))
    children += [
        focus_child(focus_col),
        entry("knob", "Knob", knob_filmstrip_data(image, KNOB_FRAMES),
              f"12 {ky} {KNOB_SIZE} {KNOB_SIZE}", "No", "Show", "Always"),
        entry("name", "Label", label_data("Name", COL_NAME, float(NAME_H), "SemiBold", "left verticallyCentred"),
              "106 8 180 42", "No", "Show", "Always"),
        entry("value", "Label", label_data("Value", COL_VALUE, float(VALUE_H), "Bold", "left verticallyCentred"),
              "112 53 162 42", "No", "Show", "Always"),
    ]
    return component_definition(control_actions(overlay), children)


def card_bg_child(image="cond_card.png"):
    return entry("card_bg", "Image", obj(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", image)),
                 f"0 0 {SLOT_W} {SLOT_H}", "No", "Show", "Always")


def make_fader_component(image, focus_col=COL_FOCUS_A, with_card_bg=False):
    children = ([card_bg_child("cond_card_radio.png")] if with_card_bg else []) + [
        focus_child(focus_col),
        entry("name", "Label", label_data("Name", COL_NAME, float(NAME_H), "SemiBold", "left verticallyCentred"),
              "14 6 170 46", "No", "Show", "Always"),
        entry("value", "Label", label_data("Value", COL_VALUE, float(FVALUE_H), "Bold", "right verticallyCentred"),
              "176 6 100 46", "No", "Show", "Always"),
        entry("fader", "Knob", knob_filmstrip_data(image, FADER_FRAMES, "Horizontal"),
              f"14 56 {FADER_W} {FADER_H}", "No", "Show", "Always"),
    ]
    return component_definition(control_actions("knob overlay"), children)


def make_ball_toggle_component(focus_col=COL_FOCUS_A, with_card_bg=False):
    by = (SLOT_H - BALL_H) // 2
    children = ([card_bg_child("cond_card_ball.png")] if with_card_bg else []) + [
        focus_child(focus_col),
        entry("name", "Label", label_data("Name", COL_NAME, float(NAME_H), "SemiBold", "left verticallyCentred"),
              "16 8 172 42", "No", "Show", "Always"),
        entry("value", "Label", label_data("Value", COL_VALUE, float(VALUE_H), "Bold", "left verticallyCentred"),
              "22 53 158 42", "No", "Show", "Always"),
        entry("toggle", "Button", button_data("ball_on.png", "ball_off.png", 1, 1),
              f"192 {by} {BALL_W} {BALL_H}", "No", "Show", "Always"),
    ]
    return component_definition(control_actions("knob overlay", double_click=False), children)


def make_radio_component(n, captions, focus_col=COL_FOCUS_A, with_card_bg=False):
    bw, xs = SEG_SPECS[n]
    children = []
    if with_card_bg:
        children.append(entry("card_bg", "Image",
                              obj(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", "cond_card_radio.png")),
                              f"0 0 {SLOT_W} {SLOT_H}", "No", "Show", "Always"))
    children += [
        focus_child(focus_col),
        entry("name", "Label", label_data("Name", COL_NAME, float(NAME_H), "SemiBold", "left verticallyCentred"),
              "14 6 266 44", "No", "Show", "Always"),
    ]
    for i, (cap, x) in enumerate(zip(captions, xs)):
        slug = seg_cap_slug(cap)
        children.append(entry(f"seg {i}", "Button",
                              button_data(f"seg{n}_{slug}_on.png", f"seg{n}_{slug}_off.png", i, n),
                              f"{x} 54 {bw} {SEG_H}", "No", "Show", "Always"))
    return component_definition(control_actions("knob overlay", double_click=False), children)


def make_overlay_component(bipolar=False):
    focus_lost = action("Focus Lost", "Focus Lost", "Focus Lost", "")
    # Mandatory duplicate "version" key for KnobOverlay (MPC binary parser requirement)
    data = obj(
        ("version", 2),
        ("version", 1),
        ("actions", [focus_lost]),
        ("overlayType", "Knob With Header"),
        ("scaleType", "Linear"),
        ("polarityType", "Bipolar" if bipolar else "Unipolar"),
        ("showMinusSign", True),
        ("handleName", "Data"),
    )
    child = entry("overlay", "KnobOverlay", data, "0 0 1280 800", "No", "Show", "Always")
    return component_definition([], [child], "e6141b1c", ignore_mouse=True)


def make_xy_puck_png(out_path, size=44):
    """Render a 3D Steampunk brass-and-ruby compass puck for the native MPC XYPad widget."""
    S = size * 2
    im = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    cx = cy = S // 2
    # Drop shadow
    d.ellipse([cx - 32, cy - 29, cx + 34, cy + 37], fill=(0, 0, 0, 155))
    im = im.filter(ImageFilter.GaussianBlur(3))
    d = ImageDraw.Draw(im)
    # Outer dark bronze rim & polished brass bezel
    d.ellipse([cx - 30, cy - 30, cx + 30, cy + 30], fill=(74, 48, 22, 255), outline=(20, 12, 6, 255), width=3)
    d.ellipse([cx - 26, cy - 26, cx + 26, cy + 26], fill=(196, 152, 82, 255), outline=(252, 226, 162, 230), width=2)
    d.ellipse([cx - 21, cy - 21, cx + 21, cy + 21], fill=(116, 78, 36, 255))
    # Glowing amber-ruby jewel core
    d.ellipse([cx - 16, cy - 16, cx + 16, cy + 16], fill=(228, 92, 28, 255), outline=(72, 22, 8, 255), width=2)
    d.ellipse([cx - 11, cy - 12, cx + 9, cy + 8], fill=(255, 178, 72, 240))
    d.ellipse([cx - 8, cy - 9, cx - 1, cy - 2], fill=(255, 246, 212, 245))
    im.resize((size, size), Image.Resampling.LANCZOS).save(out_path, optimize=True)


def make_conditional_card_pngs(out_dir, sprites):
    """Opaque weathered-copper card PNGs attached to visibleWhen controls so they cleanly
    cover the dark 'INACTIVE IN CURRENT MODE' blanking plate whenever active."""
    # the well sits where each widget's value text is, as on the plain tabs' backgrounds
    for fname, well in (("cond_card.png", (104, 52, 278, 96)), ("cond_card_ball.png", (14, 52, 184, 96)),
                        ("cond_card_radio.png", None)):
        im = Image.new("RGBA", (SLOT_W, SLOT_H), (0, 0, 0, 0))
        draw_rounded_plate(im, (0, 0, SLOT_W, SLOT_H), sprites["copper_panel_tile"],
                           offset=(45, 21), darken=0.58, border_col=(172, 130, 76, 255),
                           accent_bar=None)
        if well:
            d = ImageDraw.Draw(im)
            draw_readout_well(d, well, radius=5, opaque=True)
        im.save(os.path.join(out_dir, fname), optimize=True)


def compute_qlink_rects(page):
    """One Q-Link highlight rectangle per non-empty row, enclosing its active slots with
    exact QLINK_PAD (8 px) uniform gap on all 4 sides."""
    rects = []
    for r in range(4):
        cols = [c for c in range(4) if page.rows[r][c].param_name is not None]
        if not cols:
            continue
        x0 = SLOT_X[min(cols)] - QLINK_PAD
        x1 = SLOT_X[max(cols)] + SLOT_W + QLINK_PAD
        y0 = SLOT_Y[r] - QLINK_PAD
        y1 = SLOT_Y[r] + SLOT_H + QLINK_PAD
        rects.append(f"{x0} {y0} {x1 - x0} {y1 - y0}")
    return rects


def build_tui_and_qlinks(pages, params_by_name):
    # Reusable component definitions
    import mpc_grid_mockup as G
    radio_groups = collect_radio_groups(layer_pages(pages), params_by_name)
    defs = []
    for cond in (False, True):
        sfx = "_cond" if cond else ""
        for k in ("valve_uni", "valve_bi", "gauge_uni", "gauge_bi"):
            defs.append((k + sfx, make_knob_component(f"{k}.png", bipolar=k.endswith("_bi"), with_card_bg=cond)))
        for k in ("fader_amber", "fader_heat", "fader_color"):
            defs.append((k + sfx, make_fader_component(f"{k}.png", with_card_bg=cond)))
        defs.append(("ball_toggle" + sfx, make_ball_toggle_component(with_card_bg=cond)))
    meas = ImageDraw.Draw(Image.new("RGBA", (8, 8)))
    f_name = mpc_font(NAME_H, "SemiBold")
    room = {"f": 170, "b": 172, "r": 266}
    for (n, captions, cond), comp_name in radio_groups.items():
        defs.append((comp_name, make_radio_component(n, captions, with_card_bg=cond)))
    bx, by, bw_, bh_ = NOTICE_BTN
    defs.append(("cpu notice", component_definition([], [
        entry("panel", "Image", obj(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", "notice_panel.png")),
              f"0 0 {SCREEN_W} 628", "No", "Show", "Always"),
        entry("got it", "Button", button_data("notice_btn_on.png", "notice_btn_off.png", 2, 3),
              f"{bx} {by} {bw_} {bh_}", "No", "Show", "Always"),
    ])))
    defs += [
        ("knob overlay",         make_overlay_component(bipolar=False)),
        ("knob overlay bipolar", make_overlay_component(bipolar=True)),
    ]

    referenced_discrete = {}
    tabs = []
    qlink_maps = []

    for page in pages:
        children = []
        qmap_dict = {f"Q-Link {q}": -1 for q in range(1, 17)}

        # each row's bank: the first parameter of that row on the tab's first page (the one the Q-Links follow)
        row_handle = {}
        for r in range(4):
            first = next((sl for sl in page.layers[0][r] if sl.param_name is not None), None)
            if first is not None:
                row_handle[r] = f"Parameter {params_by_name[resolve_param_name(page, first.param_name)]['index']}"
        for li, layer in enumerate(page.layers):
          for r in range(4):
            for c in range(4):
                slot = layer[r][c]
                if slot.param_name is None:
                    continue
                full_name = resolve_param_name(page, slot.param_name)
                if full_name not in params_by_name:
                    raise KeyError(f"Tab {page.tab_name}: parameter {full_name!r} not found in params.json!")
                p = params_by_name[full_name]
                pidx = p["index"]
                handle = f"Parameter {pidx}"
                if p.get("choices"):
                    referenced_discrete[pidx] = p["choices"]

                # RowTopDown physical Q-Link mapping: top row = 13..16, bottom row = 1..4 (a MORE tab: its first page)
                if li == 0:
                    qmap_dict[f"Q-Link {13 + c - 4 * r}"] = pidx
                # the name shown: without the lane letter (the header says it), one short name per control
                shown = G.fit(slot.label, f_name, room.get(slot.widget[0], 180), meas, page.tab_name)
                if shown != full_name:
                    handle = f"WithName[{shown}]/{handle}"

                # Optional conditional visibility via IndexedEnabling
                invalidating = None
                if slot.widget.startswith("radio"):
                    n = int(slot.widget[5:])
                    captions = tuple(slot.seg_labels or list(p.get("choices") or []))
                    comp_type = radio_groups[(n, captions, slot.visible_when is not None)]
                else:
                    comp_type = slot.widget
                if slot.visible_when is not None:
                    v_raw, v_idx = slot.visible_when
                    v_full = resolve_param_name(page, v_raw)
                    vp = params_by_name[v_full]
                    v_choices = vp.get("choices") or []
                    if not v_choices or not (0 <= v_idx < len(v_choices)):
                        raise ValueError(f"Invalid visible_when {(v_full, v_idx)} on {page.tab_name}")
                    referenced_discrete[vp["index"]] = v_choices
                    invalidating = [f"IndexedEnabling/{v_idx}/{len(v_choices)}/Parameter {vp['index']}"]
                    if not slot.widget.startswith("radio"):
                        comp_type = f"{slot.widget}_cond"

                sx, sy = SLOT_X[c], SLOT_Y[r]
                bounds = f"{sx} {sy} {SLOT_W} {SLOT_H}"
                children.append(entry(
                    full_name,
                    comp_type,
                    obj(("version", 1), ("handleName", "Data")),
                    bounds,
                    "Yes",
                    "Hide",
                    "Always",
                    remap=[("Data", handle), ("Row", row_handle.get(r, f"Parameter {pidx}"))],
                    invalidating=invalidating,
                ))

        if page.page_param:   # a MORE tab: its page buttons in the header (a radio group on the page param)
            pp = params_by_name[resolve_param_name(page, page.page_param)]
            referenced_discrete[pp["index"]] = pp["choices"]
            n = len(page.page_names)
            bw, xs = page_button_geometry(n)
            kids = [entry(f"page {k}", "Button", button_data(f"pgb{bw}_{seg_cap_slug(nm)}_on.png", f"pgb{bw}_{seg_cap_slug(nm)}_off.png", k, n),
                          f"{x - xs[0]} 0 {bw} {HEADER_Y1 - HEADER_Y0}", "No", "Show", "Always")
                    for k, (nm, x) in enumerate(zip(page.page_names, xs))]
            cname = f"pages {page.slug}"
            defs.append((cname, component_definition([], kids)))
            children.append(entry("page buttons", cname, obj(("version", 1), ("handleName", "Data")),
                                  f"{xs[0]} {HEADER_Y0} {xs[-1] + bw - xs[0]} {HEADER_Y1 - HEADER_Y0}", "No", "Show", "Always",
                                  remap=[("Data", f"Parameter {pp['index']}")]))

        if page.artwork == "master":   # the DICE / BACK pills (where a MORE tab has its page buttons)
            dp = params_by_name["Dice"]
            referenced_discrete[dp["index"]] = dp["choices"]
            bw, xs = page_button_geometry(len(DICE_PILLS))
            ng = len(dp["choices"])
            kids = [entry(f"dice {nm.lower()}", "Button", button_data(f"dice_{nm.lower()}_on.png", f"dice_{nm.lower()}_off.png", v, ng),
                          f"{x - xs[0]} 0 {bw} {HEADER_Y1 - HEADER_Y0}", "No", "Show", "Always")
                    for (nm, v), x in zip(DICE_PILLS, xs)]
            defs.append(("dice pills", component_definition([], kids)))
            children.append(entry("dice pills", "dice pills", obj(("version", 1), ("handleName", "Data")),
                                  f"{xs[0]} {HEADER_Y0} {xs[-1] + bw - xs[0]} {HEADER_Y1 - HEADER_Y0}", "No", "Show", "Always",
                                  remap=[("Data", f"Parameter {dp['index']}")]))

        if page.artwork == "master":
            px, py, pw, ph = XY_PAD_BOX
            idx_x = params_by_name["XY X"]["index"]
            idx_y = params_by_name["XY Y"]["index"]
            xy_data = obj(
                ("version", 1),
                ("xPositionHandle", f"Parameter {idx_x}"),
                ("yPositionHandle", f"Parameter {idx_y}"),
                ("image", "xy_puck.png"),
            )
            children.append(entry(
                "XY Morph Pad",
                "XYPad",
                xy_data,
                f"{px} {py} {pw} {ph}",
                "No",
                "Show",
                "Always",
            ))

        # the pressure tube (CPU Load, set by the plugin) and, on top of everything, the first-load notice
        load_idx = params_by_name["CPU Load"]["index"]
        children.append(entry("load tube", "Image",
                              obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", "load_tube.png"),
                                  ("numFrames", TUBE_FRAMES), ("handleName", f"Parameter {load_idx}")),
                              " ".join(str(v) for v in TUBE_BOX), "No", "Show", "Always"))
        referenced_discrete[load_idx] = params_by_name["CPU Load"]["choices"]
        nidx = params_by_name["CPU Notice"]["index"]
        referenced_discrete[nidx] = params_by_name["CPU Notice"]["choices"]
        children.append(entry("cpu notice", "cpu notice", obj(("version", 1), ("handleName", "Data")),
                              f"0 0 {SCREEN_W} 628", "No", "Hide", "Always",
                              remap=[("Data", f"Parameter {nidx}")],
                              invalidating=[f"IndexedEnabling/1/3/Parameter {nidx}"]))
        tab_comp = component_definition([], children, COL_BG_HEX, bg_image=f"bg_{page.slug}.png")
        tabs.append(obj(
            ("version", 1),
            ("tabName", page.tab_name),
            ("fnKeyIndex", page.fn_idx),
            ("fnKeySubIndex", page.sub_idx),
            ("componentDefinition", tab_comp),
            ("qlinkBoundsData", compute_qlink_rects(page)),
        ))

        qlink_maps.append(obj(
            ("Tab", page.fn_idx + 1),
            ("SubTab", page.sub_idx + 1),
            ("Bank Direction", "RowTopDown"),
            ("Q-Links", Obj((f"Q-Link {q}", qmap_dict[f"Q-Link {q}"]) for q in range(1, 17))),
        ))

    # replacementStrings: every referenced discrete parameter
    replacements = [
        obj(("key", f"Parameter {pidx}"), ("value", list(choices)))
        for pidx, choices in sorted(referenced_discrete.items())
    ]

    tui = obj(("pageData", obj(
        ("version", 1),
        ("componentDefinitions", obj(
            ("version", 2),
            ("importFiles", []),
            ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs]),
        )),
        ("replacementStrings", replacements),
        ("info", obj(("version", 1), ("type", "CompleteDescription"))),
        ("tabs", tabs),
    )))

    # Program Mode Q-Links (Eugene 2026-12-15): performance moves over both lanes, as the knobs sit (top row first)
    prog_names = [
        "XY X", "XY Y", "A Cutoff Out", "B Cutoff Out",
        "A Resonance Out", "B Resonance Out", "A Feedback", "B Feedback",
        "A Shape", "B Shape", "A Heat", "B Heat",
        "A Rel Damp", "B Rel Damp", "Delay Return", "Reverb Amount",
    ]
    prog_qlinks = Obj(sorted(((f"Q-Link {13 + k % 4 - 4 * (k // 4)}", params_by_name[nm]["index"]) for k, nm in enumerate(prog_names)),
                             key=lambda kv: int(kv[0].split()[1])))

    qlinks = obj(
        ("version", 4),
        ("info", obj(("version", 1), ("type", "CompleteDescription"))),
        ("Screen Mode Q-Links", obj(("version", 4), ("map", qlink_maps))),
        ("Program Mode Q-Links", prog_qlinks),
    )

    return tui, qlinks


# ---------------------------------------------------------------------------
# Preview Compositor (renders realistic 1280x628 MPC screens for visual QA)
# ---------------------------------------------------------------------------
def render_previews(skins_dir, preview_dir, pages, params_by_name, show_qlinks=True):
    os.makedirs(preview_dir, exist_ok=True)
    import mpc_grid_mockup as G
    # Cache loaded film-strips and buttons
    imgs = {}
    def load_img(fn):
        if fn not in imgs:
            imgs[fn] = Image.open(os.path.join(skins_dir, fn)).convert("RGBA")
        return imgs[fn]

    f_name = get_font(17, "sans_bold")
    f_val  = get_font(21, "sans_bold")
    f_fval = get_font(18, "sans_bold")
    f_seg  = get_font(15, "sans_bold")

    # Select representative pages covering every page archetype + Lane A vs B contrast
    wanted = {
        "a_exc1", "b_exc1", "a_grain", "a_flt1", "a_reson", "a_out",
        "a_lfo", "a_mtx1", "a_voice", "lanes", "chorus", "delay", "dly_mode",
        "cauldron", "ca_harm", "master",
    }

    written = []
    for page in pages:
        pass
        im = load_img(f"bg_{page.slug}.png").copy()
        d = ImageDraw.Draw(im)

        # Evaluate default parameter values so conditional visibility previews accurately!
        def param_choice_idx(full_name):
            p = params_by_name[full_name]
            choices = p.get("choices") or []
            if not choices:
                return 0
            return int(round(float(p.get("default", 0.0)) * (len(choices) - 1)))

        for r in range(4):
            for c in range(4):
                slot = page.rows[r][c]
                if slot.param_name is None:
                    continue
                full_name = resolve_param_name(page, slot.param_name)
                p = params_by_name[full_name]
                val_norm = float(p.get("default", 0.0))
                disp = str(p.get("display", ""))
                shown = G.fit(slot.label, mpc_font(NAME_H), {"f": 170, "b": 172, "r": 266}.get(slot.widget[0], 180),
                              ImageDraw.Draw(im), page.tab_name)

                # Respect visible_when in preview so we see blanking plates too!
                if slot.visible_when is not None:
                    v_raw, v_idx = slot.visible_when
                    v_full = resolve_param_name(page, v_raw)
                    if param_choice_idx(v_full) != v_idx:
                        continue
                    card_img = load_img("cond_card_radio.png" if slot.widget.startswith(("radio", "fader"))
                                        else "cond_card_ball.png" if slot.widget == "ball_toggle" else "cond_card.png")
                    im.alpha_composite(card_img, (SLOT_X[c], SLOT_Y[r]))
                    d = ImageDraw.Draw(im)

                sx, sy = SLOT_X[c], SLOT_Y[r]

                if slot.widget in ("valve_uni", "valve_bi", "gauge_uni", "gauge_bi"):
                    strip = load_img(f"{slot.widget}.png")
                    fi = max(0, min(KNOB_FRAMES - 1, int(round(val_norm * (KNOB_FRAMES - 1)))))
                    fr = strip.crop((0, fi * KNOB_SIZE, KNOB_SIZE, (fi + 1) * KNOB_SIZE))
                    im.alpha_composite(fr, (sx + 12, sy + (SLOT_H - KNOB_SIZE) // 2))
                    d = ImageDraw.Draw(im)
                    mpc_text(d, (sx + 106, sy + 8, 180, 42), shown, NAME_H, fill=RGB_PARCHMENT + (255,))
                    mpc_text(d, (sx + 112, sy + 53, 162, 42), disp, VALUE_H, "Bold", fill=RGB_CREAM + (255,))

                elif slot.widget.startswith("fader_"):
                    strip = load_img(f"{slot.widget}.png")
                    fi = max(0, min(FADER_FRAMES - 1, int(round(val_norm * (FADER_FRAMES - 1)))))
                    fr = strip.crop((0, fi * FADER_H, FADER_W, (fi + 1) * FADER_H))
                    im.alpha_composite(fr, (sx + 14, sy + 56))
                    d = ImageDraw.Draw(im)
                    mpc_text(d, (sx + 14, sy + 6, 170, 46), shown, NAME_H, fill=RGB_PARCHMENT + (255,))
                    mpc_text(d, (sx + 176, sy + 6, 100, 46), disp, FVALUE_H, "Bold", fill=RGB_CREAM + (255,), right=True)

                elif slot.widget == "ball_toggle":
                    is_on = val_norm >= 0.5
                    btn = load_img("ball_on.png" if is_on else "ball_off.png")
                    im.alpha_composite(btn, (sx + 192, sy + (SLOT_H - BALL_H) // 2))
                    d = ImageDraw.Draw(im)
                    mpc_text(d, (sx + 16, sy + 8, 172, 42), shown, NAME_H, fill=RGB_PARCHMENT + (255,))
                    mpc_text(d, (sx + 22, sy + 53, 158, 42), disp, VALUE_H, "Bold", fill=RGB_CREAM + (255,))

                elif slot.widget.startswith("radio"):
                    n = int(slot.widget[5:])
                    bw, xs = SEG_SPECS[n]
                    active_i = param_choice_idx(full_name)
                    captions = slot.seg_labels or list(p.get("choices") or [])
                    mpc_text(d, (sx + 14, sy + 6, 266, 44), shown, NAME_H, fill=RGB_PARCHMENT + (255,))
                    for ci, (cap, bx) in enumerate(zip(captions, xs)):
                        slug = seg_cap_slug(cap)
                        btn = load_img(f"seg{n}_{slug}_{'on' if ci == active_i else 'off'}.png")
                        im.alpha_composite(btn, (sx + bx, sy + 54))
                        d = ImageDraw.Draw(im)

        if page.artwork == "master":
            px, py, pw, ph = XY_PAD_BOX
            puck = load_img("xy_puck.png")
            im.alpha_composite(puck, (px + (pw - puck.width) // 2, py + (ph - puck.height) // 2))
            d = ImageDraw.Draw(im)

        if show_qlinks:
            # Show Row 0 active Q-Link highlight rectangle (subtle authentic MPC red/amber outline)
            rects = compute_qlink_rects(page)
            if rects:
                rx, ry, rw, rh = [int(v) for v in rects[0].split()]
                d.rounded_rectangle([rx, ry, rx + rw, ry + rh], 10,
                                    outline=(242, 180, 72, 175), width=2)

        out_p = os.path.join(preview_dir, f"mpc_preview_{page.slug}.png")
        im.convert("RGB").save(out_p, optimize=True)
        written.append(out_p)

    return written


# ---------------------------------------------------------------------------
# Main CLI
# ---------------------------------------------------------------------------
def main():
    ap = argparse.ArgumentParser(description="Generate Steampunk MPC skin for ExciteBBD.")
    ap.add_argument("--params", default=os.path.join(ROOT, "build", "params.json"),
                    help="Path to build/params.json")
    ap.add_argument("--out", default=os.path.join(ROOT, "skins"),
                    help="Output skins directory (default: ExciteBBD/skins)")
    ap.add_argument("--preview", default=None,
                    help="Optional directory to render composited 1280x628 MPC preview PNGs")
    args = ap.parse_args()

    with open(args.params, "r", encoding="utf-8") as f:
        pdata = json.load(f)
    params_by_name = {p["name"]: p for p in pdata["params"]}

    os.makedirs(args.out, exist_ok=True)
    sprites = load_desktop_sprites()
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    pages = build_all_pages(params_by_name)

    print(f"make_mpc_skin: loaded {len(sprites)} sprites, {len(params_by_name)} params, {len(pages)} tabs")

    # 1. Generate film-strips & widget assets
    print("  rendering valve & gauge knob film-strips (65 frames each)...")
    make_knob_strip(os.path.join(args.out, "valve_uni.png"), sprites["valve_red"], "valve", bipolar=False)
    make_knob_strip(os.path.join(args.out, "valve_bi.png"),  sprites["valve_red"], "valve", bipolar=True)
    make_knob_strip(os.path.join(args.out, "gauge_uni.png"), sprites["gauge_brass"], "gauge", bipolar=False)
    make_knob_strip(os.path.join(args.out, "gauge_bi.png"),  sprites["gauge_brass"], "gauge", bipolar=True)

    print("  rendering smoked sight-glass liquid fader film-strips (65 frames each)...")
    make_fader_strip(os.path.join(args.out, "fader_amber.png"), style="amber")
    make_fader_strip(os.path.join(args.out, "fader_heat.png"),  style="heat")
    make_fader_strip(os.path.join(args.out, "fader_color.png"), style="color")

    print("  rendering 90-deg ball valve toggles & riveted Edison-lamp segment buttons...")
    make_ball_toggle_images(args.out, sprites)
    make_segment_buttons(args.out, sprites, sprites["copper_panel_tile"], layer_pages(pages), params_by_name)
    make_page_buttons(args.out, sprites, pages)
    make_dice_pills(args.out, sprites)
    make_load_tube(os.path.join(args.out, "load_tube.png"))
    make_notice(args.out, sprites)
    make_conditional_card_pngs(args.out, sprites)
    make_xy_puck_png(os.path.join(args.out, "xy_puck.png"))

    print("  rendering 270x110 MPC Sounds Browser image (browser_images/soundsmode.png)...")
    make_browser_image(os.path.join(args.out, "browser_images", "soundsmode.png"), sprites)

    # 2. Generate 26 bespoke 1280x628 Steampunk page backgrounds
    print(f"  rendering {len(pages)} bespoke 1280x628 Steampunk page backgrounds...")
    import copy
    for page in pages:
        if page.page_param:   # a MORE tab: no plates in the background (each slot brings its own card), page buttons in the header
            blank = copy.copy(page)
            blank.rows = [[EMPTY] * 4 for _ in range(4)]
            render_page_background(os.path.join(args.out, f"bg_{page.slug}.png"), blank, [], sprites)
        else:
            render_page_background(os.path.join(args.out, f"bg_{page.slug}.png"), page, pages, sprites)

    # 3. Build TUI.json & Q-Links.json
    tui, qlinks = build_tui_and_qlinks(pages, params_by_name)
    tui_path = os.path.join(args.out, "TUI.json")
    q_path = os.path.join(args.out, "Q-Links.json")
    with open(tui_path, "w", encoding="utf-8", newline="\n") as f:
        f.write(dump_json(tui) + "\n")
    with open(q_path, "w", encoding="utf-8", newline="\n") as f:
        f.write(dump_json(qlinks) + "\n")

    total_bytes = sum(
        os.path.getsize(os.path.join(r, fn))
        for r, _ds, fs in os.walk(args.out)
        for fn in fs
    )
    total_files = sum(len(fs) for _r, _ds, fs in os.walk(args.out))
    print(f"make_mpc_skin: wrote {args.out} ({total_files} files, {total_bytes / 1048576:.2f} MB)")

    if args.preview:
        written = render_previews(args.out, args.preview, pages, params_by_name)
        print(f"make_mpc_skin: wrote {len(written)} preview PNGs -> {args.preview}")


if __name__ == "__main__":
    main()
