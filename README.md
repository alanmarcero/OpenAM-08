# OpenAM-08

A polysynth in the spirit of the Roland JP-08, the Boutique Jupiter-8, mounted on a rack front with a backlit LCD. It
loads the JP-08's own backup files (.PRM) and comes with 64 patches, 8 patch presets and 16 sequencer patterns.

![OpenAM-08 editor](docs/screenshots/preview.png)

[Download the latest release](https://github.com/alanmarcero/OpenAM08/releases/latest) · [Install with OpenVST Manager](https://github.com/alanmarcero/alan-m-OpenVSTManager/releases/latest)

## Beta

All of these plugins are in beta. The macOS and Linux builds are not up to date, so the Windows build is the one to use for now. A plugin can change dramatically from one release to the next, but the goal is for each one to keep getting better.

Unofficial: not made, endorsed or supported by Roland. Built on [FAKE5](https://github.com/swtdr34mz-afk/FAKE5) by
swtdr34mz (its band-limited oscillator, oversampling, patch folder and build pipeline). The JP-08's knob curves,
envelope times, cutoff range and VCA curve come from its firmware's tables as decoded in
[enorrmann/roland-plugout-reveng](https://github.com/enorrmann/roland-plugout-reveng) (MIT).

[See the illuminated panel capture and snapshot instructions.](docs/SCREENSHOTS.md)

## What it has

- The JP-08's voice, one per note: VCO-1 (sine, triangle, sawtooth, pulse, square, noise; RANGE 64' to 2'; CROSS MOD,
  VCO-2 bending its frequency), VCO-2 (sine, sawtooth, pulse, each also at LOW FREQ; RANGE in semitones from 64' to
  2'; TUNE; SYNC), the VCO modulator (the LFO and ENV-1 into VCO-1, VCO-2 or both; PULSE WIDTH by hand, by the LFO or
  by ENV-1), SOURCE MIX, the HPF, a self-oscillating 4-pole VCF (-24 or -12 dB; ENV-1 or ENV-2, LFO MOD, KEY FOLLOW),
  the VCA (LEVEL, LFO MOD in four steps) and two ADSRs (ENV-1 with its polarity; key follow on either or both).
- The LFO: sine, triangle, sawtooth, square, random and noise, with DELAY TIME.
- Two parts, UPPER and LOWER, each with its own patch. WHOLE plays UPPER, DUAL layers both, SPLIT puts LOWER under the
  split point. UPPER/LOWER picks the part the panel edits.
- The assign modes POLY1, POLY2, SOLO and UNISON, portamento and bend range, as a JP-08 patch stores them. 24 voices;
  MENU sets 4 to 24 in fours (the JP-08 has 4). DUAL and SPLIT give each part half.
- An arpeggio (up, down, up and down, random; one to four octaves; its rate) and the JP-08's 16-step sequencer with its
  16 patterns (steps on, off or tied; note, velocity, gate time; scale, last step, step order, off steps, shuffle).
  Both follow the DAW's tempo with HOST on, else TEMPO.
- A JUNO-106 chorus (I, II, I+II), a CE-1 chorus with its INTENSITY, and the JP-08's delay (LEVEL, TIME, FEEDBACK).
- MIDI CC mapping as in the Open plugins: right-click any control and pick a controller. It moves the sound without
  touching the host's automation, and the mapping is saved with the project. A new instance starts with the JP-08's own
  control change numbers on the UPPER part (CC 74 VCF CUTOFF, CC 71 RESONANCE and the rest of its MIDI chart).

## Patches

- The factory bank is the 64 patches in `patches/` (JP08_PATCH1.PRM to JP08_PATCH64.PRM), listed by slot as the JP-08
  shows them: 1-1 to 8-8. The names stored in the files are not shown. `tools/make_factory.py` turns the 88 backup
  files into `dsp/FactoryData.inc`.
- PATCH PRESET 1-8 recall both parts and the key mode; held, they store them.
- WRITE saves the edited part's sound as a JP-08 .PRM file in `Documents/OpenAM-08/Patches`.
- IMPORT takes .PRM files, or a zip of a JP-08 BACKUP folder. Its patches land as a bank of their own; its patch
  presets and patterns replace this instance's.
- PREV and NEXT under the LCD step through every patch, across the banks and round from the last to 1-1; held, they
  run on. The wheel over the LCD does the same. BANK - / BANK + and the keys 1-8 pick a patch in a bank, and a click on
  the LCD lists every patch.
- MIDI program change picks a patch for the part the panel edits: 0-63 are 1-1 to 8-8, your own patches follow from 64.
  Bank select (CC 0 and 32) reaches past 128. The new sound starts at the program change itself.
- SEQ turns the sixteen keys into the pattern's steps: a click switches a step, shift-click ties it to the next, and a
  note played while a step key is held becomes its note. BANK - / BANK + pick the pattern, PLAY runs it.

## Building

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```
JUCE 8.0.9 comes from GitHub (or `-DOPENAM08_JUCE_DIR=/path/to/JUCE`).

- Engine tests (no JUCE): `cmake -S tests -B build-tests && cmake --build build-tests && build-tests/engine_tests`
- The panel as a picture, and the plugin driven as a host would: `-DOPENAM08_SNAPSHOT=ON`, then
  `build/OpenAm08Shot_artefacts/Release/OpenAm08Shot docs/screenshots/preview.png 1 [program] [lit] [x y w h]`

## Licence

MPL-2.0 (LICENSE), as FAKE5. Fonts: Fira Sans and Anonymous Pro, SIL Open Font License (fonts/).
