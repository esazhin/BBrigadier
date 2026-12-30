# MIDI routing: design note

Status: agreed direction (Eugene, 2026-12-29), to be built after 1.2. Points marked **Proposal** are Claude's and still open.

## What was decided

- The user selects how incoming MIDI reaches the sound: **Omni**, **Per Lane** or **MPE**.
- No channel per exciter: a lane's two exciters always get the same notes. (Considered and dropped the same day: the two share
  one resonator per voice, so different notes would need rules for who sets the pitch and what a muted exciter does.)
- Default: Omni, so a new user hears sound from the first note. (Suggested on the call, not explicitly confirmed.)

## What the engine does today

| | Behaviour |
|---|---|
| Lane Mode = Layer (default) | every channel plays both lanes: already omni |
| Lane Mode = Split | every channel; the key decides the lane |
| Lane Mode = Channel | channel 1 plays lane A, channel 2 lane B, 3..16 are ignored: already per lane, with fixed channels |
| Pitch bend, mod wheel, channel pressure, sustain | one value for the whole instrument; the channel is ignored |
| Polyphonic aftertouch | per card, found by note number; the channel is ignored |
| Exciter off, Lane Mute | silence the sound only: notes still take cards and tune the resonator |
| MPE | none |

## What to build

**Proposal:** no new mode switch. Lane Mode already covers Omni (Layer, Split) and Per Lane (Channel). What is missing:

1. **A receive channel per lane** (1..16, defaults 1 and 2), used when Lane Mode = Channel. With the defaults the notes of old
   projects go where they went before.
2. **Controllers per lane.** In Channel mode, bend, wheel, pressure and pedal move only the lane on their channel. In Layer and
   Split they stay as they are: any channel, both lanes. (Old projects in Channel mode change here: a bend on channel 1 no longer
   moves lane B.)
3. **MPE**, see below.

## MPE

- The MPC SDK has it ready: `enableMpe()` adds the standard parameters and `MpeInput` reads bend, press and slide per channel.
- The MPC sets up **one** zone per track, so "lower zone = lane A, upper zone = lane B" cannot be the basic design. Both lanes
  share the zone, and Layer / Split still apply. Two zones could come later, on the desktop only.
- Per note: bend, press, slide (CC 74). The zone's master channel moves everything.
- **Proposal:** `mpe_on` is the only MPE switch, because the MPC sets it itself. While it is on, Lane Mode = Channel acts as Layer.
- Press feeds the existing Aftertouch source. Slide needs a new modulation source (CC 74, neutral at 64).
- Desktop CLAP: today only the PRESSURE note expression is read. TUNING and BRIGHTNESS have to be added for hosts that send
  expressions instead of MIDI.
- MPE needs controllers on all 16 channels, so the VST3 wrapper's per-channel controller parameters must stay. They can be
  hidden from parameter lists, but not removed.

## Parameters (numbers are frozen from 1.2)

- All new ones are globals after the current last one (`kDice`): 2 lane channels, then the SDK's MPE block, which must come last.
  `tools/render/frozen_params.h` stays as it is.
- Do not add choices to Lane Mode: that rescales the normalised value hosts store.
- `isPageParam()` treats every index from `kPgFx` on as a screen-only parameter. It needs an upper limit first, or the new
  parameters would be hidden from hosts and skipped by DICE and presets.
- DICE never rolls the channels or the MPE settings.

## Build order

1. Controllers per lane in Channel mode. Layer and Split must stay bit-identical on every preset.
2. The two lane channels.
3. MPE.

`regress` needs, for each mode: only the addressed lane sounds, no hanging notes when the mode or a channel changes while keys
are held, and in MPE the same note number on two channels released independently.

## Open for Eugene

Do the channel and MPE settings belong to the preset, or to the instance (kept when browsing presets, like Quality and Skin)?
**Proposal:** the instance, since they describe the player's setup.
