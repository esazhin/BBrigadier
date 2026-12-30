BBrigadier 1.2.0 (Linux x86_64 - CLAP)
======================================

Installation:
  Copy BBrigadier.clap to ~/.clap/
  Copy Content/Presets to ~/.local/share/BBrigadier/Presets/ (or next to BBrigadier.clap).
  Copy Content/Samples to ~/.local/share/BBrigadier/Samples/ (the SAMPLE exciter's files; without them
  the sample presets play the plain oscillator).
  Your own samples: .wav files in that Samples folder (sorted by name; a note name at the end of the
  file name, e.g. "Bell F#4", is the key it plays as recorded, else C4).

Your own presets:
  The SAVE button writes them to ~/.local/share/BBrigadier/User Presets/
  An update never touches that folder. A .preset file you put there appears when you next open the list.
  "Content/Parameter Guide.md" explains every parameter and the preset file format (in the VST3: inside
  BBrigadier.vst3/Contents/Resources/Content).

Licence:
  This binary distribution includes GPL-3.0 filter/reverb components (Surge sst-filters /
  sst-effects) and is therefore distributed under GPL-3.0-or-later. See Licenses/.
