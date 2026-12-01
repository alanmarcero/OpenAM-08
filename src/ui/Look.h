/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), AM-08 changes Alan Marcero */
/* OpenAM-08's look: the JP-08's panel on a rack front.
 * The light comes from the upper left; every part casts a soft shadow down and right.
 * The fonts are embedded (Fira Sans, Anonymous Pro: SIL OFL, fonts/). */
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

namespace amui
{
namespace col
{
const juce::Colour face{0xff16171a}, legend{0xfff3f1eb}, dim{0xff9a9ca1}, orange{0xffee6a1f}, orangeHi{0xffff9442},
    orangeDeep{0xffb8480f}, rule{0xffe2e0da}, plate{0xff121315};
}

enum class Face { label, title, logo, mono };

// Keeps the fonts while an editor holds a SharedResourcePointer to it.
struct UiResources
{
    UiResources() = default;
    ~UiResources();
};
juce::Font font(Face f, float height);
float textWidth(const juce::Font &, const juce::String &);

class Look : public juce::LookAndFeel_V4
{
public:
    Look();
    juce::Typeface::Ptr getTypefaceForFont(const juce::Font &) override;
    juce::Font getPopupMenuFont() override { return font(Face::label, 16.0f); }
    void drawPopupMenuBackground(juce::Graphics &, int w, int h) override;
};

// sc: pixels per panel unit, so the grain matches the screen pixels.
void drawFace(juce::Graphics &, juce::Rectangle<float> r, float sc);
void drawRackEar(juce::Graphics &, juce::Rectangle<float> r);
void drawHeader(juce::Graphics &, juce::Rectangle<float> r, const juce::String &title);
// The JP-08's white frame lines.
void drawRule(juce::Graphics &, juce::Line<float> l, float thick = 1.6f);
void drawLegend(juce::Graphics &, const juce::String &, juce::Rectangle<float>, float size = 12.0f,
                juce::Justification j = juce::Justification::centred, juce::Colour c = col::legend);
void drawLogo(juce::Graphics &, juce::Rectangle<float> r);

// paintBackground draws the slot and scale. pos: 0..1, 0 at the bottom.
void drawSliderSlot(juce::Graphics &, juce::Rectangle<float> track);
void drawSliderCap(juce::Graphics &, juce::Rectangle<float> track, float pos, bool touched);
// r is square; pos is 0..1.
void drawKnob(juce::Graphics &, juce::Rectangle<float> r);
void drawKnobPointer(juce::Graphics &, juce::Rectangle<float> r, float pos);
// Radians clockwise from twelve o'clock, for pos 0..1.
float knobAngle(float pos);
// pos 0 is the bottom.
void drawSwitch(juce::Graphics &, juce::Rectangle<float> r, int n, int pos);
void drawKey(juce::Graphics &, juce::Rectangle<float> r, bool lit, bool down, bool over);
// level: 0..1.
void drawLed(juce::Graphics &, juce::Point<float> c, float size, float level);
/* lines of cols characters in LcdFont.h's dots, as large as fits r in whole pixels and centred: the lit dots with their
 * soft shadow, the unlit ones in their own colour (an LCD's ghost grid; OpenAM-01's) */
void drawDotMatrix(juce::Graphics &, juce::Rectangle<float> r, const juce::StringArray &lines, int cols, juce::Colour lit,
                   juce::Colour unlit);
// lit: the backlight, 0..1.
void drawLcd(juce::Graphics &, juce::Rectangle<float> r, const juce::String &line1, const juce::String &line2,
             float lit = 1.0f);
// v: 0..1. centre draws the pitch ribbon's middle mark.
void drawRibbon(juce::Graphics &, juce::Rectangle<float> r, float v, bool touched, bool centre);
enum Icon { IC_SINE, IC_TRI, IC_SAW, IC_RSAW, IC_SQUARE, IC_PULSE, IC_NOISE };
void drawWaveIcon(juce::Graphics &, juce::Rectangle<float> r, int shape, float thick = 1.4f);
} // namespace amui
