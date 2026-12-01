/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), AM-08 changes Alan Marcero */
/* OpenAM-08's look, the JP-08's face on a rack front: black anodised aluminium lit from above, white legends, each
 * section under the JP-08's orange double stripe with its name on a black plate, long sliders whose caps glow orange,
 * knobs with black knurled skirts and turned aluminium caps, black slide switches, square keys lit orange from inside
 * (or pale grey when off), two ribbon strips, brushed aluminium rack ears and a backlit 2 x 20 dot-matrix LCD, amber
 * on smoked glass. Light comes from the upper left: every part throws a soft shadow down and to the right.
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

/* the fonts: they live while an editor is open (a SharedResourcePointer in each) */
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

/* the panel: black anodised aluminium, a fine grain, lit from above (sc: the pixels a panel unit, for the grain) */
void drawFace(juce::Graphics &, juce::Rectangle<float> r, float sc);
/* a rack ear: brushed aluminium, two oval slots with their screws */
void drawRackEar(juce::Graphics &, juce::Rectangle<float> r);
/* a section's title: the orange double stripe across r, the name on a black plate in its middle */
void drawHeader(juce::Graphics &, juce::Rectangle<float> r, const juce::String &title);
/* a fine white rule (the JP-08's frame lines) */
void drawRule(juce::Graphics &, juce::Line<float> l, float thick = 1.6f);
/* a legend (white, the panel's condensed sans) */
void drawLegend(juce::Graphics &, const juce::String &, juce::Rectangle<float>, float size = 12.0f,
                juce::Justification j = juce::Justification::centred, juce::Colour c = col::legend);
/* the name, OpenAM-08, in the JP-08's open wide letters */
void drawLogo(juce::Graphics &, juce::Rectangle<float> r);

/* a slider's slot and its scale (with the panel), and its cap at pos 0..1 (0 the bottom), its light glowing */
void drawSliderSlot(juce::Graphics &, juce::Rectangle<float> track);
void drawSliderCap(juce::Graphics &, juce::Rectangle<float> track, float pos, bool touched);
/* a knob in r (square): the body is drawn once and kept; the pointer (pos 0..1 over 300 degrees) moves */
void drawKnob(juce::Graphics &, juce::Rectangle<float> r);
void drawKnobPointer(juce::Graphics &, juce::Rectangle<float> r, float pos);
/* the angle of a knob's position pos (0..1), radians clockwise from twelve o'clock */
float knobAngle(float pos);
/* a slide switch of n positions in r (pos 0 the bottom) */
void drawSwitch(juce::Graphics &, juce::Rectangle<float> r, int n, int pos);
/* a key: lit orange from inside, or pale grey; down: pressed in */
void drawKey(juce::Graphics &, juce::Rectangle<float> r, bool lit, bool down, bool over);
/* a small round LED, its light 0..1 */
void drawLed(juce::Graphics &, juce::Point<float> c, float size, float level);
/* lines of cols characters in LcdFont.h's dots, as large as fits r in whole pixels and centred: the lit dots with their
 * soft shadow, the unlit ones in their own colour (an LCD's ghost grid; OpenAM-01's) */
void drawDotMatrix(juce::Graphics &, juce::Rectangle<float> r, const juce::StringArray &lines, int cols, juce::Colour lit,
                   juce::Colour unlit);
/* the backlit LCD: two lines of twenty characters (lit: its backlight on; 0 off for the pictures) */
void drawLcd(juce::Graphics &, juce::Rectangle<float> r, const juce::String &line1, const juce::String &line2,
             float lit = 1.0f);
/* a ribbon: a touch strip, where it is held lit (v 0..1; centre: the pitch ribbon's mark in its middle) */
void drawRibbon(juce::Graphics &, juce::Rectangle<float> r, float v, bool touched, bool centre);
/* the wave symbols: 0 sine, 1 triangle, 2 sawtooth, 3 reverse sawtooth, 4 square, 5 pulse, 6 noise */
enum Icon { IC_SINE, IC_TRI, IC_SAW, IC_RSAW, IC_SQUARE, IC_PULSE, IC_NOISE };
void drawWaveIcon(juce::Graphics &, juce::Rectangle<float> r, int shape, float thick = 1.4f);
} // namespace amui
