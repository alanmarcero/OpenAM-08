# OpenAM-08 – changes

The newest first. To release a new version: raise the number in VERSION, put its notes here under
"## <the new number>", and push a tag `v<the new number>` to run the GitHub release workflow.

## 0.5.14
- Add top-level MIDI Learn / MIDI Unlearn items to every parameter right-click menu (including SEQ Pattern in sequencer mode), an in-editor MIDI Learn status and confirmation banner (Esc or click to cancel), and friendly parameter names in the hover info bar while learning.
- Allow CC 0 and CC 32 to be learned or mapped (bypassing Bank Select when consumed) while ignoring Channel Mode Messages (CC 120-127) during MIDI Learn.

## 0.5.13
- Hardware-calibrated fast LFO modulation (`37.35 Hz`), resonant `IR3109` zap sweeps, and `VCO-2 -> VCO-1` Cross-Mod against physical JP-08 hardware across a 60-case dynamic benchmark suite.
- LFO bus: upgraded VCO pitch, Mod Wheel, VCF cutoff, PWM, VCA tremolo, and `LFO DELAY` to per-sample modulation with analytical sub-sample `SAW`/`SQUARE` edge integration, a `~950 Hz` periodic CV pole, a `~450 Hz` `RANDOM` S&H pole, dual-path `LFO = NOISE` (`~140 Hz` VCO/VCF CV bus alongside the `~25 Hz` VCA/meter tap), and `-37 dB` `AMP LFO MOD = 3` gating depth.
- Oscillators and VCF: calibrated unipolar `SAW` (`0..+6.13` oct) and `PULSE` (`0..+6.38` oct) `VCO-2 -> VCO-1` Cross-Mod alongside bipolar `SINE`, added `BA662` feedback diode saturation (`k * y4`) with `5.3 Hz` low-frequency resonance coupling, and interpolated `G` across `2x`/`4x` oversampled ladder substeps.

## 0.5.12
- Package Standalone alongside VST3/AU across Windows, macOS Universal, and Linux release archives.

## 0.5.11
- Display the plugin version in the bottom-right corner of the hover info bar, clear of the resize grip and hover text.

## 0.5.10
- Prevent Python test harnesses (`python`, `python3*`, `pythonw`) from overwriting `LastSessionState` (`last-state-plugin.bin`), preserving the default 24-voice session state.
- Brand the embedded factory bank as `Alan M JP-08` in the Patch Browser and `ALAN M PATCHES` in the LCD patch popup menu, renaming the user-patches section header to `USER PATCHES` (shown only when user patches exist).

## 0.5.9
- Hardware-calibrated the voice engine against physical JP-08 measurements across all 64 factory patches, envelopes, filters, portamento, unison, and effects.
- Envelopes, VCF, and VCA: calibrated linear ENV-1/ENV-2 curves, hardware-fitted C1 VCA curve, VCF ENV-1 diode toe with 0.856x decay scaling, 4 ms fast attack floor, 20 Hz to 26 kHz cutoff range, ladder drive/resonance passband compensation, and 1.19x PWM narrowing.
- Oscillators and noise: added 6-range VCO-1 noise color filtering (`64'` white to `2'` red) from a shared per-part generator, bypassed VCO-2 hard sync when VCO-1 is on NOISE, calibrated relative oscillator levels, uncompensated cross-mod FM, 1.02 Hz VCO-2 LOW FREQ range, and the symmetric `120..135` VCO-2 fine tune center deadband.
- LFO, portamento, unison, and delay: replaced unfiltered LFO NOISE jumps with smooth rate-scaled 25 Hz noise, calibrated quadratic LFO DELAY fade-in, scaled portamento RC times (`2.14x`) with JP-08 POLY1/POLY2 lowest-silent-voice allocation and per-voice idle glide, added dynamic voice-splitting in default UNISON mode with 4-voice unity gain, and calibrated the 16-step built-in delay.

## 0.5.8
- Fixed Drag MIDI pattern export passing ticks-per-quarter-note (`480`) as BPM so exported MIDI clips keep the patch tempo.
- Direct value entry pre-fills formatted display text and round-trips all 112 integer and dB parameters (`0` on Volume sets `0.0 dB`).
- Removed duplicate `(64)` bank count suffixes in the Patch Browser, anchored popup menus, guarded buttons against right-click and Alt-click activation, and cleared MIDI CC overrides on default reset.

## 0.5.7
- Capture local sample-rate and block-size constants in the OpenAm08Shot tail test lambda and reserve a 16 MB MSVC stack for OpenAm08Shot and engine tests.

## 0.5.6
- Extended Settings Realtime Quality and Offline Render Quality offer Auto (Panel Quality) alongside 1x, 2x and 4x overrides, defaulting to Auto and migrating saved version 1 sessions so the panel QUALITY switch stays live while 2x Standard forces 2x oversampling.

## 0.5.5
- Right-click and Alt-click on a toolbar button or the master volume do nothing. Before, they ran the button, moved the volume to the pointer or reset it to 0 dB.

## 0.5.4
- WHOLE set from the DUAL key's right-click menu, Reset to Default, a MIDI CC or automation moves editing to UPPER, the only part WHOLE plays. The panel, program changes and WRITE stayed on the silent LOWER part, and UPPER/LOWER could not switch back.

## 0.5.3
- SOLO plays the lowest held key (owner's manual p. 12). Mono UNISON still plays the last key.
- A custom tuning no longer adds the Extended Settings master tune twice.
- The SoftClip safety limiter passes audio below 0.70 x the ceiling unchanged.
- The patch export button reads "Exp .PRM", the format it writes.
- A dropped .kbm file maps the loaded .scl tuning, as the Settings "Load Keyboard Map" button does.
- The LIM button colour follows the limiter mode after a click or a state load.
- Scala files with an empty description line load.
- Extended Settings hides the controls that OpenAM-08 does not use.
- Standalone crash recovery reads the settings file the app writes.
- pluginval, auval and the VST3 test host no longer write the last-session file.
- The Guide tab lists the file types that drag and drop imports, and the README lists CLAP among the default formats.
- The envelopes reach SUSTAIN and end their RELEASE, and portamento reaches its note, at the longest settings. At 192 kHz the longest decay stopped up to 8 dB above SUSTAIN and the longest glide stopped 3.3 cents short. On the lowest keys with ENV KEY FOLLOW, the longest release held a voice near -55 dBFS without end.
- The plugin reports a tail that covers the longest release through the Post-FX delay (751 s; it reported 16 s), so offline bounces keep the whole tail.
- Keys released while the host bypasses the plugin go dark on the on-screen keyboard.
- The toolbar fits at the minimum editor width. At 768 px the volume slider shrank to 0 px and the LIM button was cut.
- The LCD glow lines up with its dots at 100% and 125% zoom. It drew a ghost copy of the LCD text.
- The Copy A/B button is wide enough for its "A>B" label in the Windows font.

## 0.5.2
- Default Unison Model to `Analog (60% detune)` for new instances, add front-panel `ANALOG` button/LED and quick Unison Body / Vintage presets, and remove manufacturer brand names across UI and docs.
- Add C1 sub-threshold VCA spline and smooth exponential release taper to silence.

## 0.5.0
- Commercial suite upgrade: shared suite workflow, lock-free RT safety, MIDI fixes, multi-out buses, and CLAP format.
- Guard mono multi-bus audio, fix CC 120 keyboard reset, preserve locked master section and locked params across state restore/paste, fix WAV overwrite and Linux standalone config path, and add CLAP to macOS .pkg.

## 0.4.0
- Add Jupiter-8-inspired lower keyboard deck (1920 x 1070) with 61-key onscreen keyboard (C2-C7) and `BENDER / MOD` section featuring illuminated amber light-pipe spring-return PITCH wheel and latching MOD wheel synced with the C1/C2 touch ribbons and incoming MIDI.

## 0.3.2
- Unify parameter locking across every parameter under a single Right/Alt-click `Lock Param` menu item.
- Add CC Assignment and Value submenus to control right-click menus.

## 0.3.1
- Factory presets: tune off-frequency patches in `patches/` and `dsp/FactoryData.inc` so all 64 factory patches play exact concert pitch (or exact fifth above root). Fixed wrong `OSC2 RANGE` intervals on `1-1` (-11 st -> -12 st), `7-8` (-7 st -> +7 st), and `8-2` (+2 st -> 0 st), centered 5 solo-VCO-2 patches to 0 cents, and tightened heavy two-oscillator detuning on 31 patches to ~6.6 cents (paired with the exponential cross-modulation mean-frequency compensation in `Engine.cpp` so `1-1` and `6-5` stay on concert pitch).

## 0.3.0
- Unison: add a dedicated UNISON section on row 3 with variable voice count (2–24 voices, default 4), live detune (0–50 ct half-spread), POLY unison mode (chords with full unison stacks, HOLD/sustain, DUAL/SPLIT support, and whole-note group stealing), and stereo pan spread (0–100%, alternating constant-power L/R, mono-identical at 0%) with RMS gain compensation.
- LCD: show the active UNISON readout (`MONO`/`POLY`, voices, detune, spread) at rest when ASSIGN is UNISON, and show parameter values when UNISON controls are adjusted.

## 0.2.1
- LCD: allow 1-pixel dots so the text stays inside the glass below 62% scale, and center both dot-matrix lines vertically at 1x and 2x.
- Faders: increase Shift-drag precision from 4x to 9x so fine drags move less than one step per pixel at 0.75 scale.
- RATE LED: stop its glow area from blocking clicks at the top of the RATE fader slot, glow steadily from RATE 192 (10 Hz) up, and stay dark while DELAY TIME holds the LFO at 0.

## 0.2.0
A new panel, at 1920 x 800: the JP-08's twin orange stripes and dark title boxes, lit amber fader caps, aluminium knob
tops, translucent keys that light orange, and type in Archivo and Michroma (SIL OFL) in place of Fira Sans. Row 3 puts
ASSIGN, PORTAMENTO and BEND RANGE under VOICE and names every knob. BANK - / BANK +, PREV, NEXT, WRITE, IMPORT and MENU
are in one row under the LCD, and the LCD's dots glow behind its glass. New LEDs: RATE follows the LFO, and VOLUME is
lit while a voice sounds.

## 0.1.0
First version, from FAKE5 (swtdr34mz): the JP-08's voice, its two parts in WHOLE, DUAL and SPLIT, POLY1, POLY2, SOLO
and UNISON, an arpeggio and the JP-08's 16-step sequencer, a JUNO-106 and CE-1 chorus and the JP-08's delay, on a rack
front with a backlit LCD; the JP-08's backup files (64 patches, 8 patch presets and 16 patterns, read and written byte
for byte; WRITE, IMPORT); 24 voices (4 to 24 in fours); MIDI CC mapping as in the Open plugins, starting from the
JP-08's own CC numbers; PREV and NEXT keys; MIDI program change with bank select.
