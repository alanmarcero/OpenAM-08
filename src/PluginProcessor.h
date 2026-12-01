/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), AM-08 changes Alan Marcero */
/* OpenAM-08 as a plugin (VST3, AU on the Mac) and a standalone app: the engine (dsp/Engine.h), its parameters for the
 * host (both parts' patches and the performance; automation, saved with the project), the factory bank and the
 * user's own patches as the host's programs, MIDI in (notes, pitch bend, mod wheel, sustain), the host's tempo and
 * position for the arpeggio and the sequencer.
 * Patches are the JP-08's backup files (.PRM): the factory bank is the owner's 64, WRITE saves a .PRM, IMPORT takes
 * .PRM files or a zip of a BACKUP folder (its patch presets and patterns come in too). The panel edits one part at a
 * time (UPPER or LOWER); a program, from the host or a MIDI program change, goes to that part. MIDI CC mapping as in
 * the Open plugins (src/suite/MidiCcMapping.h): a right click on a control assigns a controller; it moves the sound,
 * the host's parameter keeps its value and its automation; the mappings start as the JP-08's own (its MIDI
 * implementation chart) and are saved with the project. A MIDI program change picks a patch (0-63 the factory bank,
 * the user's from 64; bank select CC 0 / 32 for more than 128): the sound changes at its sample, the host's program
 * and the panel follow on the message thread. */
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include "Engine.h"
#include "Presets.h"
#include "suite/MidiCcMapping.h"

class Am08Processor : public juce::AudioProcessor, private juce::Timer
{
public:
    Am08Processor();
    ~Am08Processor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

    juce::AudioProcessorEditor *createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "OpenAM-08"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 16.0; }

    /* A VST3 host sizes its program list when the plugin opens: a patch saved later would lie past it. It is told a
     * fixed number of slots instead (FAKE5's lesson); the slots past the real patches are empty. */
    static constexpr int HOST_PROGRAMS = 1024;
    int getNumPrograms() override { return wrapperType == wrapperType_VST3 ? juce::jmax(HOST_PROGRAMS, programCount()) : programCount(); }
    int programCount() const { return am::NFACTORY + (int)userPrograms.size(); }
    int getCurrentProgram() override { return program[editPart.load()]; }
    void setCurrentProgram(int index) override { selectProgram(editPart.load(), index); }
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String &) override {}
    void getStateInformation(juce::MemoryBlock &destData) override;
    void setStateInformation(const void *data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    MidiCcMapping midiCc{apvts};
    juce::RangedAudioParameter *param(int p) const { return params[p]; }
    int value(int p) const;                          /* a parameter as it sounds now (a mapped controller's, else the host's) */
    void setValue(int p, int v);                     /* (from the editor: a whole gesture) */

    /* the part the panel edits (UPPER or LOWER), the program each part plays */
    std::atomic<int> editPart{am::UPPER};
    int partProgram(int part) const { return program[part]; }
    void selectProgram(int part, int index);
    juce::String programName(int part) const;

    /* the patch presets: the two parts' patches (by the names they are listed under, "" none) and the key mode,
     * stored and recalled as on the JP-08 */
    struct PresetSlot {
        juce::String upper, lower;
        int keyMode = am::KM_WHOLE;
    };
    std::array<PresetSlot, am::NPRESET> presets;
    void recallPreset(int i);
    void storePreset(int i);

    /* the sequencer's patterns (the message thread's copy; a change goes to the engine at the next block) */
    am::Pattern pattern(int i) const;
    void setPattern(int i, const am::Pattern &p);

    /* the panel's commands to the engine (any thread; done at the next block) */
    enum Cmd { C_PANIC };
    void command(Cmd c, int v = 0);

    /* what the engine shows (the editor's LEDs and display), the last key played (for step input) */
    std::atomic<int> voicesNow{0}, seqStepNow{-1}, lastNote{-1}, lastVelocity{100};
    std::atomic<uint32_t> noteCount{0};
    std::atomic<bool> beatLed{false};
    std::atomic<float> bpmNow{120.0f}, lfoNow[am::NPART];
    juce::MidiMessageCollector uiMidi;               /* (the ribbons: pitch bend and modulation, as from a keyboard) */
    std::atomic<float> uiScale{0.75f};
    std::atomic<bool> uiScaleSet{false};

    /* the user's patches: .PRM files in Documents/OpenAM-08/Patches (and its folders), after the factory bank */
    std::vector<am::Program> userPrograms;          /* (swapped under progLock: a program change reads it on the audio thread) */
    std::vector<juce::File> userFiles;
    juce::File patchFolder() const { return patches; }
    void setPatchFolder(const juce::File &folder);   /* (another folder, read at once: the import test's) */
    void loadUserPrograms();
    void rescanUser();                               /* the folder read again (after an import): the sounds playing keep their places */
    int writeProgram(const juce::String &name);      /* WRITE: the edited part's sound as a .PRM; its program number, -1: not saved */
    /* IMPORT: JP-08 patch files and backups (files, folders' zips): the patches into the folder (a zip's into a folder
     * of its own), its patch presets and patterns into this instance. What came in, in a few words */
    juce::String importBackup(const juce::Array<juce::File> &files);
    am::Program currentProgram(int part) const;      /* the part's sound as it is now */
    bool edited(int part) const;                     /* the part's sound no longer its stored patch's */

private:
    am::Engine engine;
    juce::File patches;
    juce::RangedAudioParameter *params[am::NPARAM] = {};
    std::atomic<float> *raw[am::NPARAM] = {};
    int16_t sent[am::NPARAM] = {};
    int program[am::NPART] = {0, 0};
    float lastGain = -1.0f;

    mutable juce::SpinLock progLock;
    am::Program pending[am::NPART], live[am::NPART];
    std::atomic<bool> pendingSet[am::NPART];
    std::array<am::Pattern, am::NPATTERN> patterns;
    std::atomic<uint32_t> patternsChanged{1};
    uint32_t patternsSent = 0;
    /* a program change from MIDI: the engine has it at once, the host's side (its program, the parameters) follows on
     * the message thread; until then the part's parameters are left to the engine */
    std::atomic<int> pcProgram{-1}, pcPart{am::UPPER};
    std::atomic<uint32_t> pcSeq{0}, pcDone{0};
    int bankMsb = 0, bankLsb = 0;

    struct Command {
        int c, v;
    };
    juce::AbstractFifo fifo{256};
    std::array<Command, 256> cmds;

    void sendParams();                               /* the values that changed, to the engine */
    void programChange(int pc);                      /* (the audio thread) */
    void timerCallback() override;                   /* (the message thread: a program change's host side) */
    void handleMidi(const juce::MidiMessage &m);
    void applyProgram(int part, const am::Program &p, bool toHost);
    const am::Program *storedProgram(int index) const;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Am08Processor)
};
