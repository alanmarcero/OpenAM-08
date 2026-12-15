/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), AM-08 changes Alan Marcero */
// The panel edits one part, UPPER or LOWER; host and MIDI program changes go to that part.
// MIDI CC mapping works as in the Open plugins (src/suite/MidiCcMapping.h).
// A mapped CC changes the sound; the host parameter keeps its value and automation.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include "Engine.h"
#include "Presets.h"
#include "suite/LastSessionState.h"
#include "suite/MidiCcMapping.h"

class Am08Processor : public juce::AudioProcessor, private juce::Timer
{
public:
    Am08Processor();
    ~Am08Processor() override;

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

    // A VST3 host reads the program count once, at load. A fixed count keeps later patches in range (from FAKE5).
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
    int value(int p) const;                          // the value that sounds: a mapped CC's, else the host's
    void setValue(int p, int v);                     // from the editor, as one host gesture

    std::atomic<int> editPart{am::UPPER};
    int partProgram(int part) const { return program[part]; }
    void selectProgram(int part, int index);
    juce::String programName(int part) const;

    // Patch presets: each part's patch by listed name ("" for none), and the key mode.
    struct PresetSlot {
        juce::String upper, lower;
        int keyMode = am::KM_WHOLE;
    };
    std::array<PresetSlot, am::NPRESET> presets;
    void recallPreset(int i);
    void storePreset(int i);

    // The message thread's copy; the engine gets a change at the next block.
    am::Pattern pattern(int i) const;
    void setPattern(int i, const am::Pattern &p);

    /* the panel's commands to the engine (any thread; done at the next block) */
    enum Cmd { C_PANIC };
    void command(Cmd c, int v = 0);

    // lastNote and lastVelocity serve step input.
    std::atomic<int> voicesNow{0}, seqStepNow{-1}, lastNote{-1}, lastVelocity{100};
    std::atomic<uint32_t> noteCount{0};
    std::atomic<bool> beatLed{false};
    std::atomic<float> bpmNow{120.0f}, lfoNow[am::NPART];
    std::atomic<float> pitchBendNow{0.0f}, modWheelNow{0.0f};
    juce::MidiKeyboardState keyboardState;
    juce::MidiMessageCollector uiMidi;               // the ribbons' and wheels' pitch bend and modulation, as MIDI
    std::atomic<float> uiScale{0.75f};
    std::atomic<bool> uiScaleSet{false};

    // The .PRM files in Documents/OpenAM-08/Patches and its subfolders.
    std::vector<am::Program> userPrograms;          // swap under progLock: the audio thread reads it
    std::vector<juce::File> userFiles;
    juce::File patchFolder() const { return patches; }
    void setPatchFolder(const juce::File &folder);   // for the import test
    void loadUserPrograms();
    void rescanUser();                               // rereads the folder; each part keeps its program by name
    int writeProgram(const juce::String &name);      // WRITE: the edited part as a .PRM; returns its program or -1
    // IMPORT: patches go to the patch folder (a zip to its own subfolder); presets and patterns to this instance.
    juce::String importBackup(const juce::Array<juce::File> &files);
    am::Program currentProgram(int part) const;      // includes unsaved edits
    bool edited(int part) const;
    void markSessionStateDirty() noexcept { lastSession.markDirty(); }
    suite::LastSessionState &lastSessionForTesting() noexcept { return lastSession; }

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
    // A MIDI program change reaches the engine at once. The host side follows on the message thread.
    std::atomic<int> pcProgram{-1}, pcPart{am::UPPER};
    std::atomic<uint32_t> pcSeq{0}, pcDone{0};
    int bankMsb = 0, bankLsb = 0;

    struct Command {
        int c, v;
    };
    juce::AbstractFifo fifo{256};
    std::array<Command, 256> cmds;

    void sendParams();                               // only the changed values
    void programChange(int pc);                      // audio thread
    void timerCallback() override;                   // message thread
    void handleMidi(const juce::MidiMessage &m);
    void applyProgram(int part, const am::Program &p, bool toHost);
    const am::Program *storedProgram(int index) const;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    suite::LastSessionState lastSession{*this, "OpenAM-08"};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Am08Processor)
};
