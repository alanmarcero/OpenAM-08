/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), OpenAM-08 changes Alan Marcero */
// Drives the plugin as a host, checks it, then writes a PNG of the editor without a window.
//   OpenAm08Shot out.png [scale] [program] [lit] [x y w h]
// scale: a fraction of W x H; 0.75 is the default window.
// lit: lights the keys and LEDs, sets DUAL and shows a touched control on the LCD.
// x y w h: a panel area in panel units, for close-ups.
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "WindowSize.h"

static int fails = 0;
static void check(bool ok, const char *what)
{
    std::printf("  [%s] %s\n", ok ? " ok " : "FAIL", what);
    fails += ok ? 0 : 1;
}

int main(int argc, char **argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    // The editor saves its window size. Restore the user's saved size at the end.
    const juce::File sizeFile = winsize::file("OpenAM-08");
    const bool sizeSaved = sizeFile.existsAsFile();
    const juce::String savedSize = sizeFile.loadFileAsString();
    const juce::String out = argc > 1 ? argv[1] : "shot.png";
    const float scale = argc > 2 ? (float)std::atof(argv[2]) : 1.0f;
    const int prog = argc > 3 ? std::atoi(argv[3]) : 0;
    const juce::StringArray words(argv + std::min(argc, 4), std::max(0, argc - 4));
    const bool lit = words.contains("lit", true);
    const bool shotOnly = words.contains("shot", true);
    const bool showDual = words.contains("dual", true);
    const bool showSplit = words.contains("split", true);
    const bool showBrowser = words.contains("browser", true);
    const bool showSettings = words.contains("settings", true);
    const bool crop = argc > 8 && !shotOnly;
    Am08Processor proc;
    proc.setCurrentProgram(prog);
    proc.uiScale = 1.0f;
    proc.setPlayConfigDetails(0, 2, 48000.0, 512);
    proc.prepareToPlay(48000.0, 512);
    juce::AudioBuffer<float> buf(2, 512);
    auto block = [&](juce::MidiBuffer m) {
        buf.clear();
        proc.processBlock(buf, m);
        return buf.getMagnitude(0, 512);
    };
    if (!shotOnly) {
    {
        float peak = 0.0f;
        for (int b = 0; b < 200; b++) {
            juce::MidiBuffer m;
            if (b == 2)
                for (int n : {48, 55, 60, 64})
                    m.addEvent(juce::MidiMessage::noteOn(1, n, (juce::uint8)100), 10);
            if (b == 190)
                for (int n : {48, 55, 60, 64})
                    m.addEvent(juce::MidiMessage::noteOff(1, n), 0);
            peak = juce::jmax(peak, block(m));
        }
        check(peak > 0.01f && peak < 1.6f, "the patch sounds through processBlock");
        juce::MemoryBlock st;
        proc.getStateInformation(st);
        proc.setStateInformation(st.getData(), (int)st.getSize());
        check(proc.programName(am::UPPER) == proc.getProgramName(prog), "the state brings the patch back");
    }
    {
        int badPatches = 0;
        for (int p = 0; p < am::NFACTORY; ++p) {
            proc.command(Am08Processor::C_PANIC);
            proc.setValue(am::perfParam(am::KEY_MODE), am::KM_WHOLE);
            proc.setCurrentProgram(p);
            block({});
            const bool poly = am::FACTORY[p].p[am::ASSIGN] <= am::AS_POLY2;
            const std::vector<int> notes = poly ? std::vector<int>{48, 55, 60, 64} : std::vector<int>{45};
            float peakL = 0.0f, peakR = 0.0f;
            bool finite = true;
            for (int b = 0; b < 141; ++b) { // ~1.5 s @ 48 kHz
                juce::MidiBuffer m;
                if (b == 0)
                    for (int n : notes)
                        m.addEvent(juce::MidiMessage::noteOn(1, n, (juce::uint8)100), 0);
                buf.clear();
                proc.processBlock(buf, m);
                for (int i = 0; i < buf.getNumSamples(); ++i) {
                    const float l = buf.getSample(0, i);
                    const float r = buf.getSample(1, i);
                    if (!std::isfinite(l) || !std::isfinite(r))
                        finite = false;
                    peakL = juce::jmax(peakL, std::abs(l));
                    peakR = juce::jmax(peakR, std::abs(r));
                }
            }
            juce::MidiBuffer off;
            for (int n : notes)
                off.addEvent(juce::MidiMessage::noteOff(1, n), 0);
            block(off);
            if (!finite || peakL < 0.002f || peakR < 0.002f || peakL >= 1.6f || peakR >= 1.6f) {
                std::printf("    patch %d (%s): finite=%d peakL=%.4f peakR=%.4f\n",
                            p + 1, am::FACTORY[p].name, finite ? 1 : 0, peakL, peakR);
                ++badPatches;
            }
        }
        proc.command(Am08Processor::C_PANIC);
        block({});
        proc.setCurrentProgram(prog);
        check(badPatches == 0, "all 64 factory patches sound finite and audible through processBlock");
    }
    {
        // A host bypass drops MIDI. A note-off or pedal-up sent then must not leave a note sounding.
        const int sus = am::partParam(am::UPPER, am::ENV2_S), was = proc.value(sus);
        proc.setValue(sus, 255);                 // so a stuck note sounds
        auto send = [&](const juce::MidiMessage &m, bool bypassed) {
            juce::MidiBuffer b;
            b.addEvent(m, 0);
            buf.clear();
            if (bypassed)
                proc.processBlockBypassed(buf, b);
            else
                proc.processBlock(buf, b);
        };
        auto lastPeak = [&] {                    // the peak of the last 0.5 s of 3 s
            float peak = 0.0f;
            for (int b = 0; b < 282; b++) {
                const float m = block({});
                if (b >= 235)
                    peak = juce::jmax(peak, m);
            }
            return peak;
        };
        send(juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), false);
        send(juce::MidiMessage::noteOff(1, 60), true);
        const float offPeak = lastPeak();
        const int offVoices = proc.voicesNow.load();
        send(juce::MidiMessage::controllerEvent(1, 64, 127), false);
        send(juce::MidiMessage::noteOn(1, 62, (juce::uint8)100), false);
        send(juce::MidiMessage::noteOff(1, 62), false);
        send(juce::MidiMessage::controllerEvent(1, 64, 0), true);
        send(juce::MidiMessage::noteOn(1, 64, (juce::uint8)100), false);
        send(juce::MidiMessage::noteOff(1, 64), false);
        const float pedalPeak = lastPeak();
        const int pedalVoices = proc.voicesNow.load();
        check(offVoices == 0 && offPeak < 1e-4f && pedalVoices == 0 && pedalPeak < 1e-4f,
              juce::String::formatted("a note-off or pedal-up sent during a host bypass still ends the notes "
                                      "(voices %d and %d, peaks %.4f and %.4f)",
                                      offVoices, pedalVoices, offPeak, pedalPeak).toRawUTF8());
        check(!proc.keyboardState.isNoteOn(1, 60), "a note-off sent during a host bypass releases the on-screen key");

        // A MIDI setting changed while a key is held must not misread its note-off or pedal-up.
        auto voicesAfterChange = [&](int ch, int key, bool pedal, auto change) {
            auto ext = proc.extendedSettings();
            const auto before = ext;
            if (pedal)
                send(juce::MidiMessage::controllerEvent(1, 64, 127), false);
            send(juce::MidiMessage::noteOn(ch, key, (juce::uint8)100), false);
            if (pedal)
                send(juce::MidiMessage::noteOff(ch, key), false);
            change(ext.rt);
            proc.applyExtendedSettings(ext);
            send(pedal ? juce::MidiMessage::controllerEvent(1, 64, 0) : juce::MidiMessage::noteOff(ch, key), false);
            const float peak = lastPeak();
            const int voices = proc.voicesNow.load();
            proc.applyExtendedSettings(before);
            proc.command(Am08Processor::C_PANIC);
            block({});
            return peak < 1e-4f ? voices : voices + 100;
        };
        const int channel = voicesAfterChange(1, 60, false, [](auto &rt) { rt.midiChannelFilter = 2; });
        const int scale = voicesAfterChange(1, 61, false, [](auto &rt) { rt.scaleLockType = 1; });
        const auto ext = proc.extendedSettings();
        auto mpeOn = ext;
        mpeOn.rt.mpeEnabled = true;
        mpeOn.rt.midiChannelFilter = 1;
        proc.applyExtendedSettings(mpeOn);
        const int mpe = voicesAfterChange(3, 60, false, [](auto &rt) { rt.mpeEnabled = false; });
        proc.applyExtendedSettings(ext);
        const int pedal = voicesAfterChange(1, 60, true, [](auto &rt) { rt.sustainInverted = true; });
        check(channel + scale + mpe + pedal == 0,
              juce::String::formatted("MIDI CHANNEL, SCALE LOCK, MPE and SUSTAIN POLARITY changes release held notes "
                                      "(voices left %d, %d, %d, %d; +100 means it sounds)",
                                      channel, scale, mpe, pedal).toRawUTF8());
        proc.setValue(sus, was);
        proc.command(Am08Processor::C_PANIC);
        block({});
    }
    {
        // The arpeggiator's MIDI out: a stop sends the playing note's note-off, so a synth it drives does not stick.
        int open = 0;                            // MIDI-out note-ons without their note-off yet
        auto run = [&](juce::MidiBuffer m) {
            buf.clear();
            proc.processBlock(buf, m);           // m now holds the MIDI out
            for (const auto meta : m)
                open += meta.getMessage().isNoteOn() ? 1 : meta.getMessage().isNoteOff() ? -1 : 0;
        };
        auto openAfterStop = [&](auto stop) {
            juce::MidiBuffer key;
            key.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), 0);
            proc.setValue(am::perfParam(am::ARP), am::ARP_UP);
            run(key);
            for (int b = 0; b < 100 && open == 0; b++)
                run({});
            const int playing = open;
            stop();
            run({});
            const int left = open;
            juce::MidiBuffer up;
            up.addEvent(juce::MidiMessage::noteOff(1, 60), 0);
            run(up);
            proc.setValue(am::perfParam(am::ARP), am::ARP_OFF);
            run({});
            open = 0;
            return playing == 1 ? left : -1;     // -1: the arpeggiator never played
        };
        auto cc = [&](int number) {
            juce::MidiBuffer m;
            m.addEvent(juce::MidiMessage::controllerEvent(1, number, 0), 0);
            run(m);
        };
        const int arpOff = openAfterStop([&] { proc.setValue(am::perfParam(am::ARP), am::ARP_OFF); });
        const int allNotesOff = openAfterStop([&] { cc(123); });
        const int allSoundOff = openAfterStop([&] { cc(120); });
        check(arpOff == 0 && allNotesOff == 0 && allSoundOff == 0,
              juce::String::formatted("ARP OFF, CC 123 and CC 120 send the arpeggiator's last MIDI note-off "
                                      "(notes left on %d, %d, %d)", arpOff, allNotesOff, allSoundOff).toRawUTF8());
    }
    {
        const int cutoff = am::partParam(am::UPPER, am::CUTOFF);
        const int host = proc.value(cutoff);
        check(proc.midiCc.assignment("u_cutoff") == 74, "a new instance has the JP-08's CC 74 on VCF CUTOFF");
        juce::MidiBuffer m;
        m.addEvent(juce::MidiMessage::controllerEvent(1, 74, 0), 0);
        block(m);
        auto *q = proc.param(cutoff);
        const int hostNow = (int)std::lround(q->convertFrom0to1(q->getValue()));
        check(proc.value(cutoff) == 0 && hostNow == host, "CC 74 moves VCF CUTOFF, the host's value stays");
        proc.midiCc.assignCc("u_res", 21);
        juce::MemoryBlock st;
        proc.getStateInformation(st);
        proc.midiCc.assignCc("u_res", -1);
        proc.setStateInformation(st.getData(), (int)st.getSize());
        check(proc.midiCc.assignment("u_res") == 21 && proc.midiCc.assignment("u_cutoff") == 74,
              "the CC mappings come back with the state");
    }
    {
        proc.setCurrentProgram(44);              // 6-5: POLY1
        block({});
        juce::MidiBuffer m;
        m.addEvent(juce::MidiMessage::programChange(1, 47), 0);   // 6-8: UNISON
        m.addEvent(juce::MidiMessage::noteOn(1, 48, (juce::uint8)100), 1);
        block(m);
        check(proc.voicesNow.load() == 4, "a program change plays at once (6-8, UNISON: default 4 voices on one key)");
        juce::MessageManager::getInstance()->runDispatchLoopUntil(200);
        check(proc.getCurrentProgram() == 47 && proc.programName(am::UPPER) == "6-8", "the host's program follows the program change");
        juce::MidiBuffer off;
        off.addEvent(juce::MidiMessage::noteOff(1, 48), 0);
        off.addEvent(juce::MidiMessage::controllerEvent(1, 0, 0), 1);
        off.addEvent(juce::MidiMessage::controllerEvent(1, 32, 0), 2);
        off.addEvent(juce::MidiMessage::programChange(1, 63), 3);
        block(off);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(200);
        check(proc.programName(am::UPPER) == "8-8", "bank select 0 and program change 63: 8-8");
    }
    {
        // AM08-c3: the DUAL key's Value menu, Reset to Default and automation set WHOLE without the key.
        proc.setValue(am::perfParam(am::KEY_MODE), am::KM_DUAL);
        proc.editPart = am::LOWER;
        proc.setValue(am::perfParam(am::KEY_MODE), am::KM_WHOLE);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
        juce::MidiBuffer m;
        m.addEvent(juce::MidiMessage::programChange(1, 9), 0);
        block(m);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(200);
        check(proc.editPart.load() == am::UPPER && proc.programName(am::UPPER) == "2-2",
              "WHOLE set through its parameter edits UPPER, the part that sounds, and a program change loads there");
    }
    {
        // IMPORT a zip of the 88 files in patches/ into a temporary folder.
        const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("OpenAM-08 import test");
        folder.deleteRecursively();
        folder.createDirectory();
        proc.setPatchFolder(folder);
        const auto zipFile = folder.getSiblingFile("JP08_BACKUP.zip");
        juce::ZipFile::Builder zip;
        for (const auto &f : juce::File(AM_PATCH_DIR).findChildFiles(juce::File::findFiles, false, "*.PRM"))
            zip.addFile(f, 9, "BACKUP/" + f.getFileName());
        {
            juce::FileOutputStream os(zipFile);
            zip.writeToStream(os, nullptr);
        }
        const auto said = proc.importBackup({zipFile});
        check(said.contains("64 patches imported") && said.contains("8 patch presets and 16 patterns loaded"),
              "IMPORT takes a zipped backup: its 64 patches, 8 presets and 16 patterns");
        check(proc.programCount() == 128 && proc.getProgramName(64 + 37) == "JP08_BACKUP 5-6",
              "the backup's patches follow the factory bank in slot order");
        proc.recallPreset(5);
        check(proc.programName(am::UPPER) == "JP08_BACKUP 5-7" && proc.programName(am::LOWER) == "JP08_BACKUP 4-5",
              "the backup's patch preset 6 plays the backup's own 5-7 over 4-5");
        zipFile.deleteFile();
        folder.deleteRecursively();
        proc.setPatchFolder(folder.getNonexistentSibling());   // no user patches for the rest of the run
        proc.recallPreset(0);
        proc.setValue(am::perfParam(am::KEY_MODE), am::KM_WHOLE);
    }
    {
        // Phase 0 regression: Master Volume CC bypass fixed, remapped CC 1 no double-trigger, CC 120/121/123, Layer A<->B, Undo/AB
        proc.setCurrentProgram(0);
        proc.midiCc.assignCc("volume", 7);
        juce::MidiBuffer m;
        m.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), 0);
        m.addEvent(juce::MidiMessage::controllerEvent(1, 7, 0), 0);
        block(m); // ramps gain smoothly to 0 across the first block
        float mutedPeak = 0.0f;
        for (int b = 0; b < 3; ++b)
            mutedPeak = juce::jmax(mutedPeak, block({}));
        check(mutedPeak < 1e-5f && proc.midiCc.valueFor("volume") < 1e-5f,
              "Master Volume MIDI CC 7 mutes audio via midiCc.valueFor(\"volume\")");
        m.clear();
        m.addEvent(juce::MidiMessage::controllerEvent(1, 121, 0), 0);
        block(m);
        proc.midiCc.assignCc("volume", -1);
        proc.command(Am08Processor::C_PANIC);
        block({});

        // Remapped CC 1 does not double-trigger mod wheel
        proc.modWheelNow.store(0.0f);
        proc.midiCc.assignCc("u_cutoff", 1);
        m.clear();
        m.addEvent(juce::MidiMessage::controllerEvent(1, 1, 0), 0);
        block(m);
        check(proc.modWheelNow.load() < 0.01f && proc.value(am::partParam(am::UPPER, am::CUTOFF)) == 0,
              "remapped CC 1 moves mapped cutoff and does not double-trigger built-in mod wheel");
        m.clear();
        m.addEvent(juce::MidiMessage::controllerEvent(1, 121, 0), 0);
        block(m);
        proc.midiCc.assignCc("u_cutoff", 74);

        // CC 120 immediate silence
        m.clear();
        m.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)120), 0);
        block(m);
        m.clear();
        m.addEvent(juce::MidiMessage::controllerEvent(1, 120, 0), 0);
        check(block(m) < 1e-4f, "CC 120 silences audio immediately via engine.panic()");

        // Layer Upper <-> Lower copy & swap + Undo/AB/ExtendedSettings round-trip
        proc.setValue(am::partParam(am::UPPER, am::CUTOFF), 210);
        proc.setValue(am::partParam(am::LOWER, am::CUTOFF), 55);
        proc.swapLayers();
        check(proc.value(am::partParam(am::UPPER, am::CUTOFF)) == 55
                  && proc.value(am::partParam(am::LOWER, am::CUTOFF)) == 210,
              "swapLayers() exchanges Upper and Lower layers");
        proc.copyLayer(am::LOWER, am::UPPER);
        check(proc.value(am::partParam(am::UPPER, am::CUTOFF)) == 210, "copyLayer() copies Lower to Upper");

        proc.copyAbSlot();
        proc.setValue(am::partParam(am::UPPER, am::CUTOFF), 90);
        check(proc.undo() && proc.value(am::partParam(am::UPPER, am::CUTOFF)) == 210, "Undo restores Upper cutoff");
        check(proc.redo() && proc.value(am::partParam(am::UPPER, am::CUTOFF)) == 90, "Redo reapplies Upper cutoff");

        auto ext = proc.extendedSettings();
        ext.rt.ignoreProgramChange = true;
        proc.applyExtendedSettings(ext);
        juce::MemoryBlock st;
        proc.getStateInformation(st);
        Am08Processor restored;
        restored.setStateInformation(st.getData(), (int)st.getSize());
        check(restored.extendedSettings().rt.ignoreProgramChange, "ExtendedSettings round-trip through DAW state");
        restored.selectAbSlot(1);
        check(restored.value(am::partParam(am::UPPER, am::CUTOFF)) == 210, "A/B slot B survives DAW state round-trip");

        // Regression: mono 1-channel buffer under stereo bus layout never reads OOB and renders finite audio
        {
            proc.setCurrentProgram(0);
            proc.setValue(am::perfParam(am::KEY_MODE), am::KM_WHOLE);
            juce::AudioBuffer<float> monoBuf(1, 2048);
            bool allFinite = true;
            float monoPeak = 0.0f;
            for (int b = 0; b < 8; ++b) {
                monoBuf.clear();
                juce::MidiBuffer mm;
                if (b == 0)
                    mm.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)110), 0);
                proc.processBlock(monoBuf, mm);
                for (int i = 0; i < monoBuf.getNumSamples(); ++i) {
                    const float s = monoBuf.getSample(0, i);
                    if (!std::isfinite(s)) allFinite = false;
                    monoPeak = juce::jmax(monoPeak, std::abs(s));
                }
            }
            juce::MidiBuffer moff;
            moff.addEvent(juce::MidiMessage::controllerEvent(1, 120, 0), 0);
            proc.processBlock(monoBuf, moff);
            check(allFinite && monoPeak > 0.001f, "mono 1-ch 2048-sample buffer renders safely under stereo bus layout");
        }

        // Regression: lockMasterSection preserves master volume & limiter across setStateInformation()
        {
            auto lockExt = restored.extendedSettings();
            lockExt.rt.lockMasterSection = true;
            lockExt.rt.masterVolumeDb = -5.0f;
            lockExt.rt.limiterMode = 2;
            restored.applyExtendedSettings(lockExt);
            if (auto *vp = restored.apvts.getParameter("volume"))
                vp->setValueNotifyingHost(0.35f);
            restored.setStateInformation(st.getData(), (int)st.getSize());
            const float lockedVol = restored.apvts.getParameter("volume") != nullptr
                                        ? restored.apvts.getParameter("volume")->getValue()
                                        : 0.0f;
            check(restored.extendedSettings().rt.lockMasterSection
                      && std::abs(restored.extendedSettings().rt.masterVolumeDb - (-5.0f)) < 0.01f
                      && restored.extendedSettings().rt.limiterMode == 2
                      && std::abs(lockedVol - 0.35f) < 0.01f,
                  "lockMasterSection preserves master volume & limiter across setStateInformation()");

            // Regression: pastePatchClipboard preserves locked volume & locked parameters
            if (auto *vp = restored.apvts.getParameter("volume"))
                vp->setValueNotifyingHost(0.90f);
            restored.copyPatchClipboard();
            if (auto *vp = restored.apvts.getParameter("volume"))
                vp->setValueNotifyingHost(0.28f);
            const auto uCutId = restored.param(am::partParam(am::UPPER, am::CUTOFF))->paramID;
            restored.setValue(am::partParam(am::UPPER, am::CUTOFF), 160);
            restored.midiCc.setLocked(uCutId, true);
            restored.pastePatchClipboard();
            const float pasteVol = restored.apvts.getParameter("volume") != nullptr
                                       ? restored.apvts.getParameter("volume")->getValue()
                                       : 0.0f;
            check(std::abs(pasteVol - 0.28f) < 0.01f
                      && restored.value(am::partParam(am::UPPER, am::CUTOFF)) == 160,
                  "pastePatchClipboard preserves locked master volume and locked parameters");
            restored.midiCc.setLocked(uCutId, false);
        }

        // AM08-002 regression: Upper/Lower aux buses match Main 64-sample Lookahead PDC and gain ramp.
        {
            Am08Processor auxProc;
            auto layout = auxProc.getBusesLayout();
            layout.outputBuses.getReference(0) = juce::AudioChannelSet::stereo();
            if (layout.outputBuses.size() > 1) layout.outputBuses.getReference(1) = juce::AudioChannelSet::stereo();
            if (layout.outputBuses.size() > 2) layout.outputBuses.getReference(2) = juce::AudioChannelSet::stereo();
            const bool layoutOk = auxProc.setBusesLayout(layout);
            auxProc.prepareToPlay(48000.0, 256);
            auto auxExt = auxProc.extendedSettings();
            auxExt.rt.limiterMode = static_cast<int>(suite::SafetyLimiter::Mode::Lookahead);
            auxExt.rt.zeroLatencyMode = false;
            auxExt.rt.masterVolumeDb = 0.0f;
            auxExt.rt.limiterCeilingDb = 0.0f;
            auxExt.rt.postFx = {};
            auxProc.applyExtendedSettings(auxExt);
            auxProc.setValue(am::perfParam(am::KEY_MODE), am::KM_DUAL);
            auxProc.setValue(am::perfParam(am::CHORUS), am::CH_OFF);
            for (int part : {am::UPPER, am::LOWER}) {
                auxProc.setValue(am::partParam(part, am::OSC1_WAVE), am::W1_SAW);
                auxProc.setValue(am::partParam(part, am::MIX), 0);
                auxProc.setValue(am::partParam(part, am::HPF), 0);
                auxProc.setValue(am::partParam(part, am::CUTOFF), 255);
                auxProc.setValue(am::partParam(part, am::RESO), 0);
                auxProc.setValue(am::partParam(part, am::ENV_MOD), 0);
                auxProc.setValue(am::partParam(part, am::ENV2_A), 0);
                auxProc.setValue(am::partParam(part, am::ENV2_S), 255);
                auxProc.setValue(am::partParam(part, am::AMP_LEVEL), 255);
                auxProc.setValue(am::partParam(part, am::DELAY_LEVEL), 0);
            }
            if (auto *vp = auxProc.apvts.getParameter("volume"))
                vp->setValueNotifyingHost(0.5f);

            juce::AudioBuffer<float> auxBuf(6, 256);
            auto firstActive = [&](int ch, float thresh) {
                for (int i = 0; i < auxBuf.getNumSamples(); ++i)
                    if (std::abs(auxBuf.getSample(ch, i)) > thresh)
                        return i;
                return -1;
            };
            auxBuf.clear();
            juce::MidiBuffer mNote;
            mNote.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), 0);
            auxProc.processBlock(auxBuf, mNote);
            const int mainAny = firstActive(0, 1e-7f);
            const int upAny = firstActive(2, 1e-7f);
            const int loAny = firstActive(4, 1e-7f);
            const int lat = auxProc.getLatencySamples();
            if (!(layoutOk && lat == suite::SafetyLimiter::kLookaheadSamples && mainAny >= lat && mainAny == upAny && mainAny == loAny))
                std::printf("    aux debug: layoutOk=%d lat=%d any=(%d,%d,%d)\n",
                            layoutOk ? 1 : 0, lat, mainAny, upAny, loAny);
            check(layoutOk && lat == suite::SafetyLimiter::kLookaheadSamples && mainAny >= lat && mainAny == upAny && mainAny == loAny,
                  "Lookahead PDC aligns Main, Upper, and Lower aux bus onsets (64 samples)");

            // Sustain a block, then step CC 7 -> 0 and confirm Upper/Lower ramp smoothly (matching Main, not snapping to 0).
            juce::MidiBuffer mEmpty;
            auxBuf.clear();
            auxProc.processBlock(auxBuf, mEmpty);
            auxBuf.clear();
            juce::MidiBuffer mMute;
            mMute.addEvent(juce::MidiMessage::controllerEvent(1, 7, 0), 0);
            auxProc.processBlock(auxBuf, mMute);
            float upHeadRms = 0.0f, loHeadRms = 0.0f;
            for (int i = 64; i < 96; ++i) {
                const float u = auxBuf.getSample(2, i);
                const float l = auxBuf.getSample(4, i);
                upHeadRms += u * u;
                loHeadRms += l * l;
            }
            auxBuf.clear();
            auxProc.processBlock(auxBuf, mEmpty);
            const float upEndMag = auxBuf.getMagnitude(2, 64, 192);
            const float loEndMag = auxBuf.getMagnitude(4, 64, 192);
            check(upHeadRms > 1e-4f && loHeadRms > 1e-4f && upEndMag < 1e-5f && loEndMag < 1e-5f,
                  "Upper/Lower aux buses ramp volume smoothly to 0 on CC 7 step");
        }

        ext.rt.ignoreProgramChange = false;
        proc.applyExtendedSettings(ext);
    }
    // SUITE-006: the Extended Settings master tune moves A4 once.
    {
        auto a4Hz = [](double masterA4) {
            Am08Processor p;
            p.setPlayConfigDetails(0, 2, 48000.0, 512);
            p.prepareToPlay(48000.0, 512);
            auto e = p.extendedSettings();
            e.rt.masterTuneA4Hz = masterA4;
            p.applyExtendedSettings(e);
            p.initPatch();
            p.setValue(am::perfParam(am::KEY_MODE), am::KM_WHOLE);
            p.setValue(am::perfParam(am::CHORUS), am::CH_OFF);
            p.setValue(am::partParam(am::UPPER, am::OSC1_RANGE), 3);
            p.setValue(am::partParam(am::UPPER, am::OSC1_WAVE), am::W1_SINE);
            p.setValue(am::partParam(am::UPPER, am::MIX), 0);
            juce::AudioBuffer<float> b(2, 512);
            int crossings = 0, first = -1, last = -1;
            float prev = 0.0f;
            for (int k = 0; k < 100; k++) {
                b.clear();
                juce::MidiBuffer m;
                if (k == 0)
                    m.addEvent(juce::MidiMessage::noteOn(1, 69, (juce::uint8)100), 0);
                p.processBlock(b, m);
                for (int i = 0; i < 512 && k >= 10; i++) {
                    const float s = b.getSample(0, i);
                    if (prev < 0.0f && s >= 0.0f) {
                        first = first < 0 ? k * 512 + i : first;
                        last = k * 512 + i;
                        crossings++;
                    }
                    prev = s;
                }
            }
            return crossings > 1 ? (crossings - 1) * 48000.0 / (last - first) : 0.0;
        };
        const double movedCents = 1200.0 * std::log2(a4Hz(442.0) / a4Hz(440.0));
        std::printf("    master tune 442 Hz moves A4 by %.2f cents\n", movedCents);
        check(std::abs(movedCents - 1200.0 * std::log2(442.0 / 440.0)) < 0.5,
              "Extended Settings master tune 442 Hz moves A4 by 7.85 cents, not twice that");
    }
    // SUITE-009: SoftClip passes a -6 dBFS sine unchanged and holds +6 dBFS under the ceiling.
    {
        suite::SafetyLimiter lim;
        lim.setMode(suite::SafetyLimiter::Mode::SoftClip);
        lim.setMasterVolumeDb(0.0f);
        lim.setCeilingDb(-0.3f);
        lim.prepare(48000.0);
        float quietErr = 0.0f, loudPeak = 0.0f;
        for (float amp : {0.5f, 2.0f}) {
            std::vector<float> l(4800), r(4800);
            for (size_t i = 0; i < l.size(); ++i)
                l[i] = r[i] = amp * std::sin(juce::MathConstants<float>::twoPi * 1000.0f * (float)i / 48000.0f);
            const std::vector<float> in = l;
            lim.process(l.data(), r.data(), (int)l.size());
            for (size_t i = 0; i < l.size(); ++i) {
                quietErr = amp < 1.0f ? std::max(quietErr, std::abs(l[i] - in[i])) : quietErr;
                loudPeak = amp > 1.0f ? std::max(loudPeak, std::abs(l[i])) : loudPeak;
            }
        }
        std::printf("    SoftClip: -6 dBFS max error %.6f, +6 dBFS peak %.4f\n", quietErr, loudPeak);
        check(quietErr == 0.0f && loudPeak <= std::pow(10.0f, -0.3f / 20.0f),
              "SoftClip leaves a -6 dBFS sine unchanged and holds +6 dBFS at the ceiling");
    }
    } // !shotOnly
    std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditor());
    if (auto *amEd = dynamic_cast<Am08Editor *>(ed.get()))
        ed->setSize((int)std::lround(Am08Panel::W * scale), amEd->totalHeightForScale(scale));
    if (dynamic_cast<Am08Editor *>(ed.get()) == nullptr)
        ed->setSize((int)std::lround(Am08Panel::W * scale), (int)std::lround(Am08Panel::H * scale));
    if (auto *panel = dynamic_cast<Am08Panel *>(ed->getChildComponent(0))) {
        if (!shotOnly) {
            const int last = proc.programCount() - 1;
            proc.setCurrentProgram(0);
            panel->stepPatch(-1);
            check(proc.getCurrentProgram() == last, "PREV from 1-1 goes round to the last patch");
            panel->stepPatch(1);
            check(proc.getCurrentProgram() == 0, "NEXT from the last patch comes back to 1-1");
            for (int i = 0; i < 8; i++)
                panel->stepPatch(1);
            check(proc.getProgramName(proc.getCurrentProgram()) == "2-1" && panel->bank == 1, "NEXT goes on into the next bank");
            proc.setCurrentProgram(prog);
            panel->bank = prog / 8;
        }
        if (showDual)
            proc.setValue(am::perfParam(am::KEY_MODE), am::KM_DUAL);
        if (showSplit) {
            proc.selectProgram(am::UPPER, 0);
            proc.selectProgram(am::LOWER, 9);
            proc.setValue(am::perfParam(am::KEY_MODE), am::KM_SPLIT);
        }
        if (lit) {
            // Cache the slow background first; a touched control leaves the LCD soon.
            ed->createComponentSnapshot(ed->getLocalBounds());
            proc.setValue(am::perfParam(am::KEY_MODE), am::KM_DUAL);
            proc.setValue(am::perfParam(am::UNISON_POLY), 1);
            proc.setValue(am::perfParam(am::HOLD), 1);
            proc.setValue(am::perfParam(am::ARP), am::ARP_UP);
            proc.setValue(am::perfParam(am::CHORUS), am::CH_JUNO1);
            proc.recallPreset(5);
            panel->lastPreset = 5;
            proc.lfoNow[am::UPPER] = 1.0f;       // the LFO peak; no block runs after this
            panel->touch(am::partParam(am::UPPER, am::CUTOFF));
            if (auto *mw = panel->findChildWithID("wheel:mod")) {
                const auto t = juce::Time::getCurrentTime();
                const auto at = mw->getLocalBounds().getCentre().toFloat();
                auto src = juce::Desktop::getInstance().getMainMouseSource();
                mw->mouseDown(juce::MouseEvent(src, at, {}, 0.0f, 0, 0, 0, 0, mw, mw, t, at, t, 1, false));
                mw->mouseDrag(juce::MouseEvent(src, at.translated(0.0f, -70.0f), {}, 0.0f, 0, 0, 0, 0, mw, mw, t, at, t, 1, true));
            }
            for (const int n : {48, 52, 55, 60})
                proc.keyboardState.noteOn(1, n, 0.85f);
        }
    }
    if (!shotOnly) {
    // SUITE-010: Extended Settings shows no control for a field that OpenAM-08 never reads.
    if (auto *amEd = dynamic_cast<Am08Editor *>(ed.get())) {
        amEd->toggleSettings();
        juce::StringArray shown;
        std::function<void(juce::Component *)> collect = [&](juce::Component *c) {
            if (auto *b = dynamic_cast<juce::Button *>(c))
                shown.add(b->getButtonText());
            if (auto *l = dynamic_cast<juce::Label *>(c))
                shown.add(l->getText());
            if (auto *te = dynamic_cast<juce::TextEditor *>(c))
                shown.add(te->getText());
            if (auto *t = dynamic_cast<juce::TabbedComponent *>(c))
                for (int i = 0; i < t->getNumTabs(); i++)
                    collect(t->getTabContentComponent(i));
            for (auto *k : c->getChildren())
                collect(k);
        };
        collect(amEd);
        amEd->toggleSettings();
        bool unreadHidden = true;
        for (const char *unread : {"HW Safety Buffer:", "Turbo MIDI (vs Authentic 31.25 kbps UART)", "CPU Multicore Processing",
                                   "OpenGL UI Acceleration (restart editor)", "Assignable Macros (1-8):",
                                   "Mono Note Priority:", "Authentic Hardware DAC Character"})
            unreadHidden = unreadHidden && !shown.contains(unread);
        check(shown.contains("Voice Steal Priority:") && unreadHidden,
              "Extended Settings hides the 7 controls that OpenAM-08 never reads");
        // SUITE-001: the editor accepts every file type that the Guide tab names.
        const auto dropLine = shown.joinIntoString("\n").fromFirstOccurrenceOf("Drag & Drop", false, false)
                                  .upToFirstOccurrenceOf("\n", false, false);
        int named = 0, accepted = 0;
        for (const auto &token : juce::StringArray::fromTokens(dropLine, " ,", ""))
            if (token.startsWith(".")) {
                named++;
                accepted += amEd->isInterestedInFileDrag({"patch" + token}) ? 1 : 0;
            }
        check(named > 0 && accepted == named, "the Guide tab names only file types the editor accepts");

        // SUITE-005: default realtimeQuality (-1) follows panel QUALITY, overrides force 1x/2x/4x, and v1 XML migrates 1 -> -1.
        juce::XmlElement v1("OpenAMExtendedSettings");
        v1.setAttribute("version", 1);
        v1.setAttribute("realtimeQuality", 1);
        juce::XmlElement v2("OpenAMExtendedSettings");
        v2.setAttribute("version", 2);
        v2.setAttribute("realtimeQuality", 1);
        suite::ExtendedSettings migrated, explicit2x;
        migrated.fromXml(&v1);
        explicit2x.fromXml(&v2);
        auto renderQual = [](int rtQual, int panelQual) {
            Am08Processor qp;
            qp.setPlayConfigDetails(0, 2, 48000.0, 256);
            qp.prepareToPlay(48000.0, 256);
            qp.setCurrentProgram(0);
            qp.setValue(am::perfParam(am::QUALITY), panelQual);
            auto s = qp.extendedSettings();
            s.rt.vintageDrift = 0.0f;
            s.rt.unisonModel = 0;
            s.rt.realtimeQuality = rtQual;
            qp.applyExtendedSettings(s);
            juce::AudioBuffer<float> b(2, 256);
            juce::MidiBuffer on;
            on.addEvent(juce::MidiMessage::noteOn(1, 96, (juce::uint8)110), 0);
            b.clear();
            qp.processBlock(b, on);
            return std::vector<float>(b.getReadPointer(0), b.getReadPointer(0) + 256);
        };
        const auto autoEco = renderQual(-1, 0);
        const auto autoHigh = renderQual(-1, 1);
        const auto force1x = renderQual(0, 1);
        const auto force2x = renderQual(1, 1);
        const auto force4x = renderQual(2, 0);
        check(proc.extendedSettings().rt.realtimeQuality == -1 && migrated.rt.realtimeQuality == -1
                  && explicit2x.rt.realtimeQuality == 1 && autoEco != autoHigh && force1x != force2x
                  && force2x == autoEco && force4x == autoHigh,
              "Realtime Quality defaults to Auto (Panel Quality), migrates v1, and forces 1x/2x/4x overrides");
    }
    // AM01-002: the patch browser's export button names the .PRM file that it writes.
    if (auto *amEd = dynamic_cast<Am08Editor *>(ed.get())) {
        amEd->toggleBrowser();
        juce::StringArray labels;
        std::function<void(juce::Component *)> collect = [&](juce::Component *c) {
            if (auto *b = dynamic_cast<juce::Button *>(c))
                labels.add(b->getButtonText());
            for (auto *k : c->getChildren())
                collect(k);
        };
        collect(amEd);
        amEd->toggleBrowser();
        check(labels.contains("Exp .PRM") && !labels.contains("Exp .syx"), "the patch browser's export button reads Exp .PRM");
    }
    // SUITE-013: the LIM button is lit for every limiter mode except Off.
    for (auto *c : ed->getChildren())
        if (auto *bar = dynamic_cast<suite::SuiteToolbar *>(c)) {
            juce::TextButton *lim = nullptr;
            for (auto *k : bar->getChildren())
                if (auto *b = dynamic_cast<juce::TextButton *>(k); b != nullptr && b->getTitle() == "Safety Limiter")
                    lim = b;
            if (lim == nullptr)
                break;
            auto colour = [lim] { return lim->findColour(juce::TextButton::buttonColourId); };
            const auto &rt = proc.extendedSettings().rt;
            const auto soft = colour();
            lim->onClick();
            const auto brick = colour();
            lim->onClick();
            lim->onClick();
            const auto off = colour();
            lim->onClick();
            bar->setMasterState(rt.masterVolumeDb, 0, rt.lockMasterSection);
            const auto restoredOff = colour();
            bar->setMasterState(rt.masterVolumeDb, 1, rt.lockMasterSection);
            check(brick == soft && off != soft && restoredOff == off && colour() == soft,
                  "the LIM button lights for SOFT, BRICK and LOOK and goes dark for Off");

            // SUITE-033: "A>B" fits its button in Verdana, the Windows default font.
            juce::TextButton *abCopy = nullptr;
            for (auto *k : bar->getChildren())
                if (auto *b = dynamic_cast<juce::TextButton *>(k); b != nullptr && b->getTitle() == "Copy A/B")
                    abCopy = b;
            if (abCopy == nullptr)
                break;
            // Same font, indents and 0.7 minimum squash as LookAndFeel_V2::drawButtonText.
            const float fontH = std::min(16.0f, (float)abCopy->getHeight() * 0.6f);
            const int indent = std::min(juce::roundToInt(fontH * 0.6f), 2 + std::min(abCopy->getWidth(), abCopy->getHeight()) / 4);
            const float need = juce::GlyphArrangement::getStringWidth(juce::Font(juce::FontOptions("Verdana", fontH, juce::Font::plain)), "A>B") * 0.7f;
            const int room = abCopy->getWidth() - 2 * indent;
            std::printf("    the A>B label needs %.1f px of %d px\n", (double)need, room);
            check(need <= (float)room, "the A>B label fits its button in Verdana, the Windows default font");

            // SUITE-037: at the smallest editor size, the toolbar fits the editor, LIM keeps its full width and the volume slider
            // keeps its 44 px minimum. The right group fills from the right edge, so the controls before LIM are whole too.
            const int limW = lim->getWidth(), wasW = ed->getWidth(), wasH = ed->getHeight();
            ed->setSize(ed->getConstrainer()->getMinimumWidth(), ed->getConstrainer()->getMinimumHeight());
            int volW = 0;
            for (auto *k : bar->getChildren())
                if (auto *sl = dynamic_cast<juce::Slider *>(k); sl != nullptr && sl->getTitle() == "Master Volume")
                    volW = sl->getWidth();
            const float barRight = ed->getLocalArea(bar, bar->getLocalBounds().toFloat()).getRight();
            std::printf("    at the %d px minimum width: toolbar %.1f px, LIM %d of %d px, volume slider %d px\n", ed->getWidth(),
                        (double)barRight, lim->getWidth(), limW, volW);
            check(barRight <= (float)ed->getWidth() + 0.5f && lim->getWidth() == limW && volW >= 44,
                  "every toolbar control keeps its minimum width at the smallest editor size");
            ed->setSize(wasW, wasH);
        }
    } // !shotOnly
    auto parts = [&ed] {
        std::vector<juce::Component *> v;
        for (auto *c : ed->getChildren())
            for (auto *k : c->getChildren())
                v.push_back(k);
        return v;
    };
    for (auto *k : parts())
        if (auto *lv = dynamic_cast<Am08Panel::Live *>(k))
            lv->poll();
    proc.cpuPercent.store(0.0f);
    if (auto *amEd = dynamic_cast<Am08Editor *>(ed.get())) {
        if (showBrowser)
            amEd->toggleBrowser();
        if (showSettings)
            amEd->toggleSettings();
        ((juce::Timer *)amEd)->timerCallback();
    }
    auto area = ed->getLocalBounds();
    if (crop)
        area = juce::Rectangle<float>((float)std::atof(argv[5]), (float)std::atof(argv[6]), (float)std::atof(argv[7]), (float)std::atof(argv[8]))
                   .transformedBy(juce::AffineTransform::scale(scale)).toNearestInt();
    auto img = ed->createComponentSnapshot(area);
    juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile(out);
    f.deleteFile();
    {
        juce::FileOutputStream os(f);
        juce::PNGImageFormat().writeImageToStream(img, os);
    }
    std::printf("wrote %s (%d x %d)\n", f.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight());
    if (!shotOnly) {
    {
        auto src = juce::Desktop::getInstance().getMainMouseSource();
        auto left = juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier);
        int n = 0, moved = 0;
        for (auto *k : parts()) {
            if (!k->isVisible() || juce::String(typeid(*k).name()).indexOf("Fader") < 0)
                continue;
            auto params = proc.getParameters();
            std::vector<float> v0;
            for (auto *p : params)
                v0.push_back(p->getValue());
            auto changed = [&] {
                for (size_t i = 0; i < v0.size(); i++)
                    if (params[(int)i]->getValue() != v0[i])
                        return true;
                return false;
            };
            auto mid = juce::Point<float>((float)k->getWidth() * 0.5f, (float)k->getHeight() * 0.5f);
            auto t = juce::Time::getCurrentTime();
            auto at = [&](float dy, bool drag) {
                return juce::MouseEvent(src, mid.translated(0.0f, dy), left, 0.0f, 0, 0, 0, 0, k, k, t, mid, t, 1, drag);
            };
            k->mouseDown(at(0.0f, false));
            k->mouseDrag(at(-60.0f, true));
            if (!changed())                          // a fader at the top: drag down instead
                k->mouseDrag(at(60.0f, true));
            k->mouseUp(at(0.0f, false));
            n++;
            moved += changed() ? 1 : 0;
        }
        std::printf("  left drags on %d faders: %d moved their parameter\n", n, moved);
        check(n == 21 && moved == n, "every fader moves its parameter");
        if (auto *panel = dynamic_cast<Am08Panel *>(ed->getChildComponent(0))) {
            auto *ak = panel->findChildWithID("unison_analog");
            check(ak != nullptr && proc.extendedSettings().rt.unisonModel == 1,
                  "front-panel ANALOG unison button exists and defaults to Analog 60% (model 1)");
            if (ak != nullptr) {
                const auto akFace = ak->getBounds().reduced((int)amui::dim::keyGlow);
                bool anyHitOverlap = false;
                for (auto *sib : panel->getChildren()) {
                    if (sib == ak || !sib->isVisible() || !sib->getBounds().intersects(akFace))
                        continue;
                    for (int px : {akFace.getX(), akFace.getCentreX(), akFace.getRight() - 1})
                        for (int py : {akFace.getY(), akFace.getCentreY(), akFace.getBottom() - 1})
                            if (sib->hitTest(px - sib->getX(), py - sib->getY()))
                                anyHitOverlap = true;
                }
                check(!anyHitOverlap && akFace.getX() >= 88 && akFace.getRight() <= 421,
                      "front-panel ANALOG unison button fits inside UNISON header without hit-overlap");
                const auto t = juce::Time::getCurrentTime();
                const auto akMid = ak->getLocalBounds().getCentre().toFloat();
                auto clickAk = [&] {
                    ak->mouseDown(juce::MouseEvent(src, akMid, left, 0.0f, 0, 0, 0, 0, ak, ak, t, akMid, t, 1, false));
                    ak->mouseUp(juce::MouseEvent(src, akMid, left, 0.0f, 0, 0, 0, 0, ak, ak, t, akMid, t, 1, false));
                };
                clickAk();
                const int m1 = proc.extendedSettings().rt.unisonModel;
                clickAk();
                const int m2 = proc.extendedSettings().rt.unisonModel;
                clickAk();
                const int m3 = proc.extendedSettings().rt.unisonModel;
                check(m1 == 2 && m2 == 0 && m3 == 1, "front-panel ANALOG button cycles Analog 60% -> Analog Full -> Classic -> Analog 60%");
            }
            auto *pw = panel->findChildWithID("wheel:pitch");
            auto *mw = panel->findChildWithID("wheel:mod");
            auto *kb = panel->findChildWithID("keyboard:jp08");
            check(pw != nullptr && mw != nullptr && kb != nullptr, "pitch wheel, mod wheel, and 61-key keyboard exist");
            if (pw != nullptr && mw != nullptr && kb != nullptr) {
                const auto t = juce::Time::getCurrentTime();
                const auto pwMid = pw->getLocalBounds().getCentre().toFloat();
                pw->mouseDown(juce::MouseEvent(src, pwMid, left, 0.0f, 0, 0, 0, 0, pw, pw, t, pwMid, t, 1, false));
                pw->mouseDrag(juce::MouseEvent(src, pwMid.translated(0.0f, -50.0f), left, 0.0f, 0, 0, 0, 0, pw, pw, t, pwMid, t, 1, true));
                proc.pitchBendNow.store(0.0f);
                block({});
                const float bent = proc.pitchBendNow.load();
                pw->mouseUp(juce::MouseEvent(src, pwMid.translated(0.0f, -50.0f), left, 0.0f, 0, 0, 0, 0, pw, pw, t, pwMid, t, 1, false));
                check(bent > 0.25f && std::abs(proc.pitchBendNow.load()) < 0.01f,
                      "pitch wheel bends up on drag and spring-returns to center on release");

                const auto mwMid = mw->getLocalBounds().getCentre().toFloat();
                mw->mouseDown(juce::MouseEvent(src, mwMid, left, 0.0f, 0, 0, 0, 0, mw, mw, t, mwMid, t, 1, false));
                mw->mouseDrag(juce::MouseEvent(src, mwMid.translated(0.0f, -60.0f), left, 0.0f, 0, 0, 0, 0, mw, mw, t, mwMid, t, 1, true));
                proc.modWheelNow.store(0.0f);
                block({});
                mw->mouseUp(juce::MouseEvent(src, mwMid.translated(0.0f, -60.0f), left, 0.0f, 0, 0, 0, 0, mw, mw, t, mwMid, t, 1, false));
                const float modHeld = proc.modWheelNow.load();
                mw->mouseDoubleClick(juce::MouseEvent(src, mwMid, left, 0.0f, 0, 0, 0, 0, mw, mw, t, mwMid, t, 2, false));
                check(modHeld > 0.25f && proc.modWheelNow.load() < 0.01f,
                      "mod wheel holds value on release and resets on double-click");

                proc.selectProgram(am::UPPER, prog);
                block({});
                const juce::Point<float> keyPt((float)kb->getWidth() * 0.42f, (float)kb->getHeight() * 0.82f);
                kb->mouseDown(juce::MouseEvent(src, keyPt, left, 0.0f, 0, 0, 0, 0, kb, kb, t, keyPt, t, 1, false));
                float kbPeak = 0.0f;
                for (int b = 0; b < 30; b++)
                    kbPeak = juce::jmax(kbPeak, block({}));
                kb->mouseUp(juce::MouseEvent(src, keyPt, left, 0.0f, 0, 0, 0, 0, kb, kb, t, keyPt, t, 1, false));
                for (int b = 0; b < 10; b++)
                    block({});
                check(kbPeak > 0.01f, "clicking the 61-key keyboard sounds audio through processBlock");
            }
        }
        {
            proc.selectProgram(am::UPPER, 4);
            std::unique_ptr<juce::AudioProcessorEditor> freshEd(proc.createEditor());
            auto *freshPanel = dynamic_cast<Am08Panel *>(freshEd->getChildComponent(0));
            check(freshPanel != nullptr && freshPanel->lcdLine(0).containsIgnoreCase(proc.programName(am::UPPER)),
                  "Frame-0 panel constructor syncs active program on LCD before first timer tick");
            proc.selectProgram(am::UPPER, prog);
        }
        {
            auto *volP = proc.apvts.getParameter("volume");
            check(volP != nullptr
                      && proc.midiCc.setParamFromText("volume", "0")
                      && volP->getCurrentValueAsText() == "0.0 dB"
                      && proc.midiCc.setParamFromText("volume", "-6 dB")
                      && volP->getCurrentValueAsText() == "-6.0 dB",
                  "Direct numeric entry parses formatted dB on volume instead of raw 0..1");
            if (volP != nullptr)
                volP->setValueNotifyingHost(volP->getDefaultValue());
        }
        {
            const int prevSync = proc.value(am::perfParam(am::HOST_SYNC));
            const int prevTempo = proc.value(am::perfParam(am::TEMPO));
            proc.setValue(am::perfParam(am::HOST_SYNC), 0);
            proc.setValue(am::perfParam(am::TEMPO), 132);
            const auto midFile = proc.renderPatternMidiFile();
            double exportedBpm = 0.0;
            if (auto in = midFile.createInputStream()) {
                juce::MidiFile mf;
                if (mf.readFrom(*in) && mf.getNumTracks() > 0) {
                    const auto *tr = mf.getTrack(0);
                    for (int ei = 0; ei < tr->getNumEvents(); ++ei) {
                        const auto &msg = tr->getEventPointer(ei)->message;
                        if (msg.isTempoMetaEvent())
                            exportedBpm = 60.0 / msg.getTempoSecondsPerQuarterNote();
                    }
                }
            }
            midFile.deleteFile();
            proc.setValue(am::perfParam(am::HOST_SYNC), prevSync);
            proc.setValue(am::perfParam(am::TEMPO), prevTempo);
            check(std::abs(exportedBpm - 132.0) < 0.5,
                  "Drag-to-DAW MIDI export writes actual sequencer BPM instead of clamped 300 BPM");
        }
        if (auto *amEd = dynamic_cast<Am08Editor *>(ed.get())) {
            juce::TooltipWindow *tw = nullptr;
            suite::SuiteToolbar *tb = nullptr;
            suite::HoverInfoBar *hb = nullptr;
            for (auto *c : amEd->getChildren()) {
                if (auto *t = dynamic_cast<juce::TooltipWindow *>(c)) tw = t;
                if (auto *bar = dynamic_cast<suite::SuiteToolbar *>(c)) tb = bar;
                if (auto *info = dynamic_cast<suite::HoverInfoBar *>(c)) hb = info;
            }
            const auto expectedVer = "v" + juce::File(AM_PATCH_DIR).getSiblingFile("VERSION").loadFileAsString().trim();
            check(hb != nullptr && expectedVer.length() > 1 && hb->versionText() == expectedVer,
                  ("HoverInfoBar displays plugin version (" + expectedVer + ")").toRawUTF8());
            juce::Component *prevBtn = tb != nullptr ? tb->getChildComponent(0) : nullptr;
            auto es = proc.extendedSettings();
            es.tooltipsEnabled = false;
            proc.applyExtendedSettings(es);
            amEd->toggleSettings();
            amEd->toggleSettings();
            const juce::String tipOff = (tw != nullptr && prevBtn != nullptr) ? tw->getTipFor(*prevBtn) : "missing";
            es.tooltipsEnabled = true;
            proc.applyExtendedSettings(es);
            amEd->toggleSettings();
            amEd->toggleSettings();
            const juce::String tipOn = (tw != nullptr && prevBtn != nullptr) ? tw->getTipFor(*prevBtn) : juce::String();
            check(tipOff.isEmpty() && tipOn.isNotEmpty(),
                  "Show Tooltips setting genuinely disables and re-enables TooltipWindow");

            amEd->toggleBrowser();
            suite::PatchBrowserComponent *browser = nullptr;
            for (auto *c : amEd->getChildren())
                if (auto *b = dynamic_cast<suite::PatchBrowserComponent *>(c))
                    browser = b;
            juce::Component *closeBtn = nullptr;
            if (browser != nullptr) {
                for (auto *c : browser->getChildren())
                    if (auto *b = dynamic_cast<juce::Button *>(c); b != nullptr && b->getButtonText() == "Close")
                        closeBtn = b;
            }
            if (browser != nullptr && closeBtn != nullptr) {
                const auto t = juce::Time::getCurrentTime();
                const auto mid = closeBtn->getLocalBounds().getCentre().toFloat();
                const juce::ModifierKeys rightMods(juce::ModifierKeys::rightButtonModifier);
                const juce::ModifierKeys altMods(juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier);
                closeBtn->mouseDown(juce::MouseEvent(src, mid, rightMods, 0.0f, 0, 0, 0, 0, closeBtn, closeBtn, t, mid, t, 1, false));
                closeBtn->mouseDrag(juce::MouseEvent(src, mid.translated(2.0f, 1.0f), rightMods, 0.0f, 0, 0, 0, 0, closeBtn, closeBtn, t, mid, t, 1, true));
                closeBtn->mouseUp(juce::MouseEvent(src, mid.translated(2.0f, 1.0f), rightMods, 0.0f, 0, 0, 0, 0, closeBtn, closeBtn, t, mid, t, 1, false));
                closeBtn->mouseDown(juce::MouseEvent(src, mid, altMods, 0.0f, 0, 0, 0, 0, closeBtn, closeBtn, t, mid, t, 1, false));
                closeBtn->mouseDrag(juce::MouseEvent(src, mid.translated(1.0f, 2.0f), altMods, 0.0f, 0, 0, 0, 0, closeBtn, closeBtn, t, mid, t, 1, true));
                closeBtn->mouseUp(juce::MouseEvent(src, mid.translated(1.0f, 2.0f), altMods, 0.0f, 0, 0, 0, 0, closeBtn, closeBtn, t, mid, t, 1, false));
                const bool stayedOpen = browser->isVisible();
                closeBtn->mouseDown(juce::MouseEvent(src, mid, left, 0.0f, 0, 0, 0, 0, closeBtn, closeBtn, t, mid, t, 1, false));
                closeBtn->mouseUp(juce::MouseEvent(src, mid, left, 0.0f, 0, 0, 0, 0, closeBtn, closeBtn, t, mid, t, 1, false));
                check(stayedOpen && !browser->isVisible(),
                      "PatchBrowserComponent buttons ignore right-click and Alt-click (with drag) and respond to left-click");
            }

            // Wave 2: off-bounds keybed drag releases note immediately, secondary right-click mouseUp preserves held
            // left-click note & pitch bend, hiding keyboard mid-drag resets pitch bend & held note, locked controls ignore direct drag.
            if (auto *panel = dynamic_cast<Am08Panel *>(amEd->getChildComponent(0))) {
                auto *pw = panel->findChildWithID("wheel:pitch");
                auto *kb = panel->findChildWithID("keyboard:jp08");
                const int uCutIdx = am::partParam(am::UPPER, am::CUTOFF);
                const auto uCutId = proc.param(uCutIdx)->paramID;
                auto *vcf = panel->findChildWithID(uCutId);
                if (pw != nullptr && kb != nullptr && vcf != nullptr) {
                    const auto t = juce::Time::getCurrentTime();
                    const juce::ModifierKeys rightMods(juce::ModifierKeys::rightButtonModifier);
                    const juce::Point<float> keyPt((float)kb->getWidth() * 0.42f, (float)kb->getHeight() * 0.82f);
                    kb->mouseDown(juce::MouseEvent(src, keyPt, left, 0.0f, 0, 0, 0, 0, kb, kb, t, keyPt, t, 1, false));
                    int heldNote = -1;
                    for (int n = 36; n <= 96; ++n)
                        if (proc.keyboardState.isNoteOn(1, n))
                            heldNote = n;
                    kb->mouseDown(juce::MouseEvent(src, keyPt, rightMods, 0.0f, 0, 0, 0, 0, kb, kb, t, keyPt, t, 1, false));
                    kb->mouseUp(juce::MouseEvent(src, keyPt, rightMods, 0.0f, 0, 0, 0, 0, kb, kb, t, keyPt, t, 1, false));
                    const bool rightUpKeptNote = heldNote >= 0 && proc.keyboardState.isNoteOn(1, heldNote);
                    kb->mouseDrag(juce::MouseEvent(src, {-20.0f, -20.0f}, left, 0.0f, 0, 0, 0, 0, kb, kb, t, keyPt, t, 1, true));
                    const bool offBoundsReleased = heldNote >= 0 && !proc.keyboardState.isNoteOn(1, heldNote);
                    kb->mouseUp(juce::MouseEvent(src, {-20.0f, -20.0f}, left, 0.0f, 0, 0, 0, 0, kb, kb, t, keyPt, t, 1, false));

                    const auto pwMid = pw->getLocalBounds().getCentre().toFloat();
                    pw->mouseDown(juce::MouseEvent(src, pwMid, left, 0.0f, 0, 0, 0, 0, pw, pw, t, pwMid, t, 1, false));
                    pw->mouseDrag(juce::MouseEvent(src, pwMid.translated(0.0f, -55.0f), left, 0.0f, 0, 0, 0, 0, pw, pw, t, pwMid, t, 1, true));
                    pw->mouseUp(juce::MouseEvent(src, pwMid.translated(0.0f, -55.0f), rightMods, 0.0f, 0, 0, 0, 0, pw, pw, t, pwMid, t, 1, false));
                    const bool rightUpKeptBend = proc.pitchBendNow.load() > 0.25f;
                    panel->setKeyboardDeckVisible(false);
                    const bool hideSnappedBend = std::abs(proc.pitchBendNow.load()) < 0.01f;
                    panel->setKeyboardDeckVisible(true);

                    const int lockedCut = proc.value(uCutIdx);
                    proc.midiCc.setLocked(uCutId, true);
                    const auto vcfMid = vcf->getLocalBounds().getCentre().toFloat();
                    vcf->mouseDown(juce::MouseEvent(src, vcfMid, left, 0.0f, 0, 0, 0, 0, vcf, vcf, t, vcfMid, t, 1, false));
                    vcf->mouseDrag(juce::MouseEvent(src, vcfMid.translated(0.0f, -70.0f), left, 0.0f, 0, 0, 0, 0, vcf, vcf, t, vcfMid, t, 1, true));
                    vcf->mouseDrag(juce::MouseEvent(src, vcfMid.translated(0.0f, 70.0f), left, 0.0f, 0, 0, 0, 0, vcf, vcf, t, vcfMid, t, 1, true));
                    vcf->mouseUp(juce::MouseEvent(src, vcfMid, left, 0.0f, 0, 0, 0, 0, vcf, vcf, t, vcfMid, t, 1, false));
                    const bool lockHeld = proc.value(uCutIdx) == lockedCut;
                    proc.midiCc.setLocked(uCutId, false);

                    check(rightUpKeptNote && offBoundsReleased && rightUpKeptBend && hideSnappedBend && lockHeld,
                          "Keybed off-bounds drag releases note, secondary right-click mouseUp preserves drag, hiding keyboard resets bend, and locked fader ignores drag");
                }
            }
            const bool blockedInOverlay = [&] {
                amEd->toggleBrowser();
                const bool handled = amEd->keyPressed(juce::KeyPress('z', juce::ModifierKeys::commandModifier, 0));
                amEd->toggleBrowser();
                return !handled;
            }();
            check(blockedInOverlay, "Cmd+Z shortcut does not mutate synth undo stack while Patch Browser overlay is open");
            proc.refreshPatchBanks();
            bool noDupCountInName = true;
            for (const auto &b : proc.patchManager().banks())
                if (b.name.endsWith(")"))
                    noDupCountInName = false;
            check(noDupCountInName, "Factory bank name omits redundant count suffix so PatchBrowserComponent never renders (64) (64)");
            check(!proc.patchManager().banks().empty() && proc.patchManager().banks()[0].name == "Alan M JP-08",
                  "Factory bank is branded Alan M JP-08");

            // Reset to Default clears active MIDI CC override even when host parameter already equals getDefaultValue().
            const int uCutIdx = am::partParam(am::UPPER, am::CUTOFF);
            if (auto *cutParam = proc.param(uCutIdx)) {
                const auto cutId = cutParam->paramID;
                const int prevCc = proc.midiCc.assignment(cutId);
                cutParam->setValueNotifyingHost(cutParam->getDefaultValue());
                proc.midiCc.assignCc(cutId, 74);
                juce::MidiBuffer ccBuf;
                ccBuf.addEvent(juce::MidiMessage::controllerEvent(1, 74, 0), 0);
                block(ccBuf);
                const bool ccOverrodeAtDefault = (proc.value(uCutIdx) == 0)
                                              && std::abs(cutParam->getValue() - cutParam->getDefaultValue()) < 1e-5f;
                proc.midiCc.resetParamToDefault(cutId);
                block({});
                const bool resetClearedOverride = (proc.value(uCutIdx) == am::paramDef(uCutIdx).def);
                proc.midiCc.assignCc(cutId, prevCc);
                check(ccOverrodeAtDefault && resetClearedOverride,
                      "Reset to Default clears active MIDI CC override even when host parameter already equals default");

                // Interactive MIDI Learn: arm, ignore CC 120/121/123, capture CC 0 (skipping Bank Select) and normal CC,
                // apply immediately, flushHostNotification(), unlearn, and banner attach/detach.
                proc.selectProgram(am::UPPER, 1);
                proc.setValue(uCutIdx, 200);
                const int hostCut = proc.value(uCutIdx);
                proc.midiCc.assignCc(cutId, -1);
                const int baseChildren = amEd->getNumChildComponents();
                proc.midiCc.startLearn(cutId, amEd);
                const bool armedOk = proc.midiCc.isLearning(cutId)
                                  && proc.midiCc.learningDisplayName() == cutParam->getName(64)
                                  && amEd->getNumChildComponents() == baseChildren + 1;
                juce::MidiBuffer modeMsgs;
                modeMsgs.addEvent(juce::MidiMessage::controllerEvent(1, 120, 0), 0);
                modeMsgs.addEvent(juce::MidiMessage::controllerEvent(1, 121, 0), 1);
                modeMsgs.addEvent(juce::MidiMessage::controllerEvent(1, 123, 0), 2);
                block(modeMsgs);
                const bool ignoredModeMsgs = proc.midiCc.isLearning(cutId)
                                          && proc.midiCc.assignment(cutId) == -1;
                juce::MidiBuffer learnCc0;
                learnCc0.addEvent(juce::MidiMessage::controllerEvent(1, 0, 5), 0);
                block(learnCc0);
                const bool learnedCc0 = !proc.midiCc.isLearning()
                                     && proc.midiCc.assignment(cutId) == 0
                                     && proc.midiCc.hasMapping(0)
                                     && proc.value(uCutIdx) == 10
                                     && proc.midiCc.flushHostNotification()
                                     && !proc.midiCc.flushHostNotification();
                juce::MidiBuffer pcAfterCc0;
                pcAfterCc0.addEvent(juce::MidiMessage::programChange(1, 0), 0);
                block(pcAfterCc0);
                ((juce::Timer *)&proc)->timerCallback();
                const bool bankSelectSkipped = (proc.partProgram(am::UPPER) == 0);
                proc.setValue(uCutIdx, hostCut);
                proc.midiCc.startLearn(cutId, amEd);
                juce::MidiBuffer learnCc102;
                learnCc102.addEvent(juce::MidiMessage::controllerEvent(1, 102, 127), 0);
                block(learnCc102);
                const bool learnedCc102 = !proc.midiCc.isLearning()
                                       && proc.midiCc.assignment(cutId) == 102
                                       && proc.value(uCutIdx) == 255
                                       && proc.midiCc.flushHostNotification()
                                       && !proc.midiCc.hasMapping(0);
                proc.midiCc.assignCc(cutId, -1);
                const bool unlearnedOk = proc.midiCc.assignment(cutId) == -1
                                      && !proc.midiCc.hasMapping(102)
                                      && proc.value(uCutIdx) == hostCut;
                proc.midiCc.startLearn(cutId, amEd);
                proc.midiCc.cancelLearn();
                const bool cancelledOk = !proc.midiCc.isLearning()
                                      && amEd->getNumChildComponents() == baseChildren;
                proc.midiCc.assignCc(cutId, prevCc);
                check(armedOk && ignoredModeMsgs && learnedCc0 && bankSelectSkipped
                          && learnedCc102 && unlearnedOk && cancelledOk,
                      "MIDI Learn ignores CC 120/121/123, captures CC 0 and normal CC with immediate apply, flushHostNotification, unlearn, and banner lifecycle");
            }

            // All-parameter getText -> getValueForText round-trip across min, default, mid, and max.
            int badRoundTrip = 0;
            for (auto *ap : proc.getParameters()) {
                auto *rp = dynamic_cast<juce::RangedAudioParameter *>(ap);
                if (rp == nullptr)
                    continue;
                for (const float norm : {0.0f, rp->getDefaultValue(), 0.5f, 1.0f}) {
                    const auto txt = rp->getText(norm, 64);
                    const float parsed = rp->getValueForText(txt);
                    if (!std::isfinite(parsed) || rp->getText(juce::jlimit(0.0f, 1.0f, parsed), 64) != txt)
                        ++badRoundTrip;
                }
            }
            check(badRoundTrip == 0, "Every parameter round-trips getText(norm) through getValueForText()");
            proc.selectProgram(am::UPPER, prog);
        }
    }
    ed.reset();
    {
        const auto stateFile = juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("openam-08-last-session-test.bin");
        stateFile.deleteFile();
        const int uCutoff = am::partParam(am::UPPER, am::CUTOFF);
        {
            Am08Processor p1;
            p1.lastSessionForTesting().enableForTesting(stateFile);
            p1.setCurrentProgram(19);
            p1.setValue(uCutoff, 111);
        }
        Am08Processor p2;
        p2.lastSessionForTesting().enableForTesting(stateFile);
        check(stateFile.existsAsFile() && p2.getCurrentProgram() == 19
                  && p2.value(uCutoff) == 111,
              "LastSessionState recalls patch and VCF cutoff edit across restart");
        stateFile.deleteFile();
    }
#if JUCE_MAC
    // SUITE-011: crash recovery compares the autosave with the settings file that the Standalone app writes.
    check(proc.lastSessionForTesting().standaloneSettingsFile()
              == juce::File("~/Library/Application Support/OpenAM-08.settings"),
          "LastSessionState checks the Standalone app's own settings file");
#endif
    // SUITE-012: validators and test hosts must not write the last-session file.
    check(suite::LastSessionState::isPluginHelperProcessName("auvaltool")
              && suite::LastSessionState::isPluginHelperProcessName("pluginval")
              && suite::LastSessionState::isPluginHelperProcessName("vst3plugintesthost")
              && suite::LastSessionState::isPluginHelperProcessName("python")
              && suite::LastSessionState::isPluginHelperProcessName("python3")
              && suite::LastSessionState::isPluginHelperProcessName("python3.12")
              && suite::LastSessionState::isPluginHelperProcessName("pythonw")
              && !suite::LastSessionState::isPluginHelperProcessName("reaper"),
          "LastSessionState stays off in auval, pluginval, the VST3 test host and Python test harnesses");
    // SUITE-015: an empty line is the description of a Scala file that has none.
    {
        suite::TuningTable scl;
        const bool loaded = scl.loadSclText("! t.scl\n!\n\n 12\n!\n 100.0\n 200.0\n 300.0\n 400.0\n 500.0\n 600.0\n"
                                            " 700.0\n 800.0\n 900.0\n 1000.0\n 1100.0\n 1200.0\n");
        check(loaded && std::abs(scl.noteToHz(72) / scl.noteToHz(60) - 2.0) < 1e-9,
              "a Scala file with an empty description line loads as 12 equal steps");
    }
    // AM01-007: a dropped .kbm maps the loaded .scl. This map tunes C4 to 440 Hz.
    {
        Am08Processor kp;
        const auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory);
        const auto scl = dir.getChildFile("openam-08-test.scl");
        const auto kbm = dir.getChildFile("openam-08-test.kbm");
        scl.replaceWithText("12-TET\n 12\n 100.0\n 200.0\n 300.0\n 400.0\n 500.0\n 600.0\n 700.0\n 800.0\n 900.0\n"
                            " 1000.0\n 1100.0\n 2/1\n");
        kbm.replaceWithText("0\n0\n127\n60\n60\n440.0\n12\n");
        const bool loaded = kp.importPatchFile(scl) && kp.importPatchFile(kbm);
        check(loaded && std::abs(kp.tuningTable().noteToHz(60) - 440.0) < 1e-6,
              ("a dropped .kbm maps the loaded .scl (C4 = " + juce::String(kp.tuningTable().noteToHz(60), 2) + " Hz)")
                  .toRawUTF8());
        scl.deleteFile();
        kbm.deleteFile();
    }
    // SUITE-022: by the reported tail, the longest release and Post-FX ring fall below -60 dBFS or to the no-note floor + 1 dB.
    {
        struct SlowTempo : juce::AudioPlayHead
        {
            juce::Optional<PositionInfo> getPosition() const override
            {
                PositionInfo info;
                info.setBpm(30.0);
                return info;
            }
        } slowTempo;
        constexpr double sr = 48000.0;
        constexpr int bs = 512;
        auto setUp = [&](Am08Processor &p) {
            p.setPlayConfigDetails(0, 2, sr, bs);
            p.setPlayHead(&slowTempo);
            p.prepareToPlay(sr, bs);
            auto e = p.extendedSettings();
            auto &fx = e.rt.postFx;
            // A synced 1/2-note delay at 30 BPM clamps to the 1.9 s maximum.
            fx.enabled = fx.delayOn = fx.delaySync = fx.reverbOn = true;
            fx.delayDiv = 5;
            fx.delayFeedback = 0.88f;
            fx.delayDamp = fx.reverbDamp = 0.0f;
            fx.delayMix = fx.reverbMix = 1.0f;
            fx.reverbSize = 0.95f;
            p.applyExtendedSettings(e);
            p.initPatch();
            p.setValue(am::perfParam(am::KEY_MODE), am::KM_WHOLE);
            p.setValue(am::perfParam(am::CHORUS), am::CH_OFF);
            p.setValue(am::perfParam(am::OCTAVE), -3);
            p.setValue(am::perfParam(am::TRANSPOSE), -6);
            p.setValue(am::partParam(am::UPPER, am::ENV2_S), 255);
            p.setValue(am::partParam(am::UPPER, am::ENV2_R), 255);
            p.setValue(am::partParam(am::UPPER, am::ENV_KEY_FOLLOW), am::KF_ENV2);
            for (int q : {am::DELAY_LEVEL, am::DELAY_TIME, am::DELAY_FEEDBACK})
                p.setValue(am::partParam(am::UPPER, q), 15);
        };
        // p plays one note for 1 s; q plays none.
        Am08Processor p, q;
        setUp(p);
        setUp(q);
        const double tail = p.getTailLengthSeconds();
        const int offBlock = (int)(sr / bs), endBlock = offBlock + (int)(tail * sr / bs);
        juce::AudioBuffer<float> b(2, bs);
        std::vector<float> peaks;
        float endPeak = 0.0f, floorPeak = 0.0f;
        double floorSum = 0.0, floorSq = 0.0;
        // Render a quarter past the tail: at key -42 the oscillator clicks every 1.4 s, so a quiet block ends nothing.
        for (int k = 0; k < endBlock + endBlock / 4; k++) {
            b.clear();
            juce::MidiBuffer m;
            if (k == 0)
                m.addEvent(juce::MidiMessage::noteOn(1, 0, (juce::uint8)127), 0);
            if (k == offBlock)
                m.addEvent(juce::MidiMessage::noteOff(1, 0), 0);
            p.processBlock(b, m);
            peaks.push_back(b.getMagnitude(0, bs));
            const bool lastSecond = k >= endBlock - offBlock && k < endBlock;
            if (lastSecond)
                endPeak = std::max(endPeak, peaks.back());
            b.clear();
            m.clear();
            q.processBlock(b, m);
            if (lastSecond) {
                floorPeak = std::max(floorPeak, b.getMagnitude(0, bs));
                for (int i = 0; i < bs; i++) {
                    floorSum += b.getSample(0, i);
                    floorSq += (double)b.getSample(0, i) * b.getSample(0, i);
                }
            }
        }
        // The floor's DC is its mean. Its AC is the RMS about that mean.
        const double n = (double)offBlock * bs, dc = floorSum / n, ac = std::sqrt(std::max(0.0, floorSq / n - dc * dc));
        const float settled = std::max(floorPeak * juce::Decibels::decibelsToGain(1.0f), 0.001f);
        int lastLoud = 0;
        for (int k = 0; k < (int)peaks.size(); k++)
            if (peaks[(size_t)k] > settled)
                lastLoud = k + 1;
        auto dB = [](double g) { return juce::Decibels::gainToDecibels(std::abs(g), -200.0); };
        std::printf("    no-note floor in the tail's last second: peak %.1f dBFS, DC %.1f dBFS, AC %.1f dBFS RMS\n", dB(floorPeak), dB(dc), dB(ac));
        std::printf("    the note: %.1f dBFS in the tail's last second; above the floor + 1 dB and -60 dBFS for %.1f s after note-off (tail %.0f s)\n",
                    dB(endPeak), (lastLoud - offBlock) * bs / sr, tail);
        check(lastLoud < endBlock, "the note falls to the no-note floor + 1 dB, or below -60 dBFS, within the reported tail");
    }
    } // !shotOnly
    sizeFile.deleteFile();
    if (sizeSaved)
        sizeFile.replaceWithText(savedSize);
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}
