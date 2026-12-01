/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), AM-08 changes Alan Marcero */
#include "Look.h"
#include "BinaryData.h"
#include "LcdFont.h"
#include <map>

namespace amui
{
using namespace juce;

/* the fonts and the grain: plain pointers, made when first drawn and freed when the last editor closes. Never
 * function statics: those are freed while the host unloads the DLL, under Windows' loader lock (PROPHET 67's lesson) */
struct Store
{
    Typeface::Ptr t[4];
    std::map<int, Image> grain;                       /* the anodising's grain tile, per pixel density */
};
static Store *store = nullptr;
static Store &get()
{
    if (store == nullptr) {
        store = new Store();
        store->t[0] = Typeface::createSystemTypefaceFor(BinaryData::FiraSansSemiBold_ttf, BinaryData::FiraSansSemiBold_ttfSize);
        store->t[1] = Typeface::createSystemTypefaceFor(BinaryData::FiraSansBold_ttf, BinaryData::FiraSansBold_ttfSize);
        store->t[2] = Typeface::createSystemTypefaceFor(BinaryData::FiraSansExtraBold_ttf, BinaryData::FiraSansExtraBold_ttfSize);
        store->t[3] = Typeface::createSystemTypefaceFor(BinaryData::AnonymousProBold_ttf, BinaryData::AnonymousProBold_ttfSize);
    }
    return *store;
}
UiResources::~UiResources()
{
    /* (the last editor closed: the fonts and the grain let go here, on the message thread, never when the host
     * unloads the plugin: on Windows that runs under the loader's lock) */
    delete store;
    store = nullptr;
    Typeface::clearTypefaceCache();
    ImageCache::releaseUnusedImages();
}

Font font(Face f, float height) { return Font(FontOptions(get().t[(int)f]).withHeight(height)); }

float textWidth(const Font &f, const String &t)
{
    GlyphArrangement ga;
    ga.addLineOfText(f, t, 0.0f, 0.0f);
    return ga.getBoundingBox(0, -1, true).getWidth();
}

Look::Look()
{
    setColour(ResizableWindow::backgroundColourId, col::face);
    setColour(PopupMenu::backgroundColourId, Colour(0xff1b1c1f));
    setColour(PopupMenu::textColourId, col::legend);
    setColour(PopupMenu::highlightedBackgroundColourId, col::orange);
    setColour(PopupMenu::highlightedTextColourId, Colours::black);
    setColour(PopupMenu::headerTextColourId, col::orangeHi);
    setColour(AlertWindow::backgroundColourId, Colour(0xff1b1c1f));
    setColour(AlertWindow::textColourId, col::legend);
    setColour(TextEditor::backgroundColourId, Colour(0xff0b0b0c));
    setColour(TextEditor::textColourId, col::legend);
    setColour(TextEditor::highlightColourId, col::orange.withAlpha(0.5f));
    setColour(TextButton::buttonColourId, Colour(0xff2b2c30));
}

Typeface::Ptr Look::getTypefaceForFont(const Font &) { return get().t[1]; }

void Look::drawPopupMenuBackground(Graphics &g, int w, int h)
{
    g.fillAll(findColour(PopupMenu::backgroundColourId));
    g.setColour(col::orange.withAlpha(0.8f));
    g.drawRect(0, 0, w, h, 1);
}

/* --------------------------------------------------------------------------------- the face --- */
static const Image &grainTile(float sc)
{
    const int key = roundToInt(sc * 4.0f);
    auto &tiles = get().grain;
    auto it = tiles.find(key);
    if (it != tiles.end())
        return it->second;
    const int n = 192;
    Image im(Image::ARGB, n, n, true);
    Random rnd(0x08A8);
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            const float v = rnd.nextFloat();
            im.setPixelAt(x, y, v < 0.5f ? Colours::black.withAlpha(0.10f * (0.5f - v)) : Colours::white.withAlpha(0.045f * (v - 0.5f)));
        }
    return tiles.emplace(key, im).first->second;
}

void drawFace(Graphics &g, Rectangle<float> r, float sc)
{
    /* the metal, a shade lighter where the light falls (the top), and its grain */
    g.setGradientFill(ColourGradient(Colour(0xff1f2024), r.getX(), r.getY(), Colour(0xff0f1012), r.getX(), r.getBottom(), false));
    g.fillRect(r);
    ColourGradient sheen(Colours::white.withAlpha(0.045f), r.getX() + r.getWidth() * 0.3f, r.getY(), Colours::transparentWhite,
                         r.getX() + r.getWidth() * 0.3f, r.getY() + r.getHeight() * 0.7f, true);
    g.setGradientFill(sheen);
    g.fillRect(r);
    g.saveState();
    g.addTransform(AffineTransform::scale(1.0f / jmax(sc, 0.25f)));
    g.setTiledImageFill(grainTile(sc), 0, 0, 1.0f);
    g.fillRect(r.transformedBy(AffineTransform::scale(jmax(sc, 0.25f))));
    g.restoreState();
    /* the face's edges: a bright lip on top, shade below */
    g.setColour(Colours::white.withAlpha(0.10f));
    g.fillRect(r.withHeight(1.2f));
    g.setColour(Colours::black.withAlpha(0.55f));
    g.fillRect(r.withTop(r.getBottom() - 2.0f));
}

static void drawScrew(Graphics &g, Point<float> c, float rad)
{
    g.setColour(Colours::black.withAlpha(0.45f));
    g.fillEllipse(Rectangle<float>(rad * 2.3f, rad * 2.3f).withCentre(c.translated(0.6f, 1.2f)));
    g.setGradientFill(ColourGradient(Colour(0xffe8e9ea), c.x - rad, c.y - rad, Colour(0xff6c6e72), c.x + rad, c.y + rad, false));
    g.fillEllipse(Rectangle<float>(rad * 2.0f, rad * 2.0f).withCentre(c));
    g.setColour(Colour(0xff3c3e42));
    const float s = rad * 0.62f, w = jmax(1.2f, rad * 0.24f);
    g.fillRect(Rectangle<float>(s * 2.0f, w).withCentre(c));
    g.fillRect(Rectangle<float>(w, s * 2.0f).withCentre(c));
}

void drawRackEar(Graphics &g, Rectangle<float> r)
{
    g.setGradientFill(ColourGradient(Colour(0xffc9cbce), r.getX(), r.getY(), Colour(0xff8c8f93), r.getRight(), r.getBottom(), false));
    g.fillRect(r);
    Random rnd(0xEA5);
    for (float y = r.getY(); y < r.getBottom(); y += 1.3f) {   /* (brushed: a fine line every row, each its own shade) */
        g.setColour((rnd.nextBool() ? Colours::white : Colours::black).withAlpha(0.025f + 0.05f * rnd.nextFloat()));
        g.fillRect(r.getX(), y, r.getWidth(), 0.7f);
    }
    g.setColour(Colours::white.withAlpha(0.35f));
    g.fillRect(r.withWidth(1.0f));
    g.setColour(Colours::black.withAlpha(0.35f));
    g.fillRect(r.withLeft(r.getRight() - 1.5f));
    for (float fy : {0.1f, 0.9f}) {
        const auto slot = Rectangle<float>(r.getWidth() * 0.46f, r.getWidth() * 0.26f).withCentre({r.getCentreX(), r.getY() + r.getHeight() * fy});
        g.setColour(Colour(0xff151618));
        g.fillRoundedRectangle(slot, slot.getHeight() * 0.5f);
        g.setColour(Colours::white.withAlpha(0.4f));
        g.drawRoundedRectangle(slot.translated(0.0f, 0.8f), slot.getHeight() * 0.5f, 0.8f);
        drawScrew(g, slot.getCentre(), slot.getHeight() * 0.62f);
    }
}

void drawRule(Graphics &g, Line<float> l, float thick)
{
    g.setColour(col::rule.withAlpha(0.88f));
    g.drawLine(l, thick);
}

void drawLegend(Graphics &g, const String &s, Rectangle<float> r, float size, Justification j, Colour c)
{
    g.setColour(c);
    g.setFont(font(Face::title, size).withHorizontalScale(0.92f).withExtraKerningFactor(0.02f));
    g.drawText(s, r, j, false);
}

void drawHeader(Graphics &g, Rectangle<float> r, const String &title)
{
    /* the stripes: printed ink, a little lighter on top */
    const float h = r.getHeight(), band = h * 0.40f;
    for (float y : {r.getY(), r.getBottom() - band}) {
        const auto s = Rectangle<float>(r.getX(), y, r.getWidth(), band);
        g.setGradientFill(ColourGradient(Colour(0xfff47b31), 0.0f, s.getY(), Colour(0xffdd5816), 0.0f, s.getBottom(), false));
        g.fillRoundedRectangle(s, band * 0.35f);
    }
    if (title.isEmpty())
        return;
    const Font f = font(Face::title, h * 1.02f).withHorizontalScale(0.94f).withExtraKerningFactor(0.03f);
    const float w = textWidth(f, title) + h * 1.3f;
    const auto plate = Rectangle<float>(w, h + 4.0f).withCentre(r.getCentre());
    g.setColour(col::plate);
    g.fillRoundedRectangle(plate, 3.5f);
    g.setColour(col::legend);
    g.setFont(f);
    g.drawText(title, plate.translated(0.0f, 0.5f), Justification::centred, false);
}

void drawLogo(Graphics &g, Rectangle<float> r)
{
    /* wide, open letters, the JP-08's logo's stance */
    GlyphArrangement ga;
    ga.addLineOfText(font(Face::label, r.getHeight()).withExtraKerningFactor(0.10f), "OpenAM-08", 0.0f, 0.0f);
    Path p;
    ga.createPath(p);
    const auto b = p.getBounds();
    const float sy = r.getHeight() / b.getHeight(), sx = sy * 1.32f;
    p.applyTransform(AffineTransform::translation(-b.getX(), -b.getY()).scaled(sx, sy).translated(r.getRight() - b.getWidth() * sx, r.getY()));
    g.setColour(Colours::black.withAlpha(0.45f));
    g.fillPath(p, AffineTransform::translation(0.8f, 1.5f));
    g.setColour(col::legend);
    g.fillPath(p);
}

/* ------------------------------------------------------------------------------ the slider --- */
void drawSliderSlot(Graphics &g, Rectangle<float> track)
{
    /* the scale: nine lines either side, as the JP-08's */
    const float cx = track.getCentreX(), tw = 10.0f;
    g.setColour(col::legend.withAlpha(0.9f));
    for (int i = 0; i <= 8; i++) {
        const float y = track.getBottom() - track.getHeight() * (float)i / 8.0f;
        const float t = i % 4 == 0 ? 2.0f : 1.4f, w = i % 4 == 0 ? tw + 2.0f : tw;
        g.fillRect(Rectangle<float>(w, t).withCentre({cx - 9.5f - w * 0.5f, y}));
        g.fillRect(Rectangle<float>(w, t).withCentre({cx + 9.5f + w * 0.5f, y}));
    }
    /* the slot: deep, its lower lip catching the light */
    const auto slot = Rectangle<float>(9.0f, track.getHeight() + 34.0f).withCentre(track.getCentre());
    g.setColour(Colours::white.withAlpha(0.10f));
    g.fillRoundedRectangle(slot.translated(0.0f, 1.0f).expanded(0.8f), 4.0f);
    g.setColour(Colour(0xff040405));
    g.fillRoundedRectangle(slot, 3.5f);
    g.setGradientFill(ColourGradient(Colours::black, slot.getX(), 0.0f, Colour(0xff1a1b1e), slot.getCentreX(), 0.0f, true));
    g.fillRoundedRectangle(slot.reduced(2.6f, 3.0f), 2.0f);
}

void drawSliderCap(Graphics &g, Rectangle<float> track, float pos, bool touched)
{
    const float cy = track.getBottom() - jlimit(0.0f, 1.0f, pos) * track.getHeight();
    const auto cap = Rectangle<float>(24.0f, 32.0f).withCentre({track.getCentreX(), cy});
    /* its shadow on the panel, then the black body, a bevel on its top */
    for (int i = 0; i < 4; i++) {
        g.setColour(Colours::black.withAlpha(0.20f - 0.04f * (float)i));
        g.fillRoundedRectangle(cap.translated(1.5f + (float)i, 3.0f + 1.5f * (float)i).expanded((float)i), 4.0f + (float)i);
    }
    g.setGradientFill(ColourGradient(Colour(0xff2f3034), 0.0f, cap.getY(), Colour(0xff09090a), 0.0f, cap.getBottom(), false));
    g.fillRoundedRectangle(cap, 3.0f);
    g.setColour(Colours::white.withAlpha(0.16f));
    g.drawRoundedRectangle(cap.reduced(0.6f), 3.0f, 1.0f);
    g.setColour(Colours::black.withAlpha(0.6f));
    for (float k : {0.22f, 0.78f})
        g.fillRect(Rectangle<float>(cap.getWidth() - 6.0f, 1.0f).withCentre({cap.getCentreX(), cap.getY() + cap.getHeight() * k}));
    /* the light: a bloom, the window, its hot centre */
    const auto win = Rectangle<float>(8.0f, 13.0f).withCentre(cap.getCentre());
    const float glow = touched ? 1.0f : 0.82f;
    g.setGradientFill(ColourGradient(col::orangeHi.withAlpha(0.42f * glow), win.getCentreX(), win.getCentreY(), Colours::transparentBlack,
                                     win.getCentreX() + 16.0f, win.getCentreY(), true));
    g.fillEllipse(win.expanded(12.0f, 9.0f));
    g.setGradientFill(ColourGradient(Colour(0xffffd9a0), win.getCentreX(), win.getCentreY(), Colour(0xffe8560f), win.getCentreX(),
                                     win.getY() - 2.0f, true));
    g.fillRoundedRectangle(win, 1.5f);
    g.setColour(Colours::white.withAlpha(0.55f * glow));
    g.fillRoundedRectangle(win.reduced(2.6f, 4.2f), 1.0f);
}

/* -------------------------------------------------------------------------------- the knob --- */
static constexpr float A0 = -2.618f, A1 = 2.618f;    /* a pot's travel: 300 degrees */
float knobAngle(float pos) { return A0 + (A1 - A0) * jlimit(0.0f, 1.0f, pos); }

void drawKnob(Graphics &g, Rectangle<float> r)
{
    const float R = jmin(r.getWidth(), r.getHeight()) * 0.5f;
    const auto c = r.getCentre();
    const float rs = R * 0.93f, rc = R * 0.62f;
    /* its shadow on the panel, soft, down and to the right */
    for (int i = 0; i < 6; i++) {
        g.setColour(Colours::black.withAlpha(0.15f - 0.022f * (float)i));
        const float s = rs * (1.0f + 0.07f * (float)i);
        g.fillEllipse(Rectangle<float>(s * 2.0f, s * 2.0f).withCentre(c.translated(R * (0.05f + 0.03f * (float)i), R * (0.10f + 0.05f * (float)i))));
    }
    /* the black knurled skirt */
    g.setGradientFill(ColourGradient(Colour(0xff36373b), c.x - rs * 0.6f, c.y - rs * 0.7f, Colour(0xff050506), c.x + rs * 0.7f, c.y + rs * 0.8f, true));
    g.fillEllipse(Rectangle<float>(rs * 2.0f, rs * 2.0f).withCentre(c));
    for (int i = 0; i < 48; i++) {
        const float a = MathConstants<float>::twoPi * (float)i / 48.0f;
        const float lit = 0.5f + 0.5f * std::cos(a + 2.3f);     /* (the ridges catch the light on the upper left) */
        g.setColour(Colours::white.withAlpha(0.03f + 0.10f * lit));
        g.drawLine(Line<float>(c.getPointOnCircumference(rc * 1.08f, a), c.getPointOnCircumference(rs * 0.98f, a)), 1.0f);
    }
    g.setColour(Colours::black.withAlpha(0.7f));
    g.drawEllipse(Rectangle<float>(rs * 2.0f, rs * 2.0f).withCentre(c), 1.0f);
    /* the turned aluminium cap: rings, a sheen, its chamfer */
    g.setColour(Colours::black.withAlpha(0.65f));
    g.fillEllipse(Rectangle<float>(rc * 2.16f, rc * 2.16f).withCentre(c.translated(0.0f, R * 0.03f)));
    g.setGradientFill(ColourGradient(Colour(0xfff4f4f5), c.x - rc * 0.45f, c.y - rc * 0.55f, Colour(0xff9a9da2), c.x + rc * 0.8f, c.y + rc * 0.9f, true));
    g.fillEllipse(Rectangle<float>(rc * 2.0f, rc * 2.0f).withCentre(c));
    for (int i = 1; i < 9; i++) {
        g.setColour((i % 2 ? Colours::white : Colours::black).withAlpha(0.06f));
        g.drawEllipse(Rectangle<float>(rc * 2.0f * (float)i / 9.0f, rc * 2.0f * (float)i / 9.0f).withCentre(c), 0.8f);
    }
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.55f), c.x - rc * 0.35f, c.y - rc * 0.45f, Colours::transparentWhite,
                                     c.x - rc * 0.35f + rc * 0.7f, c.y - rc * 0.45f, true));
    g.fillEllipse(Rectangle<float>(rc * 1.2f, rc * 0.9f).withCentre(c.translated(-rc * 0.3f, -rc * 0.4f)));
    g.setColour(Colours::black.withAlpha(0.35f));
    g.drawEllipse(Rectangle<float>(rc * 2.0f, rc * 2.0f).withCentre(c), 1.0f);
}

void drawKnobPointer(Graphics &g, Rectangle<float> r, float pos)
{
    const float R = jmin(r.getWidth(), r.getHeight()) * 0.5f, a = knobAngle(pos);
    const auto c = r.getCentre();
    /* a black line on the cap, carried on the skirt as a white notch */
    g.setColour(Colour(0xff1c1d20));
    g.drawLine(Line<float>(c.getPointOnCircumference(R * 0.14f, a), c.getPointOnCircumference(R * 0.60f, a)), jmax(2.0f, R * 0.085f));
    g.setColour(col::legend);
    g.drawLine(Line<float>(c.getPointOnCircumference(R * 0.70f, a), c.getPointOnCircumference(R * 0.90f, a)), jmax(1.6f, R * 0.06f));
}

/* ------------------------------------------------------------------------------- the switch --- */
void drawSwitch(Graphics &g, Rectangle<float> r, int n, int pos)
{
    g.setColour(Colours::white.withAlpha(0.13f));
    g.fillRoundedRectangle(r.translated(0.0f, 1.0f).expanded(1.0f), 3.0f);
    g.setColour(Colour(0xff030304));
    g.fillRoundedRectangle(r, 2.5f);
    g.setColour(Colours::white.withAlpha(0.07f));
    g.drawRoundedRectangle(r.reduced(0.5f), 2.5f, 1.0f);
    const float travel = r.getHeight() - 8.0f, lh = jmax(12.0f, travel / (float)n * 1.05f);
    const float frac = n > 1 ? (float)pos / (float)(n - 1) : 0.0f;
    const float cy = r.getBottom() - 4.0f - lh * 0.5f - frac * (travel - lh);
    const auto lever = Rectangle<float>(r.getWidth() - 5.0f, lh).withCentre({r.getCentreX(), cy});
    g.setColour(Colours::black.withAlpha(0.5f));
    g.fillRoundedRectangle(lever.translated(0.8f, 2.0f), 2.0f);
    g.setGradientFill(ColourGradient(Colour(0xff3a3b3f), 0.0f, lever.getY(), Colour(0xff0d0d0f), 0.0f, lever.getBottom(), false));
    g.fillRoundedRectangle(lever, 2.0f);
    g.setColour(Colours::white.withAlpha(0.18f));
    g.fillRect(lever.reduced(2.0f, 0.0f).withHeight(1.0f).translated(0.0f, 1.0f));
    g.setColour(Colours::black.withAlpha(0.7f));
    for (int i = -1; i <= 1; i++)
        g.fillRect(Rectangle<float>(lever.getWidth() - 6.0f, 1.0f).withCentre(lever.getCentre().translated(0.0f, (float)i * lh * 0.2f)));
}

/* ---------------------------------------------------------------------------------- the key --- */
void drawKey(Graphics &g, Rectangle<float> r, bool lit, bool down, bool over)
{
    const float rad = r.getWidth() * 0.12f;
    const auto face = r.translated(0.0f, down ? 1.2f : 0.0f);
    /* its shadow and its well in the panel */
    for (int i = 0; i < 4; i++) {
        g.setColour(Colours::black.withAlpha((down ? 0.10f : 0.17f) - 0.03f * (float)i));
        g.fillRoundedRectangle(r.translated(1.0f + (float)i * 0.6f, (down ? 1.5f : 3.0f) + (float)i).expanded((float)i * 0.8f), rad + (float)i);
    }
    if (lit) {                                   /* the light through it: a bloom around, warm in the middle */
        g.setGradientFill(ColourGradient(col::orange.withAlpha(0.42f), face.getCentreX(), face.getCentreY(), Colours::transparentBlack,
                                         face.getCentreX() + face.getWidth() * 0.95f, face.getCentreY(), true));
        g.fillRoundedRectangle(face.expanded(face.getWidth() * 0.32f), rad * 3.0f);
        g.setGradientFill(ColourGradient(Colour(0xffffb36a), 0.0f, face.getY(), Colour(0xffef5f17), 0.0f, face.getBottom(), false));
        g.fillRoundedRectangle(face, rad);
        g.setGradientFill(ColourGradient(Colour(0xffffe2b8).withAlpha(over ? 0.85f : 0.7f), face.getCentreX(), face.getCentreY(),
                                         Colour(0x00ff8a30), face.getCentreX() + face.getWidth() * 0.5f, face.getCentreY(), true));
        g.fillRoundedRectangle(face.reduced(face.getWidth() * 0.12f), rad);
        g.setColour(Colour(0xffa83d0b));
        g.drawRoundedRectangle(face, rad, 1.0f);
    } else {
        g.setGradientFill(ColourGradient(over ? Colour(0xffe8ecef) : Colour(0xffdce1e5), 0.0f, face.getY(), Colour(0xff9da5ac), 0.0f,
                                         face.getBottom(), false));
        g.fillRoundedRectangle(face, rad);
        g.setColour(Colours::white.withAlpha(0.45f));
        g.drawLine(face.getX() + rad, face.getY() + 1.2f, face.getRight() - rad, face.getY() + 1.2f, 1.2f);
        g.setColour(Colour(0xff5d646a));
        g.drawRoundedRectangle(face, rad, 1.0f);
    }
}

void drawLed(Graphics &g, Point<float> c, float size, float level)
{
    level = jlimit(0.0f, 1.0f, level);
    if (level > 0.02f) {
        g.setGradientFill(ColourGradient(col::orangeHi.withAlpha(0.55f * level), c.x, c.y, Colours::transparentBlack, c.x + size * 1.6f, c.y, true));
        g.fillEllipse(Rectangle<float>(size * 3.2f, size * 3.2f).withCentre(c));
    }
    g.setColour(Colour(0xff2a1206).interpolatedWith(Colour(0xffff8a2a), level));
    g.fillEllipse(Rectangle<float>(size, size).withCentre(c));
    g.setColour(Colours::white.withAlpha(0.25f + 0.4f * level));
    g.fillEllipse(Rectangle<float>(size * 0.36f, size * 0.3f).withCentre(c.translated(-size * 0.14f, -size * 0.17f)));
}

/* ---------------------------------------------------------------------------------- the LCD --- */
void drawDotMatrix(juce::Graphics &g, juce::Rectangle<float> r, const juce::StringArray &lines, int cols, juce::Colour lit,
                   juce::Colour unlit)
{
    /* square dots: a character five across and a dot apart, the lines a dot and a half apart; the pitch and the
     * origin in whole pixels, so every dot comes out the same at any scale */
    const int cell = lcdfont::COLS + 1, dotCols = cols * cell - 1, dotRows = lines.size() * lcdfont::ROWS;
    const float sc = g.getInternalContext().getPhysicalPixelScaleFactor(), gapDots = 1.5f;
    const float tallDots = (float)dotRows + gapDots * (float)(lines.size() - 1);
    const float fit = jmin(r.getWidth() / (float)dotCols, r.getHeight() / tallDots);
    const float pitch = jmax(1.0f, std::floor(fit * sc)) / sc, lineGap = std::round(pitch * gapDots * sc) / sc;
    const float width = pitch * (float)dotCols, height = pitch * (float)dotRows + lineGap * (float)(lines.size() - 1);
    const float x0 = std::round((r.getCentreX() - width * 0.5f) * sc) / sc;
    const float y0 = std::round((r.getCentreY() - height * 0.5f) * sc) / sc;
    const float dot = pitch * 0.86f, corner = dot * 0.2f;

    std::vector<const uint8_t *> glyphs;
    for (auto &line : lines) {
        auto padded = line.paddedRight(' ', cols);
        for (int c = 0; c < cols; c++)
            glyphs.push_back(lcdfont::glyph((uint32_t)padded[c]));
    }

    /* (round corners only on the lit dots: on the faint ones they would not show, and they are slow to fill) */
    Path ghost, shade, ink;
    for (int y = 0; y < dotRows; y++) {
        const float top = y0 + (float)y * pitch + (float)(y / lcdfont::ROWS) * lineGap;
        for (int x = 0; x < dotCols; x++) {
            if (x % cell == lcdfont::COLS)
                continue;
            const uint8_t *glyph = glyphs[(size_t)((y / lcdfont::ROWS) * cols + x / cell)];
            const bool on = (glyph[y % lcdfont::ROWS] >> (lcdfont::COLS - 1 - x % cell)) & 1;
            const Rectangle<float> square(x0 + (float)x * pitch, top, dot, dot);
            if (!on) {
                ghost.addRectangle(square);
                continue;
            }
            shade.addRectangle(square);
            ink.addRoundedRectangle(square, corner);
        }
    }

    /* the crystal sits above the backlight: the lit dots cast a soft shadow on it, down and to the right */
    g.setColour(unlit);
    g.fillPath(ghost);
    g.setColour(lit.withMultipliedAlpha(0.12f));
    g.fillPath(shade, AffineTransform::translation(pitch * 0.2f, pitch * 0.25f));
    g.fillPath(shade, AffineTransform::translation(pitch * 0.4f, pitch * 0.45f));
    g.setColour(lit);
    g.fillPath(ink);
}

void drawLcd(Graphics &g, Rectangle<float> r, const String &line1, const String &line2, float lit)
{
    /* the bezel: gloss black, its edge catching the light; the smoked glass in it */
    g.setColour(Colours::black.withAlpha(0.5f));
    g.fillRoundedRectangle(r.translated(1.5f, 3.0f).expanded(1.0f), 6.0f);
    g.setGradientFill(ColourGradient(Colour(0xff2b2c30), 0.0f, r.getY(), Colour(0xff060607), 0.0f, r.getBottom(), false));
    g.fillRoundedRectangle(r, 5.0f);
    g.setColour(Colours::white.withAlpha(0.18f));
    g.drawRoundedRectangle(r.reduced(0.6f), 5.0f, 1.0f);
    const auto glass = r.reduced(r.getHeight() * 0.10f, r.getHeight() * 0.12f);
    g.setGradientFill(ColourGradient(Colour(0xff17110b).interpolatedWith(Colour(0xff0a0806), 1.0f - lit), 0.0f, glass.getY(),
                                     Colour(0xff070504), 0.0f, glass.getBottom(), false));
    g.fillRoundedRectangle(glass, 2.5f);
    g.setColour(Colours::black.withAlpha(0.8f));
    g.drawRoundedRectangle(glass, 2.5f, 1.5f);

    /* the characters, OpenAM-01's dot matrix (its LcdFont.h): amber dots lit from behind, the unlit grid faint; a
     * soft amber haze behind the text first, the light a lit LCD throws through its glass */
    const auto text = glass.reduced(glass.getWidth() * 0.03f, glass.getHeight() * 0.10f);
    if (lit > 0.0f) {
        g.setGradientFill(ColourGradient(Colour(0xffff8a1c).withAlpha(0.10f * lit), text.getCentreX(), text.getCentreY(),
                                         Colours::transparentBlack, text.getRight(), text.getCentreY(), true));
        g.fillRect(text);
    }
    drawDotMatrix(g, text, StringArray(line1, line2), 20, Colour(0xff3a2410).interpolatedWith(Colour(0xffffb347), lit),
                  Colour(0xff2c1d0f).withAlpha(0.35f + 0.45f * lit));
    /* a reflection across the glass */
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.07f), glass.getX(), glass.getY(), Colours::transparentWhite,
                                     glass.getX() + glass.getWidth() * 0.35f, glass.getBottom(), false));
    g.fillRoundedRectangle(glass, 2.5f);
}

/* ------------------------------------------------------------------------------- the ribbon --- */
void drawRibbon(Graphics &g, Rectangle<float> r, float v, bool touched, bool centre)
{
    /* the frame: a raised rim of black plastic, a soft shadow under it */
    for (int i = 0; i < 4; i++) {
        g.setColour(Colours::black.withAlpha(0.18f - 0.04f * (float)i));
        g.fillRoundedRectangle(r.translated(1.5f + (float)i, 3.0f + (float)i).expanded((float)i), 10.0f + (float)i);
    }
    g.setGradientFill(ColourGradient(Colour(0xff3a3b3f), r.getX(), r.getY(), Colour(0xff0b0b0c), r.getRight(), r.getBottom(), false));
    g.fillRoundedRectangle(r, 10.0f);
    g.setColour(Colours::white.withAlpha(0.14f));
    g.drawRoundedRectangle(r.reduced(0.7f), 10.0f, 1.0f);
    /* the strip: rubber, dull, a little sheen down its middle */
    const auto strip = r.reduced(r.getWidth() * 0.2f, r.getWidth() * 0.16f).withTrimmedRight(r.getWidth() * 0.06f);
    g.setColour(Colour(0xff050506));
    g.fillRoundedRectangle(strip.expanded(2.0f), 4.0f);
    g.setGradientFill(ColourGradient(Colour(0xff1b1c1f), strip.getX(), 0.0f, Colour(0xff2a2b2f), strip.getCentreX(), 0.0f, true));
    g.fillRoundedRectangle(strip, 3.0f);
    if (centre) {
        g.setColour(col::legend.withAlpha(0.35f));
        g.fillRect(Rectangle<float>(strip.getWidth() * 0.6f, 1.5f).withCentre(strip.getCentre()));
    }
    /* the light along its side: dim, bright where it is held */
    const auto led = Rectangle<float>(3.0f, strip.getHeight()).withPosition(strip.getRight() + r.getWidth() * 0.07f, strip.getY());
    g.setColour(col::orangeDeep.withAlpha(0.35f));
    g.fillRoundedRectangle(led, 1.5f);
    if (!touched)
        return;
    const float y = strip.getBottom() - jlimit(0.0f, 1.0f, v) * strip.getHeight();
    g.setGradientFill(ColourGradient(col::orangeHi, led.getCentreX(), y, Colours::transparentBlack, led.getCentreX(), y + 60.0f, true));
    g.fillRect(led.expanded(4.0f, 0.0f));
    g.setColour(col::orangeHi.withAlpha(0.18f));
    g.fillRoundedRectangle(strip.withY(y - 10.0f).withHeight(20.0f).getIntersection(strip), 3.0f);
}

/* -------------------------------------------------------------------------------- the icons --- */
void drawWaveIcon(Graphics &g, Rectangle<float> r, int shape, float thick)
{
    Path p;
    const float x0 = r.getX(), x1 = r.getRight(), y0 = r.getY(), y1 = r.getBottom(), xm = r.getCentreX(), ym = r.getCentreY();
    switch (shape) {
    case IC_SINE:
        p.startNewSubPath(x0, ym);
        for (int i = 1; i <= 24; i++) {
            const float t = (float)i / 24.0f;
            p.lineTo(x0 + t * (x1 - x0), ym - std::sin(t * MathConstants<float>::twoPi) * (ym - y0));
        }
        break;
    case IC_TRI:
        p.startNewSubPath(x0, ym);
        p.lineTo(x0 + (x1 - x0) * 0.25f, y0);
        p.lineTo(x0 + (x1 - x0) * 0.75f, y1);
        p.lineTo(x1, ym);
        break;
    case IC_SAW:
        p.startNewSubPath(x0, y1);
        p.lineTo(xm, y0);
        p.lineTo(xm, y1);
        p.lineTo(x1, y0);
        p.lineTo(x1, y1);
        break;
    case IC_RSAW:
        p.startNewSubPath(x0, y1);
        p.lineTo(x0, y0);
        p.lineTo(xm, y1);
        p.lineTo(xm, y0);
        p.lineTo(x1, y1);
        break;
    case IC_SQUARE:
    case IC_PULSE: {
        const float w = shape == IC_SQUARE ? 0.25f : 0.07f;
        p.startNewSubPath(x0, y1);
        p.lineTo(x0, y0);
        p.lineTo(x0 + (x1 - x0) * (w * 2.0f), y0);
        p.lineTo(x0 + (x1 - x0) * (w * 2.0f), y1);
        p.lineTo(xm, y1);
        p.lineTo(xm, y0);
        p.lineTo(xm + (x1 - x0) * (w * 2.0f), y0);
        p.lineTo(xm + (x1 - x0) * (w * 2.0f), y1);
        p.lineTo(x1, y1);
        break;
    }
    default: {                                  /* noise: strokes of every height around the middle */
        static const float H[9] = {0.35f, 0.8f, 0.5f, 1.0f, 0.62f, 0.9f, 0.4f, 0.72f, 0.3f};
        for (int i = 0; i < 9; i++) {
            const float x = x0 + (x1 - x0) * ((float)i + 0.5f) / 9.0f, h = H[i] * (y1 - y0) * 0.5f;
            p.startNewSubPath(x, ym - h);
            p.lineTo(x, ym + h);
        }
    }
    }
    g.strokePath(p, PathStrokeType(thick, PathStrokeType::mitered, PathStrokeType::square));
}
} // namespace amui
