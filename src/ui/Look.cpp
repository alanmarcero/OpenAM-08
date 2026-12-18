/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), AM-08 changes Alan Marcero */
#include "Look.h"
#include "BinaryData.h"
#include "LcdFont.h"
#include <map>

namespace amui
{
using namespace juce;

// The fonts, the textures and the cached parts: made on first draw, freed when the last editor closes.
// A function static would be freed at DLL unload, under the Windows loader lock (as found in PROPHET 67).
struct Store
{
    Typeface::Ptr t[3];
    float cap[3] = {};                                // a capital's height per unit of font height
    std::map<int, Image> images;                      // per kind and pixel scale
};
static Store *store = nullptr;
static Store &get()
{
    if (store == nullptr) {
        store = new Store();
        store->t[0] = Typeface::createSystemTypefaceFor(BinaryData::ArchivoCondensedBold_ttf, BinaryData::ArchivoCondensedBold_ttfSize);
        store->t[1] = Typeface::createSystemTypefaceFor(BinaryData::ArchivoSemiCondensedBold_ttf, BinaryData::ArchivoSemiCondensedBold_ttfSize);
        store->t[2] = Typeface::createSystemTypefaceFor(BinaryData::MichromaRegular_ttf, BinaryData::MichromaRegular_ttfSize);
        for (int i = 0; i < 3; i++) {
            GlyphArrangement ga;
            ga.addLineOfText(Font(FontOptions(store->t[i]).withHeight(100.0f)), "H", 0.0f, 0.0f);
            Path p;
            ga.createPath(p);
            store->cap[i] = p.getBounds().getHeight() / 100.0f;
        }
    }
    return *store;
}
UiResources::~UiResources()
{
    delete store;
    store = nullptr;
    Typeface::clearTypefaceCache();
    ImageCache::releaseUnusedImages();
}

Font font(Face f, float cap)
{
    const auto &s = get();
    const auto o = FontOptions(s.t[(int)f]).withHeight(cap / s.cap[(int)f]);
    if (f == Face::logo)
        return Font(o);
    // case: the hyphens and signs sit at the capitals' middle, as the JP-08 prints them
    return Font(o.withFeatureEnabled("case")).withExtraKerningFactor(f == Face::legend ? 0.01f : 0.02f);
}

float textWidth(const Font &f, const String &t)
{
    GlyphArrangement ga;
    ga.addLineOfText(f, t, 0.0f, 0.0f);
    return ga.getBoundingBox(0, -1, true).getWidth();
}

void drawText(Graphics &g, const String &s, float x, float capTop, Justification j, Face f, float cap, Colour c)
{
    GlyphArrangement ga;
    ga.addLineOfText(font(f, cap), s, 0.0f, capTop + cap);
    const float w = ga.getBoundingBox(0, -1, true).getWidth();
    ga.moveRangeOfGlyphs(0, -1, j.testFlags(Justification::left) ? x : j.testFlags(Justification::right) ? x - w : x - w * 0.5f, 0.0f);
    g.setColour(c);
    ga.draw(g);
}

Look::Look()
{
    setColour(ResizableWindow::backgroundColourId, col::face);
    setColour(PopupMenu::backgroundColourId, Colour(0xff17181b));
    setColour(PopupMenu::textColourId, col::legend);
    setColour(PopupMenu::highlightedBackgroundColourId, col::orange);
    setColour(PopupMenu::highlightedTextColourId, Colours::black);
    setColour(PopupMenu::headerTextColourId, col::keyLit);
    setColour(AlertWindow::backgroundColourId, Colour(0xff17181b));
    setColour(AlertWindow::textColourId, col::legend);
    setColour(TextEditor::backgroundColourId, Colour(0xff0b0b0c));
    setColour(TextEditor::textColourId, col::legend);
    setColour(TextEditor::highlightColourId, col::orange.withAlpha(0.5f));
    setColour(TextButton::buttonColourId, Colour(0xff2b2c30));
}

Typeface::Ptr Look::getTypefaceForFont(const Font &) { return get().t[1]; }

Font Look::getPopupMenuFont() { return Font(FontOptions(get().t[1]).withHeight(16.0f)); }

void Look::drawPopupMenuBackground(Graphics &g, int w, int h)
{
    g.fillAll(findColour(PopupMenu::backgroundColourId));
    g.setColour(col::orange.withAlpha(0.8f));
    g.drawRect(0, 0, w, h, 1);
}

void Look::drawCornerResizer(Graphics &g, int w, int h, bool isMouseOver, bool isMouseDragging)
{
    // three grooves cut across the ear's corner, lit on their lower edges
    const float s = (float)jmin(w, h), lit = isMouseOver || isMouseDragging ? 0.3f : 0.14f;
    for (int i = 0; i < 3; i++) {
        const float k = s * (0.28f + 0.24f * (float)i);
        g.setColour(Colours::white.withAlpha(lit));
        g.drawLine((float)w - k + 0.7f, (float)h - 0.8f, (float)w - 0.8f, (float)h - k + 0.7f, 1.0f);
        g.setColour(Colours::black.withAlpha(0.8f));
        g.drawLine((float)w - k, (float)h - 1.5f, (float)w - 1.5f, (float)h - k, 1.0f);
    }
}

/* ----------------------------------------------------------------------------- the helpers --- */
static float pixelScale(Graphics &g) { return g.getInternalContext().getPhysicalPixelScaleFactor(); }
static float snap(float v, float sc) { return std::round(v * sc) / sc; }
static Rectangle<float> snap(Rectangle<float> r, float sc)
{
    const float x = snap(r.getX(), sc), y = snap(r.getY(), sc);
    return {x, y, snap(r.getRight(), sc) - x, snap(r.getBottom(), sc) - y};
}
static Rectangle<float> circle(Point<float> c, float r) { return Rectangle<float>(r * 2.0f, r * 2.0f).withCentre(c); }

// a soft shadow: the shape in layers, each a little larger and further down and right
static void softShadow(Graphics &g, Rectangle<float> r, float corner, float spread, float alpha)
{
    for (int i = 1; i <= 5; i++) {
        const float k = (float)i / 5.0f;
        g.setColour(Colours::black.withAlpha(alpha / 5.0f));
        g.fillRoundedRectangle(r.expanded(spread * 0.5f * k).translated(spread * 0.3f * k, spread * 0.6f * k), corner + spread * 0.5f * k);
    }
}

// an elliptical glow from c: inner at the middle, outer at rx, ry
static void setGlow(Graphics &g, Point<float> c, float rx, float ry, Colour inner, Colour outer, float mid = -1.0f, Colour midColour = {})
{
    ColourGradient gr(inner, c.x, c.y, outer, c.x, c.y + ry, true);
    if (mid > 0.0f)
        gr.addColour(mid, midColour);
    g.setFillType(FillType(gr).transformed(AffineTransform::scale(rx / ry, 1.0f, c.x, c.y)));
}

static int key(int kind, float sc) { return kind * 1000 + roundToInt(sc * 100.0f); }

// keeps an image; past 64 of them, forgets those of other pixel scales (a window being resized)
static const Image &keep(int k, const Image &im)
{
    auto &m = get().images;
    if (m.size() > 64)
        for (auto it = m.begin(); it != m.end();)
            it = it->first % 1000 == k % 1000 ? std::next(it) : m.erase(it);
    return m.emplace(k, im).first->second;
}

// A part drawn once per pixel scale: draw() paints over area (panel units, about the part's origin).
static const Image &part(int kind, float sc, Rectangle<float> area, const std::function<void(Graphics &)> &draw)
{
    if (auto it = get().images.find(key(kind, sc)); it != get().images.end())
        return it->second;
    Image im(Image::ARGB, jmax(1, (int)std::ceil(area.getWidth() * sc)), jmax(1, (int)std::ceil(area.getHeight() * sc)), true);
    {
        Graphics pg(im);
        pg.addTransform(AffineTransform::translation(-area.getX(), -area.getY()).scaled(sc));
        draw(pg);
    }
    return keep(key(kind, sc), im);
}

// a part's image, one pixel to a pixel, its corner on a whole pixel
static void place(Graphics &g, const Image &im, Point<float> corner, float sc)
{
    g.drawImageTransformed(im, AffineTransform::scale(1.0f / sc).translated(snap(corner.x, sc), snap(corner.y, sc)));
}

/* ---------------------------------------------------------------------------- the textures --- */
enum Texture { TX_FACE, TX_SAND, TX_BRUSH };

// A tile of a finish at the pixel density it is shown at, from a fixed seed: the face's satin grain, the ribbon pads'
// sandblast, the ears' brushing.
static const Image &texture(int kind, float sc)
{
    if (auto it = get().images.find(key(kind, sc)); it != get().images.end())
        return it->second;
    const int T = 256;
    Image im(Image::ARGB, T, T, true);
    {
        Image::BitmapData bd(im, Image::BitmapData::writeOnly);
        Random rnd(0x08A8 + kind);
        std::vector<float> streak((size_t)T);
        for (auto &s : streak)
            s = rnd.nextFloat() - 0.5f;
        const float amount = kind == TX_SAND ? 0.11f : kind == TX_BRUSH ? 0.05f : 0.06f;
        for (int y = 0; y < T; y++)
            for (int x = 0; x < T; x++) {
                float v = rnd.nextFloat() - 0.5f;
                if (kind == TX_BRUSH)
                    v = 0.8f * streak[(size_t)x] + 0.2f * v;
                bd.setPixelColour(x, y, v > 0.0f ? Colours::white.withAlpha(amount * 1.2f * v) : Colours::black.withAlpha(amount * -2.0f * v));
            }
    }
    return keep(key(kind, sc), im);
}

static void fillTexture(Graphics &g, const Path &shape, int kind)
{
    const float sc = pixelScale(g);
    Graphics::ScopedSaveState s(g);
    g.setFillType(FillType(texture(kind, sc), AffineTransform::scale(1.0f / sc)));
    g.fillPath(shape);
}

static void fillTexture(Graphics &g, Rectangle<float> r, int kind)
{
    Path p;
    p.addRectangle(r);
    fillTexture(g, p, kind);
}

/* -------------------------------------------------------------------------------- the face --- */
void drawFace(Graphics &g, Rectangle<float> r)
{
    // satin black, lifted toward the light, with the paint's fine grain
    g.setColour(col::face);
    g.fillRect(r);
    g.setGradientFill(ColourGradient(col::faceLit, r.getX(), r.getY(), col::face.withAlpha(0.0f), r.getX() + r.getWidth() * 0.62f,
                                     r.getY() + r.getHeight() * 0.5f, true));
    g.fillRect(r);
    fillTexture(g, r, TX_FACE);
    // the top edge turns toward the light: a dark line, then a bright chamfer
    g.setColour(Colours::black.withAlpha(0.6f));
    g.fillRect(r.withHeight(1.0f));
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.3f), 0.0f, r.getY() + 1.0f, Colours::white.withAlpha(0.04f), 0.0f, r.getY() + 3.2f, false));
    g.fillRect(r.withTrimmedTop(1.0f).withHeight(2.2f));
    // the sides: lit on the left, in shade on the right
    g.setColour(Colours::white.withAlpha(0.12f));
    g.fillRect(r.withWidth(1.4f));
    g.setColour(Colours::black.withAlpha(0.55f));
    g.fillRect(r.withTrimmedLeft(r.getWidth() - 1.6f));
    // the front lip bends toward the viewer and gathers light down to a bright edge
    const auto lip = r.withTrimmedTop(r.getHeight() - 7.0f);
    g.setGradientFill(ColourGradient(Colours::transparentWhite, 0.0f, lip.getY(), Colours::white.withAlpha(0.13f), 0.0f, lip.getBottom() - 1.4f, false));
    g.fillRect(lip.withTrimmedBottom(1.4f));
    g.setColour(Colours::white.withAlpha(0.24f));
    g.fillRect(lip.withTrimmedTop(lip.getHeight() - 1.4f).withTrimmedBottom(0.6f));
    g.setColour(Colours::black.withAlpha(0.7f));
    g.fillRect(lip.withTrimmedTop(lip.getHeight() - 0.6f));
}

void drawLight(Graphics &g, Rectangle<float> r)
{
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.045f), r.getX(), r.getY(), Colours::transparentWhite, r.getX() + r.getWidth() * 0.55f,
                                     r.getY() + r.getHeight() * 0.6f, true));
    g.fillRect(r);
    g.setGradientFill(ColourGradient(Colours::transparentBlack, r.getX() + r.getWidth() * 0.45f, r.getY(), Colours::black.withAlpha(0.12f), r.getRight(),
                                     r.getBottom(), false));
    g.fillRect(r);
}

static void drawScrew(Graphics &g, Point<float> c, float rad, float turn)
{
    g.setColour(Colours::black.withAlpha(0.6f));
    g.fillEllipse(circle(c.translated(0.7f, 1.3f), rad + 0.9f));
    // a black pan head, domed, lit from the upper left
    ColourGradient head(Colour(0xff6b6f78), c.x - rad * 0.45f, c.y - rad * 0.55f, Colour(0xff0b0b0d), c.x + rad * 0.75f, c.y + rad * 0.85f, true);
    head.addColour(0.4, Colour(0xff222429));
    g.setGradientFill(head);
    g.fillEllipse(circle(c, rad));
    Path rim;
    rim.addCentredArc(c.x, c.y, rad - 0.5f, rad - 0.5f, 0.0f, -2.4f, -0.3f, true);
    g.setColour(Colours::white.withAlpha(0.28f));
    g.strokePath(rim, PathStrokeType(0.8f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour(Colours::black.withAlpha(0.75f));
    g.drawEllipse(circle(c, rad), 0.6f);
    // the cross: a dark recess whose lower edges catch the light
    Path cross;
    cross.addRoundedRectangle(-rad * 0.58f, -rad * 0.12f, rad * 1.16f, rad * 0.24f, rad * 0.06f);
    cross.addRoundedRectangle(-rad * 0.12f, -rad * 0.58f, rad * 0.24f, rad * 1.16f, rad * 0.06f);
    const auto at = AffineTransform::rotation(turn).translated(c);
    g.setColour(Colours::white.withAlpha(0.2f));
    g.fillPath(cross, at.translated(0.35f, 0.55f));
    g.setColour(Colour(0xff020203));
    g.fillPath(cross, at);
}

void drawRackEar(Graphics &g, Rectangle<float> r, bool left)
{
    // the rack plate: brushed, darker than the face's lit corner
    g.setGradientFill(ColourGradient(col::ear.brighter(0.1f), r.getX(), r.getY(), col::ear.darker(0.3f), r.getX(), r.getBottom(), false));
    g.fillRect(r);
    fillTexture(g, r, TX_BRUSH);
    // the face stands on it: its shadow falls on the right ear
    if (!left) {
        g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.6f), r.getX(), 0.0f, Colours::transparentBlack, r.getX() + 8.0f, 0.0f, false));
        g.fillRect(r.withWidth(8.0f));
    }
    // the plate's outer edge, bent back
    const auto edge = left ? r.withWidth(1.2f) : r.withTrimmedLeft(r.getWidth() - 1.2f);
    g.setColour(left ? Colours::white.withAlpha(0.1f) : Colours::black.withAlpha(0.6f));
    g.fillRect(edge);
    Random rnd(left ? 0x5C1 : 0x5C2);
    for (float fy : {0.085f, 0.915f}) {
        const Point<float> c(r.getCentreX(), r.getY() + r.getHeight() * fy);
        const auto slot = Rectangle<float>(26.0f, 13.0f).withCentre(c);
        g.setColour(Colour(0xff020203));
        g.fillRoundedRectangle(slot, 6.5f);
        Path lip;
        lip.addCentredArc(c.x, c.y, 12.5f, 6.0f, 0.0f, 1.9f, 4.4f, true);
        g.setColour(Colours::white.withAlpha(0.16f));
        g.strokePath(lip, PathStrokeType(0.9f));
        drawScrew(g, c, 7.4f, rnd.nextFloat() * MathConstants<float>::halfPi);
    }
}

/* -------------------------------------------------------------------------------- the print --- */
void drawRule(Graphics &g, std::initializer_list<Point<float>> points, float thick)
{
    // whole pixels thick; each leg runs on by half that at a corner, so the corners close
    const float sc = pixelScale(g), w = jmax(1.0f, std::round(thick * sc)) / sc, h = w * 0.5f;
    const auto *p = points.begin();
    const size_t n = points.size();
    g.setColour(col::rule);
    for (size_t i = 1; i < n; i++) {
        const auto d = (p[i] - p[i - 1]) / jmax(0.001f, p[i].getDistanceFrom(p[i - 1]));
        const Rectangle<float> r(p[i - 1] - d * (i > 1 ? h : 0.0f), p[i] + d * (i + 1 < n ? h : 0.0f));
        const float x = snap(r.getX() - h, sc), y = snap(r.getY() - h, sc);
        if (r.getWidth() >= r.getHeight())
            g.fillRect(Rectangle<float>(snap(r.getX(), sc), y, snap(r.getRight(), sc) - snap(r.getX(), sc), w));
        else
            g.fillRect(Rectangle<float>(x, snap(r.getY(), sc), w, snap(r.getBottom(), sc) - snap(r.getY(), sc)));
    }
}

void drawLines(Graphics &g, const Path &p, float thick)
{
    g.setColour(col::legend);
    g.strokePath(p, PathStrokeType(thick, PathStrokeType::curved, PathStrokeType::butt));
}

void drawDot(Graphics &g, Point<float> c)
{
    g.setColour(col::legend);
    g.fillEllipse(circle(c, dim::dot * 0.5f));
}

static void drawStripes(Graphics &g, Rectangle<float> band)
{
    const float sc = pixelScale(g), x0 = snap(band.getX(), sc), x1 = snap(band.getRight(), sc), stripe = dim::band * 0.428f;
    g.setColour(col::orange);
    for (float y : {band.getY(), band.getBottom() - stripe}) {
        const float t = snap(y, sc);
        g.fillRoundedRectangle(Rectangle<float>(x0, t, x1 - x0, snap(y + stripe, sc) - t), 1.9f);
    }
}

void drawHeader(Graphics &g, Rectangle<float> band, const String &title)
{
    drawStripes(g, band);
    // the title box: darker than the face, a sliver of each stripe showing above and below it; a narrow band keeps a
    // little orange at its ends
    const float w = jmin(textWidth(font(Face::title, dim::title), title) + 28.0f, band.getWidth() - 11.6f);
    g.setColour(col::titleBox);
    g.fillRoundedRectangle(snap(Rectangle<float>(w, dim::band * 0.765f).withCentre(band.getCentre()), pixelScale(g)), 2.9f);
    drawText(g, title, band.getCentreX(), band.getCentreY() - dim::title * 0.5f, Justification::centred, Face::title, dim::title);
}

void drawMiniHeader(Graphics &g, Rectangle<float> band, const String &upper, const String &lower)
{
    drawStripes(g, band);
    // the words knocked out of the stripes: the largest that keeps orange above and below them in the 0.75 window
    const float stripe = dim::band * 0.428f, cap = 8.4f;
    drawText(g, upper, band.getCentreX(), band.getY() + (stripe - cap) * 0.5f, Justification::centred, Face::title, cap, col::titleBox);
    drawText(g, lower, band.getCentreX(), band.getBottom() - stripe + (stripe - cap) * 0.5f, Justification::centred, Face::title, cap, col::titleBox);
}

void drawLogo(Graphics &g, float right, float capTop, float cap)
{
    // Michroma, stretched wide and stroked to the JP-08 logo's weight; its hyphen a bar at the capitals' middle
    const float stroke = 0.088f * cap, c0 = cap - stroke, sx = 1.38f;
    const Font f = font(Face::logo, c0).withExtraKerningFactor(0.058f);
    const auto outline = [&f, sx](const String &s) {
        GlyphArrangement ga;
        ga.addLineOfText(f, s, 0.0f, 0.0f);
        Path p;
        ga.createPath(p);
        p.applyTransform(AffineTransform::scale(sx, 1.0f));
        return p;
    };
    Path p = outline("OpenAM");
    const Path digits = outline("08");
    // the sizes are final ones: the outline is smaller by the stroke
    const float gap = 0.23f * cap + stroke, barX = p.getBounds().getRight() + gap;
    const float barW = 0.56f * cap - stroke, barH = 0.183f * cap - stroke;
    p.addRectangle(barX, -0.5f * c0 - 0.5f * barH, barW, barH);
    p.addPath(digits, AffineTransform::translation(barX + barW + gap - digits.getBounds().getX(), 0.0f));
    p.applyTransform(AffineTransform::translation(right - 0.5f * stroke - p.getBounds().getRight(), capTop + 0.5f * stroke + c0));
    g.setColour(col::legend);
    g.fillPath(p);
    g.strokePath(p, PathStrokeType(stroke, PathStrokeType::curved, PathStrokeType::rounded));
}

/* ------------------------------------------------------------------------------- the slider --- */
// a black frame a little proud of the face round a black opening: the frame's lit upper edge and lower lip, its shadow
static void drawRecess(Graphics &g, Rectangle<float> r, float inset)
{
    r = snap(r, pixelScale(g));
    softShadow(g, r, 2.4f, 3.0f, 0.55f);
    g.setColour(col::frame);
    g.fillRoundedRectangle(r, 2.4f);
    g.setGradientFill(ColourGradient(Colours::transparentWhite, 0.0f, r.getBottom() - 6.0f, Colours::white.withAlpha(0.13f), 0.0f, r.getBottom(), false));
    g.fillRoundedRectangle(r.withTop(r.getBottom() - 6.0f), 2.4f);
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.16f), r.getX(), r.getY(), Colours::transparentWhite, r.getX() + 4.0f, r.getY() + 14.0f, false));
    g.drawRoundedRectangle(r.reduced(0.45f), 2.0f, 0.9f);
    const auto o = r.reduced(inset);
    g.setColour(Colours::black);
    g.fillRoundedRectangle(o, 1.6f);
    g.setGradientFill(ColourGradient(Colours::transparentWhite, 0.0f, o.getBottom() - 2.5f, Colours::white.withAlpha(0.12f), 0.0f, o.getBottom(), false));
    g.fillRect(o.withTop(o.getBottom() - 2.5f).reduced(1.5f, 0.0f));
}

void drawSlot(Graphics &g, Rectangle<float> slot) { drawRecess(g, slot, 2.0f); }

static const Rectangle<float> CAP_AREA(-dim::slotW * 0.5f, -24.0f, dim::slotW, 48.0f);

static void sliderCap(Graphics &g, bool touched)
{
    // the light pipe's glow in the slot round the cap: dark red, stopping at the rims, which it tints
    {
        Graphics::ScopedSaveState s(g);
        Path opening;
        opening.addRectangle(-9.5f, -24.0f, 19.0f, 48.0f);
        g.reduceClipRegion(opening);
        g.setGradientFill(ColourGradient(col::pipeHalo.brighter(touched ? 0.6f : 0.0f), 0.0f, 0.0f, col::pipeHalo.withAlpha(0.0f), 0.0f,
                                         touched ? 26.0f : 21.0f, true));
        g.fillRect(opening.getBounds());
    }
    g.setGradientFill(ColourGradient(col::pipe.withAlpha(touched ? 0.22f : 0.12f), 0.0f, 0.0f, col::pipe.withAlpha(0.0f), 0.0f, 16.0f, true));
    g.fillRect(CAP_AREA.withTrimmedTop(8.0f).withTrimmedBottom(8.0f));
    // the cap: a black lever as wide as the opening, its top edge catching the light
    const auto body = Rectangle<float>(-9.5f, -15.0f, 19.0f, 30.0f);
    g.setGradientFill(ColourGradient(Colour(0xff32343a), 0.0f, body.getY(), Colour(0xff0d0d10), 0.0f, body.getBottom(), false));
    g.fillRoundedRectangle(body, 1.6f);
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.22f), body.getX(), body.getY(), Colours::white.withAlpha(0.04f), body.getRight(),
                                     body.getBottom(), false));
    g.drawRoundedRectangle(body.reduced(0.4f), 1.3f, 0.8f);
    g.setColour(Colours::white.withAlpha(0.3f));
    g.fillRect(body.reduced(2.0f, 0.0f).withHeight(0.8f).translated(0.0f, 0.4f));
    // the light pipe: clear amber lit from inside, hot at the middle, deep at its rim; its light on the cap round it
    const auto win = Rectangle<float>(-7.0f, -10.0f, 14.0f, 20.0f);
    g.setGradientFill(ColourGradient(col::pipe.withAlpha(touched ? 0.7f : 0.45f), 0.0f, 0.0f, col::pipe.withAlpha(0.0f), 0.0f, touched ? 15.0f : 12.5f, true));
    g.fillRoundedRectangle(body, 1.6f);
    ColourGradient pipe(col::pipeCore, 0.0f, -1.5f, col::pipeRim, 0.0f, 11.5f, true);
    pipe.addColour(0.42, col::pipe);
    g.setGradientFill(pipe);
    g.fillRoundedRectangle(win, 2.2f);
    const float hot = touched ? 6.5f : 4.8f;
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(touched ? 0.95f : 0.7f), 0.0f, -1.5f, Colours::white.withAlpha(0.0f), 0.0f, -1.5f + hot, true));
    g.fillEllipse(circle({0.0f, -1.5f}, hot));
    g.setColour(col::pipeRim.darker(0.4f).withAlpha(0.85f));
    g.drawRoundedRectangle(win, 2.2f, 0.8f);
    g.setColour(Colours::white.withAlpha(0.6f));
    g.fillRoundedRectangle(Rectangle<float>(-5.2f, -8.7f, 4.2f, 1.3f), 0.6f);
}

void drawSliderCap(Graphics &g, Point<float> window, bool touched)
{
    const float sc = pixelScale(g);
    place(g, part(touched ? 11 : 10, sc, CAP_AREA, [touched](Graphics &pg) { sliderCap(pg, touched); }), window + CAP_AREA.getTopLeft(), sc);
}

/* -------------------------------------------------------------------------------- the knob --- */
static const Rectangle<float> KNOB_AREA(-dim::knobPaint, -dim::knobPaint, 2.0f * dim::knobPaint, 2.0f * dim::knobPaint);

static void knobBody(Graphics &g)
{
    const float rs = dim::knob * 0.5f, rb = 26.5f, rc = 19.5f, sc = pixelScale(g);
    const Point<float> c;
    // its shadow on the panel: soft, down and right
    for (int i = 1; i <= 7; i++) {
        const float k = (float)i / 7.0f;
        g.setColour(Colours::black.withAlpha(0.085f));
        g.fillEllipse(circle({1.2f + 2.4f * k, 2.2f + 4.0f * k}, rs + 0.5f + 4.5f * k));
    }
    // the skirt: gloss black, eight shallow flutes, lit at the upper left
    Path skirt;
    for (int i = 0; i <= 256; i++) {
        const float a = MathConstants<float>::twoPi * (float)i / 256.0f, s = std::sin(4.0f * a);
        const auto p = c.getPointOnCircumference(rs - 1.3f * std::pow(s * s, 0.7f), a);
        i == 0 ? skirt.startNewSubPath(p) : skirt.lineTo(p);
    }
    skirt.closeSubPath();
    g.setGradientFill(ColourGradient(Colour(0xff3c3e45), -rs * 0.62f, -rs * 0.72f, Colour(0xff060607), rs * 0.6f, rs * 0.8f, false));
    g.fillPath(skirt);
    for (int i = 0; i < 8; i++) {                     // each flute's crest catches the light on its lit side
        const float a = MathConstants<float>::twoPi * (float)i / 8.0f, lit = 0.5f + 0.5f * std::cos(a + MathConstants<float>::pi * 0.25f);
        Path crest;
        crest.addCentredArc(0.0f, 0.0f, rs - 0.9f, rs - 0.9f, 0.0f, a - 0.22f, a + 0.05f, true);
        g.setColour(Colours::white.withAlpha(0.08f + 0.45f * lit * lit));
        g.strokePath(crest, PathStrokeType(0.9f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    g.setColour(Colours::black.withAlpha(0.7f));
    g.strokePath(skirt, PathStrokeType(0.7f));
    // the polished bevel the pointer sits on
    g.setGradientFill(ColourGradient(Colour(0xff2e3036), -rb * 0.6f, -rb * 0.7f, Colour(0xff09090b), rb * 0.55f, rb * 0.75f, false));
    g.fillEllipse(circle(c, rb));
    Path bevelLit;
    bevelLit.addCentredArc(0.0f, 0.0f, rb - 0.5f, rb - 0.5f, 0.0f, -2.5f, -0.2f, true);
    g.setColour(Colours::white.withAlpha(0.3f));
    g.strokePath(bevelLit, PathStrokeType(0.8f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour(Colours::black.withAlpha(0.6f));
    g.drawEllipse(circle(c, rb), 0.6f);
    // the spun aluminium cap in its thin black rim: a soft sheen offset to the light, the lathe's fine rings, and the
    // bright streak across the grain toward the light
    g.setColour(Colour(0xff050506));
    g.fillEllipse(circle(c, rc + 1.0f));
    g.setGradientFill(ColourGradient(Colour(0xfff4f6f8), -rc * 0.35f, -rc * 0.45f, Colour(0xffa5a9b0), rc * 0.9f, rc * 0.95f, true));
    g.fillEllipse(circle(c, rc));
    for (int i = 0; i < 120; i++) {
        const float a0 = MathConstants<float>::twoPi * (float)i / 120.0f, a1 = a0 + MathConstants<float>::twoPi / 120.0f + 0.004f;
        const float m = (a0 + a1) * 0.5f;
        const float streak = std::pow(std::abs(std::cos(m + MathConstants<float>::pi * 0.25f)), 10.0f) +
                             0.35f * std::pow(std::abs(std::cos(m - MathConstants<float>::pi * 0.25f)), 10.0f);
        Path wedge;
        wedge.addPieSegment(circle(c, rc), a0, a1, 0.0f);
        g.setColour(streak > 0.1f ? Colours::white.withAlpha(0.42f * streak) : Colours::black.withAlpha(0.06f));
        g.fillPath(wedge);
    }
    Random rnd(0x8A08);
    for (float r = 1.5f / sc; r < rc - 0.5f; r += 1.0f / sc) {
        g.setColour((rnd.nextBool() ? Colours::white : Colours::black).withAlpha(0.03f + 0.04f * rnd.nextFloat()));
        g.drawEllipse(circle(c, r), 0.6f / sc);
    }
    g.setColour(Colours::black.withAlpha(0.3f));
    g.fillEllipse(circle(c, 1.0f));
    Path capLit, capShade;
    capLit.addCentredArc(0.0f, 0.0f, rc - 0.45f, rc - 0.45f, 0.0f, -2.7f, -0.15f, true);
    capShade.addCentredArc(0.0f, 0.0f, rc - 0.45f, rc - 0.45f, 0.0f, 0.6f, 2.6f, true);
    g.setColour(Colours::white.withAlpha(0.9f));
    g.strokePath(capLit, PathStrokeType(0.9f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour(Colours::black.withAlpha(0.35f));
    g.strokePath(capShade, PathStrokeType(0.9f, PathStrokeType::curved, PathStrokeType::rounded));
}

void drawKnob(Graphics &g, Point<float> c)
{
    const float sc = pixelScale(g);
    place(g, part(20, sc, KNOB_AREA, knobBody), c + KNOB_AREA.getTopLeft(), sc);
}

void drawKnobPointer(Graphics &g, Point<float> c, float angle, bool held)
{
    Path p;
    p.startNewSubPath(c.getPointOnCircumference(21.0f, angle));
    p.lineTo(c.getPointOnCircumference(27.2f, angle));
    if (held) {
        g.setColour(col::legend.withAlpha(0.25f));
        g.strokePath(p, PathStrokeType(8.0f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    g.setColour(Colours::black.withAlpha(0.5f));
    g.strokePath(p, PathStrokeType(3.7f, PathStrokeType::curved, PathStrokeType::rounded), AffineTransform::translation(0.4f, 0.8f));
    g.setColour(col::legend);
    g.strokePath(p, PathStrokeType(3.7f, PathStrokeType::curved, PathStrokeType::rounded));
}

/* ------------------------------------------------------------------------------ the switch --- */
Rectangle<float> switchBezel(Point<float> c, int n) { return Rectangle<float>(28.5f, n == 4 ? 64.0f : n == 3 ? 43.5f : 42.0f).withCentre(c); }

float switchStop(Rectangle<float> bezel, int n, int pos)
{
    const float pitch = n == 2 ? 21.0f : 11.25f;
    return bezel.getCentreY() + ((float)(n - 1) * 0.5f - (float)pos) * pitch;
}

void drawSwitchBezel(Graphics &g, Rectangle<float> bezel) { drawRecess(g, bezel, 2.5f); }

void drawSwitchLever(Graphics &g, Rectangle<float> bezel, float stop)
{
    // a black lever; its grip's four ribs, the top one brightest, carry the position
    const float sc = pixelScale(g);
    const auto lever = Rectangle<float>(17.0f, 14.0f).withCentre({bezel.getCentreX(), snap(stop, sc)});
    g.setColour(Colours::black.withAlpha(0.8f));
    g.fillRoundedRectangle(lever.translated(0.6f, 1.5f), 1.6f);
    g.setGradientFill(ColourGradient(Colour(0xff2d2f35), 0.0f, lever.getY(), Colour(0xff0e0e11), 0.0f, lever.getBottom(), false));
    g.fillRoundedRectangle(lever, 1.6f);
    static const float RIB[4] = {0.7f, 0.46f, 0.34f, 0.26f};
    const float t = jmax(1.0f, std::round(1.1f * sc)) / sc;
    for (int i = 0; i < 4; i++) {
        g.setColour(Colours::white.withAlpha(RIB[i]));
        g.fillRect(Rectangle<float>(lever.getX() + 2.5f, snap(lever.getY() + 2.2f + 3.2f * (float)i, sc), 12.0f, t));
    }
}

/* --------------------------------------------------------------------------------- the key --- */
void drawKeyWell(Graphics &g, Rectangle<float> face)
{
    const auto w = face.expanded(2.5f);
    const float r = jmin(5.5f, face.getHeight() * 0.25f + 2.5f);
    g.setColour(Colour(0xff030304));
    g.fillRoundedRectangle(w, r);
    g.setGradientFill(ColourGradient(Colours::transparentWhite, 0.0f, w.getBottom() - 5.0f, Colours::white.withAlpha(0.2f), 0.0f, w.getBottom(), false));
    g.drawRoundedRectangle(w.reduced(0.4f), r, 0.9f);
}

static void keyCap(Graphics &g, Rectangle<float> f, bool lit, bool down, bool over)
{
    const float r = jmin(4.0f, f.getHeight() * 0.2f), x = f.getCentreX();
    if (down)
        f = f.translated(0.0f, 0.7f);
    if (lit)                                          // its light on the well and the panel round it
        for (int i = 1; i <= 8; i++) {
            const float k = (float)i / 8.0f;
            g.setColour(col::keyEdge.withAlpha(0.055f));
            g.fillRoundedRectangle(f.expanded(14.0f * k), r + 14.0f * k);
        }
    g.setColour(Colours::black.withAlpha(down ? 0.4f : 0.6f));
    g.fillRoundedRectangle(f.translated(0.7f, down ? 0.8f : 1.7f), r);
    if (lit) {
        // translucent cap lit from inside: hot just above the middle, deep orange at the edge, peach low down
        g.setColour(col::keyEdge);
        g.fillRoundedRectangle(f, r);
        setGlow(g, {x, f.getY() + f.getHeight() * 0.42f}, f.getWidth() * 0.62f, f.getHeight() * 0.62f, over ? col::keyHot.brighter(0.15f) : col::keyHot,
                col::keyLit.withAlpha(0.0f), 0.5f, col::keyLit);
        g.fillRoundedRectangle(f, r);
        g.setGradientFill(ColourGradient(col::keyPeach.withAlpha(0.0f), 0.0f, f.getY() + f.getHeight() * 0.55f, col::keyPeach.withAlpha(0.6f), 0.0f,
                                         f.getBottom(), false));
        g.fillRoundedRectangle(f, r);
        g.setColour(Colour(0xffb5360a).withAlpha(0.85f));
        g.drawRoundedRectangle(f.reduced(0.4f), r, 0.9f);
    } else {
        // translucent blue-grey, lighter low down and in its core, a pale rim
        const float lift = over ? 1.08f : down ? 0.9f : 1.0f;
        g.setGradientFill(ColourGradient(col::keyOffTop.withMultipliedBrightness(lift), 0.0f, f.getY(), col::keyOffBottom.withMultipliedBrightness(lift), 0.0f,
                                         f.getBottom(), false));
        g.fillRoundedRectangle(f, r);
        // its top face turns away from the light
        g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.24f), 0.0f, f.getY(), Colours::transparentBlack, 0.0f, f.getY() + f.getHeight() * 0.4f, false));
        g.fillRoundedRectangle(f, r);
        setGlow(g, {x, f.getY() + f.getHeight() * 0.58f}, f.getWidth() * 0.5f, f.getHeight() * 0.5f, Colours::white.withAlpha(0.12f),
                Colours::white.withAlpha(0.0f));
        g.fillRoundedRectangle(f, r);
        g.setGradientFill(ColourGradient(col::keyRim.withAlpha(0.15f), 0.0f, f.getY(), col::keyRim.withAlpha(0.6f), 0.0f, f.getBottom(), false));
        g.drawRoundedRectangle(f.reduced(0.9f), r - 0.5f, 0.9f);
        g.setColour(Colours::black.withAlpha(0.6f));
        g.drawRoundedRectangle(f.reduced(0.2f), r, 0.6f);
    }
    // the gloss at its upper left
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(lit ? 0.75f : 0.45f), f.getX() + 3.0f, f.getY() + 2.0f, Colours::white.withAlpha(0.0f),
                                     f.getX() + f.getWidth() * 0.55f, f.getY() + 2.0f, false));
    g.fillRoundedRectangle(Rectangle<float>(f.getX() + 2.2f, f.getY() + 1.8f, f.getWidth() * 0.5f, jmin(2.2f, f.getHeight() * 0.12f)), 1.0f);
}

void drawKey(Graphics &g, Rectangle<float> face, bool lit, bool down, bool over)
{
    const float sc = pixelScale(g);
    // every key is dim::keyW wide: the cache tells them apart by height
    const auto f = face.withPosition(0.0f, 0.0f);
    const auto area = f.expanded(dim::keyGlow);
    const int kind = 100 + (lit ? 1 : 0) + (down ? 2 : 0) + (over ? 4 : 0) + 8 * roundToInt(face.getHeight());
    place(g, part(kind, sc, area, [f, lit, down, over](Graphics &pg) { keyCap(pg, f, lit, down, over); }), face.getTopLeft() + area.getTopLeft(), sc);
}

/* --------------------------------------------------------------------------------- the LED --- */
void drawLed(Graphics &g, Point<float> c, float level, bool emissiveOnly)
{
    level = jlimit(0.0f, 1.0f, level);
    const float r = 3.9f;
    if (emissiveOnly) {
        if (level <= 0.04f)
            return;
        g.setColour(Colour(0xFFFF6A1A));
        g.fillEllipse(circle(c, r));
        g.setColour(Colour(0xFFFFF6EA));
        g.fillEllipse(circle(c, r * 0.38f));
        return;
    }
    g.setColour(Colour(0xff020203));
    g.fillEllipse(circle(c, r + 1.8f));
    Path lip;
    lip.addCentredArc(c.x, c.y, r + 1.4f, r + 1.4f, 0.0f, 1.2f, 3.6f, true);
    g.setColour(Colours::white.withAlpha(0.18f));
    g.strokePath(lip, PathStrokeType(0.8f));
    ColourGradient lens(col::ledOff.brighter(0.5f).interpolatedWith(col::pipeCore, level), c.x - r * 0.25f, c.y - r * 0.3f,
                        col::ledOff.interpolatedWith(col::ledEdge, level), c.x + r, c.y + r, true);
    lens.addColour(0.45, col::ledOff.interpolatedWith(col::ledCore, level));
    g.setGradientFill(lens);
    g.fillEllipse(circle(c, r));
    g.setColour(Colours::white.withAlpha(0.55f));
    g.fillEllipse(Rectangle<float>(r * 0.8f, r * 0.55f).withCentre(c.translated(-r * 0.35f, -r * 0.45f)));
}

/* --------------------------------------------------------------------------------- the LCD --- */
void drawDotMatrix(Graphics &g, Rectangle<float> r, const StringArray &lines, int cols, Colour lit, Colour unlit, bool emissiveOnly)
{
    /* square dots, a character five across and a dot apart, the lines a dot and a half apart; the pitch, the dots and the
     * origin in whole pixels, so every dot comes out the same */
    const int cell = lcdfont::COLS + 1, dotCols = cols * cell - 1, dotRows = lines.size() * lcdfont::ROWS;
    const float sc = pixelScale(g), tall = (float)dotRows + 1.5f * (float)(lines.size() - 1);
    const int px = jmax(1, (int)std::floor(jmin(r.getWidth() / (float)dotCols, r.getHeight() / tall) * sc + 0.01f));
    const float pitch = (float)px / sc, dot = (float)jmax(1, px - jmax(1, roundToInt((float)px * 0.17f))) / sc;
    const float lineGap = (float)roundToInt((float)px * 1.5f) / sc;
    const float width = pitch * (float)(dotCols - 1) + dot, height = pitch * (float)(dotRows - lines.size()) + dot * (float)lines.size() + lineGap * (float)(lines.size() - 1);
    const float x0 = snap(r.getCentreX() - width * 0.5f, sc), y0 = snap(r.getCentreY() - height * 0.5f, sc);

    std::vector<const uint8_t *> glyphs;
    for (auto &line : lines) {
        auto padded = line.paddedRight(' ', cols);
        for (int c = 0; c < cols; c++)
            glyphs.push_back(lcdfont::glyph((uint32_t)padded[c]));
    }
    Path ghost, ink;
    for (int y = 0; y < dotRows; y++) {
        const float top = y0 + (float)(y % lcdfont::ROWS) * pitch + (float)(y / lcdfont::ROWS) * (pitch * (float)(lcdfont::ROWS - 1) + dot + lineGap);
        for (int x = 0; x < dotCols; x++) {
            if (x % cell == lcdfont::COLS)
                continue;
            const uint8_t *glyph = glyphs[(size_t)((y / lcdfont::ROWS) * cols + x / cell)];
            const bool on = (glyph[y % lcdfont::ROWS] >> (lcdfont::COLS - 1 - x % cell)) & 1;
            (on ? ink : ghost).addRectangle(x0 + (float)x * pitch, top, dot, dot);
        }
    }
    if (emissiveOnly) {
        g.setColour(Colour(0xFFFFB060));
        g.fillPath(ink);
        return;
    }
    g.setColour(unlit);
    g.fillPath(ghost);
    g.setColour(lit);
    g.fillPath(ink);
}

Rectangle<float> lcdGlass(Rectangle<float> bezel) { return bezel.reduced(6.0f); }

void drawLcdWindow(Graphics &g, Rectangle<float> bezel)
{
    // the module's black frame stands a little proud; the glass sits in it
    softShadow(g, bezel, 4.8f, 5.0f, 0.6f);
    g.setGradientFill(ColourGradient(Colour(0xff202126), 0.0f, bezel.getY(), Colour(0xff09090b), 0.0f, bezel.getBottom(), false));
    g.fillRoundedRectangle(bezel, 4.8f);
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.22f), bezel.getX(), bezel.getY(), Colours::white.withAlpha(0.03f), bezel.getRight(),
                                     bezel.getBottom(), false));
    g.drawRoundedRectangle(bezel.reduced(0.5f), 4.4f, 0.9f);
    const auto glass = lcdGlass(bezel);
    g.setColour(col::glass);
    g.fillRoundedRectangle(glass, 2.5f);
    // the backlight behind the characters, fading toward the glass's edges
    setGlow(g, glass.getCentre(), glass.getWidth() * 0.56f, glass.getHeight() * 0.7f, col::dotLit.withAlpha(0.085f), col::dotLit.withAlpha(0.0f));
    g.fillRoundedRectangle(glass, 2.5f);
    // set in: the glass's upper and left edges in the frame's shade, its lower lip lit
    g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.85f), 0.0f, glass.getY(), Colours::transparentBlack, 0.0f, glass.getY() + 8.0f, false));
    g.fillRoundedRectangle(glass.withHeight(8.0f), 2.5f);
    g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.6f), glass.getX(), 0.0f, Colours::transparentBlack, glass.getX() + 6.0f, 0.0f, false));
    g.fillRect(glass.withWidth(6.0f).reduced(0.0f, 2.5f));
    g.setGradientFill(ColourGradient(Colour(0x00474b43), glass.getX(), 0.0f, Colour(0xcc474b43), glass.getCentreX(), 0.0f, true));
    g.fillRect(glass.withTop(glass.getBottom() - 1.0f).reduced(3.0f, 0.0f));
}

void drawLcdSheen(Graphics &g, Rectangle<float> bezel)
{
    // one soft diagonal reflection on the glass, and its top edge catching the light
    const auto glass = lcdGlass(bezel);
    Graphics::ScopedSaveState s(g);
    Path clip;
    clip.addRoundedRectangle(glass, 2.5f);
    g.reduceClipRegion(clip);
    const float w = glass.getWidth(), x = glass.getX(), y = glass.getY(), b = glass.getBottom();
    Path band;
    band.startNewSubPath(x + w * 0.06f, y);
    band.lineTo(x + w * 0.34f, y);
    band.lineTo(x + w * 0.22f, b);
    band.lineTo(x - w * 0.06f, b);
    band.closeSubPath();
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.06f), x, y, Colours::white.withAlpha(0.01f), x + w * 0.3f, b, false));
    g.fillPath(band);
    g.setColour(Colours::white.withAlpha(0.07f));
    g.fillRect(glass.withHeight(1.0f).reduced(4.0f, 0.0f));
}

/* ------------------------------------------------------------------------------ the ribbon --- */
// Its cross-section, left to right: rim and band 15, the well's wall 15, the pad 56, the wall 14.5, a band 9.6, the light
// strip 13, a band 9.6 and the rim; the walls are 12 at the pad's ends.
Rectangle<float> ribbonPad(Rectangle<float> r) { return {r.getX() + 30.0f, r.getY() + 25.0f, 56.0f, r.getHeight() - 50.0f}; }
static Rectangle<float> ribbonStrip(Rectangle<float> r) { return {r.getX() + 110.0f, r.getY() + 25.0f, 13.0f, r.getHeight() - 50.0f}; }

void drawRibbon(Graphics &g, Rectangle<float> r, bool centre)
{
    const float rad = 9.6f;
    softShadow(g, r, rad, 9.0f, 0.6f);
    g.setGradientFill(ColourGradient(Colour(0xff1c1d22), r.getX(), r.getY(), Colour(0xff0a0a0c), r.getRight(), r.getY() + r.getWidth() * 2.5f, false));
    g.fillRoundedRectangle(r, rad);
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.45f), r.getX(), r.getY(), Colours::white.withAlpha(0.03f), r.getRight(), r.getY() + 160.0f, false));
    g.drawRoundedRectangle(r.reduced(0.6f), rad - 0.5f, 1.0f);
    g.setColour(Colours::black.withAlpha(0.7f));
    g.drawRoundedRectangle(r, rad, 0.7f);
    // the well round the pad: its walls slope down to it, the near ones (top, left) in shade, the far ones lit
    const auto pad = ribbonPad(r);
    const Rectangle<float> well(r.getX() + 15.0f, r.getY() + 13.0f, 85.5f, r.getHeight() - 26.0f);
    const auto wall = [&g](Point<float> a, Point<float> b, Point<float> c, Point<float> d, Colour c0, Colour c1, Point<float> p0, Point<float> p1) {
        Path p;
        p.addQuadrilateral(a.x, a.y, b.x, b.y, c.x, c.y, d.x, d.y);
        g.setGradientFill(ColourGradient(c0, p0, c1, p1, false));
        g.fillPath(p);
    };
    wall(well.getTopLeft(), well.getTopRight(), pad.getTopRight(), pad.getTopLeft(), Colour(0xff040405), Colour(0xff0a0a0c), well.getTopLeft(),
         pad.getTopLeft());
    wall(well.getTopLeft(), pad.getTopLeft(), pad.getBottomLeft(), well.getBottomLeft(), Colour(0xff050506), Colour(0xff0c0d0f), well.getTopLeft(),
         pad.getTopLeft());
    wall(pad.getBottomLeft(), pad.getBottomRight(), well.getBottomRight(), well.getBottomLeft(), Colour(0xff1c1e23), Colour(0xff2c2f35), pad.getBottomLeft(),
         well.getBottomLeft());
    wall(pad.getTopRight(), well.getTopRight(), well.getBottomRight(), pad.getBottomRight(), Colour(0xff141518), Colour(0xff202226), pad.getTopRight(),
         well.getTopRight());
    // the pad: sandblasted, a soft reflection toward the light, a shadow under its top edge
    g.setColour(Colour(0xff27292f));
    g.fillRect(pad);
    fillTexture(g, pad, TX_SAND);
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.1f), pad.getX(), pad.getY(), Colours::transparentWhite, pad.getRight(), pad.getY() + 180.0f, false));
    g.fillRect(pad);
    g.setGradientFill(ColourGradient(Colours::transparentBlack, 0.0f, pad.getY(), Colours::black.withAlpha(0.3f), 0.0f, pad.getBottom(), false));
    g.fillRect(pad);
    g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.5f), 0.0f, pad.getY(), Colours::transparentBlack, 0.0f, pad.getY() + 7.0f, false));
    g.fillRect(pad.withHeight(7.0f));
    g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.35f), pad.getX(), 0.0f, Colours::transparentBlack, pad.getX() + 4.0f, 0.0f, false));
    g.fillRect(pad.withWidth(4.0f));
    // the light strip: a glossy dark channel, a specular streak down its left side, a clear dot at its top
    const auto strip = ribbonStrip(r);
    g.setColour(Colour(0xff040405));
    g.fillRoundedRectangle(strip.expanded(1.3f), 7.8f);
    g.setColour(col::stripOff);
    g.fillRoundedRectangle(strip, 6.5f);
    g.setColour(Colours::white.withAlpha(0.18f));
    g.fillRoundedRectangle(Rectangle<float>(strip.getX() + 2.4f, strip.getY() + 7.0f, 1.6f, strip.getHeight() - 14.0f), 0.8f);
    const Point<float> dot(strip.getCentreX(), r.getY() + 14.0f);
    g.setColour(Colour(0xff050506));
    g.fillEllipse(circle(dot, 3.6f));
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.75f), dot.x - 1.0f, dot.y - 1.2f, Colours::white.withAlpha(0.05f), dot.x + 2.5f, dot.y + 2.5f, true));
    g.fillEllipse(circle(dot, 2.9f));
    if (!centre)
        return;
    // the pitch ribbon's middle: a tick on the band each side of the well
    for (auto x : {Range<float>(r.getX() + 4.0f, r.getX() + 12.0f), Range<float>(well.getRight() + 1.8f, strip.getX() - 1.8f)})
        drawRule(g, {{x.getStart(), pad.getCentreY()}, {x.getEnd(), pad.getCentreY()}});
}

void drawRibbonLight(Graphics &g, Rectangle<float> r, float a, float b, bool emissiveOnly)
{
    // the strip lit from a to the held point b and fading past it: its light on the channel's rim, the strip, a hotter
    // left third and a pale core line
    if (std::abs(b - a) < 0.004f)
        return;
    const auto s = ribbonStrip(r);
    const float ya = s.getBottom() - jlimit(0.0f, 1.0f, a) * s.getHeight(), yb = s.getBottom() - jlimit(0.0f, 1.0f, b) * s.getHeight();
    if (emissiveOnly) {
        const auto core = Rectangle<float>::leftTopRightBottom(s.getX(), jmin(ya, yb), s.getRight(), jmax(ya, yb));
        g.setColour(Colour(0xFFFF5A12));
        g.fillRect(core);
        g.setColour(Colour(0xFFFFF0E0));
        g.fillRect(core.withX(s.getX() + 2.8f).withWidth(1.6f));
        return;
    }
    const float end = yb + (yb < ya ? -40.0f : 40.0f);
    const auto span = Rectangle<float>::leftTopRightBottom(s.getX(), jmin(ya, end), s.getRight(), jmax(ya, end));
    const auto along = [ya, yb, end](Colour c) {
        ColourGradient gr(c, 0.0f, ya, c.withAlpha(0.0f), 0.0f, end, false);
        gr.addColour((double)(std::abs(yb - ya) / std::abs(end - ya)), c);
        return gr;
    };
    Graphics::ScopedSaveState st(g);
    Path channel, lit;
    channel.addRoundedRectangle(s.expanded(1.5f), 7.5f);
    lit.addRoundedRectangle(s, 6.5f);
    g.reduceClipRegion(channel);
    g.setGradientFill(along(col::strip.withAlpha(0.35f)));
    g.fillRect(span.expanded(1.5f, 0.0f));
    g.reduceClipRegion(lit);
    g.setGradientFill(along(col::strip));
    g.fillRect(span);
    g.setGradientFill(along(col::stripHot));
    g.fillRect(span.withX(s.getX() + 1.5f).withWidth(s.getWidth() * 0.4f));
    g.setGradientFill(along(col::keyPeach.withAlpha(0.7f)));
    g.fillRect(span.withX(s.getX() + 2.8f).withWidth(1.6f));
}

/* ------------------------------------------------------------------------------- the icons --- */
void drawWaveIcon(Graphics &g, Rectangle<float> r, int shape)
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
        const float w = (x1 - x0) * (shape == IC_SQUARE ? 0.5f : 0.2f) * 0.5f;
        p.startNewSubPath(x0, y1);
        p.lineTo(x0, y0);
        p.lineTo(x0 + w, y0);
        p.lineTo(x0 + w, y1);
        p.lineTo(xm, y1);
        p.lineTo(xm, y0);
        p.lineTo(xm + w, y0);
        p.lineTo(xm + w, y1);
        p.lineTo(x1, y1);
        break;
    }
    default: {                                  // noise: seven thin bars, tallest in the middle
        static const float H[7] = {0.35f, 0.62f, 0.85f, 1.0f, 0.85f, 0.62f, 0.35f};
        for (int i = 0; i < 7; i++) {
            const float x = x0 + (x1 - x0) * ((float)i + 0.5f) / 7.0f, h = H[i] * (y1 - y0) * 0.5f;
            p.startNewSubPath(x, ym - h);
            p.lineTo(x, ym + h);
        }
        drawLines(g, p, dim::thin);
        return;
    }
    }
    g.setColour(col::legend);
    g.strokePath(p, PathStrokeType(dim::thin, PathStrokeType::mitered, PathStrokeType::square));
}

void drawEnvelope(Graphics &g, Rectangle<float> r, bool inverted)
{
    static const float X[5] = {0.0f, 0.2f, 0.42f, 0.72f, 1.0f}, Y[5] = {1.0f, 0.0f, 0.46f, 0.46f, 1.0f};
    Path p;
    for (int i = 0; i < 5; i++) {
        const Point<float> q(r.getX() + X[i] * r.getWidth(), inverted ? r.getBottom() - Y[i] * r.getHeight() : r.getY() + Y[i] * r.getHeight());
        i == 0 ? p.startNewSubPath(q) : p.lineTo(q);
    }
    g.setColour(col::legend);
    g.strokePath(p, PathStrokeType(dim::line, PathStrokeType::mitered, PathStrokeType::butt));
}

void drawKeyboardDeck(Graphics &g, Rectangle<float> deck, Rectangle<float> pitchSlot, Rectangle<float> modSlot,
                      Rectangle<float> kbWell)
{
    // Satin-black Jupiter-8 lower deck matching the upper JP-08 metal finish
    g.setGradientFill(ColourGradient(col::face.brighter(0.05f), deck.getX(), deck.getY(), Colour(0xff08080a), deck.getX(), deck.getBottom(), false));
    g.fillRect(deck);
    fillTexture(g, deck, TX_FACE);

    // Subtle recessed seam under the upper JP-08 front lip
    g.setColour(Colours::black.withAlpha(0.75f));
    g.fillRect(deck.withHeight(3.0f));
    g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.5f), 0.0f, deck.getY() + 3.0f, Colours::transparentBlack, 0.0f, deck.getY() + 14.0f, false));
    g.fillRect(deck.withTrimmedTop(3.0f).withHeight(11.0f));

    // Side edges & lower chassis bezel lip
    g.setColour(Colours::white.withAlpha(0.11f));
    g.fillRect(deck.withWidth(1.4f));
    g.setColour(Colours::black.withAlpha(0.55f));
    g.fillRect(deck.withTrimmedLeft(deck.getWidth() - 1.6f));
    g.setColour(Colours::white.withAlpha(0.18f));
    g.fillRect(deck.withTop(deck.getBottom() - 2.0f).withHeight(1.2f));
    g.setColour(Colours::black.withAlpha(0.75f));
    g.fillRect(deck.withTop(deck.getBottom() - 0.8f));

    // Jupiter-8 left-hand performance bay with signature orange dual-stripe header bar
    drawHeader(g, {88.0f, deck.getY() + 14.0f, 236.0f, dim::band}, "BENDER / MOD");

    // Crisp white Jupiter-8 tick ladders beside each wheel slot
    auto drawWheelTicks = [&](Rectangle<float> s, bool centerMark) {
        const float topY = s.getY() + 16.0f, botY = s.getBottom() - 16.0f;
        for (int i = 0; i < 7; i++) {
            const float y = topY + (botY - topY) * (float)i / 6.0f;
            const bool mid = centerMark && i == 3;
            const float len = mid ? 14.0f : 8.5f;
            drawRule(g, {{s.getX() - 4.0f - len, y}, {s.getX() - 4.0f, y}}, mid ? dim::line : dim::thin);
            drawRule(g, {{s.getRight() + 4.0f, y}, {s.getRight() + 4.0f + len, y}}, mid ? dim::line : dim::thin);
        }
    };
    drawWheelTicks(pitchSlot, true);
    drawWheelTicks(modSlot, false);

    // Crisp Archivo legends below each wheel
    const float labelY = pitchSlot.getBottom() + 13.0f;
    drawText(g, "PITCH", pitchSlot.getCentreX(), labelY);
    drawText(g, "MOD", modSlot.getCentreX(), labelY);

    // Deep recessed keybed bezel
    const auto kbFrame = kbWell.expanded(3.5f);
    g.setColour(Colour(0xff040406));
    g.fillRoundedRectangle(kbFrame, 4.0f);
    g.setColour(Colours::white.withAlpha(0.13f));
    g.fillRect(kbFrame.getX() + 3.0f, kbFrame.getBottom() - 1.2f, kbFrame.getWidth() - 6.0f, 1.2f);
}

void drawJp08Wheel(Graphics &g, Rectangle<float> slot, float value, bool isPitch, bool dragging)
{
    const float v = jlimit(0.0f, 1.0f, value);
    const auto outer = slot.expanded(3.5f);

    // Recessed satin-black bevel matching amui::drawSlot lighting
    g.setColour(Colours::white.withAlpha(0.10f));
    g.fillRoundedRectangle(outer.translated(0.8f, 1.2f), 5.0f);
    g.setColour(Colour(0xff040406));
    g.fillRoundedRectangle(outer, 5.0f);
    g.setColour(Colour(0xff020203));
    g.fillRoundedRectangle(slot, 3.8f);

    {
        Graphics::ScopedSaveState ss(g);
        Path clip;
        clip.addRoundedRectangle(slot.reduced(1.0f), 3.2f);
        g.reduceClipRegion(clip);

        const auto drum = slot.reduced(4.5f, 3.0f);
        ColourGradient vert(Colour(0xff0c0d10), drum.getX(), drum.getY(), Colour(0xff0a0b0e), drum.getX(), drum.getBottom(), false);
        vert.addColour(0.24, Colour(0xff25272e));
        vert.addColour(0.48, Colour(0xff3a3d46));
        vert.addColour(0.74, Colour(0xff1e2026));
        g.setGradientFill(vert);
        g.fillRoundedRectangle(drum, 3.0f);

        ColourGradient horiz(Colours::white.withAlpha(0.11f), drum.getX(), drum.getCentreY(),
                             Colours::black.withAlpha(0.45f), drum.getRight(), drum.getCentreY(), false);
        horiz.addColour(0.24, Colours::white.withAlpha(0.02f));
        horiz.addColour(0.76, Colours::black.withAlpha(0.16f));
        g.setGradientFill(horiz);
        g.fillRoundedRectangle(drum, 3.0f);

        // Roland-style machined horizontal traction ribs rotating smoothly with wheel throw
        const float travelAngle = (v - 0.5f) * 1.15f;
        for (int i = -13; i <= 13; i++) {
            const float a = (float)i * 0.11f - travelAngle;
            if (std::abs(a) > 1.4f)
                continue;
            const float ry = drum.getCentreY() + std::sin(a) * drum.getHeight() * 0.48f;
            const float cosA = std::cos(a);
            g.setColour(Colours::black.withAlpha(0.48f * cosA));
            g.fillRect(drum.getX() + 1.5f, ry, drum.getWidth() - 3.0f, 1.3f);
            g.setColour(Colours::white.withAlpha(0.09f * cosA));
            g.fillRect(drum.getX() + 1.5f, ry + 1.3f, drum.getWidth() - 3.0f, 0.9f);
        }

        // Concave thumb scoop with glowing Jupiter-8 amber-orange light-pipe index bar
        const float pipeY = drum.getBottom() - drum.getHeight() * (0.16f + 0.68f * v);
        const auto scoop = Rectangle<float>(drum.getWidth() - 2.0f, 16.0f).withCentre({drum.getCentreX(), pipeY});
        ColourGradient sGrad(Colour(0xff070709), scoop.getX(), scoop.getY(), Colour(0xff42454e), scoop.getX(), scoop.getBottom(), false);
        sGrad.addColour(0.45, Colour(0xff131418));
        g.setGradientFill(sGrad);
        g.fillRoundedRectangle(scoop, 3.0f);

        const float litStrength = dragging ? 1.0f : (isPitch ? 0.85f : 0.72f + 0.28f * v);
        g.setGradientFill(ColourGradient(col::pipe.withAlpha(0.55f * litStrength), drum.getCentreX(), pipeY,
                                         col::pipeHalo.withAlpha(0.0f), drum.getCentreX(), pipeY + 14.0f, true));
        g.fillEllipse(Rectangle<float>(drum.getWidth() * 1.1f, 22.0f).withCentre({drum.getCentreX(), pipeY}));

        const auto bar = Rectangle<float>(drum.getWidth() - 7.0f, 4.4f).withCentre({drum.getCentreX(), pipeY});
        g.setColour(col::pipeRim);
        g.fillRoundedRectangle(bar.expanded(0.8f), 2.2f);
        g.setColour(col::pipe);
        g.fillRoundedRectangle(bar, 1.6f);
        g.setColour(col::pipeCore.withAlpha(0.95f * litStrength));
        g.fillRoundedRectangle(bar.reduced(2.0f, 1.1f), 1.0f);

        // Deep recessed top/bottom cylindrical shadow
        g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.84f), 0.0f, slot.getY(), Colours::transparentBlack, 0.0f, slot.getY() + 26.0f, false));
        g.fillRect(slot.withHeight(26.0f));
        g.setGradientFill(ColourGradient(Colours::transparentBlack, 0.0f, slot.getBottom() - 26.0f, Colours::black.withAlpha(0.86f), 0.0f, slot.getBottom(), false));
        g.fillRect(slot.withTop(slot.getBottom() - 26.0f));
    }
}
} // namespace amui
