# Preset matching log (presets 15..24 vs reference recordings)

Method: PRESET_MATCHING.md. Renders: `render chord <preset> out.wav <note>` (velocity 100, HOLD 3 s), mono sum.
Numbers: ">2k a-b" = energy share above 2 kHz in that window (dB, of the window's total); "c0-10" = spectral centroid
of the first 10 ms; t-10 / t-40 = time from the peak to -10 / -40 dB (5 ms RMS). Reference audio stays in the scratch
folder (not in the project). Envelope DELAY bug (HANDOFF item 0) NOT fixed: lane B's strum offsets only work on cards
that have played before; all measurements below are single notes on fresh cards, so lane B starts with lane A
(both lanes are the same patch apart from pan / fine tune in the guitars, so it does not change the numbers).

## 15 Guitar Duet
Reference: FreePats "FSS Steel String Guitar" (Gary Campion / FlameStudios), HV samples of notes 40 / 52 / 64 / 76,
https://freepats.zenvoid.org/Guitar/steel-acoustic-guitar.html - GPL-3.0+ with the FreePats special exception
(analysis only, nothing redistributed).

| note | metric | reference | before | after |
|---|---|---|---|---|
| E4 64 | >2k 30-100 / 100-300 / 500-1000 ms | -4.8 / -8.1 / -14.4 | -21.3 / -53.4 / -59.1 | -6.1 / -10.6 / -10.8 |
| E5 76 | >2k 30-100 / 100-300 / 500-1000 ms | -2.3 / -5.1 / -11.8 | -43.5 / -63.8 / -51.0 | -6.3 / -4.5 / -8.1 |
| E5 76 | harmonics h2..h6 at 100 ms (re h1) | -3 -7 -14 -4 -8 | -26 -51 -73 -82 -82 | -3 -8 -11 -12 -12 |
| E2 40 | >2k 30-100 / 100-300 ms | -27.4 / -40.8 | -12.1 / -13.6 | -32.0 / -42.6 |
| E3 52 | >2k 100-300 / 500-1000 ms | -25.0 / -54.2 | -28.3 / -60.8 | -24.0 / -33.2 |
| all | t-40 dB (s) E2 / E3 / E4 / E5 | 3.3 / 4.2 / 3.5 / 1.6 | 3.0 / 3.0 / 2.2 / 1.4 | 3.0 / 3.0 / 2.9 / 1.6 |
| all | rms 0-300 ms vs peak (dB) E4 | 11 | 15 | 13 |

Changes: the sound moved from "loop rings, exciter plucks it" to "exciter is the string, loop colours it":
Dry/Wet 80 -> 15, exciter 1 = square + Warp 90 (narrow pulse: flat, bright harmonics) with Decay 2500 ms (Key ->
Decay -20 %: highs shorter), filter 1 at 2.5 kHz + Env 55 % / 900 ms + Key 100 % + Key -> Cutoff routing +60 %
(dark E2, bright E5), Attack 6 ms; Fb 93 -> 85; exciter 2 (owner's metallic pick) kept but +24 st, Fold 80, plus
60 % noise, high-passed at 2 kHz, 10 ms, Level 100. Level -2 -> -18 dB. E-major chord (40 47 52 56 59 64) peaks
-4.3 dBFS.

Still differs: the reference's first 10 ms is a 6-7 kHz pick click above a string that builds over ~7 ms; ours
reaches full level faster and the click is only in the first ~2.5 ms (c0-10 E2 170 Hz vs 6 kHz; at E4 0.7 vs 2 kHz).
The reference's E4 has a strong h3 / weak h2 (pluck position comb) that a pulse cannot place; the sustained upper
harmonics at E3 stay ~20 dB brighter at 0.5-1 s (the filter envelope closes to Key-tracked 2.5 kHz, not further).
Engine limit found: the BBD loop's treble loss per pass makes any loop-carried tone above ~C4 a near sine after
100 ms (before: E5 h2 -26 dB, h3 -51 dB at 100 ms); a bright plucked string can only come from the dry exciter.
A pluck-position comb / per-pass treble give-back in the loop would let the RESONATOR carry it.

## 16 12-String
Reference: the same FreePats FSS Steel String Guitar (GPL-3.0+ w/ exception), notes 40 / 52 / 64 / 76 (a 6-string:
the 12-string should be that plus an octave course, brighter).

| note | metric | reference (6-string) | before | after |
|---|---|---|---|---|
| E4 64 | >2k 30-100 / 100-300 / 500-1000 ms | -4.8 / -8.1 / -14.4 | -26.6 / -57.3 / -52.7 | -5.0 / -6.9 / -10.5 |
| E5 76 | >2k 30-100 / 100-300 ms | -2.3 / -5.1 | -40.7 / -60.5 | -2.3 / -4.0 |
| E4 64 | h2..h6 at 100 ms | -12 +5 -4 -12 -34 | +9 -24 -13 -20 -34 | -2 -2 -4 -4 -2 |
| E2 40 | >2k 100-300 / 500-1000 ms | -40.8 / -73.1 | -19.4 / -45.0 | -38.7 / -44.1 |
| all | t-40 dB (s) E2 / E4 / E5 | 3.3 / 3.5 / 1.6 | 3.0 / 2.7 / 1.5 | 3.0 / 2.9 / 1.8 |

Changes: lane A = the 15 Guitar Duet string (see above); lane B = octave course (+12 st, Warp 95, filter 3.5 kHz,
Decay 1800 ms, its own quieter pick, 9 ms delay, -3 dB). Before, the high notes were near sines after 100 ms (the
loop carried the tone). E-major chord peaks -5.0 dBFS.
Still differs / limits: a real 12-string has UNISON pairs on the top two courses (B3, E4 strings); lane B is an octave
on every key (no per-key transpose in the engine short of Split mode, which is global). The octave course comes 9 ms
AFTER the main one only on reused cards (envelope DELAY bug). Upper partials at 0.5-1 s stay brighter than the
6-string reference (intended jangle, but E3 is ~15 dB brighter there).

## 17 Church Bells
Reference: "Samariter Church Bell II (g).ogg", Wikimedia Commons, CC BY-SA 4.0
(https://commons.wikimedia.org/wiki/File:Samariter_Church_Bell_II_(g).ogg), one strike at 2.4 s. Partials re the
strike note S (= nominal / 2 = 410 Hz): hum 0.54, prime 0.95, tierce 1.16, nominal 2.0, 3.05, 4.27, 5.6, 7.1.
Rendered G4 (67). Levels in dB re the strongest partial at 0.05 s / 0.5 s; T60 from 0.5..3 s.

| partial | reference | before | after |
|---|---|---|---|
| hum 0.5 | -26 / -22 (T60 very long) | -70 / -57 | -37 / -42 |
| prime 1 | -11 / -7 (T60 52 s) | 0 / -3 (T60 16 s) | -10 / -15 (T60 18 s) |
| tierce 1.16 | -6 / -2.5 (T60 32 s) | -37 / -29 (lane B at 1.2) | -2 / -1 (T60 13 s) |
| nominal 2 | -9 / -5 (T60 5.2 s) | -22 / -33 | 0 / -7 (T60 5.5 s) |
| 3.05 | -4 / -7 (T60 3.6 s) | -29 / -40 (3.0) | -4 / -7 (T60 6.3 s) |
| 4.27 | 0 / -3 (T60 5.8 s) | -33 / -39 (4.0) | -4 / -13 (4.06; T60 6.8 s) |
| 5.6 / 7.1 | -18 / -22 | -55 / -63 (6, 7) | -13 (6.1) / -42 (7) |

Before: a prime with a weak hum and almost nothing above (every upper partial 22-55 dB down): it sounded like a
plucked string an octave down. After: the strike is led by nominal / 3.05 / ~4.1, which die in ~5 s while the
prime / tierce / hum keep ringing, as in the reference. Released keys ring on (exciter releases 3 s, Rel Damp 0).
The owner's clang (folded sine +19 st +37 ct) stays and is now ALSO the 3.05 partial: its filter opens for ~15 ms,
then lets only the partial through. Chord C4 E4 G4 C5 peaks -4.8 dBFS.
Still differs: 4.27 is at 4.06 (Warp's 2nd harmonic of the nominal: exciter tune stops at +24 st, so a partial above
4 x S needs a harmonic of a lower oscillator); 3.05 / 4.x decay a little slower than the reference; the prime is
the note itself (reference 0.95: a flat prime is part of that bell's character).
Engine limits: the loop cannot carry upper partials (the in-loop saturation + BBD filters leave the 2nd..4th
harmonics 30-60 dB under the fundamental on a struck loop at G4), so a bell takes all four oscillators; an
inharmonic-partial source (a 3rd oscillator, or exciter tune beyond +24 st) would free them.

## 21 Grand Piano
Reference: University of Iowa MIS piano, ff, C2 / C3 / C4 / C5 / C6
(https://theremin.music.uiowa.edu/MISpiano.html; "freely available ... may be used for any projects, without
restrictions").

| note | metric | reference | before | after |
|---|---|---|---|---|
| C2..C6 | >5k 0-30 ms (dB) | -56 / -49 / -32 / -45 / -51 | -25 / -26 / -29 / -34 / -41 | -40 / -46 / -54 / -51 / -41 |
| C2..C6 | >2k 500-1000 ms | -16 / -25 / -14 / -19 / -11 | -45 / -47 / -50 / -50 / -38 | -23 / -25 / -29 / -28 / -30 |
| C2 | h2..h7 at 100 ms (re h1) | +12 +19 +23 +23 +26 +26 | -2 -3 -5 -6 -7 -8 | -6 -1 +7 +7 +5 -7 |
| C3 | h2..h7 at 1 s | +11 -5 -11 -14 -18 -2 | -5 -9 -17 -23 -30 -39 | -8 -12 -29 -15 -18 -11 |
| C5 | h2..h6 at 100 ms | -16 -15 -23 -33 -40 | -29 -43 -58 -52 -60 | -22 -17 -32 -26 -45 |
| C6 | h2..h4 at 100 ms | -25 -35 -43 | -53 -51 -66 | -35 -31 -64 |
| C2..C6 | t-40 dB (s) | 16.5 / 15.8 / 5.2 / 4.3 / 2.0 | 3.6 / 4.1 / 4.2 / 3.7 / 0.7 | 4.7 / >8 / >8 / >8 / 3.4 |
| C2..C6 | rms 0-300 ms (dB) | -26.5 / -22.3 / -20.0 / -17.5 / -26.1 | -29.2 / -27.1 / -25.4 / -24.2 / -23.9 | -30 / -29 / -27 / -28 / -29 (before -4 dB level change) |

Before: a bright noise "pluck" (5 kHz share 20-30 dB above a piano's in the first 30 ms) whose harmonics vanished
within half a second (the loop carried the tone) and died in ~4 s on every key = the guitar with a longer tail.
After: the dry saw through a steep low filter (OB 24) carries a dark, lasting string; bass notes get the harmonic-
heavy, fundamental-light spectrum (output high-pass), the treble thins to near sines; two lanes give a prompt sound
and a long aftersound. 7-note chord (C2..C5) peaks -6.4 dBFS (with the reverb as before).
Still differs: the bass is ~15 dB less harmonic-heavy than the reference (h4..h7 +5..+7 vs +23..+26); C2 still
dies at ~5 s (reference 16 s): lane B's loop at 65 Hz decays faster than its 8 s exciter (Fb 97); the mid keys
(C4) ring longer than the reference's 5 s while held; no string stretch / inharmonicity (the loop is harmonic;
reference C2 partials are stretched); the hammer knock is a 4 ms triangle + noise burst, not the reference's
2 kHz "thock". OB 24 needs HQ quality: on CLEAN (MPC / ECO) the top end above 5 kHz is ~15 dB higher.
Engine wishes: stretch tuning for the loop (an allpass in the loop: piano and bell partials); exciter decay
longer than 8 s (bass strings ring 15+ s).

## 24 Electric Bass
Reference: FreePats "Finger Bass YR" (Andrea Biasior, Yamaha RBX, DI), CC0,
https://freepats.zenvoid.org/ElectricGuitar/clean-electric-bass.html - notes E1 28, A1 33, C2 36, D#2 39 (the set
has one octave; renders also checked at E2 / E3 for level).

| note | metric | reference | before | after |
|---|---|---|---|---|
| E1 | level over the first 3 s (0.5 s steps, dB) | 0 -2 -4 -4 -4 -5 | 0 -3 -6 -9 -13 -16 | -2 0 -1 -2 -2 -3 |
| E1 / C2 | first 10 ms (2.5 ms frames re peak) | -13 0 -9 -1 | -31 -25 -27 -40 (loop builds ~25 ms) | -26 ... -3 at 12 ms |
| E1 | h2..h6 at 100 ms | +5 +3 -8 -15 -9 | -9 -10 -16 -14 -28 | +2 +1 -1 -3 -6 |
| C2 | h2..h6 at 100 ms | -1 -7 -20 -27 -29 | -8 -10 -16 -15 -21 | -2 -4 -8 -12 -17 |
| D#2 | h2..h6 at 100 ms | -2 -11 -24 -32 -37 | -8 -10 -16 -16 -22 | -4 -6 -12 -16 -21 |
| E1..D#2 | >2k 30-100 ms | -53 / -45 / -53 / -53 | -52 / -50 / -49 / -46 | -67 / -69 / -70 / -70 |

Before: the loop carried the note: it took ~25 ms to build (a soft, bowed onset) and lost 16 dB in 3 s, with weak
2nd / 3rd harmonics. After: exciter sustains (Decay 4 s -> Sustain 25 %), dry share 60 %, Exciter level 30 (the
sustained feed made the loop +25 dB louder), filter 1 at 300 Hz Key 60 + a 60 ms envelope, output filter switched
from LP 1.8 kHz to a fixed BP at 180 Hz (h2 / h3 forward). E1+E2+B2 peaks -8.2 dBFS; single notes -13..-15.
Still differs: the onset still needs ~12 ms to reach full level at E1 (first cycle weak; the reference is full at
2.5 ms); a bit too much h4..h6 at E1 and a few dB too little 2 kHz finger / fret noise; E1 ~6 dB quieter than E2
(the band-pass thins it; the reference is level across the octave).

## 18 Harpsichord
Reference: Versilian Community Sample Library, "Harpsichord, French", Sustains C1..C4 (= MIDI 36 / 48 / 60 / 72,
checked by pitch), CC0, https://github.com/sgossner/VCSL (Chordophones/Zithers/Harpsichord, French).

| note | metric | reference | before | after |
|---|---|---|---|---|
| C2..C5 | >2k 100-300 ms | -11.8 / -16.0 / -11.6 / -6.4 | -16.3 / -19.5 / -38.0 / -40.5 | -12.5 / -13.3 / -10.1 / -4.4 |
| C2..C5 | >2k 500-1000 ms | -16.0 / -14.3 / -16.8 / -10.2 | -31.3 / -47.3 / -52.0 / -50.5 | -13.5 / -14.6 / -10.2 / -7.5 |
| C5 | h2..h6 at 100 ms | +10 +2 -3 -4 +3 | -10 -29 -38 -57 -60 | -1 +2 +3 -1 +1 |
| C2..C5 | t-40 dB (s; held 3 s) | 8.8 / 4.8 / 4.1 / 1.9 | 1.0 / 2.1 / 2.3 / 1.4 | 2.1 / >3 / >3 / >3 |
| C3 | first 2.5 ms centroid | 10.6 kHz | (soft pluck, ~1-2 kHz) | 4.8 kHz |

Before: a pluck whose brightness was gone in ~300 ms (C5 a near sine), dying in 1-2 s. After: a bright, lasting
string from the dry narrow pulse; the quill click on exciter 2 leads the string by ~3 ms. 6-note chord peaks
-6.2 dBFS. Lane B's 4' choir is 4 ms late only on reused cards (envelope DELAY bug).
Still differs: C5 3-4 dB too bright, C2 dies sooner than the reference (2.1 vs 8.8 s to -40 dB: exciter Decay
5 s x Key -> Decay); the quill click is weaker / lower (ref 8-10 kHz, 5k share -12..-17 dB in 30 ms vs ours
-20..-23); the real click comes ~5 ms BEFORE the string (would need the exciter DELAY, which the bug skips).

## 22 String Section
Reference: VSCO 2 Community Edition (CC0, https://github.com/sgossner/VSCO-2-CE): Cello Section susvib C1 / C3
(measured 65 / 262 Hz = MIDI 36 / 60) and Violin Section susVib A2 / C4 (measured 438 / 524 Hz = MIDI 69 / 72;
the file names' octaves do not follow one convention). Sustained 3 s; spectrum over 0.8-1.6 s.

| note | metric | reference | before | after |
|---|---|---|---|---|
| C2 36 | centroid / >2k / >5k | 417 Hz / -21 / -40 | 181 / -17.6 / -30 | 293 / -24.6 / -45 |
| C2 36 | h2..h6 at 1 s (re h1) | +14 +16 +14 +25 +18 | -27 -16 -16 -20 -24 | -17 -4 -4 -4 -7 |
| C4 60 | centroid / >2k / >5k | 489 / -14 / -29 | 627 / -13 / -27 | 667 / -15 / -33 |
| A4 69 | centroid / >2k / >5k | 1097 / -8.5 / -29 | 533 / -18 / -32 | 600 / -16 / -34 |
| A4 69 | h2..h6 | -5 -4 -14 -8 -19 | -21 -19 -23 -27 -31 | -16 -15 -18 -21 -24 |
| C5 72 | centroid / >2k / >5k | 979 / -7.6 / -22 | 731 / -13.7 / -29 | 878 / -11.9 / -28 |
| C5 72 | h2..h6 | -13 -17 -13 -18 -22 | -11 -13 -18 -25 -27 | -6 -7 -13 -16 -18 |
| all | rise to -3 dB of sustain (ms) | 110 / 30 / 290 / 80 | 90 / 50 / 40 / 30 | 120 / 90 / 70 / 40 |

Before: noise-bowed loops (fundamental-heavy, dark violins, a cello with almost no harmonics). After: each lane's saw
played dry at 70 % with a slower full-sustain attack, noise down to 8 %, an OB 24 low-pass at 6 kHz (key 35 %),
output high-pass 120 Hz, hiss 15 -> 3 (it filled the top octave). 6-note chord peaks -5.7 dBFS.
Still differs: violins (A4) ~6 dB darker than the reference (h2 / h3 -16 vs -5; dry-only A4 is h2 -13 too while C5 is
-3: not understood, possibly the detune split / vibrato smearing the harmonic peaks); the cello's fundamental still
louder than its harmonics (reference +14..+25 dB harmonics; the 12 dB/oct output high-pass at 120 Hz gives ~-4);
amplitude wobble 3 dB sd vs 1.5-2.7 (the vibrato moves the pitch through the loop's resonance).

## 23 Brass Section
Reference: VSCO 2 Community Edition (CC0, https://github.com/sgossner/VSCO-2-CE), Brass: Tenor Trombone sus F1 / C3 /
F2 v3 (measured F3 53 / C4 60 / F4 65) and Trumpet sus C3 v3 (C4 60). Started from the project file as it is now
(Dynamic unison on both lanes, the owner's choice: kept). Measured over 0.8-1.6 s of a 2 s note.

| note | metric | reference | before | after |
|---|---|---|---|---|
| F3 53 | centroid / >2k / >5k | 469 Hz / -24 / -52 (tbn) | 385 / -17 / -32 | 713 / -13 / -37 |
| F3 53 | h2..h6 at 1 s | +5 -5 -4 -6 -8 | -12 -14 -20 -20 -21 | -7 -8 -13 -14 -13 |
| C4 60 | centroid / >2k / >5k | 1188 / -12 / -35 (tpt), 846 / -25 / -49 (tbn) | 512 / -15 / -27 | 843 / -11 / -34 |
| C4 60 | h2..h7 | tpt +1 -4 -3 0 0 +1 | -11 -13 -16 -21 -22 -22 | -6 -9 -11 -15 -14 -13 |
| F4 65 | centroid / >2k / >5k | 760 / -22 / -50 (tbn) | 978 / -10 / -21 | 1234 / -7.5 / -30 |
| C4 60 | centroid over the first 300 ms (20 ms frames) | tpt 0.7 1.1 1.3 1.2 1.0 ... 1.1 | 0.8 0.4 0.3 ... 0.4 | 1.0 0.9 0.5 0.5 0.6 ... 0.7 |

Before: fundamental-heavy (h2..h6 11-22 dB down) with too much above 5 kHz: a muted, buzzy pad. After: mostly dry saw
(Dry/Wet 50 -> 25 %), resonant OB 24 formant (cut ~1 kHz, res 50 %, env 40 %, attack 25 ms), key-tracked output
high-pass 250 Hz, hiss 5 -> 1, drive 55 -> 25, heat 60 -> 30. 5-note chord peaks -6.3 dBFS.
Still differs: the top note (F4) is too bright for a trombone (the section's high notes are trumpet-like); the
brightness dips 40-80 ms after the onset (the loop dominates before the filter envelope has opened) where a trumpet
overshoots bright (1.3 kHz) - the "blat" is missing; the unison stack's pitch spread (~80 ct p-p) is wider than a real
section's (4-10 ct per player).
