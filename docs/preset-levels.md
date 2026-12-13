# Factory preset levels

The reference is −24 LUFS integrated over a 13-second stereo render. This leaves room for the sharpest plucks.
The passage plays eight isolated notes, a fast run and three sustained chords at velocities 80–112, followed by a second of decay.
Drum Resonator receives a synthetic decaying kick every 250 ms at a nominal peak of −6 dBFS. Its level depends on the input.
Real performances vary with pitch, velocity, polyphony and duration.

Run from the repository root with libebur128 development headers installed.

```sh
BBRIGADIER_TEST_RATE=44100 sh tools/preset_loudness.sh mpc
sh tools/preset_loudness.sh mpc
sh tools/preset_loudness.sh desktop
```

The default rate is 48 kHz. The MPC columns use the offline MPC DSP configuration.
All programs use the existing Master parameter. For patches with different desktop filter responses,
`master_hq` overrides the factory Master value in desktop builds. Switching quality during playback does not change the knob.
Crunch Pluck also uses +4.7 dB Lane A Level because Master tops out at +6 dB.
Master precedes the output soft clip, so lowering hot patches also reduces saturation.

| Preset | Previous MPC 48 kHz (LUFS) | MPC 48 kHz (LUFS) | MPC 44.1 kHz (LUFS) | Desktop 48 kHz (LUFS) | Highest true peak (dBTP) |
|---|---:|---:|---:|---:|---:|
| 01 Init Pluck | -22.94 | -24.03 | -24.12 | -24.03 | -6.44 |
| 02 Bowed BBD | -13.78 | -24.05 | -24.05 | -24.05 | -12.76 |
| 03 Hollow Reed | -8.22 | -23.95 | -23.94 | -23.95 | -14.76 |
| 04 Crunch Pluck | -35.11 | -24.50 | -23.48 | -24.50 | -1.88 |
| 05 Wail Lead | -16.80 | -23.98 | -23.97 | -23.98 | -17.25 |
| 06 Cello - Go Low! | -7.87 | -24.02 | -23.99 | -24.02 | -16.90 |
| 07 Cello Expressive | -15.48 | -24.04 | -23.98 | -24.04 | -15.06 |
| 08 Clock Chirp | -29.15 | -23.97 | -23.89 | -23.98 | -5.09 |
| 09 BBD Pad | -12.96 | -24.03 | -23.90 | -24.03 | -12.14 |
| 10 Split Bass / Reed | -9.60 | -24.02 | -24.02 | -24.02 | -14.57 |
| 11 Low Hum High Pluck | -19.22 | -24.00 | -23.82 | -24.00 | -11.42 |
| 12 Drum Resonator | -27.95 | -24.01 | -24.17 | -24.01 | -9.92 |
| 13 Spattering Strings | -17.50 | -24.05 | -23.89 | -23.97 | -9.10 |
| 14 Tide Is Coming | -14.07 | -24.01 | -23.84 | -24.01 | -8.72 |
| 15 Guitar Duet | -26.02 | -23.97 | -24.17 | -23.97 | -3.32 |
| 16 12-String | -30.04 | -24.14 | -23.88 | -24.14 | -4.80 |
| 17 Church Bells | -20.02 | -24.00 | -24.01 | -24.00 | -9.70 |
| 18 Harpsichord | -10.97 | -23.98 | -23.69 | -23.97 | -5.07 |
| 19 Organ | -14.94 | -24.05 | -24.33 | -24.05 | -12.26 |
| 20 Rhodes | -12.73 | -23.97 | -23.83 | -24.01 | -9.70 |
| 21 Grand Piano | -11.29 | -24.37 | -23.55 | -24.03 | -6.50 |
| 22 String Section | -22.69 | -23.98 | -23.99 | -24.02 | -8.30 |
| 23 Brass Section | -17.07 | -24.02 | -24.00 | -23.96 | -7.69 |
| 24 Electric Bass | -14.89 | -23.97 | -24.15 | -24.01 | -11.66 |
| 25 Busy Radio Space | -18.34 | -24.01 | -23.95 | -24.05 | -10.95 |
| 26 BBD MN Pad | -10.57 | -23.97 | -24.18 | -23.97 | -12.05 |
| 27 A0 Persuader | -6.97 | -24.04 | -23.97 | -24.04 | -13.85 |
| 28 Grand Piano Split | -14.74 | -24.28 | -23.78 | -24.03 | -9.39 |
| 29 Grand Piano Hammer | -15.17 | -24.32 | -23.72 | -23.98 | -9.99 |
| 30 Grand - Steinway Study | — | -24.21 | -23.80 | -24.21 | -5.98 |
| 31 Grand - Steel and Felt | — | -23.82 | -23.84 | -23.82 | -9.17 |
