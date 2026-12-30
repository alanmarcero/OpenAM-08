# OpenAM-08

Clean-room bi-timbral polysynth plugin modeled on the JP-08 (Jupiter-8 architecture) mounted on a rack faceplate with a backlit dot-matrix LCD. It comes pre-loaded with Alan Marcero's JP-08 bank (64 patches, 8 patch presets, and 16 sequencer patterns), requires no proprietary firmware or ROM files, and loads and writes native JP-08 `.PRM` backup files. Knob curves, envelope times, cutoff range, and VCA curve come from measured JP-08 tables by Emil Norrmann (MIT).

![OpenAM-08 front panel](docs/screenshots/preview.png)

[Download the latest release](https://github.com/alanmarcero/OpenAM-08/releases/latest) | [Install with OpenVST Manager](https://github.com/alanmarcero/alan-m-OpenVSTManager/releases/latest) | [All plugins at alanmarcero.com/plugins](https://alanmarcero.com/plugins)

## Beta status

All plugins in this collection are in beta. The Windows build is the main release target for now; macOS and Linux builds may lag behind. Behavior and layout can change between releases as the engine improves.

## Features

- Hardware-calibrated dual-VCO JP-08 voice engine: VCO-1 (sine, triangle, sawtooth, pulse, square, 6-range colored noise; 64' to 2'; bipolar/unipolar CROSS MOD from VCO-2), VCO-2 (sine, sawtooth, pulse plus LOW FREQ modes; semitone range 64' to 2'; TUNE; hard SYNC), VCO Modulator (LFO and ENV-1 to VCO-1, VCO-2, or both; manual/LFO/ENV-1 pulse width), SOURCE MIX, HPF, self-oscillating `IR3109` 4-pole VCF (-24 or -12 dB; `BA662` feedback knee; ENV-1 or ENV-2, LFO MOD, KEY FOLLOW), VCA (LEVEL, 4-step LFO MOD, C1 sub-threshold spline with smooth exponential release taper to silence), two ADSRs (ENV-1 polarity; key follow on either or both), and per-sample 6-waveform LFO (`0.04` to `37.35 Hz`, dual-path `NOISE`, DELAY TIME).
- Two independent parts (UPPER and LOWER) playable in WHOLE, DUAL, or SPLIT mode, with POLY1, POLY2, SOLO, and UNISON assign modes and 4 to 24 voices (steps of 4 via MENU; split evenly across parts in DUAL and SPLIT).
- Dedicated UNISON section with front-panel `POLY` and `ANALOG` illuminated keys, variable voice count (2 to 24 voices, default 4), live detune (0 to 50 cents half-spread), POLY unison mode (chords with full unison stacks across WHOLE/DUAL/SPLIT), and constant-power stereo pan spread (0 to 100%) with RMS gain compensation.
- Front-panel **`ANALOG`** unison key (and **Extended Settings → Tuning & Voice → Unison Model**): left-click cycles **Analog (60% detune)** (the default for new instances) → **Analog (full detune)** → **Classic**, and right-click/Alt-click opens quick presets for **Unison Model**, **Unison Body** (steadying the fundamental while backing off for close, evenly mixed oscillator pairs), and **Unison Vintage** (per-card voice circuit tolerances). Existing DAW sessions without an explicit `unisonModel` recall **Classic** cleanly.
- Arpeggiator (up, down, up/down, random; 1 to 4 octaves; rate) and 16-step sequencer with 16 patterns (on/off/tied steps, note, velocity, gate time, scale, last step, step order, off steps, shuffle), synced to DAW host tempo or internal TEMPO.
- Onboard effects: JUNO-106 chorus (I, II, I+II), CE-1 chorus with INTENSITY, and JP-08 delay (LEVEL, TIME, FEEDBACK).
- 61-key onscreen keyboard (C2-C7) with a `BENDER / MOD` spring-return PITCH wheel and a latching MOD wheel, synced with incoming MIDI.
- Starts with the JP-08 MIDI CC chart mapped to UPPER (CC 74 VCF CUTOFF, CC 71 RESONANCE, and the full chart), plus right-click or Alt-click on any control for Lock Param, CC Assignment, and Value submenus.
- Optical bloom on the LEDs and the LCD. The panel paint stays matte.

## Screenshots

Illuminated panel with DUAL mode, HOLD, arpeggio, JUNO-106 chorus, and touched VCF CUTOFF on the dot-matrix LCD:

![OpenAM-08 illuminated front panel](docs/screenshots/lit.png)

See [docs/SCREENSHOTS.md](docs/SCREENSHOTS.md) for deterministic snapshot generation instructions.

## Formats and installation

Install automatically with [OpenVST Manager](https://github.com/alanmarcero/alan-m-OpenVSTManager/releases/latest), or download an archive from [Releases](https://github.com/alanmarcero/OpenAM-08/releases/latest) and copy the plugin bundle to your system folder:

| Platform | Formats | Standard plugin location |
|---|---|---|
| Windows | VST3, CLAP | `C:\Program Files\Common Files\VST3\` and `C:\Program Files\Common Files\CLAP\` |

macOS and Linux builds are not published yet.

User `.PRM` patches save to and load from `Documents/OpenAM-08/Patches`.

## Patches, presets, and sequencer patterns

- The factory bank embeds Alan Marcero's 64 patches (`patches/JP08_PATCH1.PRM` through `JP08_PATCH64.PRM`), numbered 1-1 through 8-8, alongside 8 patch presets and 16 sequencer patterns. `tools/make_factory.py` compiles the 88 backup files into `dsp/FactoryData.inc`.
- PATCH PRESET 1-8 recall both parts and key mode; holding a button stores them.
- WRITE exports the edited part as a JP-08 `.PRM` file in `Documents/OpenAM-08/Patches`.
- IMPORT loads `.PRM` files or a `.zip` of a JP-08 BACKUP folder (adding its patches as a bank and loading its patch presets and sequencer patterns).
- PREV and NEXT (or mouse-wheel scrolling over the LCD) step through all patches; BANK - / BANK + and keys 1-8 jump directly; clicking the LCD opens the patch list. MIDI program change 0-63 selects factory slots 1-1 through 8-8, with user patches starting at 64 and bank select (CC 0 and CC 32) reaching past 127.
- SEQ turns the 16 patch keys into pattern steps (click to toggle, shift-click to tie, play a MIDI note while holding a step to assign its pitch).

## Building from source

Requires CMake 3.22+ and a C11/C++17 compiler. Formats default to VST3, CLAP and Standalone, plus AU on macOS and LV2 on Linux. JUCE 8.0.9 is fetched from GitHub unless `-DOPENAM08_JUCE_DIR=/path/to/JUCE` is set.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Standalone DSP unit tests (no JUCE required):

```bash
cmake -S tests -B build-tests -DCMAKE_BUILD_TYPE=Release
cmake --build build-tests
./build-tests/engine_tests
```

Headless UI snapshot and host verification tool (`-DOPENAM08_SNAPSHOT=ON`):

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DOPENAM08_SNAPSHOT=ON
cmake --build build --config Release --target OpenAm08Shot
./build/OpenAm08Shot_artefacts/Release/OpenAm08Shot docs/screenshots/preview.png 1 0
```

## Documentation

- [docs/SCREENSHOTS.md](docs/SCREENSHOTS.md): panel captures and `OpenAm08Shot` usage
- [CHANGES.md](CHANGES.md): version history

## License

Distributed under the **GNU Affero General Public License v3.0 (AGPL-3.0)** — see [LICENSE](LICENSE) and [THIRD_PARTY.md](THIRD_PARTY.md). Bundled UI fonts under `fonts/` are licensed under the SIL Open Font License 1.1 (`fonts/OFL-*.txt`).
