#!/usr/bin/env python3
# make_samples.py - the synthetic factory samples for the SAMPLE exciter (Content/Samples), 48 kHz 16-bit mono.
# A note name ending a file name is its root key (voice/sample_player.h: sampleRoot); none = C4.
# 01 Piano Hit C2 / 02 Piano Hit C6 are Eugene's own recordings (not made here). usage: python3 tools/make_samples.py [out dir]
import os, sys, wave
import numpy as np

SR = 48000
rng = np.random.default_rng(20261213)
out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Content", "Samples")


def hz(midi): return 440.0 * 2 ** ((midi - 69) / 12)


def t_(sec): return np.arange(int(sec * SR)) / SR


def bp(x, f, q):
    # RBJ band-pass (constant 0 dB peak), run as a plain loop-free IIR via lfilter-like recursion
    w = 2 * np.pi * f / SR; a = np.sin(w) / (2 * q)
    b0, b2, a0, a1, a2 = a, -a, 1 + a, -2 * np.cos(w), 1 - a
    y = np.zeros_like(x); x1 = x2 = y1 = y2 = 0.0
    for i, v in enumerate(x):
        o = (b0 * v + b2 * x2 - a1 * y1 - a2 * y2) / a0
        x2, x1, y2, y1 = x1, v, y1, o; y[i] = o
    return y


def lp1(x, f):
    g = 1 - np.exp(-2 * np.pi * f / SR); y = np.zeros_like(x); s = 0.0
    for i, v in enumerate(x): s += g * (v - s); y[i] = s
    return y


def modes(root, ratios, amps, decays, sec, attack=0.0005):
    t = t_(sec); y = np.zeros_like(t)
    for r, a, d in zip(ratios, amps, decays):
        y += a * np.sin(2 * np.pi * hz(root) * r * t + rng.uniform(0, 6.28)) * np.exp(-t / d)
    return y * np.minimum(1, t / attack)


def save(name, y):
    y = y / (np.max(np.abs(y)) + 1e-9) * 0.89                 # -1 dBFS
    n = int(0.004 * SR); y[-n:] *= np.linspace(1, 0, n)
    with wave.open(os.path.join(out, name + ".wav"), "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes((np.clip(y, -1, 1) * 32767).astype("<i2").tobytes())
    print(name, f"{len(y) / SR:.2f} s")


os.makedirs(out, exist_ok=True)
# soft mallet on a wooden bar (marimba-like 1 : 3.9 : 9.2), felt attack
save("03 Felt Mallet C4", lp1(modes(60, [1, 3.9, 9.2], [1, 0.35, 0.12], [0.45, 0.12, 0.04], 1.2, 0.002), 5000))
# a knuckle on a wooden box: short noise through body resonances
nz = rng.standard_normal(int(0.25 * SR)) * np.exp(-t_(0.25) / 0.012)
save("04 Wood Knock", bp(nz, 180, 6) + 0.7 * bp(nz, 420, 8) + 0.4 * bp(nz, 1150, 10) + 0.15 * nz * np.exp(-t_(0.25) / 0.002))
# struck metal: inharmonic plate / bell partials
save("05 Metal Ping A4", modes(69, [1, 2.76, 5.40, 8.93, 13.34], [1, 0.6, 0.4, 0.25, 0.15], [1.6, 0.9, 0.5, 0.3, 0.15], 2.5))
# glass tap: high, short, bright
save("06 Glass Tap C6", modes(84, [1, 2.32, 4.25, 6.63], [1, 0.5, 0.3, 0.2], [0.35, 0.15, 0.08, 0.05], 0.8, 0.0002))
# a plectrum scraping a wound string: noise with a falling resonance
n = int(0.18 * SR); sw = rng.standard_normal(n); fc = np.geomspace(3500, 900, n); g = np.zeros(n); s1 = s2 = 0.0
for i in range(n):   # state-variable band-pass with a moving centre
    f = 2 * np.sin(np.pi * fc[i] / SR); s2 += f * s1; s1 += f * (sw[i] - s2 - 0.25 * s1); g[i] = s1
save("07 Pick Scrape", g * np.minimum(1, t_(0.18) / 0.003) * np.exp(-t_(0.18) / 0.06))
# breath: band-passed noise swelling in and out
br = rng.standard_normal(int(0.9 * SR)); env = np.sin(np.pi * np.minimum(1, t_(0.9) / 0.9)) ** 1.5
save("08 Breath", (bp(br, 900, 1.2) + 0.5 * bp(br, 2400, 2)) * env)
# kick: a falling sine with a click
tk = t_(0.6); ph = 2 * np.pi * np.cumsum(45 + 140 * np.exp(-tk / 0.03)) / SR
save("09 Kick C1", np.sin(ph) * np.exp(-tk / 0.22) + 0.3 * rng.standard_normal(len(tk)) * np.exp(-tk / 0.002))
# a bowed / rubbed string onset: a stick-slip sawtooth with rosin noise, C3
tb = t_(1.0); saw = 2 * ((hz(48) * tb + 0.03 * rng.standard_normal(len(tb)).cumsum() / SR * 50) % 1) - 1
save("10 Bow Rosin C3", lp1(saw + 0.3 * rng.standard_normal(len(tb)), 3500) * np.minimum(1, tb / 0.06) * np.exp(-tb / 0.6))
