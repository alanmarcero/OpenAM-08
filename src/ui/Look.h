/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), AM-08 changes Alan Marcero */
/* OpenAM-08's look: the JP-08's panel on a rack front.
 * The light comes from the upper left; every part casts a soft shadow down and right.
 * The fonts are embedded (Archivo, Michroma: SIL OFL, fonts/). */
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

namespace amui
{
namespace col
{
// the paint and print
const juce::Colour face{0xff0c0c0f}, faceLit{0xff1d2027}, ear{0xff0f0f12}, orange{0xffde600a}, titleBox{0xff060608},
    legend{0xffe8edf2}, rule{0xfff0f4f8}, frame{0xff17171a};
// the light: slider caps, lit keys, the LED, the LCD and the C2 strip
const juce::Colour pipeCore{0xfffff1bd}, pipe{0xffff9420}, pipeRim{0xffc8470a}, pipeHalo{0xff5a0c03}, keyHot{0xfffec233},
    keyLit{0xffff9f4c}, keyEdge{0xfff5600c}, keyPeach{0xfffeb67b}, keyOffTop{0xff56637a}, keyOffBottom{0xff8d9fb7},
    keyRim{0xffc8d4e2}, ledCore{0xfffb8005}, ledEdge{0xffcf1d03}, ledOff{0xff1a0604}, dotLit{0xffff9a30}, dotGhost{0xff1b0e07},
    glass{0xff070605}, strip{0xffea3707}, stripHot{0xffff6a1a}, stripOff{0xff11121e};
}

// The parts' sizes in panel units: the JP-08's, at 62 units to its slider pitch.
namespace dim
{
constexpr float band = 23.4f, slotW = 23.0f, slotH = 108.0f, rung = 9.4f, stub = 12.4f, knob = 57.0f, dotRing = 37.2f,
                markRing = 43.5f, dot = 3.9f, keyW = 34.0f, keyH = 52.0f, legend = 9.6f, title = 14.0f, line = 1.9f, thin = 1.4f,
                frameRule = 2.9f;
// how far a part paints past its centre or face: shadow and light included
constexpr float knobPaint = 42.0f, keyGlow = 16.0f, ledGlow = 14.0f;
}

enum class Face { legend, title, logo };

// Keeps the fonts and the cached parts while an editor holds a SharedResourcePointer to it.
struct UiResources
{
    UiResources() = default;
    ~UiResources();
};
// cap: the height of a capital, in panel units
juce::Font font(Face f, float cap);
float textWidth(const juce::Font &, const juce::String &);
// One line by its capitals' top; j: left, right or centred on x.
void drawText(juce::Graphics &, const juce::String &, float x, float capTop, juce::Justification j = juce::Justification::centred,
              Face f = Face::legend, float cap = dim::legend, juce::Colour c = col::legend);

class Look : public juce::LookAndFeel_V4
{
public:
    Look();
    juce::Typeface::Ptr getTypefaceForFont(const juce::Font &) override;
    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground(juce::Graphics &, int w, int h) override;
    void drawCornerResizer(juce::Graphics &, int w, int h, bool isMouseOver, bool isMouseDragging) override;
};

void drawFace(juce::Graphics &, juce::Rectangle<float> r);
// the room's light over the face and its print: a soft lift toward the upper left
void drawLight(juce::Graphics &, juce::Rectangle<float> r);
void drawRackEar(juce::Graphics &, juce::Rectangle<float> r, bool left);
// White print: a rule through points, each leg level or upright, snapped to whole pixels; lines and a scale's dot.
void drawRule(juce::Graphics &, std::initializer_list<juce::Point<float>> points, float thick = dim::line);
void drawLines(juce::Graphics &, const juce::Path &, float thick = dim::line);
void drawDot(juce::Graphics &, juce::Point<float> c);
void drawHeader(juce::Graphics &, juce::Rectangle<float> band, const juce::String &title);
// the two bars over SOURCE MIX, a word knocked out of each
void drawMiniHeader(juce::Graphics &, juce::Rectangle<float> band, const juce::String &upper, const juce::String &lower);
void drawLogo(juce::Graphics &, float right, float capTop, float cap);

// paintBackground draws the slots and their ladders; the Fader draws its cap. window: the light pipe's centre.
void drawSlot(juce::Graphics &, juce::Rectangle<float> slot);
void drawSliderCap(juce::Graphics &, juce::Point<float> window, bool touched);
// The knob's body and its pointer; angle: radians clockwise from twelve o'clock.
void drawKnob(juce::Graphics &, juce::Point<float> c);
void drawKnobPointer(juce::Graphics &, juce::Point<float> c, float angle, bool held);
// A slide switch of n positions: the bezel, then the lever at a stop (pos 0 is the bottom).
juce::Rectangle<float> switchBezel(juce::Point<float> c, int n);
float switchStop(juce::Rectangle<float> bezel, int n, int pos);
void drawSwitchBezel(juce::Graphics &, juce::Rectangle<float> bezel);
void drawSwitchLever(juce::Graphics &, juce::Rectangle<float> bezel, float stop);
// The key's well in the panel, then its translucent cap.
void drawKeyWell(juce::Graphics &, juce::Rectangle<float> face);
void drawKey(juce::Graphics &, juce::Rectangle<float> face, bool lit, bool down, bool over);
// level: 0..1.
void drawLed(juce::Graphics &, juce::Point<float> c, float level, bool emissiveOnly = false);
/* lines of cols characters in LcdFont.h's dots, as large as fits r in whole pixels and centred: the lit dots with their
 * glow, the unlit ones in their own colour (an LCD's ghost grid) */
void drawDotMatrix(juce::Graphics &, juce::Rectangle<float> r, const juce::StringArray &lines, int cols, juce::Colour lit,
                   juce::Colour unlit, bool emissiveOnly = false);
// The LCD module: its bezel and glass (paintBackground), then the glass's reflection over the dots.
juce::Rectangle<float> lcdGlass(juce::Rectangle<float> bezel);
void drawLcdWindow(juce::Graphics &, juce::Rectangle<float> bezel);
void drawLcdSheen(juce::Graphics &, juce::Rectangle<float> bezel);
// The ribbon (paintBackground), then its light strip lit from a to b (0..1, 0 at the bottom).
juce::Rectangle<float> ribbonPad(juce::Rectangle<float> r);
void drawRibbon(juce::Graphics &, juce::Rectangle<float> r, bool centre);
void drawRibbonLight(juce::Graphics &, juce::Rectangle<float> r, float a, float b, bool emissiveOnly = false);
enum Icon { IC_SINE, IC_TRI, IC_SAW, IC_RSAW, IC_SQUARE, IC_PULSE, IC_NOISE };
void drawWaveIcon(juce::Graphics &, juce::Rectangle<float> r, int shape);
// ENV-1 POLARITY's envelope, upright or inverted.
void drawEnvelope(juce::Graphics &, juce::Rectangle<float> r, bool inverted);
// Lower Jupiter-8 keyboard deck surround and Roland-style pitch/mod wheels with amber light-pipe indicators.
void drawKeyboardDeck(juce::Graphics &, juce::Rectangle<float> deck, juce::Rectangle<float> pitchSlot,
                      juce::Rectangle<float> modSlot, juce::Rectangle<float> kbWell);
void drawJp08Wheel(juce::Graphics &, juce::Rectangle<float> slot, float value, bool isPitch, bool dragging);
} // namespace amui
