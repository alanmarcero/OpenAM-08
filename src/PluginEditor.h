/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), AM-08 changes Alan Marcero */
/* The editor draws the JP-08's controls at 1920 x 880 and scales them to the window.
 * Rows 1 and 2 are the JP-08's synth panel. Row 3 holds the controls that the JP-08 keeps in its settings.
 * In SEQ, the sixteen keys are the pattern's steps, and BANK - and BANK + select the pattern.
 *
 * The synth controls show and set the part that UPPER/LOWER selects.
 * MENU holds the JP-08's SYSTEM and sequencer settings. */
#pragma once
#include "PluginProcessor.h"
#include "ui/Look.h"

class Am08Panel : public juce::Component, private juce::Timer
{
public:
    static constexpr int W = 1920, H = 880;
    explicit Am08Panel(Am08Processor &);
    ~Am08Panel() override;
    void paint(juce::Graphics &) override;

    Am08Processor &proc;
    struct Live {
        virtual ~Live() = default;
        virtual void poll() = 0;
    };

    void touch(int p);                           // p's value on the LCD for SHOW_FOR seconds
    void message(const juce::String &);          // a line on the LCD for SHOW_FOR seconds
    juce::String lcdLine(int row) const;
    void patchMenu(juce::Rectangle<int> screen);
    void setupMenu(juce::Rectangle<int> screen);
    void writeDialog();
    void importPatches();
    void stepPatch(int d);                       // PREV and NEXT: steps across the banks and wraps around
    void patchKey(int k);                        // a PATCH NUMBER key 1-8 in the current bank
    // SEQ step keys: shift-press toggles the tie. A release with no note played toggles the step.
    // Lit: the step is on, inverted for the playing step.
    void stepDown(int step, bool shift);
    void stepUp(int step);
    bool stepLit(int step) const;
    void stepKeys(juce::Component *key, int step, std::function<void()> down, std::function<void(bool)> up);
    int bank = 0;
    bool seqMode = false;
    int heldStep = -1, shownStep = 0, lastPreset = -1;
    uint32_t heldNotes = 0;
    bool stepWritten = false;

private:
    struct Text {
        juce::String s;
        juce::Rectangle<float> r;
        float size;
        juce::Justification j;
        juce::Colour c;
    };
    struct Icon {
        juce::Rectangle<float> r;
        int shape;
    };

    void timerCallback() override;
    void build();
    void paintBackground(juce::Graphics &, float sc);
    // patch: a patch parameter of the edited part, or -1 to use fixed.
    void fader(int patch, float cx, float row, const juce::String &label);
    void knob(int patch, int fixed, float cx, float cy, float size, const juce::String &label, const juce::StringArray &marks = {},
              const int *iconsOf = nullptr);
    void slide(int patch, int fixed, float cx, float cy, float h, const juce::StringArray &labelsTopDown, bool labelsLeft = false);
    juce::Component *key(float cx, float cy, float w, float h, const juce::String &label, std::function<void()> press,
                         std::function<bool()> lit);
    void mapKey(juce::Component *key, int param);   // a right click on the key maps a MIDI CC to param
    void text(const juce::String &s, float cx, float cy, float size = 13.0f, float w = 120.0f,
              juce::Colour c = amui::col::legend, juce::Justification j = juce::Justification::centred);

    amui::Look look;
    std::vector<std::unique_ptr<juce::Component>> parts;
    std::vector<Live *> live;
    std::vector<Text> texts;
    std::vector<std::pair<juce::Rectangle<float>, juce::String>> headers;
    std::vector<juce::Rectangle<float>> slots;
    std::vector<juce::Line<float>> rules;
    std::vector<Icon> icons;
    std::vector<juce::Rectangle<float>> dots;
    juce::Image background;
    float backgroundScale = 0.0f;
    juce::Component *lcd = nullptr;
    int shownParam = -1, shownProgram = -1;
    double shownAt = -10.0;
    juce::String msg, shownLines[2];
    juce::Component::SafePointer<juce::AlertWindow> dialog;
    template <class T, class... A> T *add(A &&...a);
};

class Am08Editor : public juce::AudioProcessorEditor
{
public:
    explicit Am08Editor(Am08Processor &);
    void resized() override;

private:
    Am08Processor &proc;
    juce::SharedResourcePointer<amui::UiResources> resources;   // declared before the panel, so it outlives the panel
    Am08Panel panel;
    bool sized = false;                          // resized() stores no scale before the constructor ends
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Am08Editor)
};
