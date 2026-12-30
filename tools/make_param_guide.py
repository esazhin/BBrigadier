#!/usr/bin/env python3
"""Make "Content/Parameter Guide.md" (shipped beside the presets) from the engine's own parameter table and tools/param_notes.txt.

  python3 tools/make_param_guide.py          writes the guide
  python3 tools/make_param_guide.py --check  exit 1 if the guide in the repository is not what the table and notes give now

Stops when a parameter has no note, or a note has no parameter: the guide cannot go stale unnoticed.
"""
import os, re, subprocess, sys, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "Content", "Parameter Guide.md")

def table():
    x = "external"
    flags = subprocess.run(["pkg-config", "--cflags", "--libs", "cairo", "freetype2", "x11"], capture_output=True, text=True, check=True).stdout.split()
    with tempfile.TemporaryDirectory() as t:
        exe = os.path.join(t, "param_guide")
        inc = sum([["-isystem", f"{x}/{d}"] for d in ("sst-filters/include", "sst-basic-blocks/include", "sst-effects/include", "fmt/include", "CloudSeedCore")], [])
        subprocess.run([os.environ.get("CXX", "g++"), "-std=c++20", "-O0", "-w", "-DEXCITEBBD_HQ", *inc, f"-I{x}/mpc-sdk/framework", "-Isrc", "-Idesktop",
                        "tools/param_guide.cpp", "-o", exe, *flags, "-lpthread"], cwd=ROOT, check=True)
        env = dict(os.environ, BBRIGADIER_PRESETS=os.path.join(ROOT, "Content", "Presets"))
        out = subprocess.run([exe], cwd=ROOT, env=env, capture_output=True, text=True, check=True).stdout
    keys = "i id name kind hidden box page switch lo hi default choices min max defv".split()
    return [dict(zip(keys, l.split("\t"))) for l in out.splitlines()]

# parameters explained by their twin's note
TWINS = [(r"^x2(shape|tune|fine|noise|nrate)$", r"ex\1"), (r"^exnrate$", "nrate"), (r"^x2(dly|att|dec|sus|rel|vel)$", r"e\1"), (r"^x2(warp|sync|fold)$", r"ex\1"),
         (r"^f2(.*)$", r"f1\1"), (r"^of(.*)$", r"f1\1"), (r"^gr2(.*)$", r"gr\1"), (r"^smp2(.*)$", r"smp\1"), (r"^ham2(.*)$", r"ham\1"), (r"^fm2(.*)$", r"fm\1"),
         (r"^m\d+(src|dst|dep)$", r"m1\1")]

def main():
    notes = {}
    for l in open(os.path.join(ROOT, "tools", "param_notes.txt"), encoding="utf-8"):
        if l.startswith("#") or not l.strip(): continue
        f = [p.strip() for p in l.split("|")]
        notes[f[0]] = (f[1], f[2] if len(f) > 2 else "")
    used = set()
    def note(pid):
        while pid not in notes:
            for a, b in TWINS:
                if re.match(a, pid): pid2 = re.sub(a, b, pid); break
            else: return None
            if pid2 == pid: return None
            pid = pid2
        used.add(pid); return notes[pid]

    ps = table()
    shown = [p for p in ps if p["hidden"] == "0"]
    lane = [p for p in shown if p["name"].startswith("A ")]
    laneB = {p["id"] for p in shown if p["name"].startswith("B ")}
    glob = [p for p in shown if p["name"][:2] not in ("A ", "B ")]
    assert {"b_" + p["id"] for p in lane} == laneB, "lane B is not lane A's mirror"
    byid = {p["id"]: p for p in ps}
    missing = [p["id"] for p in lane + glob if note(p["id"]) is None]
    extra = [k for k in notes if k not in used]
    if missing or extra: sys.exit(f"tools/param_notes.txt: no note for {missing}; no parameter for {extra}")

    def rng(p):
        if p["kind"] in "cb": c = p["choices"].split("|"); return ", ".join(f"{i} = {v}" for i, v in enumerate(c))
        if p["id"].endswith("dst"): return "-1 = none, else a # below"
        r = f'{p["lo"]} .. {p["hi"]}'
        num = lambda s: (re.match(r"[-+]?[\d.]+", s) or [None])[0]
        plain = f'{float(p["min"]):g} .. {float(p["max"]):g}'
        # the file holds plain numbers: said when they are not the ones shown
        same = all(num(p[a]) is not None and abs(float(num(p[a])) - float(p[b])) < 0.051 for a, b in (("lo", "min"), ("hi", "max")))
        return r if same else f"{r} (file: {plain})"
    def dflt(p):
        if p["kind"] in "cb": return p["choices"].split("|")[int(float(p["defv"]))]
        return p["default"] if p["default"] != "-" else "none"
    def rows(items, name):
        o = ["| # | Preset id | Host name | Range | Default | What it does | Only heard when |", "|--:|---|---|---|---|---|---|"]
        for p in items:
            what, when = note(p["id"])
            sw = p["switch"]
            if sw: when = f'{byid[sw]["name"].removeprefix("A ")} is on' + (f"; {when}" if when else "")
            o.append(f'| {p["i"]} | `{p["id"]}` | {name(p)} | {rng(p)} | {dflt(p)} | {what} | {when} |')
        return o
    def sections(items):
        s = {}
        for p in items:
            if re.match(r"^m\d+(src|dst|dep)$", p["id"]) and not p["id"].startswith(("m1src", "m1dst", "m1dep")): continue
            s.setdefault((p["box"].replace("LANE A SENDS", "LANE SENDS") or "NOT ON THE PANEL", p["page"]), []).append(p)
        return s
    LANE = ["EXCITER 1", "ENVELOPE 1", "FILTER 1", "EXCITER 2", "ENVELOPE 2", "FILTER 2", "BLENDER", "BBD RESONATOR", "FEEDBACK", "OUTPUT", "LANE SENDS", "VOICES", "ASSIGN",
            "MODULATION", "LFO 1", "LFO 2", "ENV 1", "AFTERTOUCH", "ROUTINGS", "NOT ON THE PANEL"]
    GLOB = ["HEADER", "XY", "CAULDRON", "FLAME", "BBD CHORUS", "CHORUS OUT", "BBD DELAY", "DELAY OUT", "REVERB"]
    out = [HEAD.strip().replace("@VERSION@", re.search(r'"version":\s*"([^"]+)"', open(os.path.join(ROOT, "plugin.json")).read())[1])]
    def emit(items, order, name):
        secs = sections(items)
        lost = {b for b, _ in secs} - set(order)
        if lost: sys.exit(f"make_param_guide.py: no place in the guide for the boxes {lost}")
        for b in order:
            for (box, page), its in secs.items():
                if box != b: continue
                out.append(f"\n### {box}" + (f" > {page}" if page else ""))
                if box == "ROUTINGS": out.append("\n16 of these per lane: `m1src` .. `m16src`, `m1dst` .. `m16dst`, `m1dep` .. `m16dep` (Mod 1 .. Mod 16).")
                out.append(""); out.extend(rows(its, name))
    n = len(lane)
    out.append(f"\n## Lane parameters\n\n{n} per lane. The table gives lane A: id `fb`, host name \"A Feedback\". Lane B is the same with `b_` in front of the id and \"B \" in the name: `b_fb`, \"B Feedback\".")
    emit(lane, LANE, lambda p: p["name"])
    out.append("\n## Parameters for the whole instrument")
    emit(glob, GLOB, lambda p: p["name"])
    out.append(TAIL.rstrip() + "\n")
    text = "\n".join(out)
    if "--check" in sys.argv:
        ok = os.path.exists(OUT) and open(OUT, encoding="utf-8").read() == text
        print("parameter guide: " + ("up to date" if ok else "OUT OF DATE: run python3 tools/make_param_guide.py")); sys.exit(0 if ok else 1)
    open(OUT, "w", encoding="utf-8").write(text)
    print(f"{OUT}: {n} lane parameters, {len(glob)} global")

HEAD = """
# BBrigadier @VERSION@: parameter guide

Every parameter, by the name your host shows and the id a preset file uses. Made from the plugin's own table, so the numbers are the
ones it runs on.

## How a note is made

Each voice is a string built from a delay chip:

1. **Exciters** make a strike or a stream of sound: exciter 1 and, when it is switched on, exciter 2. Each has an oscillator, noise and
   other sources (hammer, sample, FM, grains), then its own **envelope** and **filter**.
2. The **BLENDER** sets how hard each one drives the resonator.
3. The **BBD resonator** is a bucket-brigade delay as long as one period of the note, fed back into itself. That loop is what rings.
   **Feedback** sets how long, **Fb Cut** how fast the treble goes.
4. **OUTPUT**: dry/wet, the output filter, the amp envelope, level. Then the lane's tube amp.
5. The lanes are mixed (XY), pass the **Cauldron**, **chorus** and **delay**, then the **reverb** and Master.

There are two lanes, A and B, each a whole instrument.

### Two kinds of envelope

This is what surprises people most:

* **ENVELOPE 1 and 2** (Attack, Decay, Sustain, Release) open the *exciters*: they set how long the resonator is **fed**. With Feedback up,
  the loop goes on ringing by itself, so turning Sustain down to 0 hardly changes a held note.
* The **AMP envelope** (Amp Attack .. Amp Release) shapes the *finished* note, as on an ordinary synth. It does nothing until
  **Amp Amount** is up.

So for a note that stops when you let go, use Rel Damp or Amp Amount + Amp Release, not Release.

## Recipes

Start with the first one in each list.

* **Darker**: Fb Cut down; Input Cut down; Cutoff Out down; Fold and Harmonics down; Drive down.
* **Brighter**: Fb Cut up; Input Cut up; Shape towards saw or square; Harmonics up.
* **More attack**: Attack to its minimum; Dry/Wet a little lower, so the bare strike is heard; Input Cut up; Hammer or Sample Mix up; FM Punch up
  if FM is in use.
* **Softer attack**: Attack up to 20 .. 60 ms; Input Cut down; or Amp Amount 100 % with a longer Amp Attack.
* **Less reedy or nasal**: Fold, Warp and Sync to 0; Polarity to +; Shape towards sine or triangle; less Drive.
* **More body**: Level or Level 2 up; Drive up; Decay longer; Exciter 2 on, an octave down (Tune 2 at -12); Pre Drive a little with Bass up.
* **Longer or shorter ring**: Feedback for held notes; Rel Damp for what follows the key's release.
* **Even over the keyboard**: Fb Track at 100 %, Key Trk Out up.
* **More piano-like**: Stiffness near 50 %, Hammer or a piano sample as the strike, AMP envelope with a long decay and low sustain.
* **Bells and metal**: Spill at 30 .. 60 %; Harmonics or FM with ratio 1.41, 2.76 or 3.5; Stiffness high.
* **Wider**: Spread up; Unison on with Uni Width up; Chorus Send up.
* **Cleaner, less noise**: BBD Hiss 0; more BBD Stages; BBD Chip Hi-Fi; Clock Bleed 0.
* **Less CPU**: fewer Voices; Unison off; fewer BBD Stages; a chip other than Hi-Fi; reverb engine Plate or Hall.

## Preset files

A preset is a text file ending in `.preset`:

```
# a comment
name = My Bass
fb = 82
fbcut = 3200
x2on = 1
b_voices = 0
```

* One `id = value` per line. Values are plain numbers in the unit shown: ms (not seconds), Hz (not kHz), dB, %, semitones, cents. For
  choices and switches the number in front of the choice (On = 1). Where the table says "file:", those are the numbers a file takes.
* Whatever is not listed keeps its default, so a file only holds what differs. Unknown ids are skipped. A value outside the range is clamped.
* `<id>.name = Piano Hit C2` picks a sample by name (`smpfile.name`, `smp2file.name`, `b_smpfile.name` ...).

**Your own presets** go here, never into the plugin's folder (an update replaces that one):

* Windows: `%APPDATA%\\BBrigadier\\User Presets`
* Linux: `~/.local/share/BBrigadier/User Presets`

The SAVE button in the plugin writes there. A file you put there yourself appears when you next open the preset list, marked USER. The host's own
"Preset" parameter only knows the factory presets.
"""
TAIL = """
## Not in the list

* The old **Amp Env** switch (`ampon`) is hidden since 1.2. Amp Amount replaced it: On is the same as Amp Amount 100 %. Old projects and
  presets that use it still sound the same.
* **Skin**, **CPU Load**, **CPU Notice**, **Dice** and the **... Page** parameters belong to the display and do nothing to the sound.
* In the VST3 version hosts may also list "Ch 1 CC 74" and the like: they are how VST3 hands MIDI controllers to a plugin, not controls.
"""
if __name__ == "__main__": main()
