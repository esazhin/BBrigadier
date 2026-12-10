# Brief: match presets 15..24 against real reference recordings

For an agent. Read CLAUDE.md first. Eugene's verdict on the first takes (2026-12-10): the attacks are all soft
"nylon string" plucks with different sustains (Grand Piano = the guitar with a longer tail). Coloured / flavoured is
fine (it is a BBD resonator synth), but each preset must carry its instrument's ATTACK and spectral character.
Method: compare each preset with a freely available recording of the real instrument, by measurement, and iterate.

## References (free, licence allows analysis; keep them OUTSIDE the project, in your scratch folder)
Untrusted downloads: each into its own empty directory; analyse with `python3 -I`.
- University of Iowa MIS (theremin.music.uiowa.edu/MIS.html): piano, strings, brass, guitar-ish, single notes.
- VSCO 2 Community Edition (CC0, github versilian/VSCO-2-CE): strings, brass, organ, harpsichord, upright piano.
- Salamander Grand Piano (CC-BY), Freesound CC0 searches for: church bell, Rhodes / electric piano, 12-string guitar,
  acoustic guitar, electric bass (DI), harpsichord, pipe organ.
Use the same notes / velocities as your renders (e.g. C2, C3, C4, C5, mf and f).

## Measure, reference vs render (numpy)
- Attack: onset to peak time; spectral centroid and energy above 2 / 5 kHz in the first 10, 30, 100 ms; the
  hammer / pick / chiff transient (noise vs tonal).
- Harmonic levels h1..h12 at 100 ms and 1 s; per-partial decay rates (T60 per harmonic); inharmonicity (piano
  stretch, bell partials).
- Overall decay (T20 / T60), release, level across the keyboard (C2 vs C5).
Write a small tools/scratch script that prints both side by side; iterate preset values until the shape matches
(not the exact numbers: the BBD colours it).

## What we already learned (use it)
- A long exciter (25 ms of a saw) BOWS the loop = a scrape; a hit is a short (2..6 ms) burst, the loop rings.
- Bright / metallic attack: exciter 2 as a short (4..6 ms) folded sine, inharmonic (e.g. +19 st +37 ct) - see
  15 Guitar Duet, 17 Church Bells.
- Timbre of held tones: the WAVE page (WARP = even harmonics, FOLD = odd, SYNC = formant-ish). 19 Organ uses sine +
  warp 20 + fold 30 (principal pipe); a plain sine into the loop gives odd harmonics (stopped pipe).
- Ringing sounds lose treble every pass (BBD filters: -3.7 dB / pass at 6 kHz): use Fb Cut 20k, Drive 0, In Cut
  high; the attack's brightness has to come from the exciter (and its dry share, MIX < 100 %), not the loop.
- Low plucks are ~10 dB quieter than high: Key -> Level routings (Level Out caps at +6 dB).
- BUG (HANDOFF.md item 0): the envelope DELAY is skipped on a card's first note - fix it first, or the lane offsets
  in Guitar Duet / 12-String / Harpsichord / Brass don't work.

## Rules
Only edit Content/Presets/15..24 (and add new ones if asked); no source changes (if the engine lacks something,
REPORT it with the measurement that shows it). Check every id against src/ExciteBBD.cpp. Chord peaks -12..-3 dBFS.
Report per preset: reference used (URL + licence), before / after numbers, what still differs.
