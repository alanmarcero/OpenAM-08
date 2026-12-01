/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), AM-08 changes Alan Marcero */
/* The editor: the JP-08's controls on a rack front with a backlit LCD, drawn at 1920 x 880 and scaled to the window
 * (drag the corner). The first two rows are the JP-08's synth panel (LFO, VCO MOD, VCO-1, VCO-2; HPF, VCF, VCA, ENV-1,
 * ENV-2), the third the performance and effects the JP-08 keeps in its settings (PORTAMENTO, BENDER, ASSIGN,
 * ARPEGGIO, CLOCK, CHORUS, DELAY); the ribbons C1 and C2 on the left; under them the JP-08's key row: PATCH NUMBER
 * keys 1-8 between BANK - and BANK +, the LCD with PREV and NEXT, PATCH PRESET 1-8 (held: stored), UPPER/LOWER, the key
 * mode (WHOLE, DUAL, SPLIT), SEQ and PLAY. In SEQ the sixteen keys are the pattern's steps (a click switches one,
 * shift-click ties it to the next, a note played while one is held is its note) and BANK - / BANK + pick the pattern.
 *
 * The synth controls show and set the part UPPER/LOWER picks. The LCD shows the patch and the last control touched;
 * a click on it lists every patch (and WRITE, IMPORT), the wheel over it steps through them. MENU holds the settings
 * the JP-08 keeps in its SYSTEM and the sequencer's. A right click on a control maps a MIDI controller to it. */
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

    void touch(int p);                           /* a control in hand: its value on the LCD for a moment */
    void message(const juce::String &);          /* a line on the LCD for a moment */
    juce::String lcdLine(int row) const;
    void patchMenu(juce::Rectangle<int> screen);
    void setupMenu(juce::Rectangle<int> screen);
    void writeDialog();
    void importPatches();
    void stepPatch(int d);                       /* PREV, NEXT: the next patch, across the banks and round */
    void patchKey(int k);                        /* a PATCH key 1-8: the bank's patch */
    /* the sixteen keys in SEQ: a step pressed (shift: tied to the next, or not), let go (no note played meanwhile:
     * switched on or off); lit when on, the step playing the other way round */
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
    /* the parts and their legends (patch: a part's patch parameter, shown for the part being edited) */
    void fader(int patch, float cx, float row, const juce::String &label);
    void knob(int patch, int fixed, float cx, float cy, float size, const juce::String &label, const juce::StringArray &marks = {},
              const int *iconsOf = nullptr);
    void slide(int patch, int fixed, float cx, float cy, float h, const juce::StringArray &labelsTopDown, bool labelsLeft = false);
    juce::Component *key(float cx, float cy, float w, float h, const juce::String &label, std::function<void()> press,
                         std::function<bool()> lit);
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
    juce::SharedResourcePointer<amui::UiResources> resources;   // (before the panel: freed after it)
    Am08Panel panel;
    bool sized = false;                          /* (resizes during the constructor keep nothing) */
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Am08Editor)
};
