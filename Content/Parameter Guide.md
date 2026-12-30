# BBrigadier 1.2.0: parameter guide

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

* Windows: `%APPDATA%\BBrigadier\User Presets`
* Linux: `~/.local/share/BBrigadier/User Presets`

The SAVE button in the plugin writes there. A file you put there yourself appears when you next open the preset list, marked USER. The host's own
"Preset" parameter only knows the factory presets.

## Lane parameters

255 per lane. The table gives lane A: id `fb`, host name "A Feedback". Lane B is the same with `b_` in front of the id and "B " in the name: `b_fb`, "B Feedback".

### EXCITER 1 > OSC

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 0 | `exshape` | A Shape | Sine .. Square (file: 0 .. 3) | Saw | Wave of the oscillator, morphing sine > triangle > saw > square. More harmonics = a brighter, richer strike. | Exciter 1 is on |
| 1 | `extune` | A Tune | -24 st .. 24 st | 0 st | Oscillator pitch in semitones against the key. The note you hear stays the resonator's; this changes which of its harmonics get fed. | Exciter 1 is on |
| 2 | `exfine` | A Fine | -100 ct .. 100 ct | 0 ct | Fine pitch of the oscillator. A few cents against the resonator give slow beating. | Exciter 1 is on |
| 3 | `exnoise` | A Noise Mix | 0 % .. 100 % | 0 % | Crossfades the oscillator into noise. Breath, bow, hammer and pick noise. | Exciter 1 is on |
| 4 | `nrate` | A Noise Rate | 100 Hz .. White (file: 100 .. 48000) | White | Rate of the noise: low = crunchy, stepped; White = full noise. | Exciter 1 is on; Noise Mix is up |
| 195 | `ex1on` | A Exciter 1 | 0 = Off, 1 = On | On | Switches exciter 1 on or off. |  |

### EXCITER 1 > EXT

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 5 | `exext` | A Ext In | Off .. Input only (file: 0 .. 100) | Off | Feeds the plugin's audio input or sidechain into exciter 1: up to 50 % added, above that the oscillator fades out until only the input is left. | Exciter 1 is on; something is routed to the plugin's input |

### EXCITER 1 > WAVE

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 161 | `exwarp` | A Warp | Off .. 100 % (file: 0 .. 100) | Off | Squeezes one half of the wave: pulse width on a square, a sharper, more nasal tone on the others. | Exciter 1 is on |
| 162 | `exsync` | A Sync | Off .. 100% x8 (file: 0 .. 100) | Off | Hard sync, up to 8 times the pitch: the tearing lead sound. | Exciter 1 is on |
| 163 | `exfold` | A Fold | Off .. 100 % (file: 0 .. 100) | Off | Wave folder: adds metallic, reedy harmonics. | Exciter 1 is on |

### EXCITER 1 > GRAIN

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 176 | `grmix` | A Grain Mix | 0 % .. 100 % | 0 % | Replaces the exciter with a cloud of short grains of itself. | Exciter 1 is on |
| 179 | `grsize` | A Grain Size | 5 ms .. 400 ms | 60 ms | Length of a grain. Short = buzz, long = smooth. | Exciter 1 is on; the exciter's Grain Mix is up |
| 180 | `grdens` | A Grain Density | 1 /s .. 200 /s | 30 /s | Grains per second. | Exciter 1 is on; the exciter's Grain Mix is up |
| 181 | `grspread` | A Grain Spread | 0 % .. 100 % | 20 % | How far apart in the captured sound the grains start. | Exciter 1 is on; the exciter's Grain Mix is up |
| 182 | `grpitch` | A Grain Pitch | 0.0 st .. 12.0 st | 0.0 st | Random pitch per grain, up or down. | Exciter 1 is on; the exciter's Grain Mix is up |
| 183 | `grfrz` | A Grain Freeze | 0 = Off, 1 = On | On | Keeps the strike and plays grains of it for as long as the key is held, so a pluck sustains. | Exciter 1 is on; the exciter's Grain Mix is up |

### EXCITER 1 > HAMMER

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 208 | `hammix` | A Hammer | 0 % .. 100 % | 0 % | Replaces the oscillator with a modelled hammer hitting the string; velocity changes its tone, not only its level. | Exciter 1 is on |
| 209 | `hamhard` | A Hardness | Felt 0 .. Steel 100 (file: 0 .. 100) | Felt/Wood 30 | Material of the hammer: felt, wood, steel. Harder = brighter and shorter contact. | Exciter 1 is on; the exciter's Hammer is up |
| 210 | `hammass` | A Mass | Light 0 .. Press 100 (file: 0 .. 100) | Hammer 40 | Weight of the hammer. Heavier = longer contact: rounder and louder. | Exciter 1 is on; the exciter's Hammer is up |
| 211 | `hampos` | A Strike Pos | 2.0 % .. 50.0 % | 12.5 % | Where it strikes along the string: 12.5 % takes out every 8th harmonic, 50 % every 2nd. | Exciter 1 is on; the exciter's Hammer is up |
| 212 | `hamthud` | A Thud | 0 % .. 100 % | 0 % | Knock of the body under the strike. | Exciter 1 is on; the exciter's Hammer is up |
| 213 | `hamthz` | A Thud Pitch | 25 Hz .. 400 Hz | 80 Hz | Pitch of that knock. | Exciter 1 is on; the exciter's Thud is up |

### EXCITER 1 > SAMPLE

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 214 | `smpmix` | A Sample Mix | 0 % .. 100 % | 0 % | Replaces the oscillator with a recorded sample as the strike. | Exciter 1 is on |
| 215 | `smpfile` | A Sample File | 0 = Piano Hit C2, 1 = Piano Hit C6, 2 = Felt Mallet C4, 3 = Wood Knock, 4 = Metal Ping A4, 5 = Glass Tap C6, 6 = Pick Scrape, 7 = Breath, 8 = Kick C1, 9 = Bow Rosin C3 | Piano Hit C2 | Which file of the Samples folder. In a preset file write "<id>.name = Piano Hit C2": the name wins over the number. | Exciter 1 is on; the exciter's Sample Mix is up |
| 216 | `smpstart` | A Sample Start | 0.0 % .. 100.0 % | 0.0 % | Where in the file it starts. | Exciter 1 is on; the exciter's Sample Mix is up |
| 217 | `smplen` | A Sample Length | 5 ms .. Full (file: 5 .. 2000) | 80 ms | How much of the file is played. Short = only its attack. | Exciter 1 is on; the exciter's Sample Mix is up |
| 218 | `smpkey` | A Sample Key | 0 % .. 100 % | 100 % | 100 % = the sample follows the keys, 0 % = always its own pitch. | Exciter 1 is on; the exciter's Sample Mix is up |
| 219 | `smptune` | A Sample Tune | -24.0 st .. 24.0 st | 0.0 st | Pitch of the sample. | Exciter 1 is on; the exciter's Sample Mix is up |

### EXCITER 1 > FM

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 230 | `fmmix` | A FM Mix | 0 % .. 100 % | 0 % | Replaces the oscillator with a two-operator FM strike: electric piano, bell, metal. | Exciter 1 is on |
| 231 | `fmpunch` | A FM Punch | 0 % .. 100 % | 33 % | How much of the FM strike is heard directly, ahead of the resonator. | Exciter 1 is on; the exciter's FM Mix is up |
| 232 | `fmdepth` | A FM Depth | 0 % .. 100 % | 60 % | How many overtones the FM makes: bright or dull. | Exciter 1 is on; the exciter's FM Mix is up |
| 233 | `fmratio` | A FM Ratio | 0 = 0.5, 1 = 1, 2 = 2, 3 = 3, 4 = 5, 5 = 7, 6 = 1.41, 7 = 2.76, 8 = 3.5 | 1 | Which overtones: whole numbers are harmonic, 1.41 / 2.76 / 3.5 metallic. | Exciter 1 is on; the exciter's FM Mix is up |

### ENVELOPE 1 > AMP

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 7 | `edly` | A Delay | 0.00 ms .. 2.00 s (file: 0 .. 2000) | 0.00 ms | Time before exciter 1 starts. | Exciter 1 is on |
| 8 | `eatt` | A Attack | 0.03 ms .. 5.00 s (file: 0.03 .. 5000) | 0.16 ms | Fade-in of exciter 1. Short = plucked or struck, long = bowed or blown. | Exciter 1 is on |
| 9 | `edec` | A Decay | 1.0 ms .. 8.00 s (file: 1 .. 8000) | 40 ms | How long the strike lasts. Longer feeds the resonator more: fuller and less plucky. | Exciter 1 is on |
| 10 | `esus` | A Sustain | 0 % .. 100 % | 0 % | How much exciter 1 goes on feeding while the key is held. It hardly changes a note whose Feedback is high, since the loop keeps ringing by itself. | Exciter 1 is on |
| 11 | `erel` | A Release | 1.0 ms .. 8.00 s (file: 1 .. 8000) | 60 ms | How long exciter 1 goes on after the key is let go. | Exciter 1 is on |
| 12 | `evel` | A Velocity | 0 % .. 100 % | 70 % | How much key velocity changes exciter 1's level. | Exciter 1 is on |

### ENVELOPE 1 > FILTER

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 114 | `f1env` | A Env Amt 1 | -100 % .. 100 % | 0 % | How far this filter's envelope moves the cutoff; negative = downwards. | Exciter 1 is on |
| 120 | `f1dly` | A F Delay 1 | 0.00 ms .. 2.00 s (file: 0 .. 2000) | 0.00 ms | Time before this filter envelope starts. | Exciter 1 is on; its Env Amt is not 0 |
| 121 | `f1att` | A F Attack 1 | 0.03 ms .. 5.00 s (file: 0.03 .. 5000) | 0.32 ms | Attack of this filter envelope. | Exciter 1 is on; its Env Amt is not 0 |
| 122 | `f1dec` | A F Decay 1 | 1.0 ms .. 8.00 s (file: 1 .. 8000) | 300 ms | Decay of this filter envelope. | Exciter 1 is on; its Env Amt is not 0 |
| 123 | `f1sus` | A F Sustain 1 | 0 % .. 100 % | 0 % | Level this filter envelope holds. | Exciter 1 is on; its Env Amt is not 0 |
| 124 | `f1rel` | A F Release 1 | 1.0 ms .. 8.00 s (file: 1 .. 8000) | 300 ms | Release of this filter envelope. | Exciter 1 is on; its Env Amt is not 0 |

### ENVELOPE 1 > FM

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 234 | `fmdly` | A FM Delay | 0 ms .. 2000 ms | 0 ms | Time before the FM envelope starts. | Exciter 1 is on; the exciter's FM Mix is up (exciter 1's also moves Harmonics) |
| 235 | `fmatt` | A FM Attack | 0.03 ms .. 5000.00 ms | 0.03 ms | Attack of the FM's overtones. | Exciter 1 is on; the exciter's FM Mix is up (exciter 1's also moves Harmonics) |
| 236 | `fmdec` | A FM Decay | 1 ms .. 8000 ms | 300 ms | How fast the overtones fall to FM Sustain. | Exciter 1 is on; the exciter's FM Mix is up (exciter 1's also moves Harmonics) |
| 237 | `fmsus` | A FM Sustain | 0 % .. 100 % | 100 % | Overtones left while the key is held. | Exciter 1 is on; the exciter's FM Mix is up (exciter 1's also moves Harmonics) |
| 238 | `fmrel` | A FM Release | 1 ms .. Hold (file: 1 .. 8000) | Hold | How fast they go after the key is let go; Hold = they stay while the note rings. | Exciter 1 is on; the exciter's FM Mix is up (exciter 1's also moves Harmonics) |
| 239 | `fmamt` | A FM Amount | 0 % .. 100 % | 100 % | How much of the FM's overtones is mixed in; 0 leaves the bare note. | Exciter 1 is on; the exciter's FM Mix is up (exciter 1's also moves Harmonics) |

### FILTER 1 > MAIN

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 112 | `f1cut` | A Cutoff 1 | 20 Hz .. 20.0 kHz (file: 20 .. 20000) | 20.0 kHz | Cutoff of the filter on exciter 1, before the resonator: the colour of the strike, not of the ring. | Exciter 1 is on |
| 113 | `f1res` | A Resonance 1 | 0 % .. 100 % | 0 % | Peak at the cutoff. | Exciter 1 is on |
| 117 | `f1mode` | A Flt Mode 1 | LP .. HP (file: 0 .. 100) | LP | Low-pass (0) through band-pass (50) to high-pass (100). | Exciter 1 is on |
| 155 | `f1model` | A Model 1 | 0 = CLEAN, 1 = OB 12, 2 = OB 24, 3 = LADDER, 4 = DIODE, 5 = K35, 6 = WARM, 7 = SURGE | CLEAN | Which analogue filter is modelled. | Exciter 1 is on; Quality is HQ (ECO always plays CLEAN) |

### FILTER 1 > MORE

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 115 | `f1key` | A Key Trk 1 | 0 % .. 100 % | 0 % | How far the cutoff follows the keys. Keeps high notes from getting dull. | Exciter 1 is on |
| 116 | `f1vel` | A Vel>Flt 1 | 0 % .. 100 % | 0 % | Harder notes are brighter. | Exciter 1 is on |
| 118 | `f1drv` | A Flt Drive 1 | 0 % .. 100 % | 0 % | Drive into the filter: warmer, then dirtier. | Exciter 1 is on |
| 119 | `f1acc` | A Accent 1 | 0 % .. 100 % | 0 % | Extra cutoff and snap on hard notes only. | Exciter 1 is on |

### EXCITER 2 > OSC

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 13 | `x2on` | A Exciter 2 | 0 = Off, 1 = On | Off | Switches exciter 2 on. Off costs no CPU and silences everything named "2". |  |
| 15 | `x2shape` | A Shape 2 | Sine .. Square (file: 0 .. 3) | Sine | Wave of the oscillator, morphing sine > triangle > saw > square. More harmonics = a brighter, richer strike. | Exciter 2 is on |
| 16 | `x2tune` | A Tune 2 | -24 st .. 24 st | 12 st | Oscillator pitch in semitones against the key. The note you hear stays the resonator's; this changes which of its harmonics get fed. | Exciter 2 is on |
| 17 | `x2fine` | A Fine 2 | -100 ct .. 100 ct | 0 ct | Fine pitch of the oscillator. A few cents against the resonator give slow beating. | Exciter 2 is on |
| 18 | `x2noise` | A Noise Mix 2 | 0 % .. 100 % | 0 % | Crossfades the oscillator into noise. Breath, bow, hammer and pick noise. | Exciter 2 is on |
| 19 | `x2nrate` | A Noise Rate 2 | 100 Hz .. White (file: 100 .. 48000) | White | Rate of the noise: low = crunchy, stepped; White = full noise. | Exciter 2 is on; Noise Mix is up |

### EXCITER 2 > WAVE

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 164 | `x2warp` | A Warp 2 | Off .. 100 % (file: 0 .. 100) | Off | Squeezes one half of the wave: pulse width on a square, a sharper, more nasal tone on the others. | Exciter 2 is on |
| 165 | `x2sync` | A Sync 2 | Off .. 100% x8 (file: 0 .. 100) | Off | Hard sync, up to 8 times the pitch: the tearing lead sound. | Exciter 2 is on |
| 166 | `x2fold` | A Fold 2 | Off .. 100 % (file: 0 .. 100) | Off | Wave folder: adds metallic, reedy harmonics. | Exciter 2 is on |

### EXCITER 2 > GRAIN

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 184 | `gr2mix` | A Grain 2 Mix | 0 % .. 100 % | 0 % | Replaces the exciter with a cloud of short grains of itself. | Exciter 2 is on |
| 187 | `gr2size` | A Grain 2 Size | 5 ms .. 400 ms | 60 ms | Length of a grain. Short = buzz, long = smooth. | Exciter 2 is on; the exciter's Grain Mix is up |
| 188 | `gr2dens` | A Grain 2 Density | 1 /s .. 200 /s | 30 /s | Grains per second. | Exciter 2 is on; the exciter's Grain Mix is up |
| 189 | `gr2spread` | A Grain 2 Spread | 0 % .. 100 % | 20 % | How far apart in the captured sound the grains start. | Exciter 2 is on; the exciter's Grain Mix is up |
| 190 | `gr2pitch` | A Grain 2 Pitch | 0.0 st .. 12.0 st | 0.0 st | Random pitch per grain, up or down. | Exciter 2 is on; the exciter's Grain Mix is up |
| 191 | `gr2frz` | A Grain 2 Freeze | 0 = Off, 1 = On | On | Keeps the strike and plays grains of it for as long as the key is held, so a pluck sustains. | Exciter 2 is on; the exciter's Grain Mix is up |

### EXCITER 2 > SAMPLE

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 220 | `smp2mix` | A Sample 2 Mix | 0 % .. 100 % | 0 % | Replaces the oscillator with a recorded sample as the strike. | Exciter 2 is on |
| 221 | `smp2file` | A Sample 2 File | 0 = Piano Hit C2, 1 = Piano Hit C6, 2 = Felt Mallet C4, 3 = Wood Knock, 4 = Metal Ping A4, 5 = Glass Tap C6, 6 = Pick Scrape, 7 = Breath, 8 = Kick C1, 9 = Bow Rosin C3 | Piano Hit C2 | Which file of the Samples folder. In a preset file write "<id>.name = Piano Hit C2": the name wins over the number. | Exciter 2 is on; the exciter's Sample Mix is up |
| 222 | `smp2start` | A Sample 2 Start | 0.0 % .. 100.0 % | 0.0 % | Where in the file it starts. | Exciter 2 is on; the exciter's Sample Mix is up |
| 223 | `smp2len` | A Sample 2 Length | 5 ms .. Full (file: 5 .. 2000) | 80 ms | How much of the file is played. Short = only its attack. | Exciter 2 is on; the exciter's Sample Mix is up |
| 224 | `smp2key` | A Sample 2 Key | 0 % .. 100 % | 100 % | 100 % = the sample follows the keys, 0 % = always its own pitch. | Exciter 2 is on; the exciter's Sample Mix is up |
| 225 | `smp2tune` | A Sample 2 Tune | -24.0 st .. 24.0 st | 0.0 st | Pitch of the sample. | Exciter 2 is on; the exciter's Sample Mix is up |

### EXCITER 2 > HAMMER

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 240 | `ham2mix` | A Hammer 2 | 0 % .. 100 % | 0 % | Replaces the oscillator with a modelled hammer hitting the string; velocity changes its tone, not only its level. | Exciter 2 is on |
| 241 | `ham2hard` | A Hardness 2 | Felt 0 .. Steel 100 (file: 0 .. 100) | Felt/Wood 30 | Material of the hammer: felt, wood, steel. Harder = brighter and shorter contact. | Exciter 2 is on; the exciter's Hammer is up |
| 242 | `ham2mass` | A Mass 2 | Light 0 .. Press 100 (file: 0 .. 100) | Hammer 40 | Weight of the hammer. Heavier = longer contact: rounder and louder. | Exciter 2 is on; the exciter's Hammer is up |
| 243 | `ham2pos` | A Strike Pos 2 | 2.0 % .. 50.0 % | 12.5 % | Where it strikes along the string: 12.5 % takes out every 8th harmonic, 50 % every 2nd. | Exciter 2 is on; the exciter's Hammer is up |
| 244 | `ham2thud` | A Thud 2 | 0 % .. 100 % | 0 % | Knock of the body under the strike. | Exciter 2 is on; the exciter's Hammer is up |
| 245 | `ham2thz` | A Thud Pitch 2 | 25 Hz .. 400 Hz | 80 Hz | Pitch of that knock. | Exciter 2 is on; the exciter's Thud is up |

### EXCITER 2 > FM

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 246 | `fm2mix` | A FM 2 Mix | 0 % .. 100 % | 0 % | Replaces the oscillator with a two-operator FM strike: electric piano, bell, metal. | Exciter 2 is on |
| 247 | `fm2punch` | A FM 2 Punch | 0 % .. 100 % | 33 % | How much of the FM strike is heard directly, ahead of the resonator. | Exciter 2 is on; the exciter's FM Mix is up |
| 248 | `fm2depth` | A FM 2 Depth | 0 % .. 100 % | 60 % | How many overtones the FM makes: bright or dull. | Exciter 2 is on; the exciter's FM Mix is up |
| 249 | `fm2ratio` | A FM 2 Ratio | 0 = 0.5, 1 = 1, 2 = 2, 3 = 3, 4 = 5, 5 = 7, 6 = 1.41, 7 = 2.76, 8 = 3.5 | 1 | Which overtones: whole numbers are harmonic, 1.41 / 2.76 / 3.5 metallic. | Exciter 2 is on; the exciter's FM Mix is up |

### ENVELOPE 2 > AMP

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 21 | `x2dly` | A Delay 2 | 0.00 ms .. 2.00 s (file: 0 .. 2000) | 0.00 ms | Time before exciter 1 starts. | Exciter 2 is on |
| 22 | `x2att` | A Attack 2 | 0.03 ms .. 5.00 s (file: 0.03 .. 5000) | 0.16 ms | Fade-in of exciter 1. Short = plucked or struck, long = bowed or blown. | Exciter 2 is on |
| 23 | `x2dec` | A Decay 2 | 1.0 ms .. 8.00 s (file: 1 .. 8000) | 40 ms | How long the strike lasts. Longer feeds the resonator more: fuller and less plucky. | Exciter 2 is on |
| 24 | `x2sus` | A Sustain 2 | 0 % .. 100 % | 0 % | How much exciter 1 goes on feeding while the key is held. It hardly changes a note whose Feedback is high, since the loop keeps ringing by itself. | Exciter 2 is on |
| 25 | `x2rel` | A Release 2 | 1.0 ms .. 8.00 s (file: 1 .. 8000) | 60 ms | How long exciter 1 goes on after the key is let go. | Exciter 2 is on |
| 26 | `x2vel` | A Velocity 2 | 0 % .. 100 % | 70 % | How much key velocity changes exciter 1's level. | Exciter 2 is on |

### ENVELOPE 2 > FILTER

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 127 | `f2env` | A Env Amt 2 | -100 % .. 100 % | 0 % | How far this filter's envelope moves the cutoff; negative = downwards. | Exciter 2 is on |
| 133 | `f2dly` | A F Delay 2 | 0.00 ms .. 2.00 s (file: 0 .. 2000) | 0.00 ms | Time before this filter envelope starts. | Exciter 2 is on; its Env Amt is not 0 |
| 134 | `f2att` | A F Attack 2 | 0.03 ms .. 5.00 s (file: 0.03 .. 5000) | 0.32 ms | Attack of this filter envelope. | Exciter 2 is on; its Env Amt is not 0 |
| 135 | `f2dec` | A F Decay 2 | 1.0 ms .. 8.00 s (file: 1 .. 8000) | 300 ms | Decay of this filter envelope. | Exciter 2 is on; its Env Amt is not 0 |
| 136 | `f2sus` | A F Sustain 2 | 0 % .. 100 % | 0 % | Level this filter envelope holds. | Exciter 2 is on; its Env Amt is not 0 |
| 137 | `f2rel` | A F Release 2 | 1.0 ms .. 8.00 s (file: 1 .. 8000) | 300 ms | Release of this filter envelope. | Exciter 2 is on; its Env Amt is not 0 |

### ENVELOPE 2 > FM

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 250 | `fm2dly` | A FM 2 Delay | 0 ms .. 2000 ms | 0 ms | Time before the FM envelope starts. | Exciter 2 is on; the exciter's FM Mix is up (exciter 1's also moves Harmonics) |
| 251 | `fm2att` | A FM 2 Attack | 0.03 ms .. 5000.00 ms | 0.03 ms | Attack of the FM's overtones. | Exciter 2 is on; the exciter's FM Mix is up (exciter 1's also moves Harmonics) |
| 252 | `fm2dec` | A FM 2 Decay | 1 ms .. 8000 ms | 300 ms | How fast the overtones fall to FM Sustain. | Exciter 2 is on; the exciter's FM Mix is up (exciter 1's also moves Harmonics) |
| 253 | `fm2sus` | A FM 2 Sustain | 0 % .. 100 % | 100 % | Overtones left while the key is held. | Exciter 2 is on; the exciter's FM Mix is up (exciter 1's also moves Harmonics) |
| 254 | `fm2rel` | A FM 2 Release | 1 ms .. Hold (file: 1 .. 8000) | Hold | How fast they go after the key is let go; Hold = they stay while the note rings. | Exciter 2 is on; the exciter's FM Mix is up (exciter 1's also moves Harmonics) |
| 255 | `fm2amt` | A FM 2 Amount | 0 % .. 100 % | 100 % | How much of the FM's overtones is mixed in; 0 leaves the bare note. | Exciter 2 is on; the exciter's FM Mix is up (exciter 1's also moves Harmonics) |

### FILTER 2 > MAIN

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 125 | `f2cut` | A Cutoff 2 | 20 Hz .. 20.0 kHz (file: 20 .. 20000) | 20.0 kHz | Cutoff of the filter on exciter 1, before the resonator: the colour of the strike, not of the ring. | Exciter 2 is on |
| 126 | `f2res` | A Resonance 2 | 0 % .. 100 % | 0 % | Peak at the cutoff. | Exciter 2 is on |
| 130 | `f2mode` | A Flt Mode 2 | LP .. HP (file: 0 .. 100) | LP | Low-pass (0) through band-pass (50) to high-pass (100). | Exciter 2 is on |
| 156 | `f2model` | A Model 2 | 0 = CLEAN, 1 = OB 12, 2 = OB 24, 3 = LADDER, 4 = DIODE, 5 = K35, 6 = WARM, 7 = SURGE | CLEAN | Which analogue filter is modelled. | Exciter 2 is on; Quality is HQ (ECO always plays CLEAN) |

### FILTER 2 > MORE

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 128 | `f2key` | A Key Trk 2 | 0 % .. 100 % | 0 % | How far the cutoff follows the keys. Keeps high notes from getting dull. | Exciter 2 is on |
| 129 | `f2vel` | A Vel>Flt 2 | 0 % .. 100 % | 0 % | Harder notes are brighter. | Exciter 2 is on |
| 131 | `f2drv` | A Flt Drive 2 | 0 % .. 100 % | 0 % | Drive into the filter: warmer, then dirtier. | Exciter 2 is on |
| 132 | `f2acc` | A Accent 2 | 0 % .. 100 % | 0 % | Extra cutoff and snap on hard notes only. | Exciter 2 is on |

### BLENDER

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 6 | `exlvl` | A Level | 0 % .. 100 % | 70 % | How hard exciter 1 drives the resonator. More is louder and also denser, since the loop saturates. |  |
| 20 | `x2lvl` | A Level 2 | 0 % .. 100 % | 70 % | How hard exciter 2 drives the resonator. | Exciter 2 is on |
| 138 | `heat` | A Heat | 0 % .. 100 % | 0 % | Saturates the middle of the exciter mix, around Color: more bite and body in the strike. |  |
| 139 | `color` | A Color | 200 Hz .. 5000 Hz | 1000 Hz | The centre of what Heat drives. | Heat is up |

### BBD RESONATOR > MAIN

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 27 | `incut` | A Input Cut | 40 Hz .. 18.0 kHz (file: 40 .. 18000) | 6.0 kHz | Low-pass on what enters the resonator. Lower = softer, duller strike, less click. |  |
| 28 | `rtune` | A Res Tune | -24 st .. 24 st | 0 st | Pitch of the resonator in semitones: this is the pitch you hear. |  |
| 29 | `rfine` | A Res Fine | -100 ct .. 100 ct | 0 ct | Fine pitch of the resonator. |  |
| 30 | `fb` | A Feedback | 0% 23ms .. 105.0% osc | 76% 1.0s | How long the note rings: the value shows the decay time. 100 % holds for ever, above that it oscillates by itself. |  |
| 31 | `fbtrack` | A Fb Track | 0 % .. 100 % | 100 % | Evens out the decay over the keyboard. 0 % = the raw loop, where high notes die much faster. |  |
| 32 | `pol` | A Polarity | 0 = +, 1 = - | + | + is the full harmonic series; - inverts the loop: hollow, odd harmonics, like a clarinet or a stopped pipe. The key stays in tune. |  |
| 33 | `stages` | A BBD Stages | 0 = 64, 1 = 128, 2 = 256, 3 = 512, 4 = 1024, 5 = 2048, 6 = 4096 | 1024 | Number of buckets in the delay chip. Fewer = slower clock: grittier, darker, more aliasing. More = cleaner and more CPU. |  |
| 35 | `rdamp` | A Rel Damp | Off .. 40 ms (file: 0 .. 100) | 1.0 s | How fast the ring is damped after the key is let go. The value is the time; it can only shorten what Feedback gives. |  |

### BBD RESONATOR > CHIP

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 34 | `hiss` | A BBD Hiss | 0 % .. 100 % | 10 % | Noise of the bucket-brigade chip, following the note. |  |
| 192 | `bbdchip` | A BBD Chip | 0 = Juno-60, 1 = MN3005, 2 = SAD1024, 3 = Hi-Fi | Juno-60 | Which delay chip: Juno-60 = the reference, MN3005 = darker, SAD1024 = darkest and roughest, Hi-Fi = open and clean (more CPU). |  |
| 193 | `bbdcomp` | A Compander | 0 % .. 100 % | 0 % | Compander around the chip: less hiss, some breathing. |  |
| 194 | `bbdbl` | A Clock Bleed | 0 % .. 100 % | 0 % | The chip's clock leaking into the sound: a high whine that follows the note. |  |

### BBD RESONATOR > TUBE

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 197 | `pretube` | A Pre Tube | 0 = 12AX7, 1 = 12AU7, 2 = EF86, 3 = 6SN7 | 12AX7 | Which preamp tube. | Pre Drive is up |
| 198 | `predrv` | A Pre Drive | Off .. 100 % (file: 0 .. 100) | Off | Preamp distortion on the whole lane, so chords growl together. Off = the preamp and its tone controls are skipped. |  |
| 199 | `tbass` | A Bass | -12.0 dB .. +12.0 dB | 0.0 dB | Bass of the tube amp. | a tube drive is up |
| 200 | `tmid` | A Mid | -12.0 dB .. +12.0 dB | 0.0 dB | Middle of the tube amp. | a tube drive is up |
| 201 | `ttreb` | A Treble | -12.0 dB .. +12.0 dB | 0.0 dB | Treble of the tube amp. | a tube drive is up |
| 202 | `amptube` | A Amp Tube | 0 = 6L6, 1 = EL34, 2 = KT88, 3 = Edison | 6L6 | Which power tube; Edison is a light bulb used as a slow compressor. | Amp Drive is up |
| 203 | `ampdrv` | A Amp Drive | Off .. 100 % (file: 0 .. 100) | Off | Power amp distortion on the whole lane. |  |
| 204 | `tpres` | A Presence | 0 % .. 100 % | 0 % | Upper-middle edge of the power amp. | Amp Drive is up |
| 205 | `tsag` | A Sag | 0 % .. 100 % | 35 % | How far the power supply gives in on loud notes: softer attack, some pumping. | Amp Drive is up |

### BBD RESONATOR > LAB

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 206 | `stiff` | A Stiffness | 0 % .. 100 % | 0 % | Stretches the overtones as a stiff string does: 50 % = like a piano, more = bell-like. |  |
| 226 | `harm` | A Harmonics | 0 % .. 100 % | 0 % | Grows new overtones from the ringing note by FM. The note itself keeps its level and its decay. |  |
| 227 | `harmrt` | A Harm Ratio | 0 = 0.5, 1 = 1, 2 = 2, 3 = 3, 4 = 5, 5 = 7, 6 = 1.41, 7 = 2.76, 8 = 3.5 | 1 | Which overtones: whole numbers are harmonic, 1.41 / 2.76 / 3.5 metallic, 0.5 an octave below. | Harmonics is up |
| 228 | `spill` | A Spill | 0 % .. 100 % | 0 % | A second body that rings along: odd harmonics > bell > gong > metal bar. |  |
| 229 | `spillamt` | A Spill Level | 0 % .. 150 % | 100 % | How much of that body is added. | Spill is up |

### FEEDBACK

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 36 | `fbcut` | A Fb Cut | 100 Hz .. 20.0 kHz (file: 100 .. 20000) | 7.0 kHz | Low-pass inside the loop: the higher harmonics lose more on every pass. Lower = the note darkens faster. The strongest "darker" control. |  |
| 37 | `drive` | A Drive | 0 % .. 100 % | 20 % | Saturation inside the loop. Thickens sustained notes and evens out their level. |  |

### OUTPUT > MIX

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 38 | `mix` | A Dry/Wet | 0 % .. 100 % | 90 % | Balance of the bare exciter (0 %) and the resonator (100 %). A little dry adds attack. |  |
| 39 | `pan` | A Pan | L100 .. R100 (file: -100 .. 100) | C | Place of the lane in the stereo image. |  |
| 40 | `level` | A Level Out | -36.0 dB .. 6.0 dB | -6.0 dB | Volume of the lane. Balance presets here and leave Master at 0. |  |

### OUTPUT > FILTER

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 142 | `ofcut` | A Cutoff Out | 20 Hz .. 20.0 kHz (file: 20 .. 20000) | 20.0 kHz | Cutoff of the filter after the resonator: the tone of the whole note. |  |
| 143 | `ofres` | A Resonance Out | 0 % .. 100 % | 0 % | Peak at the cutoff. |  |
| 147 | `ofmode` | A Flt Mode Out | LP .. HP (file: 0 .. 100) | LP | Low-pass (0) through band-pass (50) to high-pass (100). |  |
| 157 | `ofmodel` | A Model Out | 0 = CLEAN, 1 = OB 12, 2 = OB 24, 3 = LADDER, 4 = DIODE, 5 = K35, 6 = WARM, 7 = SURGE | CLEAN | Which analogue filter is modelled. | Quality is HQ (ECO always plays CLEAN) |

### OUTPUT > ENV

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 144 | `ofenv` | A Env Amt Out | -100 % .. 100 % | 0 % | How far this filter's envelope moves the cutoff; negative = downwards. |  |
| 150 | `ofdly` | A F Delay Out | 0.00 ms .. 2.00 s (file: 0 .. 2000) | 0.00 ms | Time before this filter envelope starts. | its Env Amt is not 0 |
| 151 | `ofatt` | A F Attack Out | 0.03 ms .. 5.00 s (file: 0.03 .. 5000) | 0.32 ms | Attack of this filter envelope. | its Env Amt is not 0 |
| 152 | `ofdec` | A F Decay Out | 1.0 ms .. 8.00 s (file: 1 .. 8000) | 300 ms | Decay of this filter envelope. | its Env Amt is not 0 |
| 153 | `ofsus` | A F Sustain Out | 0 % .. 100 % | 0 % | Level this filter envelope holds. | its Env Amt is not 0 |
| 154 | `ofrel` | A F Release Out | 1.0 ms .. 8.00 s (file: 1 .. 8000) | 300 ms | Release of this filter envelope. | its Env Amt is not 0 |

### OUTPUT > MORE

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 145 | `ofkey` | A Key Trk Out | 0 % .. 100 % | 0 % | How far the cutoff follows the keys. Keeps high notes from getting dull. |  |
| 146 | `ofvel` | A Vel>Flt Out | 0 % .. 100 % | 0 % | Harder notes are brighter. |  |
| 148 | `ofdrv` | A Flt Drive Out | 0 % .. 100 % | 0 % | Drive into the filter: warmer, then dirtier. |  |
| 149 | `ofacc` | A Accent Out | 0 % .. 100 % | 0 % | Extra cutoff and snap on hard notes only. |  |

### OUTPUT > AMP

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 168 | `adly` | A Amp Delay | 0.00 ms .. 2.00 s (file: 0 .. 2000) | 0.00 ms | Time before the amp envelope starts. | Amp Amount is up |
| 169 | `aatt` | A Amp Attack | 0.03 ms .. 5.00 s (file: 0.03 .. 5000) | 0.16 ms | Fade-in of the finished note. | Amp Amount is up |
| 170 | `adec` | A Amp Decay | 1.0 ms .. 8.00 s (file: 1 .. 8000) | 600 ms | How fast the finished note falls to Amp Sustain. | Amp Amount is up |
| 171 | `asus` | A Amp Sustain | 0 % .. 100 % | 100 % | Level the finished note holds while the key is down. | Amp Amount is up |
| 172 | `arel` | A Amp Release | 1.0 ms .. 8.00 s (file: 1 .. 8000) | 300 ms | Fade-out of the finished note after the key is let go. | Amp Amount is up |
| 174 | `aamt` | A Amp Amount | 0 % .. 100 % | 0 % | How much the amp envelope shapes the finished note: 0 = not at all, 100 % = fully. This is what makes Amp Sustain and Amp Release audible. |  |

### LANE SENDS

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 56 | `sendch` | A Chorus Send | Off .. 6.0 dB (file: 0 .. 100) | Off | Send of this lane into the BBD chorus (about 53 % = unity). | Chorus On is on |
| 57 | `senddl` | A Delay Send | Off .. 6.0 dB (file: 0 .. 100) | Off | Send of this lane into the BBD delay (about 53 % = unity). | Delay On is on |
| 175 | `sendca` | A Cauldron Mix | 0 % .. 100 % | 0 % | How much of the lane goes through the Cauldron instead of straight on; 100 % = only the Cauldron. | Cauldron On is on |

### VOICES

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 46 | `voices` | A Voices | Off .. 16 (file: 0 .. 16) | 8 | Cards this lane may use. Off = lane silent, 1 = mono. |  |
| 47 | `analog` | A Analog | 0 % .. 100 % | 40 % | How much the cards differ and drift, as in an old polysynth. |  |
| 48 | `spread` | A Spread | 0 % .. 100 % | 50 % | Width: how far notes sit from the centre. |  |
| 49 | `glide` | A Glide | 0.00 ms .. 2.00 s (file: 0 .. 2000) | 0.00 ms | Slide time from one note to the next. |  |
| 50 | `legato` | A Legato | 0 = Off, 1 = On | Off | Tied notes change pitch without a new strike. | Voices is 1 |
| 51 | `bend` | A Bend Range | 0 st .. 24 st | 2 st | Range of the pitch wheel. |  |
| 52 | `spmode` | A Spread By | 0 = Key, 1 = Voice | Key | What sets a note's place: its key (low left, high right) or the card playing it. | Spread is up |
| 140 | `detune` | A Detune | 0 ct .. 50 ct | 0 ct | Spreads the pitches of the exciters and the resonator apart: chorus-like movement. |  |

### ASSIGN > CARDS

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 53 | `assign` | A Assign | 0 = Rotate, 1 = Reset | Rotate | Which free card a new note takes: the next in turn, or the first free one. |  |
| 54 | `steal` | A Steal | 0 = Chirp, 1 = Clean | Chirp | What a taken-over card does with its old ring: sweeps to the new pitch, or is cut short first. | more notes ring than there are Voices |
| 55 | `keeplow` | A Keep Low | 0 = Off, 1 = On | On | Never steal the lowest held note. |  |

### ASSIGN > UNISON

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 158 | `unison` | A Unison | 0 = Off, 1 = Dynamic, 2 = 2, 3 = 4, 4 = 8 | Off | Cards stacked on each note. Dynamic shares all of them among the held keys. |  |
| 159 | `unidet` | A Uni Detune | 0 ct .. 100 ct | 40 ct | Pitch spread of the stack. | Unison is on |
| 160 | `uniwid` | A Uni Width | 0 % .. 200 % | 150 % | Stereo width of the stack. | Unison is on |

### MODULATION

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 42 | `lrate` | A LFO 1 Rate | 0.05 Hz .. 30.00 Hz | 4.50 Hz | Speed of LFO 1. | LFO 1 Mode is Free or Retrig |
| 61 | `l2rate` | A LFO 2 Rate | 0.02 Hz .. 30.00 Hz | 0.30 Hz | Speed of LFO 2. | a routing uses LFO 2 and its Mode is Free or Retrig |

### LFO 1

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 41 | `lshape` | A LFO 1 Shape | 0 = Sine, 1 = Triangle, 2 = Ramp, 3 = Square, 4 = S&H | Sine | Wave of LFO 1. S&H = random steps. |  |
| 43 | `lpitch` | A LFO>Pitch | 0 ct .. 100 ct | 0 ct | Vibrato depth of LFO 1. |  |
| 44 | `lfbcut` | A LFO>Fb Cut | 0 % .. 100 % | 0 % | How far LFO 1 moves the loop's low-pass: a slow or pulsing change of brightness. |  |
| 58 | `l1mode` | A LFO 1 Mode | 0 = Free, 1 = Retrig, 2 = Sync | Free | Free = runs by itself, Retrig = restarts with each note, Sync = follows the host's tempo. |  |
| 59 | `l1div` | A LFO 1 Div | 0 = 1/32, 1 = 1/16T, 2 = 1/16, 3 = 1/16D, 4 = 1/8T, 5 = 1/8, 6 = 1/8D, 7 = 1/4T, 8 = 1/4, 9 = 1/4D, 10 = 1/2, 11 = 1/1, 12 = 2/1, 13 = 4/1, 14 = 8/1 | 1/8 | Note value of LFO 1. | LFO 1 Mode is Sync |

### LFO 2

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 60 | `l2shape` | A LFO 2 Shape | 0 = Sine, 1 = Triangle, 2 = Ramp, 3 = Square, 4 = S&H | Triangle | Wave of LFO 2. S&H = random steps. | a routing uses LFO 2 |
| 62 | `l2mode` | A LFO 2 Mode | 0 = Free, 1 = Retrig, 2 = Sync | Free | Free = runs by itself, Retrig = restarts with each note, Sync = follows the host's tempo. | a routing uses LFO 2 |
| 63 | `l2div` | A LFO 2 Div | 0 = 1/32, 1 = 1/16T, 2 = 1/16, 3 = 1/16D, 4 = 1/8T, 5 = 1/8, 6 = 1/8D, 7 = 1/4T, 8 = 1/4, 9 = 1/4D, 10 = 1/2, 11 = 1/1, 12 = 2/1, 13 = 4/1, 14 = 8/1 | 1/4 | Note value of LFO 2. | LFO 2 Mode is Sync |

### ENV 1

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 45 | `epitch` | A Env>Pitch | -24.0 st .. 24.0 st | 0.0 st | Exciter 1's envelope bends the pitch: a short envelope gives a drum-like drop or a chirp. |  |

### AFTERTOUCH

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 141 | `atramp` | A Pressure Ramp | 5.0 ms .. 3.00 s (file: 5 .. 3000) | 300 ms | How smoothly pressure arrives. | a routing uses Aftertouch |

### ROUTINGS

16 of these per lane: `m1src` .. `m16src`, `m1dst` .. `m16dst`, `m1dep` .. `m16dep` (Mod 1 .. Mod 16).

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 64 | `m1src` | A Mod 1 Source | 0 = Off, 1 = LFO 1, 2 = LFO 2, 3 = Env 1, 4 = Env 2, 5 = Velocity, 6 = Key, 7 = Mod Wheel, 8 = Aftertouch, 9 = Random | Off | What moves the target of this routing. |  |
| 65 | `m1dst` | A Mod 1 Target | -1 = none, else a # below | none | The parameter being moved. In a preset file: its number within the lane (the # column of this guide), -1 = none. |  |
| 66 | `m1dep` | A Mod 1 Depth | -100.0 % .. 100.0 % | 0.0 % | How far it is moved, as a share of the target's range; negative = the other way. |  |

### NOT ON THE PANEL

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 14 | `blend` | A Blend | 0 % .. 100 % | 50 % | Old balance between the exciters, not on the panel any more: 50 % = both full. Use Level and Level 2 instead. | both exciters are on |
| 173 | `avel` | A Amp Velocity | 0 % .. 100 % | 0 % | Velocity on the amp envelope; not on the panel. | Amp Amount is up |
| 177 | `grpos` | A Grain Position | 0 % .. 100 % | 0 % | Where in the captured sound the grains start; not on the panel. | the exciter's Grain Mix is up |
| 178 | `grscan` | A Grain Scan | -100 %/s .. 100 %/s | 0 %/s | Moves that place by itself; not on the panel. | the exciter's Grain Mix is up |
| 185 | `gr2pos` | A Grain 2 Position | 0 % .. 100 % | 0 % | Where in the captured sound the grains start; not on the panel. | the exciter's Grain Mix is up |
| 186 | `gr2scan` | A Grain 2 Scan | -100 %/s .. 100 %/s | 0 %/s | Moves that place by itself; not on the panel. | the exciter's Grain Mix is up |
| 196 | `lmute` | A Lane Mute | 0 = Off, 1 = On | Off | Mutes the lane. |  |
| 207 | `bright` | A Brightness | 0 % .. 100 % | 0 % | Gives back some of the treble the loop loses; not on the panel. Mostly heard on ringing notes above C4. |  |

## Parameters for the whole instrument

### HEADER

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 520 | `mode` | Lane Mode | 0 = Layer, 1 = Split, 2 = Channel | Layer | Layer = both lanes on every key, Split = A below and B above the split key, Channel = MIDI channel 1 plays A and 2 plays B. |  |
| 521 | `split` | Split Key | C-2 .. G8 (file: 0 .. 127) | C3 | Where lane B starts. | Lane Mode is Split |
| 522 | `master` | Master | -36.0 dB .. 6.0 dB | 0.0 dB | Volume of everything, before a soft limit at the output. Factory presets keep it at 0. |  |
| 541 | `quality` | Quality | 0 = ECO, 1 = HQ | HQ | HQ = the modelled analogue filters, ECO = the clean filter everywhere (less CPU). Presets do not change it. |  |
| 544 | `splitfade` | Overlap | Off .. 48 st (file: 0 .. 48) | Off | Keys above the split on which A fades into B. | Lane Mode is Split |

### XY

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 582 | `xyx` | XY X | 0 % .. 100 % | 50 % | Fades between lane A (0 %) and lane B (100 %); 50 % = both full. |  |
| 583 | `xyy` | XY Y | 0 % .. 100 % | 50 % | Fades between exciter 1 (0 %) and exciter 2 (100 %) in both lanes; 50 % = both full. |  |

### CAULDRON > BOIL

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 555 | `cadepth` | Pot Depth | 50 ms .. 1500 ms | 400 ms | How much of the past sound is in the pot for the grains to pick from. | Cauldron On is on |
| 559 | `calid` | Lid | 0 = Off, 1 = On | Off | Closes the pot: nothing new goes in, the grains go on playing what is there. | Cauldron On is on |
| 560 | `caon` | Cauldron On | 0 = Off, 1 = On | On | Switches the Cauldron (granular effect) on. |  |
| 570 | `casize` | Bubble Size | 2.0 ms .. 400.0 ms | 24.5 ms | Length of the grains. | Cauldron On is on |
| 571 | `carate` | Intensity | 0.05 /s .. 100.00 /s | 7.07 /s | Grains per second, before Flame. | Cauldron On is on |
| 572 | `casoft` | Softness | 0 % .. 100 % | 0 % | Edges of the grains: 0 = clicky pops, 50 % = no clicks, 100 % = swells. | Cauldron On is on |

### CAULDRON > MORE

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 556 | `capitch` | Bubble Pitch | 0 % .. 100 % | 50 % | How far big bubbles drop in pitch. | Cauldron On is on |
| 557 | `caspread` | Bubble Spread | 0 % .. 100 % | 70 % | Stereo width of the grains. | Cauldron On is on |
| 558 | `caret` | Cauldron Return | 0 % .. 100 % | 100 % | Volume of the Cauldron. | Cauldron On is on |
| 579 | `cacolour` | BBD Colour | 0 % .. 100 % | 0 % | Sends the grains through a bucket-brigade chip: darker. | Cauldron On is on |
| 580 | `catoch` | Cauldron>Chorus | 0 % .. 100 % | 0 % | Sends the Cauldron into the chorus. | Cauldron On is on; Chorus On is on |
| 581 | `catodl` | Cauldron>Delay | 0 % .. 100 % | 0 % | Sends the Cauldron into the delay. | Cauldron On is on; Delay On is on |

### CAULDRON > HARMONY

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 573 | `cahmode` | Harmony Mode | 0 = Still, 1 = Drip, 2 = Stream, 3 = Bucket, 4 = Steam, 5 = Waterfall, 6 = Tide, 7 = Geyser | Still | How the harmony voices take turns: all at once, one after the other, in waves ... | Cauldron On is on; Harmony is up |
| 574 | `cav1` | Voice 1 | -12 st .. +7 st | +7 st | Interval of voice 1. | Cauldron On is on; Harmony is up |
| 575 | `cav2` | Voice 2 | -12 st .. +7 st | -5 st | Interval of voice 2. | Cauldron On is on; Harmony is up |
| 576 | `cav3` | Voice 3 | -12 st .. +7 st | -12 st | Interval of voice 3. | Cauldron On is on; Harmony is up |
| 577 | `caharm` | Harmony | 0 % .. 100 % | 0 % | Volume of the three harmony voices. | Cauldron On is on |
| 578 | `camotion` | Motion | 0.02 Hz .. 10.00 Hz | 0.50 Hz | Speed of the moving harmony modes. | Cauldron On is on; Harmony is up and Harmony Mode moves |

### FLAME

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 554 | `caflame` | Flame | 0 % .. 100 % | 40 % | The main control: from a few small bubbles to a rolling boil. | Cauldron On is on |

### BBD CHORUS > MAIN

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 523 | `chrate` | Chorus Rate | 0.05 Hz .. 10.00 Hz | 0.50 Hz | Speed of the chorus. | Chorus On is on |
| 524 | `chdepth` | Chorus Depth | 0 % .. 100 % | 50 % | How far it sways. | Chorus On is on |
| 525 | `chtime` | Chorus Time | 1.5 ms .. 20.0 ms | 4.0 ms | Delay of the chorus: short = flanger-like, long = wide and seasick. | Chorus On is on |
| 526 | `chfb` | Chorus Fb | 0 % .. 90 % | 0 % | Feedback: a flanger's whistle. | Chorus On is on |
| 527 | `chret` | Chorus Return | 0 % .. 100 % | 100 % | Volume of the chorus. | Chorus On is on |
| 537 | `chlow` | Chorus Low Cut | Off .. 2.0 kHz (file: 20 .. 2000) | 250 Hz | Takes lows out of what goes in, so the bass stays firm. | Chorus On is on |
| 538 | `chhigh` | Chorus High Cut | 1.0 kHz .. Off (file: 1000 .. 20000) | Off | Takes highs out of what goes in. | Chorus On is on |
| 542 | `chon` | Chorus On | 0 = Off, 1 = On | On | Switches the chorus on. |  |

### BBD CHORUS > CHIP

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 584 | `chchip` | Chorus Chip | 0 = Juno-60, 1 = MN3005, 2 = SAD1024, 3 = Hi-Fi | Juno-60 | Which delay chip the chorus uses (as BBD Chip). | Chorus On is on |
| 585 | `chstages` | Chorus Stages | 0 = 64, 1 = 128, 2 = 256, 3 = 512, 4 = 1024 | 256 | Buckets of the chorus. Fewer = grittier. | Chorus On is on |
| 586 | `chcomp` | Chorus Compander | 0 % .. 100 % | 0 % | Compander: less hiss, some breathing. | Chorus On is on |
| 587 | `chbleed` | Chorus Bleed | 0 % .. 100 % | 0 % | Clock whine of the chorus. | Chorus On is on |

### CHORUS OUT

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 536 | `chtodl` | Chorus>Delay | 0 % .. 100 % | 0 % | Sends the chorus into the delay. | Delay On is on |
| 561 | `chtoca` | Chorus>Cauldron | 0 % .. 100 % | 0 % | Sends the chorus into the Cauldron. | Cauldron On is on |

### BBD DELAY > ECHO

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 528 | `dlsync` | Delay Sync | 0 = Free, 1 = Sync | Sync | Free = Delay Time, Sync = Delay Div at the host's tempo. | Delay On is on; Delay Mode is not Slap |
| 529 | `dltime` | Delay Time | 20 ms .. 2000 ms | 375 ms | Echo time. | Delay On is on; Delay Sync is Free, Delay Mode is not Slap |
| 530 | `dldiv` | Delay Div | 0 = 1/32, 1 = 1/16T, 2 = 1/16, 3 = 1/16D, 4 = 1/8T, 5 = 1/8, 6 = 1/8D, 7 = 1/4T, 8 = 1/4, 9 = 1/4D, 10 = 1/2, 11 = 1/2D, 12 = 1/1 | 1/8D | Echo time as a note value. | Delay On is on; Delay Sync is Sync, Delay Mode is not Slap |
| 531 | `dlfb` | Delay Fb | 0 % .. 110 % | 40 % | Number of repeats; above 100 % they build up. | Delay On is on; Delay Mode is not Slap |
| 532 | `dltone` | Delay Tone | 500 Hz .. 10000 Hz | 3000 Hz | Low-pass on the repeats. | Delay On is on; Delay Mode is not Slap |
| 533 | `dlmod` | Delay Wow | 0 % .. 100 % | 20 % | Pitch wobble of the repeats, like a worn tape. | Delay On is on |
| 534 | `dlping` | Ping-Pong | 0 = Off, 1 = On | On | Repeats jump between left and right. | Delay On is on |
| 535 | `dlret` | Delay Return | 0 % .. 100 % | 80 % | Volume of the delay. | Delay On is on |
| 539 | `dllow` | Delay Low Cut | Off .. 2.0 kHz (file: 20 .. 2000) | 80 Hz | Takes lows out of what goes in. | Delay On is on |
| 540 | `dlhigh` | Delay High Cut | 1.0 kHz .. Off (file: 1000 .. 20000) | Off | Takes highs out of what goes in. | Delay On is on |
| 543 | `dlon` | Delay On | 0 = Off, 1 = On | On | Switches the delay on. |  |

### BBD DELAY > VCA

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 545 | `dlduck` | Delay Duck | 0 % .. 100 % | 0 % | Turns the echoes down while you play, so they fill the gaps. | Delay On is on |
| 546 | `dlduckrel` | Duck Release | 50 ms .. 3.00 s (file: 50 .. 3000) | 400 ms | How fast they come back. | Delay On is on; Delay Duck is up |
| 552 | `dlswell` | Delay Swell | Off .. 1.50 s (file: 0 .. 100) | Off | Fades each echo in, without its attack. | Delay On is on |

### BBD DELAY > MODE

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 547 | `dlmode` | Delay Mode | 0 = Echo, 1 = Multi-Tap, 2 = Pitch Ramp, 3 = Slap | Echo | Echo; Multi-Tap = several taps of one chip; Pitch Ramp = every repeat moves in pitch; Slap = one short echo. | Delay On is on |
| 548 | `dltaps` | Tap Pattern | 0 = MN3011, 1 = Even, 2 = Dotted, 3 = Triplet | MN3011 | Rhythm of the taps. | Delay On is on; Delay Mode is Multi-Tap |
| 549 | `dlspread` | Tap Spread | 0 % .. 100 % | 80 % | Stereo width of the taps. | Delay On is on; Delay Mode is Multi-Tap |
| 550 | `dlramp` | Pitch Ramp | -12.0 st .. +7.0 st | 0 st | Pitch step of each repeat. | Delay On is on; Delay Mode is Pitch Ramp |
| 551 | `dlslap` | Slap Time | 40 ms .. 180 ms | 90 ms | Time of the single echo. | Delay On is on; Delay Mode is Slap |

### BBD DELAY > CHIP

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 588 | `dlchip` | Delay Chip | 0 = Juno-60, 1 = MN3005, 2 = SAD1024, 3 = Hi-Fi | Juno-60 | Which delay chip the echo uses (as BBD Chip). | Delay On is on |
| 589 | `dlstages` | Delay Stages | 0 = 512, 1 = 1024, 2 = 2048, 3 = 4096, 4 = 8192 | 4096 | Buckets of the delay. Fewer = darker and grittier at the same time. | Delay On is on |
| 590 | `dlcomp` | Delay Compander | 0 % .. 100 % | 0 % | Compander: less hiss, some breathing. | Delay On is on |
| 591 | `dlbleed` | Delay Bleed | 0 % .. 100 % | 0 % | Clock whine of the delay. | Delay On is on |

### DELAY OUT

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 562 | `dltoca` | Delay>Cauldron | 0 % .. 100 % | 0 % | Sends the delay into the Cauldron. | Cauldron On is on |

### REVERB

| # | Preset id | Host name | Range | Default | What it does | Only heard when |
|--:|---|---|---|---|---|---|
| 563 | `rvon` | Reverb On | 0 = Off, 1 = On | Off | Switches the reverb on (on everything, before Master). |  |
| 564 | `rveng` | Reverb Engine | 0 = Cloud, 1 = Plate, 2 = Hall | Cloud | Cloud = lush and long (most CPU), Plate = dense and bright, Hall = darker. | Reverb On is on |
| 565 | `rvsize` | Reverb Size | 0 = Spoon, 1 = Cup, 2 = Bowl, 3 = Bucket, 4 = Tank, 5 = Cistern, 6 = Silo | Bucket | The room, from a Spoon to a Silo. | Reverb On is on |
| 566 | `rvdecay` | Reverb Decay | 0 % .. 100 % | 50 % | Shorter or longer than the room's own decay (50 % = as it is). | Reverb On is on |
| 567 | `rvtone` | Reverb Tone | 0 % .. 100 % | 50 % | Darker or brighter than the room (50 % = as it is). | Reverb On is on |
| 568 | `rvpre` | Reverb Pre-Delay | 0 ms .. 250 ms | 0 ms | Extra gap before the reverb. Keeps the attack clear. | Reverb On is on |
| 569 | `rvamt` | Reverb Amount | 0 % .. 100 % | 25 % | Amount of reverb. | Reverb On is on |

## Not in the list

* The old **Amp Env** switch (`ampon`) is hidden since 1.2. Amp Amount replaced it: On is the same as Amp Amount 100 %. Old projects and
  presets that use it still sound the same.
* **Skin**, **CPU Load**, **CPU Notice**, **Dice** and the **... Page** parameters belong to the display and do nothing to the sound.
* In the VST3 version hosts may also list "Ch 1 CC 74" and the like: they are how VST3 hands MIDI controllers to a plugin, not controls.
