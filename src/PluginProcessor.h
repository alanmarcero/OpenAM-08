/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), AM-08 changes Alan Marcero */
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include <mutex>
#include <vector>
#include "Engine.h"
#include "Presets.h"
#include "suite/AbSlots.h"
#include "suite/ExtendedSettings.h"
#include "suite/LastSessionState.h"
#include "suite/LockFreeQueue.h"
#include "suite/MidiCcMapping.h"
#include "suite/ParameterUndo.h"
#include "suite/PatchBankManager.h"
#include "suite/PostFxRack.h"
#include "suite/SafetyLimiter.h"
#include "suite/StandaloneAudioBridge.h"
#include "suite/WavDragButton.h"

class Am08Processor : public juce::AudioProcessor, private juce::Timer
{
public:
    Am08Processor();
    ~Am08Processor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
    void processBlockBypassed(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

    juce::AudioProcessorEditor *createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "OpenAM-08"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    // ENV-2 release to -60 dB at key -42 (659.3 s) plus the Post-FX delay ring at 1.9 s and 0.88 feedback (91.7 s).
    double getTailLengthSeconds() const override { return 751.0; }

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
    int value(int p) const;
    void setValue(int p, int v);

    std::atomic<int> editPart{am::UPPER};
    int partProgram(int part) const { return program[part]; }
    void selectProgram(int part, int index);
    juce::String programName(int part) const;
    void copyLayer(int fromPart, int toPart);
    void swapLayers();

    struct PresetSlot {
        juce::String upper, lower;
        int keyMode = am::KM_WHOLE;
    };
    std::array<PresetSlot, am::NPRESET> presets;
    void recallPreset(int i);
    void storePreset(int i);

    am::Pattern pattern(int i) const;
    void setPattern(int i, const am::Pattern &p);

    enum Cmd { C_PANIC, C_AUDITION, C_STOP_AUDITION };
    void command(Cmd c, int v = 0);

    std::atomic<int> voicesNow{0}, seqStepNow{-1}, lastNote{-1}, lastVelocity{100};
    std::atomic<uint32_t> noteCount{0};
    std::atomic<bool> beatLed{false};
    std::atomic<float> bpmNow{120.0f}, lfoNow[am::NPART];
    std::atomic<float> pitchBendNow{0.0f}, modWheelNow{0.0f};
    std::atomic<float> peakL{0.0f}, peakR{0.0f}, limiterGrDb{0.0f}, cpuPercent{0.0f};
    std::atomic<bool> clipHold{false};
    juce::MidiKeyboardState keyboardState;
    juce::MidiMessageCollector uiMidi;
    std::atomic<float> uiScale{0.75f};
    std::atomic<bool> uiScaleSet{false};

    std::vector<am::Program> userPrograms;
    std::vector<juce::File> userFiles;
    juce::File patchFolder() const { return patches; }
    void setPatchFolder(const juce::File &folder);
    void loadUserPrograms();
    void rescanUser();
    int writeProgram(const juce::String &name);
    juce::String importBackup(const juce::Array<juce::File> &files);
    am::Program currentProgram(int part) const;
    bool edited(int part) const;
    void markSessionStateDirty() noexcept { lastSession.markDirty(); }
    suite::LastSessionState &lastSessionForTesting() noexcept { return lastSession; }

    // Commercial suite API
    const suite::ExtendedSettings &extendedSettings() const noexcept { return extendedSettings_; }
    void applyExtendedSettings(const suite::ExtendedSettings &s);
    suite::PatchBankManager &patchManager() noexcept { return patchManager_; }
    const suite::MtsEspClient &mtsClient() const noexcept { return mtsClient_; }
    const suite::TuningTable &tuningTable() const noexcept { return tuningTable_; }
    void refreshPatchBanks();
    bool loadPatchRecord(const suite::PatchRecord &rec);
    bool importPatchFile(const juce::File &file);
    bool exportCurrentPatchPrm(const juce::File &destPrm);
    bool exportPatchPackZip(const juce::File &destZip);
    bool createUserBank(const juce::String &name);
    bool renameUserBank(const juce::String &bankId, const juce::String &newName);
    bool duplicateUserBank(const juce::String &bankId);
    bool deleteUserBank(const juce::String &bankId);
    void initPatch();
    void revertPatch();
    void mutatePatch(float amount01);
    void copyPatchClipboard();
    bool pastePatchClipboard();
    void triggerAutoAudition();
    void stopAutoAudition();
    bool loadScalaFiles(const juce::File &scl, const juce::File &kbm = {});
    bool loadTunFile(const juce::File &tun);
    void resetMicrotuning();

    // Undo / Redo & A/B Compare
    void recordUndoCheckpoint(const juce::String &label = {});
    bool undo();
    bool redo();
    bool canUndo() const noexcept { return undoMgr_.canUndo(); }
    bool canRedo() const noexcept { return undoMgr_.canRedo(); }
    int activeAbSlot() const noexcept { return abSlots_.activeSlot(); }
    void selectAbSlot(int slot);
    void copyAbSlot();
    juce::MemoryBlock capturePatchSnapshot();
    bool applyPatchSnapshot(const juce::MemoryBlock &mb, bool preserveLocked = false);

    // Drag-to-DAW WAV & MIDI exports
    juce::File renderPreviewWav();
    juce::File renderPatternMidiFile();
    void syncLatencyIfNeeded();

private:
    struct PartPatchCmd {
        int part = 0;
        am::Program prog{};
    };
    struct PatternSetPod {
        std::array<am::Pattern, am::NPATTERN> patterns{};
        uint32_t generation = 0;
    };
    struct UserBankSnapshot {
        static constexpr int kMaxUserPatches = 256;
        int count = 0;
        std::array<am::Program, kMaxUserPatches> progs{};
    };
    struct TuningCentsPod {
        std::array<float, 128> cents{};
        float masterCents = 0.0f;
    };

    am::Engine engine;
    suite::PostFxRack postFx_;
    suite::SafetyLimiter safetyLimiter_;
    juce::File patches;
    juce::RangedAudioParameter *params[am::NPARAM] = {};
    std::atomic<float> *raw[am::NPARAM] = {};
    const MidiCcMapping::Entry *ccEntries_[am::NPARAM] = {};
    const MidiCcMapping::Entry *ccVolume_ = nullptr;
    int16_t sent[am::NPARAM] = {};
    int program[am::NPART] = {0, 0};
    am::Glide gainGlide_;
    std::atomic<float> ccVolScale_{1.0f};
    float ccExprScale_ = 1.0f;
    double preparedRate_ = 48000.0;
    int reportedLatency_ = 0;

    mutable std::mutex liveMutex_;
    am::Program live[am::NPART];
    std::array<am::Pattern, am::NPATTERN> patterns;
    uint32_t patternGen_ = 1;
    uint32_t patternsAppliedGen_ = 0;

    suite::SpscRing<PartPatchCmd, 32> patchQueue_;
    suite::TripleBuffer<PatternSetPod> patternBuf_;
    suite::TripleBuffer<UserBankSnapshot> userBankSnap_;
    suite::TripleBuffer<suite::RtSettings> rtSettingsBuf_;
    suite::TripleBuffer<TuningCentsPod> tuningBuf_;
    suite::RtSettings audioRt_{};

    std::atomic<int> pcProgram{-1}, pcPart{am::UPPER};
    std::atomic<uint32_t> pcSeq{0}, pcDone{0};
    int bankMsb = 0, bankLsb = 0;
    int auditionSamplesLeft_ = 0;
    int auditionNote_ = 60;
    bool bypassed_ = false;                      // set by the first bypassed block; processBlock clears it

    struct Command {
        int c, v;
    };
    suite::SpscRing<Command, 256> cmdQueue_;

    suite::ExtendedSettings extendedSettings_;
    suite::MtsEspClient mtsClient_;
    suite::TuningTable tuningTable_;
    suite::PatchBankManager patchManager_{"OpenAM-08"};
    suite::StateUndoManager undoMgr_;
    suite::AbCompareSlots abSlots_;
    juce::MemoryBlock patchClipboard_;
    bool applyingSnapshot_ = false;
    static constexpr int kAuxDelaySize = suite::SafetyLimiter::kLookaheadSamples;
    static_assert((kAuxDelaySize & (kAuxDelaySize - 1)) == 0, "kAuxDelaySize must be a power of two");
    std::array<float, kAuxDelaySize> auxUpL_{}, auxUpR_{}, auxLoL_{}, auxLoR_{};
    int auxDelayPos_ = 0;
    bool prevAuxLookahead_ = false;
    void resetAuxDelay() noexcept;

    std::vector<float> monoScratchR_;

    void publishRtSettings();
    void publishTuningTable();
    void publishPatterns();
    void publishUserBankSnapshot();
    void sendParams();
    void programChange(int pc);
    void timerCallback() override;
    void handleMidi(const juce::MidiMessage &m, bool ccConsumed);
    void applyProgram(int part, const am::Program &p, bool toHost, bool toEngine = true);
    const am::Program *storedProgram(int index) const;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    suite::LastSessionState lastSession{*this, "OpenAM-08"};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Am08Processor)
};
