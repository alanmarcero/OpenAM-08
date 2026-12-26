/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), AM-08 changes Alan Marcero */
/* The editor draws the JP-08's controls at 1920 x 800 and scales them to the window.
 * Rows 1 and 2 are the JP-08's synth panel. Row 3 holds the controls that the JP-08 keeps in its settings.
 * In SEQ, the sixteen keys are the pattern's steps, and BANK - and BANK + select the pattern.
 *
 * The synth controls show and set the part that UPPER/LOWER selects.
 * MENU holds the JP-08's SYSTEM and sequencer settings. */
#pragma once
#include "PluginProcessor.h"
#include "suite/ExtendedSettingsDialog.h"
#include "suite/PatchBrowserComponent.h"
#include "suite/SuiteToolbar.h"
#include "ui/Look.h"

class Am08Panel : public juce::Component, private juce::Timer
{
public:
    static constexpr int W = 1920, H = 1070;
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
    void setKeyboardDeckVisible(bool visible);
    void cancelPerformanceDrag();
    bool isKeyboardDeckVisible() const noexcept { return keyboardDeckVisible_; }
    int visiblePanelHeight() const noexcept { return keyboardDeckVisible_ ? H : 800; }
    int bank = 0;
    bool seqMode = false;
    int heldStep = -1, shownStep = 0, lastPreset = -1;
    uint32_t heldNotes = 0;
    bool stepWritten = false;

private:
    void timerCallback() override;
    void build();
    void paintBackground(juce::Graphics &);
    // The print and the parts in the cached background, recorded by build() in the order they are painted.
    void art(std::function<void(juce::Graphics &)> f) { arts.push_back(std::move(f)); }
    void text(const juce::String &s, float x, float capTop, juce::Justification j = juce::Justification::centred);
    void namedLed(const juce::String &name, float cx, float capTop, std::function<float()> level);   // a name, an LED after it
    void header(float x0, float x1, int row, const juce::String &title);
    void ladder(int row, float x0, float x1);    // seven lines across the row's centre line, behind its slots
    // patch: a patch parameter of the edited part, or -1 to use fixed.
    void fader(int patch, float cx, int row, const juce::String &name, bool ownLadder = true);
    // A knob on its row's centre line, named on the name line. marks: a rotary switch's steps over span degrees (words,
    // or icons where icons[i] >= 0); none: a pot. Returns its centre.
    juce::Point<float> knob(int patch, int fixed, float cx, int row, const juce::String &title, const juce::StringArray &marks = {},
                            const int *icons = nullptr, float span = 0.0f);
    void dots(juce::Point<float> c, const std::vector<float> &degrees, float ring = amui::dim::dotRing);
    // A slide switch on its row's centre line; returns its bezel. Its words: a title on the switch-title line and a word
    // above and below the bezel, or four words beside it.
    juce::Rectangle<float> slide(int patch, int fixed, float cx, int row);
    void twoWay(juce::Rectangle<float> bezel, const juce::String &title, const juce::String &top, const juce::String &bottom);
    void fourWay(juce::Rectangle<float> bezel, const juce::String &title, const juce::StringArray &topDown);
    juce::Component *key(juce::Rectangle<float> face, std::function<void()> press, std::function<bool()> lit);
    void mapKey(juce::Component *key, int param);   // a right click on the key maps a MIDI CC to param
    // a group's name between two rules with end ticks, from x0 to x1; the ticks point down, or up
    void bracket(float x0, float x1, float capTop, const juce::String &name, bool down);

    amui::Look look;
    std::vector<std::unique_ptr<juce::Component>> parts;
    std::vector<Live *> live;
    std::vector<std::function<void(juce::Graphics &)>> arts;
    juce::Image background, litFrame_, bloomSrc_, bloomTmp_;
    float backgroundScale = 0.0f;
    juce::Component *lcd = nullptr;
    bool keyboardDeckVisible_ = true;
    int shownParam = -1, shownProgram = -1;
    double shownAt = -10.0;
    juce::String msg, shownLines[2];
    juce::Component::SafePointer<juce::AlertWindow> dialog;
    template <class T, class... A> T *add(A &&...a);
};

class Am08Editor : public juce::AudioProcessorEditor,
                   public juce::FileDragAndDropTarget,
                   private juce::Timer
{
public:
    static constexpr int kTopBarH = suite::SuiteToolbar::kBarHeight;
    static constexpr int kBottomBarH = suite::HoverInfoBar::kBarHeight;

    explicit Am08Editor(Am08Processor &);
    ~Am08Editor() override;
    void paint(juce::Graphics &) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress &key) override;
    bool isInterestedInFileDrag(const juce::StringArray &files) override;
    void filesDropped(const juce::StringArray &files, int x, int y) override;

    int totalHeightForScale(float scale) const noexcept;
    void applyScale(float scale);
    void toggleBrowser();
    void toggleSettings();
    void toggleKeyboard();

private:
    void timerCallback() override;
    void syncThemeAndChrome();
    void updateHoverInfo();

    struct EditorTooltipWindow final : juce::TooltipWindow
    {
        using juce::TooltipWindow::TooltipWindow;
        void setEnabledState(bool on)
        {
            enabled_ = on;
            if (!enabled_)
                hideTip();
        }
        juce::String getTipFor(juce::Component &c) override
        {
            if (!enabled_ || juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown())
                return {};
            for (auto *comp = &c; comp != nullptr; comp = comp->getParentComponent()) {
                if (comp->isCurrentlyBlockedByAnotherModalComponent())
                    return {};
                const auto tip = comp->getPeer() != nullptr ? juce::TooltipWindow::getTipFor(*comp)
                                                            : (dynamic_cast<juce::TooltipClient *>(comp) != nullptr
                                                                   ? dynamic_cast<juce::TooltipClient *>(comp)->getTooltip()
                                                                   : juce::String());
                if (tip.isNotEmpty())
                    return tip;
            }
            return {};
        }
        bool enabled_ = true;
    };

    Am08Processor &proc;
    juce::SharedResourcePointer<amui::UiResources> resources;   // declared before the panel, so it outlives the panel
    Am08Panel panel;
    std::unique_ptr<suite::SuiteToolbar> toolbar_;
    suite::HoverInfoBar hoverBar_;
    std::unique_ptr<suite::PatchBrowserComponent> browser_;
    std::unique_ptr<suite::ExtendedSettingsDialog> settings_;
    std::unique_ptr<juce::FileChooser> fileChooser_;
    EditorTooltipWindow tooltips{this, 650};
    bool sized = false;                          // resized() stores no scale before the constructor ends
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Am08Editor)
};
