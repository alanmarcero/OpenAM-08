/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), AM-08 changes Alan Marcero */
#include "PluginEditor.h"
#include "PanelDialog.h"
#include "PatchFolderIO.h"
#include "WindowSize.h"

using namespace amui;
using namespace am;
using Panel = Am08Panel;

namespace
{
constexpr double SHOW_FOR = 1.6;                       // seconds the LCD shows a touched control
constexpr int BLOOM_REACH = 32;                        // how far a lamp's glow reaches, in panel units (down to 0.4x)
constexpr float EAR = 48.0f, LEFT = 88.0f, RIGHT = 1832.0f, CONTROLS = 428.0f;   // the rack ears; the print's edges; row 3's control field
// Rows 1 and 2 used to start at CONTROLS, beside the C1 and C2 ribbons. They span the print, and their controls grow with it.
constexpr float FIELD = (RIGHT - LEFT) / (RIGHT - CONTROLS);
float ux(float x) { return LEFT + (x - CONTROLS) * FIELD; }
float grow(int row) { return row < 2 ? FIELD : 1.0f; }
constexpr float ROW[3] = {98.0f, 268.0f, 438.0f};      // the rows' header bands
// down from a band's top: the names' capital tops and the centre line (row 3 has no sliders: its knobs sit lower, clear
// of their names); up from the centre line: a switch title's capital top
constexpr float NAME = 30.4f, MID[3] = {99.0f, 99.0f, 108.0f}, TITLE = 50.6f;
constexpr float PITCH = 14.9f;                         // two lines of legends: 1.55 capitals apart
constexpr float TRAVEL = 6.0f * dim::rung;             // a cap's light pipe runs from the ladder's bottom line to its top
// the key block: its rules, its lines' capital tops (group names, key names, hints), its keys' tops
constexpr float BLOCK_TOP = 612.0f, BLOCK_BOTTOM = 770.0f, GROUP = 624.0f, NUMBER = 645.0f, HINT = 723.0f, KEYS = 663.0f, SOFT = 738.0f;
constexpr float UPPER_H = 800.0f;
const juce::Rectangle<float> PITCH_SLOT{120.0f, 854.0f, 52.0f, 162.0f}, MOD_SLOT{240.0f, 854.0f, 52.0f, 162.0f};
const juce::Rectangle<float> KB_WELL{356.0f, 816.0f, 1492.0f, 232.0f};
const std::vector<float> POT{-150.0f, 0.0f, 150.0f};   // a pot's dots: its ends and its middle

// a mark at angle a on a knob's scale: its edge that faces the knob on the ring r
juce::Point<float> markAt(juce::Point<float> c, float a, float r, float w, float h)
{
    return c.getPointOnCircumference(r + std::abs(std::sin(a)) * w * 0.5f + std::abs(std::cos(a)) * h * 0.5f, a);
}
juce::Rectangle<int> knobBounds(juce::Point<float> c, float scale = 1.0f)
{
    return juce::Rectangle<float>(2.0f * dim::knobPaint * scale, 2.0f * dim::knobPaint * scale).withCentre(c).getSmallestIntegerContainer();
}
float legendWidth(const juce::String &s) { return textWidth(font(Face::legend, dim::legend), s); }
bool isMenuTrigger(const juce::MouseEvent &e) { return e.mods.isPopupMenu() || e.mods.isAltDown(); }
bool isSecondaryReleaseWhileLeftHeld(const juce::MouseEvent &e) noexcept
{
    return e.mods.isRightButtonDown() && !e.mods.isLeftButtonDown();
}

// ------------------------------------------------------------------------- a parameter's control ---
// Every part paints in panel units (setOrigin), so it snaps to the same pixels as the background.
class Control : public juce::Component, public Panel::Live
{
public:
    Control(Panel &pn, int patchParam, int fixedParam) : panel(pn), patch(patchParam), fixed(fixedParam)
    {
        if (auto *q = param()) {
            setComponentID(q->paramID);
            setTitle(q->getName(64));
            setDescription("Control: " + q->getName(64));
        }
    }
    ~Control() override
    {
        if (gestureParam != nullptr)
            gestureParam->endChangeGesture();
    }
    int index() const { return patch >= 0 ? partParam(panel.proc.editPart.load(), patch) : fixed; }
    juce::RangedAudioParameter *param() const { return panel.proc.param(index()); }
    const ParamDef &def() const { return paramDef(index()); }
    int get() const { return panel.proc.value(index()); }
    void set(int v)
    {
        auto *q = param();
        if (q == nullptr || panel.proc.midiCc.isLocked(q->paramID))
            return;
        q->setValueNotifyingHost(q->convertTo0to1((float)juce::jlimit(def().lo, def().hi, v)));
        panel.touch(index());
        poll();
    }
    float pos() const { return def().hi > def().lo ? (float)(get() - def().lo) / (float)(def().hi - def().lo) : 0.0f; }
    void poll() override
    {
        const int v = get(), i = index();
        if (i != shownIndex) {
            if (auto *q = param()) {
                setComponentID(q->paramID);
                setTitle(q->getName(64));
                setDescription("Control: " + q->getName(64));
            }
        }
        if (v == shown && i == shownIndex)
            return;
        shown = v;
        shownIndex = i;
        repaint();
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        right = isMenuTrigger(e);
        auto *q = param();
        if (right) {
            if (q != nullptr)
                panel.proc.midiCc.showMenu(q->paramID, *this);
            return;
        }
        if (q == nullptr || panel.proc.midiCc.isLocked(q->paramID))
            return;
        if (gestureParam != nullptr)
            gestureParam->endChangeGesture();
        gestureParam = q;
        gestureParam->beginChangeGesture();
        startY = e.position.y;
        startV = get();
        press(e);
        panel.touch(index());
        repaint();
    }
    void mouseDrag(const juce::MouseEvent &e) override
    {
        if (gestureParam != nullptr && !right && !isMenuTrigger(e))
            drag(e, startY - e.position.y);
    }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (isSecondaryReleaseWhileLeftHeld(e))
            return;
        if (gestureParam != nullptr) {
            auto *q = gestureParam;
            gestureParam = nullptr;
            q->endChangeGesture();
            panel.proc.recordUndoCheckpoint(q->getName(32));
        }
        right = false;
        repaint();
    }
    void mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w) override
    {
        auto *q = param();
        if (!panel.proc.extendedSettings().scrollWheelEnabled || q == nullptr || panel.proc.midiCc.isLocked(q->paramID))
            return;
        if (std::abs(w.deltaY) < 1e-6f)
            return;
        const int d = w.deltaY > 0 ? 1 : -1;
        const int span = def().hi - def().lo;
        q->beginChangeGesture();
        set(get() + d * (span > 32 && !e.mods.isShiftDown() ? 4 : 1));
        q->endChangeGesture();
        panel.proc.recordUndoCheckpoint(q->getName(32));
        panel.touch(index());
    }
    void mouseDoubleClick(const juce::MouseEvent &e) override
    {
        auto *q = param();
        if (isMenuTrigger(e) || q == nullptr || panel.proc.midiCc.isLocked(q->paramID))
            return;
        if (gestureParam != nullptr && gestureParam != q) {
            gestureParam->endChangeGesture();
            gestureParam = nullptr;
        }
        if (gestureParam == nullptr)
            q->beginChangeGesture();
        gestureParam = nullptr;
        q->setValueNotifyingHost(q->getDefaultValue());
        q->endChangeGesture();
        panel.proc.recordUndoCheckpoint(q->getName(32));
        panel.touch(index());
    }

protected:
    virtual void press(const juce::MouseEvent &) {}
    // dy: the upward mouse travel since the press.
    virtual void drag(const juce::MouseEvent &e, float dy) = 0;

    Panel &panel;
    juce::RangedAudioParameter *gestureParam = nullptr;
    int patch, fixed, shown = std::numeric_limits<int>::min(), shownIndex = -1, startV = 0;
    float startY = 0.0f;
    bool right = false;
};

// -------------------------------------------------------------------------------- a fader ---
// Its bounds are its slot.
class Fader : public Control
{
public:
    Fader(Panel &pn, int patchParam, int fixedParam, float scale = 1.0f) : Control(pn, patchParam, fixedParam), capScale(scale) {}
    void paint(juce::Graphics &g) override
    {
        g.setOrigin(-getPosition());
        drawSliderCap(g, getBounds().toFloat().getCentre().translated(0.0f, TRAVEL * (0.5f - pos())), isMouseButtonDown(), capScale);
    }
    float capScale;

private:
    void drag(const juce::MouseEvent &e, float dy) override
    {
        // With shift, one pixel of drag moves less than one step in the 0.75 window.
        set(startV + (int)std::lround(dy / (TRAVEL * (e.mods.isShiftDown() ? 9.0f : 1.0f)) * (float)(def().hi - def().lo)));
    }
};

// --------------------------------------------------------------------------------- a knob ---
// steps: 0 for a pot, else the switch positions. The pointer turns from a0 to a1 (radians).
class Knob : public Control
{
public:
    Knob(Panel &pn, int patchParam, int fixedParam, int steps, juce::Point<float> centre, float from, float to, float scale = 1.0f)
        : Control(pn, patchParam, fixedParam), n(steps), c(centre), a0(from), a1(to), knobScale(scale)
    {
        setBounds(knobBounds(c, knobScale));
    }
    void paint(juce::Graphics &g) override
    {
        g.setOrigin(-getPosition());
        drawKnob(g, c, knobScale);
        drawKnobPointer(g, c, a0 + (a1 - a0) * pos(), isMouseButtonDown(), knobScale);
    }
    bool hitTest(int x, int y) override
    {
        return getPosition().toFloat().translated((float)x, (float)y).getDistanceFrom(c) < dim::knob * 0.5f * knobScale;
    }

private:
    void drag(const juce::MouseEvent &e, float dy) override
    {
        const int span = def().hi - def().lo;
        const float perStep = n > 0 ? 34.0f : 220.0f / (float)juce::jmax(1, span);
        set(startV + (int)std::lround(dy / (perStep * (e.mods.isShiftDown() ? 4.0f : 1.0f))));
    }
    int n;
    juce::Point<float> c;
    float a0, a1, knobScale;
};

// ------------------------------------------------------------------------ a slide switch ---
class Slide : public Control
{
public:
    Slide(Panel &pn, int patchParam, int fixedParam, juce::Point<float> centre, float scale = 1.0f) : Control(pn, patchParam, fixedParam)
    {
        bezel = switchBezel(centre, count(), scale);
        setBounds(bezel.getSmallestIntegerContainer());
    }
    void paint(juce::Graphics &g) override
    {
        g.setOrigin(-getPosition());
        drawSwitchLever(g, bezel, switchStop(bezel, count(), get() - def().lo));
    }
    juce::Rectangle<float> bezel;

private:
    int count() const { return def().hi - def().lo + 1; }
    void press(const juce::MouseEvent &e) override
    {
        set(get() + (e.position.y + (float)getY() < switchStop(bezel, count(), get() - def().lo) ? 1 : -1));
    }
    void drag(const juce::MouseEvent &e, float) override
    {
        // the stop nearest the mouse
        const int n = count();
        const float s0 = switchStop(bezel, n, 0), pitch = s0 - switchStop(bezel, n, 1);
        set(def().lo + juce::jlimit(0, n - 1, (int)std::lround((s0 - e.position.y - (float)getY()) / pitch)));
    }
};

// ------------------------------------------------------------------------------ VOLUME ---
class Volume : public juce::Component, public Panel::Live
{
public:
    Volume(Panel &pn, juce::Point<float> centre) : panel(pn), q(pn.proc.apvts.getParameter("volume")), c(centre)
    {
        setComponentID("volume");
        setDescription("Master output volume");
        setBounds(knobBounds(c));
    }
    ~Volume() override
    {
        if (gestureOpen && q != nullptr)
            q->endChangeGesture();
    }
    void paint(juce::Graphics &g) override
    {
        g.setOrigin(-getPosition());
        drawKnob(g, c);
        const float pos = effectiveNorm();
        drawKnobPointer(g, c, juce::degreesToRadians(-150.0f + 300.0f * pos), dragging);
    }
    bool hitTest(int x, int y) override { return getPosition().toFloat().translated((float)x, (float)y).getDistanceFrom(c) < dim::knob * 0.5f; }
    void poll() override
    {
        const float pos = effectiveNorm();
        if (std::abs(pos - shown) < 1e-5f)
            return;
        shown = pos;
        repaint();
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        if (isMenuTrigger(e)) {
            panel.proc.midiCc.showMenu(q->paramID, *this);
            return;
        }
        if (q == nullptr || panel.proc.midiCc.isLocked(q->paramID))
            return;
        start = effectiveNorm();
        dragging = true;
        gestureOpen = true;
        q->beginChangeGesture();
        q->setValueNotifyingHost(start);
        repaint();
    }
    void mouseDrag(const juce::MouseEvent &e) override
    {
        if (!dragging || isMenuTrigger(e))
            return;
        const float span = e.mods.isShiftDown() ? 880.0f : 220.0f;
        q->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, start - (float)e.getDistanceFromDragStartY() / span));
        poll();
    }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (isSecondaryReleaseWhileLeftHeld(e))
            return;
        dragging = false;
        if (gestureOpen) {
            gestureOpen = false;
            q->endChangeGesture();
            panel.proc.recordUndoCheckpoint(q->getName(32));
        }
        repaint();
    }
    void mouseDoubleClick(const juce::MouseEvent &e) override
    {
        if (isMenuTrigger(e) || q == nullptr || panel.proc.midiCc.isLocked(q->paramID))
            return;
        dragging = false;
        if (!gestureOpen)
            q->beginChangeGesture();
        q->setValueNotifyingHost(q->getDefaultValue());
        gestureOpen = false;
        q->endChangeGesture();
        panel.proc.recordUndoCheckpoint(q->getName(32));
        poll();
        repaint();
    }
    void mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w) override
    {
        if (!panel.proc.extendedSettings().scrollWheelEnabled || dragging || q == nullptr || panel.proc.midiCc.isLocked(q->paramID))
            return;
        const float step = e.mods.isShiftDown() ? 0.01f : 0.05f;
        q->beginChangeGesture();
        q->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, effectiveNorm() + w.deltaY * step));
        q->endChangeGesture();
        panel.proc.recordUndoCheckpoint(q->getName(32));
        poll();
    }

private:
    float effectiveNorm() const noexcept { return q->convertTo0to1(panel.proc.midiCc.valueFor(q->paramID)); }
    Panel &panel;
    juce::RangedAudioParameter *q;
    juce::Point<float> c;
    float shown = -1.0f, start = 0.0f;
    bool dragging = false, gestureOpen = false;
};

// --------------------------------------------------------------------------------- a key ---
// Held, the key repeats onDown (repeats) or runs onHold once.
// onUp gets whether onHold ran. Its bounds take in its light; only its face takes the mouse.
class Key : public juce::Component, public Panel::Live, private juce::Timer
{
public:
    Key(juce::Rectangle<float> keyFace, std::function<void(bool)> down, std::function<bool()> lit)
        : onDown(std::move(down)), face(keyFace), isLit(std::move(lit))
    {
        setBounds(face.expanded(dim::keyGlow).getSmallestIntegerContainer());
    }
    ~Key() override { stopTimer(); }
    std::function<void(bool)> onDown;
    std::function<void()> onHold;
    std::function<void(bool)> onUp;
    std::function<void(juce::Component &)> onMenu;   // a right click: the MIDI CC menu of the parameter it switches
    std::function<bool()> isLocked;
    bool repeats = false;
    void paint(juce::Graphics &g) override
    {
        g.setOrigin(-getPosition());
        drawKey(g, face, shownLit, isMouseButtonDown(), isMouseOver());
    }
    bool hitTest(int x, int y) override { return face.contains(getPosition().toFloat().translated((float)x, (float)y)); }
    void poll() override
    {
        const bool l = isLit && isLit();
        if (l != shownLit) {
            shownLit = l;
            repaint();
        }
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        right = isMenuTrigger(e);
        if (right) {
            if (onMenu)
                onMenu(*this);
            return;
        }
        if (isLocked && isLocked())
            return;
        activeDown = true;
        held = false;
        if (onDown)
            onDown(e.mods.isShiftDown());
        if (repeats || onHold != nullptr)
            startTimer(repeats ? 420 : 800);
        repaint();
    }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (isSecondaryReleaseWhileLeftHeld(e))
            return;
        stopTimer();
        if (onUp && activeDown && !right)
            onUp(held);
        activeDown = false;
        right = false;
        repaint();
    }
    void mouseEnter(const juce::MouseEvent &) override { repaint(); }
    void mouseExit(const juce::MouseEvent &) override { repaint(); }

private:
    void timerCallback() override
    {
        if (!isMouseButtonDown()) {
            stopTimer();
            return;
        }
        if (!repeats) {
            stopTimer();
            held = true;
            if (onHold)
                onHold();
            return;
        }
        startTimer(110);
        if (onDown)
            onDown(false);
    }
    juce::Rectangle<float> face;
    std::function<bool()> isLit;
    bool shownLit = false, held = false, right = false, activeDown = false;
};

// a lamp the panel blooms. The pass paints only this core; the part itself stays in paint().
struct EmissivePainter {
    // snapScale: the pixel scale of paint(). The bloom image is half size, so g's own scale is smaller.
    virtual void paintEmissive(juce::Graphics &g, float snapScale) const = 0;
    virtual ~EmissivePainter() = default;
};

// Jupiter-8 inspired pitch-bend (spring-return) and modulation wheels.
class Jp08Wheel : public juce::Component, public Panel::Live
{
public:
    Jp08Wheel(Panel &pn, juce::Rectangle<float> slotArea, bool pitchWheel)
        : panel(pn), slot(slotArea), isPitch(pitchWheel), value(pitchWheel ? 0.5f : 0.0f)
    {
        setBounds(slotArea.expanded(5.0f).getSmallestIntegerContainer());
        setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
    }
    ~Jp08Wheel() override { cancelDrag(); }
    void cancelDrag()
    {
        if (!dragging)
            return;
        dragging = false;
        if (isPitch) {
            setWheel(0.5f);
            return;
        }
        repaint();
    }
    void visibilityChanged() override
    {
        if (!isVisible())
            cancelDrag();
    }
    void paint(juce::Graphics &g) override
    {
        g.setOrigin(-getPosition());
        drawJp08Wheel(g, slot, value, isPitch, dragging);
    }
    void poll() override
    {
        if (dragging)
            return;
        const float liveVal = isPitch ? juce::jlimit(0.0f, 1.0f, 0.5f + 0.5f * panel.proc.pitchBendNow.load(std::memory_order_relaxed))
                                      : juce::jlimit(0.0f, 1.0f, panel.proc.modWheelNow.load(std::memory_order_relaxed));
        if (std::abs(liveVal - value) < 1e-4f)
            return;
        value = liveVal;
        repaint();
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        if (isMenuTrigger(e))
            return;
        dragging = true;
        startY = e.position.y;
        startV = value;
        repaint();
    }
    void mouseDrag(const juce::MouseEvent &e) override
    {
        if (!dragging)
            return;
        const float travel = slot.getHeight() * (e.mods.isShiftDown() ? 2.6f : 0.85f);
        setWheel(juce::jlimit(0.0f, 1.0f, startV + (startY - e.position.y) / juce::jmax(1.0f, travel)));
    }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (!dragging || isSecondaryReleaseWhileLeftHeld(e))
            return;
        cancelDrag();
    }
    void mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w) override
    {
        if (!panel.proc.extendedSettings().scrollWheelEnabled)
            return;
        if (isPitch || std::abs(w.deltaY) < 1e-6f)
            return;
        const float step = e.mods.isShiftDown() ? 0.01f : 0.05f;
        setWheel(juce::jlimit(0.0f, 1.0f, value + (w.deltaY > 0.0f ? step : -step)));
    }
    void mouseDoubleClick(const juce::MouseEvent &e) override
    {
        if (isMenuTrigger(e))
            return;
        setWheel(isPitch ? 0.5f : 0.0f);
    }

private:
    void setWheel(float next)
    {
        value = next;
        const double ts = juce::Time::getMillisecondCounterHiRes() * 0.001;
        if (isPitch) {
            const int raw = juce::jlimit(0, 16383, (int)std::lround(value * 16383.0f));
            panel.proc.pitchBendNow.store((float)(raw - 8192) / 8192.0f, std::memory_order_relaxed);
            panel.proc.uiMidi.addMessageToQueue(juce::MidiMessage::pitchWheel(1, raw).withTimeStamp(ts));
            repaint();
            return;
        }
        const int ccVal = juce::jlimit(0, 127, (int)std::lround(value * 127.0f));
        panel.proc.modWheelNow.store((float)ccVal / 127.0f, std::memory_order_relaxed);
        panel.proc.uiMidi.addMessageToQueue(juce::MidiMessage::controllerEvent(1, 1, ccVal).withTimeStamp(ts));
        repaint();
    }

    Panel &panel;
    juce::Rectangle<float> slot;
    bool isPitch = false, dragging = false;
    float value = 0.0f, startY = 0.0f, startV = 0.0f;
};

// 61-key Jupiter-8 keyboard (C2..C7, MIDI 36..96: 36 white, 25 black).
class Jp08Keyboard : public juce::Component, private juce::MidiKeyboardStateListener, private juce::AsyncUpdater
{
public:
    static constexpr int LOW_NOTE = 36, HIGH_NOTE = 96, NUM_WHITE = 36;

    Jp08Keyboard(juce::MidiKeyboardState &ks, juce::Rectangle<float> wellArea) : state(ks)
    {
        setBounds(wellArea.getSmallestIntegerContainer());
        state.addListener(this);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        setOpaque(true);
    }
    ~Jp08Keyboard() override
    {
        cancelPendingUpdate();
        cancelDrag();
        state.removeListener(this);
    }
    void cancelDrag()
    {
        leftDragging = false;
        if (mouseNote >= 0) {
            state.noteOff(1, mouseNote, 0.0f);
            mouseNote = -1;
            repaint();
        }
    }
    void visibilityChanged() override
    {
        if (!isVisible())
            cancelDrag();
    }
    void paint(juce::Graphics &g) override
    {
        using namespace juce;
        const float w = (float)getWidth(), h = (float)getHeight();
        g.fillAll(Colour(0xff050507));

        std::array<bool, 128> down{};
        for (int n = LOW_NOTE; n <= HIGH_NOTE; n++)
            down[(size_t)n] = state.isNoteOnForChannels(0xffff, n);

        // Pass 1: 61-key synth-action ivory-white keys
        for (int n = LOW_NOTE; n <= HIGH_NOTE; n++) {
            if (isBlack(n))
                continue;
            const auto r = keyRect(n);
            const bool pressed = down[(size_t)n], hover = hoverNote == n && !pressed;
            const auto k = r.withTrimmedLeft(0.65f).withTrimmedRight(0.65f).withTrimmedBottom(pressed ? 1.2f : 4.5f);
            const float lipH = pressed ? 5.5f : 10.5f;
            const auto face = k.withTrimmedBottom(lipH), lip = k.withTop(face.getBottom());

            ColourGradient grad(Colour(pressed ? 0xfffce0be : (hover ? 0xfffaf9f5 : 0xfff4f4ee)), face.getX(), face.getY(),
                                Colour(pressed ? 0xfff6c184 : (hover ? 0xffefeee6 : 0xffe6e6de)), face.getX(), face.getBottom(), false);
            grad.addColour(0.16, Colour(pressed ? 0xfff9d1a0 : 0xfffafaf5));
            g.setGradientFill(grad);
            g.fillRoundedRectangle(k, 2.4f);

            ColourGradient lipGrad(Colour(pressed ? 0xffe4781c : 0xffcacac2), lip.getX(), lip.getY(),
                                   Colour(pressed ? 0xff943606 : 0xff96968e), lip.getX(), lip.getBottom(), false);
            g.setGradientFill(lipGrad);
            g.fillRoundedRectangle(lip.expanded(0.0f, 0.5f), 2.0f);

            g.setColour(pressed ? col::keyHot.withAlpha(0.85f) : Colours::white.withAlpha(0.9f));
            g.drawHorizontalLine((int)face.getBottom(), face.getX() + 1.0f, face.getRight() - 1.0f);
            g.setColour(Colours::white.withAlpha(pressed ? 0.25f : 0.65f));
            g.drawVerticalLine((int)(k.getX() + 0.6f), k.getY() + 2.5f, face.getBottom() - 1.0f);

            if (pressed) {
                g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.28f), k.getX(), k.getCentreY(),
                                                 Colours::transparentBlack, k.getX() + 5.5f, k.getCentreY(), false));
                g.fillRect(k.withWidth(5.5f));
                g.setGradientFill(ColourGradient(Colours::transparentBlack, k.getRight() - 5.5f, k.getCentreY(),
                                                 Colours::black.withAlpha(0.22f), k.getRight(), k.getCentreY(), false));
                g.fillRect(k.withLeft(k.getRight() - 5.5f));
                g.setColour(col::orange);
                g.fillRoundedRectangle(face.getCentreX() - face.getWidth() * 0.26f, face.getBottom() - 6.5f, face.getWidth() * 0.52f, 2.8f, 1.3f);
            }
            if (n % 12 == 0) {
                g.setColour(pressed ? Colour(0xff7d2b05) : Colour(0xff7d8086));
                g.setFont(font(Face::legend, 10.0f));
                g.drawText("C" + String(n / 12 - 1), (int)face.getX(), (int)(face.getBottom() - 24.0f), (int)face.getWidth(), 13,
                           Justification::centred);
            }
        }

        // Jupiter-8 deep burgundy-orange felt strip & overhang shadow
        g.setColour(Colour(0xff5e180c));
        g.fillRect(0.0f, 0.0f, w, 5.0f);
        g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.70f), 0.0f, 3.0f, Colours::transparentBlack, 0.0f, 18.0f, false));
        g.fillRect(0.0f, 3.0f, w, 15.0f);

        // Pass 2: Sculpted glossy black sharps
        for (int n = LOW_NOTE; n <= HIGH_NOTE; n++) {
            if (!isBlack(n))
                continue;
            const auto r = keyRect(n);
            const bool pressed = down[(size_t)n], hover = hoverNote == n && !pressed;
            const float shX = pressed ? 1.5f : 3.5f, shY = pressed ? 2.2f : 5.2f;
            g.setColour(Colours::black.withAlpha(pressed ? 0.28f : 0.38f));
            g.fillRoundedRectangle(r.translated(shX, shY), 2.8f);

            const auto bk = pressed ? r.translated(0.0f, 2.0f) : r;
            g.setGradientFill(ColourGradient(Colour(0xff23252b), bk.getX(), bk.getY(), Colour(0xff08090c), bk.getX(), bk.getBottom(), false));
            g.fillRoundedRectangle(bk, 2.6f);

            const float rampH = pressed ? 9.0f : 13.5f;
            const auto ramp = bk.reduced(1.5f, 1.0f).removeFromBottom(rampH);
            g.setGradientFill(ColourGradient(Colour(pressed ? 0xffcc5e14 : 0xff464952), ramp.getX(), ramp.getY(),
                                             Colour(pressed ? 0xff5a2204 : 0xff101116), ramp.getX(), ramp.getBottom(), false));
            g.fillRoundedRectangle(ramp, 1.8f);

            const auto topCap = bk.reduced(2.4f, 0.0f).withTrimmedTop(1.2f).withTrimmedBottom(rampH + 0.6f);
            g.setGradientFill(ColourGradient(Colour(pressed ? 0xff4c2912 : (hover ? 0xff3b3e47 : 0xff2f323a)), topCap.getX(), topCap.getY(),
                                             Colour(pressed ? 0xff221006 : 0xff13151a), topCap.getX(), topCap.getBottom(), false));
            g.fillRoundedRectangle(topCap, 1.6f);

            g.setColour(Colours::white.withAlpha(pressed ? 0.22f : 0.16f));
            g.drawVerticalLine((int)(topCap.getX() + 0.6f), topCap.getY() + 2.0f, topCap.getBottom() - 2.0f);
            g.setColour(pressed ? col::pipe.withAlpha(0.92f) : Colours::white.withAlpha(0.28f));
            g.drawHorizontalLine((int)topCap.getBottom(), topCap.getX() + 1.2f, topCap.getRight() - 1.2f);
            if (pressed) {
                g.setColour(col::pipe);
                g.fillRoundedRectangle(topCap.getCentreX() - topCap.getWidth() * 0.28f, topCap.getBottom() - 6.5f, topCap.getWidth() * 0.56f, 2.4f, 1.0f);
            }
            g.setColour(Colours::black.withAlpha(0.8f));
            g.drawRoundedRectangle(bk, 2.6f, 0.9f);
        }
        g.setColour(Colours::black.withAlpha(0.65f));
        g.drawHorizontalLine((int)(h - 1.0f), 0.0f, w);
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        if (isMenuTrigger(e))
            return;
        leftDragging = true;
        const int n = hitNote(e.position);
        if (n < 0)
            return;
        mouseNote = n;
        state.noteOn(1, n, velocityAt(e.position.y, isBlack(n)));
        repaint();
    }
    void mouseDrag(const juce::MouseEvent &e) override
    {
        if (!leftDragging)
            return;
        const int n = hitNote(e.position);
        if (n == mouseNote)
            return;
        if (mouseNote >= 0)
            state.noteOff(1, mouseNote, 0.0f);
        mouseNote = n;
        if (mouseNote >= 0)
            state.noteOn(1, mouseNote, velocityAt(e.position.y, isBlack(mouseNote)));
        repaint();
    }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (!leftDragging || isSecondaryReleaseWhileLeftHeld(e))
            return;
        cancelDrag();
    }
    void mouseMove(const juce::MouseEvent &e) override
    {
        const int n = hitNote(e.position);
        if (n == hoverNote)
            return;
        hoverNote = n;
        repaint();
    }
    void mouseExit(const juce::MouseEvent &) override
    {
        if (hoverNote < 0)
            return;
        hoverNote = -1;
        repaint();
    }

private:
    static bool isBlack(int note)
    {
        const int pc = ((note % 12) + 12) % 12;
        return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
    }
    juce::Rectangle<float> keyRect(int note) const
    {
        const float whiteW = (float)getWidth() / (float)NUM_WHITE, h = (float)getHeight();
        const int rel = note - LOW_NOTE, oct = rel / 12, pc = rel % 12;
        static constexpr int WHITE_IN_OCT[12] = {0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6};
        const int wi = oct * 7 + WHITE_IN_OCT[pc];
        if (!isBlack(note))
            return {(float)wi * whiteW, 0.0f, whiteW, h};
        static constexpr float SHIFT[12] = {0.0f, -0.09f, 0.0f, 0.09f, 0.0f, 0.0f, -0.10f, 0.0f, 0.0f, 0.0f, 0.10f, 0.0f};
        const float bw = whiteW * 0.62f, bh = h * 0.61f, cx = ((float)wi + 1.0f + SHIFT[pc]) * whiteW;
        return {cx - bw * 0.5f, 0.0f, bw, bh};
    }
    int hitNote(juce::Point<float> p) const
    {
        if (!getLocalBounds().toFloat().contains(p))
            return -1;
        for (int n = LOW_NOTE; n <= HIGH_NOTE; n++)
            if (isBlack(n) && keyRect(n).contains(p))
                return n;
        for (int n = LOW_NOTE; n <= HIGH_NOTE; n++)
            if (!isBlack(n) && keyRect(n).contains(p))
                return n;
        return -1;
    }
    float velocityAt(float y, bool black) const
    {
        const float maxH = black ? (float)getHeight() * 0.61f : (float)getHeight();
        return juce::jlimit(0.45f, 0.98f, 0.45f + 0.52f * juce::jlimit(0.0f, 1.0f, y / juce::jmax(1.0f, maxH)));
    }
    void handleNoteOn(juce::MidiKeyboardState *, int, int, float) override { triggerAsyncUpdate(); }
    void handleNoteOff(juce::MidiKeyboardState *, int, int, float) override { triggerAsyncUpdate(); }
    void handleAsyncUpdate() override { repaint(); }

    juce::MidiKeyboardState &state;
    int mouseNote = -1, hoverNote = -1;
    bool leftDragging = false;
};

// -------------------------------------------------------------------------------- an LED ---
class Led : public juce::Component, public Panel::Live, public EmissivePainter
{
public:
    Led(juce::Point<float> centre, std::function<float()> l) : c(centre), level(std::move(l))
    {
        setBounds(juce::Rectangle<float>(2.0f * dim::ledGlow, 2.0f * dim::ledGlow).withCentre(c).getSmallestIntegerContainer());

        // The glow box overlaps the RATE fader's slot.
        setInterceptsMouseClicks(false, false);
    }
    void paintEmissive(juce::Graphics &g, float) const override
    {
        g.setOrigin(-getPosition());
        drawLed(g, c, shown, true);
    }
    void paint(juce::Graphics &g) override
    {
        g.setOrigin(-getPosition());
        drawLed(g, c, shown);
    }
    void poll() override
    {
        const float v = level();
        if (std::abs(v - shown) > 0.02f) {
            shown = v;
            if (auto *p = getParentComponent())
                p->repaint(getBounds().expanded(BLOOM_REACH));
        }
    }

private:
    juce::Point<float> c;
    std::function<float()> level;
    float shown = -1.0f;
};

// --------------------------------------------------------------------------------- the LCD ---
// Its bounds are the module's bezel; the background holds the bezel and glass, this paints the characters and the
// glass's reflection.
class Lcd : public juce::Component, public EmissivePainter
{
public:
    Lcd(Panel &pn, juce::Rectangle<float> bezelArea) : panel(pn), bezel(bezelArea)
    {
        setBounds(bezel.getSmallestIntegerContainer());
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        setTitle("Patch Display");
        setDescription("Click to choose patch; scroll to step");
    }
    void paintEmissive(juce::Graphics &g, float snapScale) const override
    {
        g.setOrigin(-getPosition());
        const auto glass = lcdGlass(bezel);
        drawDotMatrix(g, juce::Rectangle<float>(357.0f, 52.5f).withCentre(glass.getCentre()), {panel.lcdLine(0), panel.lcdLine(1)}, 20,
                      col::dotLit, col::dotGhost, true, snapScale);
    }
    void paint(juce::Graphics &g) override
    {
        g.setOrigin(-getPosition());
        // 20 characters of 6 dots and two lines of 8 with 1.5 between: 3 units a dot
        const auto glass = lcdGlass(bezel);
        drawDotMatrix(g, juce::Rectangle<float>(357.0f, 52.5f).withCentre(glass.getCentre()), {panel.lcdLine(0), panel.lcdLine(1)}, 20,
                      col::dotLit, col::dotGhost);
        drawLcdSheen(g, bezel);
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        if (!isMenuTrigger(e))
            panel.patchMenu(getScreenBounds());
    }
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w) override
    {
        if (!panel.proc.extendedSettings().scrollWheelEnabled)
            return;
        if (w.deltaY != 0.0f)
            panel.stepPatch(w.deltaY > 0 ? -1 : 1);
    }

private:
    Panel &panel;
    juce::Rectangle<float> bezel;
};

// Icons for the stepped knobs' marks; -1 shows the word.
const int LFO_ICONS[NLFOWAVE] = {IC_SINE, IC_TRI, IC_RSAW, IC_SQUARE, -1, IC_NOISE};
const int VCO1_ICONS[NOSC1WAVE] = {IC_SINE, IC_TRI, IC_SAW, IC_PULSE, IC_SQUARE, IC_NOISE};
const int VCO2_ICONS[NOSC2WAVE] = {IC_SINE, IC_SAW, IC_PULSE, IC_SINE, IC_SAW, IC_PULSE};

// A box blur along one axis, inside area only (its edges clamp).
void blurAxis(juce::Image &src, juce::Image &dst, int radius, bool horizontal, juce::Rectangle<int> area)
{
    const int x0 = area.getX(), x1 = area.getRight() - 1, y0 = area.getY(), y1 = area.getBottom() - 1;
    const int win = radius * 2 + 1;
    juce::Image::BitmapData srcData(src, juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData dstData(dst, juce::Image::BitmapData::readWrite);
    if (horizontal) {
        for (int y = y0; y <= y1; ++y) {
            const auto *row = reinterpret_cast<const juce::PixelARGB *>(srcData.getLinePointer(y));
            auto *out = reinterpret_cast<juce::PixelARGB *>(dstData.getLinePointer(y));
            int accR = 0, accG = 0, accB = 0;
            for (int i = -radius; i <= radius; ++i) {
                const auto &px = row[std::clamp(x0 + i, x0, x1)];
                accR += px.getRed();
                accG += px.getGreen();
                accB += px.getBlue();
            }
            for (int x = x0; x <= x1; ++x) {
                out[x].setARGB(255, (juce::uint8)((accR + win / 2) / win), (juce::uint8)((accG + win / 2) / win), (juce::uint8)((accB + win / 2) / win));
                const auto &removePx = row[std::clamp(x - radius, x0, x1)];
                const auto &addPx = row[std::clamp(x + radius + 1, x0, x1)];
                accR += addPx.getRed() - removePx.getRed();
                accG += addPx.getGreen() - removePx.getGreen();
                accB += addPx.getBlue() - removePx.getBlue();
            }
        }
        return;
    }
    for (int x = x0; x <= x1; ++x) {
        int accR = 0, accG = 0, accB = 0;
        for (int i = -radius; i <= radius; ++i) {
            const auto *row = reinterpret_cast<const juce::PixelARGB *>(srcData.getLinePointer(std::clamp(y0 + i, y0, y1)));
            accR += row[x].getRed();
            accG += row[x].getGreen();
            accB += row[x].getBlue();
        }
        for (int y = y0; y <= y1; ++y) {
            auto *out = reinterpret_cast<juce::PixelARGB *>(dstData.getLinePointer(y));
            out[x].setARGB(255, (juce::uint8)((accR + win / 2) / win), (juce::uint8)((accG + win / 2) / win), (juce::uint8)((accB + win / 2) / win));
            const auto *removeRow = reinterpret_cast<const juce::PixelARGB *>(srcData.getLinePointer(std::clamp(y - radius, y0, y1)));
            const auto *addRow = reinterpret_cast<const juce::PixelARGB *>(srcData.getLinePointer(std::clamp(y + radius + 1, y0, y1)));
            accR += addRow[x].getRed() - removeRow[x].getRed();
            accG += addRow[x].getGreen() - removeRow[x].getGreen();
            accB += addRow[x].getBlue() - removeRow[x].getBlue();
        }
    }
}

void compositeBloom(juce::Image &frame, const juce::Image &bloom, float gain, juce::Rectangle<int> area)
{
    const int fw = frame.getWidth(), fh = frame.getHeight(), bw = bloom.getWidth(), bh = bloom.getHeight();
    juce::Image::BitmapData frameData(frame, juce::Image::BitmapData::readWrite);
    juce::Image::BitmapData bloomData(bloom, juce::Image::BitmapData::readOnly);
    for (int y = area.getY(); y < area.getBottom(); ++y) {
        auto *frameRow = reinterpret_cast<juce::PixelARGB *>(frameData.getLinePointer(y));
        const float sy = (float(y) + 0.5f) * float(bh) / float(fh) - 0.5f;
        const int y0 = std::clamp((int)std::floor(sy), 0, bh - 1);
        const int y1 = std::min(y0 + 1, bh - 1);
        const float fy = std::clamp(sy - std::floor(sy), 0.0f, 1.0f);
        const auto *row0 = reinterpret_cast<const juce::PixelARGB *>(bloomData.getLinePointer(y0));
        const auto *row1 = reinterpret_cast<const juce::PixelARGB *>(bloomData.getLinePointer(y1));
        for (int x = area.getX(); x < area.getRight(); ++x) {
            const float sx = (float(x) + 0.5f) * float(bw) / float(fw) - 0.5f;
            const int x0 = std::clamp((int)std::floor(sx), 0, bw - 1);
            const int x1 = std::min(x0 + 1, bw - 1);
            const float fx = std::clamp(sx - std::floor(sx), 0.0f, 1.0f);
            const float w00 = (1.0f - fx) * (1.0f - fy), w10 = fx * (1.0f - fy), w01 = (1.0f - fx) * fy, w11 = fx * fy;
            const float br = row0[x0].getRed() * w00 + row0[x1].getRed() * w10 + row1[x0].getRed() * w01 + row1[x1].getRed() * w11;
            const float bg = row0[x0].getGreen() * w00 + row0[x1].getGreen() * w10 + row1[x0].getGreen() * w01 + row1[x1].getGreen() * w11;
            const float bb = row0[x0].getBlue() * w00 + row0[x1].getBlue() * w10 + row1[x0].getBlue() * w01 + row1[x1].getBlue() * w11;
            if (br + bg + bb < 36.0f)
                continue;
            frameRow[x].setARGB(255, (juce::uint8)std::min(255, frameRow[x].getRed() + (int)(br * gain)),
                                (juce::uint8)std::min(255, frameRow[x].getGreen() + (int)(bg * gain)),
                                (juce::uint8)std::min(255, frameRow[x].getBlue() + (int)(bb * gain)));
        }
    }
}

juce::Rectangle<int> panelAreaIn(const juce::Image &img, juce::Rectangle<int> area)
{
    const auto s = juce::AffineTransform::scale((float)img.getWidth() / (float)Am08Panel::W, (float)img.getHeight() / (float)Am08Panel::H);
    return area.toFloat().transformedBy(s).getSmallestIntegerContainer().expanded(1).getIntersection(img.getBounds());
}

// Two short passes, lamps only. Panel paint stays matte: the orange caps and silkscreen are not emitters.
// Only area (panel units: the part being painted) is bloomed, from the lamps within BLOOM_REACH of it.
void addEmissiveBloom(juce::Image &frame, juce::Image &bloomSrc, juce::Image &bloomTmp, const juce::Component &panel, juce::Rectangle<int> area,
                      float snapScale)
{
    const int bw = std::max(1, frame.getWidth() / 2), bh = std::max(1, frame.getHeight() / 2);
    if (bloomSrc.getWidth() != bw || bloomSrc.getHeight() != bh) {
        bloomSrc = juce::Image(juce::Image::ARGB, bw, bh, true);
        bloomTmp = juce::Image(juce::Image::ARGB, bw, bh, true);
    }
    const auto bloomArea = panelAreaIn(bloomSrc, area.expanded(BLOOM_REACH)), frameArea = panelAreaIn(frame, area);
    if (bloomArea.isEmpty() || frameArea.isEmpty())
        return;
    const struct Pass { int radius; float gain; } passes[] = {{2, 0.28f}, {1, 0.62f}};
    for (const auto &pass : passes) {
        bloomSrc.clear(bloomArea, juce::Colours::black);
        {
            juce::Graphics emitters(bloomSrc);
            emitters.reduceClipRegion(bloomArea);
            emitters.addTransform(juce::AffineTransform::scale((float)bw / (float)Am08Panel::W, (float)bh / (float)Am08Panel::H));
            for (int i = 0; i < panel.getNumChildComponents(); ++i) {
                auto *c = panel.getChildComponent(i);
                if (c == nullptr || !c->isVisible() || !c->getBounds().intersects(area.expanded(BLOOM_REACH)))
                    continue;
                auto *lamp = dynamic_cast<EmissivePainter *>(c);
                if (lamp == nullptr)
                    continue;
                juce::Graphics::ScopedSaveState saved(emitters);
                emitters.addTransform(juce::AffineTransform::translation((float)c->getX(), (float)c->getY()));
                lamp->paintEmissive(emitters, snapScale);
            }
        }
        blurAxis(bloomSrc, bloomTmp, pass.radius, true, bloomArea);
        blurAxis(bloomTmp, bloomSrc, pass.radius, false, bloomArea);
        blurAxis(bloomSrc, bloomTmp, pass.radius, true, bloomArea);
        blurAxis(bloomTmp, bloomSrc, pass.radius, false, bloomArea);
        compositeBloom(frame, bloomSrc, pass.gain, frameArea);
    }
}
} // namespace

template <class T, class... A> T *Panel::add(A &&...a)
{
    auto *c = new T(std::forward<A>(a)...);
    parts.emplace_back(c);
    addAndMakeVisible(c);
    if (auto *l = dynamic_cast<Live *>(c))
        live.push_back(l);
    return c;
}

Panel::Am08Panel(Am08Processor &p) : proc(p)
{
    setLookAndFeel(&look);
    setSize(W, H);
    build();
    bank = juce::jmax(0, proc.getCurrentProgram()) / 8;
    timerCallback();
    startTimerHz(30);
}

Panel::~Am08Panel()
{
    stopTimer();
    if (dialog != nullptr)
        delete dialog.getComponent();
    setLookAndFeel(nullptr);
}

// ------------------------------------------------------------------------------- the LCD ---
void Panel::touch(int p)
{
    shownParam = p;
    shownAt = juce::Time::getMillisecondCounterHiRes() * 0.001;
    msg.clear();
}

void Panel::message(const juce::String &m)
{
    msg = m;
    shownAt = juce::Time::getMillisecondCounterHiRes() * 0.001;
    shownParam = -1;
}

juce::String Panel::lcdLine(int row) const
{
    const auto fit = [](juce::String a, const juce::String &b) {   // a left, b right, in 20 characters
        a = a.substring(0, juce::jmax(0, 19 - b.length()));
        return a + juce::String::repeatedString(" ", juce::jmax(1, 20 - a.length() - b.length())) + b;
    };
    const int part = proc.editPart.load(), mode = proc.value(perfParam(KEY_MODE));
    const bool recent = juce::Time::getMillisecondCounterHiRes() * 0.001 - shownAt < SHOW_FOR;
    char t[40];
    if (row == 0) {
        if (seqMode) {
            const Pattern pt = proc.pattern(proc.value(perfParam(SEQ_PATTERN)));
            static const char *const SCALES[NSEQSCALE] = {"1/32", "1/16", "1/8T", "1/16T"};
            return fit("PATTERN " + juce::String(proc.value(perfParam(SEQ_PATTERN)) + 1).paddedLeft('0', 2),
                       juce::String(SCALES[juce::jlimit(0, NSEQSCALE - 1, pt.scale)]) + " " + juce::String(pt.lastStep + 1));
        }
        const juce::String tag = mode == KM_WHOLE ? juce::String() : juce::String(part == UPPER ? "U " : "L ");
        paramText(partParam(part, ASSIGN), proc.value(partParam(part, ASSIGN)), t, sizeof t);
        return fit(tag + proc.programName(part) + (proc.edited(part) ? "*" : ""), t);
    }
    if (recent && msg.isNotEmpty())
        return msg.substring(0, 20);
    if (recent && shownParam >= 0) {
        paramText(shownParam, proc.value(shownParam), t, sizeof t);
        juce::String name = paramDef(shownParam).name;
        return fit(name.toUpperCase(), t);
    }
    if (seqMode) {
        const Pattern pt = proc.pattern(proc.value(perfParam(SEQ_PATTERN)));
        const int s = juce::jlimit(0, SEQ_STEPS - 1, heldStep >= 0 ? heldStep : shownStep);
        static const char *const SW[3] = {"OFF", "ON", "TIE"};
        return fit("STEP " + juce::String(s + 1).paddedLeft('0', 2) + " " + SW[juce::jmin(2, (int)pt.sw[s])],
                   juce::MidiMessage::getMidiNoteName(pt.note[s], true, true, 4) + " " + juce::String(pt.gate[s]) + "%");
    }
    if (proc.value(partParam(part, ASSIGN)) == AS_UNISON) {
        const juce::String uniMode = proc.value(perfParam(UNISON_POLY)) ? "POLY " : "MONO ";
        return fit(uniMode + juce::String(proc.value(perfParam(UNISON_VOICES))) + "V",
                   juce::String(proc.value(perfParam(UNISON_DETUNE))) + "CT " +
                       juce::String(proc.value(perfParam(UNISON_SPREAD))) + "%");
    }
    if (mode == KM_WHOLE) {
        paramText(perfParam(VOICES), proc.value(perfParam(VOICES)), t, sizeof t);
        return fit("WHOLE", juce::String(POLY_VOICES[proc.value(perfParam(VOICES))]) + "V  " +
                                juce::String(juce::roundToInt(proc.bpmNow.load())) + " BPM");
    }
    return fit(juce::String(mode == KM_DUAL ? "DUAL " : "SPLIT ") + "U:" + proc.programName(UPPER), "L:" + proc.programName(LOWER));
}

// ----------------------------------------------------------------------------- the patches ---
void Panel::stepPatch(int d)
{
    const int part = proc.editPart.load(), n = proc.programCount();
    proc.selectProgram(part, ((proc.partProgram(part) + d) % n + n) % n);
    bank = proc.partProgram(part) / 8;
}

void Panel::patchKey(int k)
{
    const int index = bank * 8 + k;
    if (index < proc.programCount())
        proc.selectProgram(proc.editPart.load(), index);
}

void Panel::stepDown(int step, bool shift)
{
    heldStep = shownStep = step;
    heldNotes = proc.noteCount.load();
    stepWritten = shift;
    shownParam = -1;
    msg.clear();
    if (!shift)
        return;
    const int index = proc.value(perfParam(SEQ_PATTERN));
    Pattern pt = proc.pattern(index);
    pt.sw[step] = pt.sw[step] == ST_TIE ? ST_ON : ST_TIE;
    proc.setPattern(index, pt);
}

void Panel::stepUp(int step)
{
    if (heldStep == step && !stepWritten) {
        const int index = proc.value(perfParam(SEQ_PATTERN));
        Pattern pt = proc.pattern(index);
        pt.sw[step] = pt.sw[step] == ST_OFF ? ST_ON : ST_OFF;
        proc.setPattern(index, pt);
    }
    heldStep = -1;
}

bool Panel::stepLit(int step) const
{
    const Pattern pt = proc.pattern(proc.value(perfParam(SEQ_PATTERN)));
    return (pt.sw[step] != ST_OFF) != (proc.seqStepNow.load() == step);
}

void Panel::stepKeys(juce::Component *c, int step, std::function<void()> down, std::function<void(bool)> up)
{
    auto *k = (Key *)c;
    k->onDown = [this, step, down](bool shift) {
        if (seqMode) {
            stepDown(step, shift);
            return;
        }
        if (down)
            down();
    };
    k->onUp = [this, step, up](bool held) {
        if (seqMode) {
            stepUp(step);
            return;
        }
        if (up)
            up(held);
    };
    if (step < 8)
        return;
    k->onHold = [this, step] {                   // a held PATCH PRESET key stores the parts and the key mode
        if (seqMode)
            return;
        proc.storePreset(step - 8);
        lastPreset = step - 8;
        message("PRESET " + juce::String(step - 7) + " STORED");
    };
}

void Panel::patchMenu(juce::Rectangle<int> screen)
{
    juce::PopupMenu m;
    const int cur = proc.partProgram(proc.editPart.load());
    m.addSectionHeader("ALAN M PATCHES");
    for (int b = 0; b < 8; b++) {
        juce::PopupMenu sub;
        for (int k = 0; k < 8; k++)
            sub.addItem(1 + b * 8 + k, juce::String(b + 1) + "-" + juce::String(k + 1), true, cur == b * 8 + k);
        m.addSubMenu("BANK " + juce::String(b + 1), sub, true, nullptr, cur / 8 == b);
    }
    std::map<juce::String, juce::PopupMenu> folders;
    juce::PopupMenu loose;
    const auto root = proc.patchFolder();
    for (int i = 0; i < (int)proc.userFiles.size(); i++) {
        const auto &f = proc.userFiles[(size_t)i];
        const int id = 1 + NFACTORY + i;
        const juce::String name = proc.getProgramName(NFACTORY + i);
        if (f.getParentDirectory() == root) {
            loose.addItem(id, name, true, cur == NFACTORY + i);
            continue;
        }
        folders[f.getParentDirectory().getFileName()].addItem(id, name, true, cur == NFACTORY + i);
    }
    if (!folders.empty() || loose.getNumItems() > 0) {
        m.addSeparator();
        m.addSectionHeader("USER PATCHES");
        for (auto &f : folders)
            m.addSubMenu(f.first, f.second);
        m.addSubMenu("PATCHES", loose, loose.getNumItems() > 0);
    }
    m.addSeparator();
    m.addItem(100001, "WRITE...");
    m.addItem(100002, "IMPORT...");
    m.addItem(100003, "OPEN FOLDER");
    m.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(screen), [sp = juce::Component::SafePointer<Panel>(this)](int r) {
        if (sp == nullptr || r <= 0)
            return;
        if (r == 100001) {
            sp->writeDialog();
            return;
        }
        if (r == 100002) {
            sp->importPatches();
            return;
        }
        if (r == 100003) {
            pfio::open(sp->proc.patchFolder());
            return;
        }
        sp->proc.selectProgram(sp->proc.editPart.load(), r - 1);
        sp->bank = (r - 1) / 8;
    });
}

void Panel::setupMenu(juce::Rectangle<int> screen)
{
    juce::PopupMenu m;
    const auto choices = [this](int p) {
        juce::PopupMenu sub;
        const ParamDef &d = paramDef(p);
        const int cur = proc.value(p);
        for (int v = d.lo; v <= d.hi; v++) {
            char t[32];
            paramText(p, v, t, sizeof t);
            sub.addItem(1 + p * 1000 + (v - d.lo), t, true, v == cur);
        }
        return sub;
    };
    m.addSectionHeader("SYSTEM");
    for (int q : {VOICES, QUALITY, SPLIT_POINT, OCTAVE, TRANSPOSE, MASTER_TUNE, HOST_SYNC})
        m.addSubMenu(juce::String(PERF_PARAMS[q].name).toUpperCase(), choices(perfParam(q)));
    m.addSectionHeader("SEQUENCER");
    for (int q : {SEQ_ORDER, SEQ_OFF_STEP, SEQ_SHUFFLE})
        m.addSubMenu(juce::String(PERF_PARAMS[q].name).toUpperCase(), choices(perfParam(q)));
    const int pi = proc.value(perfParam(SEQ_PATTERN));
    const Pattern pt = proc.pattern(pi);
    juce::PopupMenu scale, last;
    static const char *const SCALES[NSEQSCALE] = {"1/32", "1/16", "1/8 T", "1/16 T"};
    for (int s = 0; s < NSEQSCALE; s++)
        scale.addItem(200001 + s, SCALES[s], true, pt.scale == s);
    for (int s = 0; s < SEQ_STEPS; s++)
        last.addItem(200101 + s, juce::String(s + 1), true, pt.lastStep == s);
    m.addSubMenu("PATTERN SCALE", scale);
    m.addSubMenu("LAST STEP", last);
    m.addSeparator();
    m.addSectionHeader("LAYERS (UPPER / LOWER)");
    m.addItem(300010, "COPY UPPER -> LOWER");
    m.addItem(300011, "COPY LOWER -> UPPER");
    m.addItem(300012, "SWAP UPPER <-> LOWER");
    m.addSeparator();
    m.addItem(300001, "MIDI CC MAPPING...");
    m.addItem(300002, "ALL NOTES OFF");
    m.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(screen), [sp = juce::Component::SafePointer<Panel>(this), pi](int r) {
        if (sp == nullptr || r <= 0)
            return;
        auto &pr = sp->proc;
        if (r >= 200001 && r < 200201) {
            Pattern p = pr.pattern(pi);
            if (r < 200101)
                p.scale = r - 200001;
            if (r >= 200101)
                p.lastStep = r - 200101;
            pr.setPattern(pi, p);
            return;
        }
        if (r == 300001) {
            pr.midiCc.showAllParametersMenu(*sp->lcd);
            return;
        }
        if (r == 300002) {
            pr.command(Am08Processor::C_PANIC);
            return;
        }
        if (r == 300010) { pr.copyLayer(UPPER, LOWER); sp->message("COPIED U -> L"); return; }
        if (r == 300011) { pr.copyLayer(LOWER, UPPER); sp->message("COPIED L -> U"); return; }
        if (r == 300012) { pr.swapLayers(); sp->message("SWAPPED U <-> L"); return; }
        const int p = (r - 1) / 1000, v = (r - 1) % 1000 + paramDef(p).lo;
        if (p < NPARAM) {
            pr.setValue(p, v);
            sp->touch(p);
        }
    });
}

void Panel::writeDialog()
{
    if (dialog != nullptr)
        return;
    auto *w = new juce::AlertWindow("WRITE", "The edited part's sound as a JP-08 patch file (.PRM), in Documents/OpenAM-08/Patches.",
                                    juce::MessageBoxIconType::NoIcon);
    w->setLookAndFeel(&look);
    w->addTextEditor("name", juce::String(proc.programName(proc.editPart.load())).trimCharactersAtEnd("*"), "Name:");
    w->addButton("Write", 1, juce::KeyPress(juce::KeyPress::returnKey));
    w->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    pfio::addButtons(*w);
    pdlg::showInside(*this, w);
    dialog = w;
    juce::Component::SafePointer<Panel> self(this);
    w->enterModalState(true, juce::ModalCallbackFunction::create([self, safeW = juce::Component::SafePointer<juce::AlertWindow>(w)](int r) {
                           if (self == nullptr)
                               return;
                           if (r == pfio::OPEN)
                               pfio::open(self->proc.patchFolder());
                           if (r == pfio::IMPORT)
                               juce::MessageManager::callAsync([self] {
                                   if (self != nullptr)
                                       self->importPatches();
                               });
                           if (r != 1 || safeW == nullptr)
                               return;
                           const int at = pdlg::checked(self->proc.writeProgram(safeW->getTextEditorContents("name")), *self);
                           if (at < 0)
                               return;
                           self->bank = at / 8;
                           self->message("WRITTEN");
                       }),
                       true);
}

void Panel::importPatches()
{
    auto home = juce::File::getSpecialLocation(juce::File::userHomeDirectory);
    auto start = home.getChildFile("Downloads").isDirectory() ? home.getChildFile("Downloads") : home;
    auto *fc = new juce::FileChooser("Import JP-08 patches (.PRM files, or a .zip of a BACKUP folder)", start, "*.PRM;*.prm;*.zip",
                                     true, false, &pfio::window(*this));
    fc->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles |
                        juce::FileBrowserComponent::canSelectMultipleItems,
                    [fc, sp = juce::Component::SafePointer<Panel>(this)](const juce::FileChooser &c) {
                        const auto files = c.getResults();
                        if (sp != nullptr && !files.isEmpty())
                            pfio::tell(*sp, "IMPORT", sp->proc.importBackup(files));
                        juce::MessageManager::callAsync([fc] { delete fc; });
                    });
}

/* ------------------------------------------------------------------------------- the build --- */
void Panel::text(const juce::String &s, float x, float capTop, juce::Justification j)
{
    if (s.isNotEmpty())
        art([=](juce::Graphics &g) { drawText(g, s, x, capTop, j); });
}

void Panel::namedLed(const juce::String &name, float cx, float capTop, std::function<float()> level)
{
    const float w = legendWidth(name), x = cx - (w + 17.0f) * 0.5f;
    text(name, x, capTop, juce::Justification::left);
    add<Led>(juce::Point<float>(x + w + 11.0f, capTop + dim::legend * 0.5f), std::move(level));
}

void Panel::header(float x0, float x1, int row, const juce::String &title)
{
    if (row < 2) {
        x0 = ux(x0);
        x1 = ux(x1);
    }
    art([=](juce::Graphics &g) { drawHeader(g, {x0, ROW[row], x1 - x0, dim::band}, title); });
}

void Panel::ladder(int row, float x0, float x1)
{
    const float cy = ROW[row] + MID[row];
    art([=](juce::Graphics &g) {
        for (int i = -3; i <= 3; i++)
            drawRule(g, {{x0, cy + (float)i * dim::rung}, {x1, cy + (float)i * dim::rung}});
    });
}

void Panel::fader(int patch, float cx, int row, const juce::String &name, bool ownLadder)
{
    const float s = grow(row);
    if (row < 2)
        cx = ux(cx);
    const auto slot = juce::Rectangle<float>(dim::slotW * s, dim::slotH).withCentre({cx, ROW[row] + MID[row]});
    if (ownLadder)
        ladder(row, slot.getX() - dim::stub * s, slot.getRight() + dim::stub * s);
    art([slot](juce::Graphics &g) { drawSlot(g, slot); });
    add<Fader>(*this, patch, -1, s)->setBounds(slot.getSmallestIntegerContainer());
    text(name, cx, ROW[row] + NAME);
}

juce::Point<float> Panel::knob(int patch, int fixed, float cx, int row, const juce::String &title, const juce::StringArray &marks,
                               const int *icons, float span)
{
    // 30 degrees a step: a six-step scale from -60 to +90, as the JP-08's, the others even about the top
    const float s = grow(row);
    if (row < 2)
        cx = ux(cx);
    const juce::Point<float> c(cx, ROW[row] + MID[row]);
    const int n = marks.size();
    const float step = n < 2 ? 0.0f : span > 0.0f ? span / (float)(n - 1) : 30.0f;
    const float first = n == 0 ? -150.0f : n == 6 && span == 0.0f ? -60.0f : -step * (float)(n - 1) * 0.5f;
    const float last = n == 0 ? 150.0f : first + step * (float)(n - 1);
    add<Knob>(*this, patch, fixed, n, c, juce::degreesToRadians(first), juce::degreesToRadians(last), s);
    text(title, cx, ROW[row] + NAME);
    std::vector<float> at;
    for (int i = 0; i < n; i++) {
        const float a = juce::degreesToRadians(first + step * (float)i);
        const int icon = icons != nullptr ? icons[i] : -1;
        at.push_back(first + step * (float)i);
        if (icon == IC_NOISE) {                  // the JP-08's noise: a line down from its dot to a burst of bars
            const auto d = c.getPointOnCircumference(dim::dotRing * s, a);
            art([d, s](juce::Graphics &g) {
                drawRule(g, {d, d.translated(0.0f, 13.5f * s)}, dim::thin);
                drawWaveIcon(g, juce::Rectangle<float>(12.5f * s, 16.0f * s).withCentre(d.translated(0.0f, 26.0f * s)), IC_NOISE);
            });
            continue;
        }
        if (icon >= 0) {
            const auto box = juce::Rectangle<float>(14.0f * s, 9.0f * s).withCentre(markAt(c, a, dim::markRing * s, 14.0f * s, 9.0f * s));
            art([box, icon](juce::Graphics &g) { drawWaveIcon(g, box, icon); });
            continue;
        }
        const auto m = markAt(c, a, dim::markRing * s, legendWidth(marks[i]), dim::legend);
        text(marks[i], m.x, m.y - dim::legend * 0.5f);
    }
    dots(c, at, dim::dotRing * s);
    return c;
}

void Panel::dots(juce::Point<float> c, const std::vector<float> &degrees, float ring)
{
    art([c, degrees, ring](juce::Graphics &g) {
        for (float d : degrees)
            drawDot(g, c.getPointOnCircumference(ring, juce::degreesToRadians(d)));
    });
}

juce::Rectangle<float> Panel::slide(int patch, int fixed, float cx, int row)
{
    const float s = grow(row);
    if (row < 2)
        cx = ux(cx);
    const auto bezel = add<Slide>(*this, patch, fixed, juce::Point<float>(cx, ROW[row] + MID[row]), s)->bezel;
    art([bezel](juce::Graphics &g) { drawSwitchBezel(g, bezel); });
    return bezel;
}

void Panel::twoWay(juce::Rectangle<float> bezel, const juce::String &title, const juce::String &top, const juce::String &bottom)
{
    // the title, then the top position's word under it at the two-line pitch; the bottom one's under the bezel
    text(title, bezel.getCentreX(), bezel.getCentreY() - TITLE);
    text(top, bezel.getCentreX(), bezel.getCentreY() - TITLE + PITCH);
    text(bottom, bezel.getCentreX(), bezel.getBottom() + 5.4f);
}

void Panel::fourWay(juce::Rectangle<float> bezel, const juce::String &title, const juce::StringArray &topDown)
{
    // a dot at each stop, its word beside it; the words spread to a legend's pitch
    const float x = bezel.getRight() + 4.5f;
    float right = x;
    for (int i = 0; i < 4; i++) {
        const auto d = juce::Point<float>(x, switchStop(bezel, 4, 3 - i));
        art([d](juce::Graphics &g) { drawDot(g, d); });
        text(topDown[i], x + 5.0f, bezel.getCentreY() + ((float)i - 1.5f) * 13.5f - dim::legend * 0.5f, juce::Justification::left);
        right = juce::jmax(right, x + 5.0f + legendWidth(topDown[i]));
    }
    text(title, (bezel.getX() + right) * 0.5f, bezel.getCentreY() - TITLE);
}

juce::Component *Panel::key(juce::Rectangle<float> face, std::function<void()> press, std::function<bool()> lit)
{
    art([face](juce::Graphics &g) { drawKeyWell(g, face); });
    return add<Key>(face, [action = std::move(press)](bool) {
        if (action)
            action();
    }, std::move(lit));
}

void Panel::mapKey(juce::Component *k, int param)
{
    ((Key *)k)->onMenu = [this, param](juce::Component &c) { proc.midiCc.showMenu(proc.param(param)->paramID, c); };
    ((Key *)k)->isLocked = [this, param] { return !seqMode && proc.midiCc.isLocked(proc.param(param)->paramID); };
}

void Panel::bracket(float x0, float x1, float capTop, const juce::String &name, bool down)
{
    const float y = capTop + dim::legend * 0.5f, mid = (x0 + x1) * 0.5f, half = legendWidth(name) * 0.5f + 7.0f;
    const float tick = down ? 8.0f : -8.0f;
    text(name, mid, capTop);
    art([=](juce::Graphics &g) {
        drawRule(g, {{x0, y + tick}, {x0, y}, {mid - half, y}});
        drawRule(g, {{mid + half, y}, {x1, y}, {x1, y + tick}});
    });
}

void Panel::build()
{
    const float r1 = ROW[0] + MID[0], r3 = ROW[2] + MID[2];
    art([](juce::Graphics &g) {
        // the subtitle in the logo's face: two lines from the logo's cap top to its baseline
        const float cap = 32.0f / (1.0f + PITCH / dim::legend);
        drawText(g, "POLYPHONIC", LEFT, 30.0f, juce::Justification::left, Face::logo, cap);
        drawText(g, "SYNTHESIZER", LEFT, 62.0f - cap, juce::Justification::left, Face::logo, cap);
        drawLogo(g, RIGHT, 30.0f, 32.0f);
        drawRule(g, {{LEFT, 82.0f}, {RIGHT, 82.0f}}, dim::frameRule);
    });

    // ------------------------------------------------------------------- row 1 ---
    header(CONTROLS, 698, 0, "LFO");
    fader(LFO_RATE, 460, 0, "");
    // From RATE 192 (10 Hz), the 30 Hz poll cannot show the blink. DELAY TIME holds the LFO at 0.
    namedLed("RATE", ux(460.0f), ROW[0] + NAME, [this] {
        const int part = proc.editPart.load();
        const float lfo = proc.lfoNow[part].load();
        if (proc.value(partParam(part, LFO_RATE)) < 192)
            return juce::jmax(0.0f, lfo);
        if (juce::approximatelyEqual(lfo, 0.0f))
            return 0.0f;
        return 0.5f;
    });
    fader(LFO_DELAY, 533, 0, "DELAY TIME");
    knob(LFO_WAVE, -1, 630, 0, "", {"", "", "", "", "RND", ""}, LFO_ICONS);

    header(705, 1034, 0, "VCO MOD");
    fader(OSC_LFO_MOD, 736, 0, "LFO MOD");
    fader(OSC_ENV_MOD, 809, 0, "ENV MOD");
    {
        // FREQ MOD: the JP-08's brackets join each word to a dot at its lever position
        const auto fm = slide(OSC_MOD_DST, -1, 874, 0);
        twoWay(fm, "FREQ MOD", "VCO-1", "");
        const float l = fm.getX() - 4.5f, r = fm.getRight() + 4.5f, xl = l - 4.0f, xr = r + 4.0f, low = fm.getBottom() + 12.5f;
        const float topWord = fm.getCentreY() - TITLE + PITCH + dim::legend * 0.5f, wordEnd = fm.getCentreX() + legendWidth("VCO-1") * 0.5f + 3.0f;
        const float top = switchStop(fm, 3, 2), middle = switchStop(fm, 3, 1), bottom = switchStop(fm, 3, 0);
        text("VCO-1+2", xl, low);
        text("VCO-2", xr, low + PITCH);
        art([=](juce::Graphics &g) {
            drawRule(g, {{wordEnd, topWord}, {xr, topWord}, {xr, top}, {r, top}});
            drawRule(g, {{l, middle}, {xl, middle}, {xl, low - 3.5f}});
            drawRule(g, {{r, bottom}, {xr, bottom}, {xr, low + PITCH - 3.5f}});
            for (auto d : {juce::Point<float>(r, top), juce::Point<float>(l, middle), juce::Point<float>(r, bottom)})
                drawDot(g, d);
        });
    }
    fader(PWM, 939, 0, "");
    text("PULSE WIDTH MOD", (ux(939.0f) + ux(1004.0f)) * 0.5f, ROW[0] + NAME);
    {
        // PWM's source: the ladder's middle line runs on toward the switch's middle position
        const auto src = slide(PWM_SRC, -1, 1004, 0);
        twoWay(src, "", "LFO", "ENV-1");
        text("M", src.getRight() + 4.0f, r1 - dim::legend * 0.5f, juce::Justification::left);
        const float pwmRight = ux(939.0f) + (dim::slotW * 0.5f + dim::stub) * FIELD;
        art([src, r1, pwmRight](juce::Graphics &g) { drawRule(g, {{pwmRight, r1}, {src.getX() - 4.8f, r1}}); });
    }

    header(1041, 1339, 0, "VCO-1");
    fader(OSC1_XMOD, 1077, 0, "CROSS MOD");
    knob(OSC1_RANGE, -1, 1175, 0, "", {"64", "32", "16", "8", "4", "2"});
    knob(OSC1_WAVE, -1, 1280, 0, "", {"", "", "", "", "", ""}, VCO1_ICONS);

    header(1346, 1738, 0, "VCO-2");
    twoWay(slide(OSC2_SYNC, -1, 1378, 0), "SYNC", "ON", "OFF");
    {
        // VCO-2 RANGE is continuous: an arc, and each footage where the knob first reaches it
        const auto c = knob(OSC2_RANGE, -1, 1476, 0, "");
        static const char *const FEET[6] = {"64", "32", "16", "8", "4", "2"};
        for (int f = 0; f < 6; f++) {
            int v = 0;
            while (v < 255 && osc2Semitones(v) < 12 * f - 36)
                v++;
            const float a = juce::degreesToRadians(-150.0f + 300.0f * (float)v / 255.0f);
            const auto m = markAt(c, a, dim::dotRing * FIELD, legendWidth(FEET[f]), dim::legend);
            text(FEET[f], m.x, m.y - dim::legend * 0.5f);
        }
        art([c](juce::Graphics &g) {
            juce::Path arc;
            arc.addCentredArc(c.x, c.y, 32.7f * FIELD, 32.7f * FIELD, 0.0f, juce::degreesToRadians(-150.0f), juce::degreesToRadians(150.0f), true);
            drawLines(g, arc, dim::thin);
        });
    }
    {
        // TUNE: a dot at the middle, minus and plus at the ends
        const auto c = knob(OSC2_TUNE, -1, 1581, 0, "TUNE");
        dots(c, {0.0f}, dim::dotRing * FIELD);
        for (int s : {-1, 1}) {
            const auto m = c.getPointOnCircumference(dim::dotRing * FIELD, juce::degreesToRadians(146.0f * (float)s));
            text(s < 0 ? juce::String(juce::CharPointer_UTF8("\xe2\x88\x92")) : "+", m.x, m.y - dim::legend * 0.5f);
        }
    }
    {
        // VCO-2 WAVE: its last three steps play at LOW FREQ, marked by an arc inside the dots
        const auto c = knob(OSC2_WAVE, -1, 1686, 0, "", {"", "", "", "", "", ""}, VCO2_ICONS);
        text("LOW", c.x + 44.0f * FIELD, c.y + 23.0f * FIELD);
        text("FREQ", c.x + 44.0f * FIELD, c.y + 23.0f * FIELD + PITCH);
        art([c](juce::Graphics &g) {
            juce::Path arc;
            arc.addCentredArc(c.x, c.y, 32.5f * FIELD, 32.5f * FIELD, 0.0f, juce::degreesToRadians(24.0f), juce::degreesToRadians(132.0f), true);
            drawLines(g, arc, dim::thin);
        });
    }
    const float mixHead = ux(1745.0f);
    art([mixHead](juce::Graphics &g) { drawMiniHeader(g, {mixHead, ROW[0], RIGHT - mixHead, dim::band}, "VCO-1", "VCO-2"); });
    dots(knob(MIX, -1, 1791, 0, "SOURCE MIX"), POT, dim::dotRing * FIELD);

    // ------------------------------------------------------------------- row 2 ---
    header(CONTROLS, 493, 1, "HPF");
    fader(HPF, 460, 1, "CUTOFF");

    header(500, 981, 1, "VCF");
    ladder(1, ux(533.0f) - (dim::slotW * 0.5f + dim::stub) * FIELD, ux(606.0f) + (dim::slotW * 0.5f + dim::stub) * FIELD);
    fader(CUTOFF, 533, 1, "CUTOFF", false);
    fader(RESO, 606, 1, "RES", false);
    twoWay(slide(SLOPE, -1, 671, 1), "SLOPE", juce::CharPointer_UTF8("\xe2\x88\x92" "12dB"), juce::CharPointer_UTF8("\xe2\x88\x92" "24dB"));
    fader(FLT_LFO_MOD, 736, 1, "LFO MOD");
    fader(ENV_MOD, 809, 1, "ENV MOD");
    twoWay(slide(ENV_MOD_SRC, -1, 874, 1), "", "ENV-1", "ENV-2");
    fader(KEY_FOLLOW, 939, 1, "KEY FOLLOW");

    header(988, 1117, 1, "VCA");
    fader(AMP_LEVEL, 1012, 1, "LEVEL");
    fourWay(slide(AMP_LFO_MOD, -1, 1077, 1), "LFO MOD", {"3", "2", "1", "0"});

    header(1124, 1447, 1, "ENV-1");
    ladder(1, ux(1142.0f) - (dim::slotW * 0.5f + dim::stub) * FIELD, ux(1361.0f) + (dim::slotW * 0.5f + dim::stub) * FIELD);
    fader(ENV1_A, 1142, 1, "A", false);
    fader(ENV1_D, 1215, 1, "D", false);
    fader(ENV1_S, 1288, 1, "S", false);
    fader(ENV1_R, 1361, 1, "R", false);
    {
        // POLARITY: the envelope above, inverted below
        const auto pol = slide(ENV1_POL, -1, 1426, 1);
        art([pol](juce::Graphics &g) {
            const auto icon = juce::Rectangle<float>(18.0f, dim::legend);
            drawEnvelope(g, icon.withCentre({pol.getCentreX(), pol.getCentreY() - TITLE + PITCH + dim::legend * 0.5f}), false);
            drawEnvelope(g, icon.withCentre({pol.getCentreX(), pol.getBottom() + 5.4f + dim::legend * 0.5f}), true);
        });
    }

    header(1454, RIGHT, 1, "ENV-2");
    ladder(1, ux(1491.0f) - (dim::slotW * 0.5f + dim::stub) * FIELD, ux(1710.0f) + (dim::slotW * 0.5f + dim::stub) * FIELD);
    fader(ENV2_A, 1491, 1, "A", false);
    fader(ENV2_D, 1564, 1, "D", false);
    fader(ENV2_S, 1637, 1, "S", false);
    fader(ENV2_R, 1710, 1, "R", false);
    fourWay(slide(ENV_KEY_FOLLOW, -1, 1771, 1), "KEY FOLLOW", {"1+2", "ENV-2", "ENV-1", "OFF"});

    // ------------------------------------------------------------------- row 3 ---
    // wider scales than rows 1-2, for the words; the parts an even gap apart, twice that between sections
    header(LEFT, 421, 2, "UNISON");
    text("POLY", 114, r3 - TITLE);
    mapKey(key(juce::Rectangle<float>(dim::keyW, dim::keyH).withCentre({114.0f, r3}),
               [this] {
                   proc.setValue(perfParam(UNISON_POLY), proc.value(perfParam(UNISON_POLY)) ? 0 : 1);
                   touch(perfParam(UNISON_POLY));
               },
               [this] { return proc.value(perfParam(UNISON_POLY)) != 0; }),
           perfParam(UNISON_POLY));
    text("ANALOG", 167, r3 - TITLE);
    auto *analogKey = static_cast<Key *>(key(
        juce::Rectangle<float>(dim::keyW, dim::keyH).withCentre({167.0f, r3}),
        [this] {
            auto s = proc.extendedSettings();
            s.rt.unisonModel = (s.rt.unisonModel == 1) ? 2 : ((s.rt.unisonModel == 2) ? 0 : 1);
            proc.applyExtendedSettings(s);
            message(s.rt.unisonModel == 1 ? "UNISON: ANALOG (60%)"
                  : s.rt.unisonModel == 2 ? "UNISON: ANALOG FULL"
                                          : "UNISON: CLASSIC");
        },
        [this] { return proc.extendedSettings().rt.unisonModel > 0; }));
    analogKey->setComponentID("unison_analog");
    analogKey->setTitle("Analog Unison");
    analogKey->setDescription("Left-click: cycle Analog 60% / Full / Classic. Right-click: Body & Vintage.");
    analogKey->onMenu = [this](juce::Component &c) {
        const auto ext = proc.extendedSettings();
        juce::PopupMenu m;
        m.addSectionHeader("Analog Unison Model");
        m.addItem(1, "Analog (60% detune - Default)", true, ext.rt.unisonModel == 1);
        m.addItem(2, "Analog (100% full detune)", true, ext.rt.unisonModel == 2);
        m.addItem(3, "Classic (digital)", true, ext.rt.unisonModel == 0);
        m.addSeparator();
        m.addSectionHeader("Fundamental Body Anchor");
        m.addItem(10, "100% (Full bass lock)", true, ext.rt.unisonBody >= 0.90f);
        m.addItem(11, "75%", true, ext.rt.unisonBody >= 0.65f && ext.rt.unisonBody < 0.90f);
        m.addItem(12, "50%", true, ext.rt.unisonBody >= 0.40f && ext.rt.unisonBody < 0.65f);
        m.addItem(13, "25%", true, ext.rt.unisonBody > 0.05f && ext.rt.unisonBody < 0.40f);
        m.addItem(14, "0% (Off)", true, ext.rt.unisonBody <= 0.05f);
        m.addSeparator();
        m.addSectionHeader("Analog Card Trim & Drift");
        m.addItem(20, "100% (Calibrated vintage)", true, ext.rt.unisonVintage >= 0.75f);
        m.addItem(21, "50%", true, ext.rt.unisonVintage > 0.15f && ext.rt.unisonVintage < 0.75f);
        m.addItem(22, "0% (Clean)", true, ext.rt.unisonVintage <= 0.15f);
        juce::Component::SafePointer<Panel> self(this);
        m.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(c.getScreenBounds()), [self](int choice) {
            if (self == nullptr || choice == 0)
                return;
            auto cur = self->proc.extendedSettings();
            switch (choice) {
            case 1: cur.rt.unisonModel = 1; break;
            case 2: cur.rt.unisonModel = 2; break;
            case 3: cur.rt.unisonModel = 0; break;
            case 10: cur.rt.unisonBody = 1.0f; break;
            case 11: cur.rt.unisonBody = 0.75f; break;
            case 12: cur.rt.unisonBody = 0.50f; break;
            case 13: cur.rt.unisonBody = 0.25f; break;
            case 14: cur.rt.unisonBody = 0.0f; break;
            case 20: cur.rt.unisonVintage = 1.0f; break;
            case 21: cur.rt.unisonVintage = 0.5f; break;
            case 22: cur.rt.unisonVintage = 0.0f; break;
            default: break;
            }
            self->proc.applyExtendedSettings(cur);
            self->message(cur.rt.unisonModel == 1 ? "UNISON: ANALOG (60%)"
                        : cur.rt.unisonModel == 2 ? "UNISON: ANALOG FULL"
                                                  : "UNISON: CLASSIC");
            self->repaint();
        });
    };
    dots(knob(-1, perfParam(UNISON_VOICES), 236, 2, "VOICES"), POT);
    dots(knob(-1, perfParam(UNISON_DETUNE), 309, 2, "DETUNE"), POT);
    dots(knob(-1, perfParam(UNISON_SPREAD), 382, 2, "SPREAD"), POT);

    header(CONTROLS, 800, 2, "VOICE");
    knob(ASSIGN, -1, 521, 2, "ASSIGN", {"POLY1", "POLY2", "SOLO", "UNISON"}, nullptr, 150.0f);
    twoWay(slide(PORTA_SW, -1, 635, 2), "", "ON", "OFF");
    text("PORTAMENTO", (635.0f + 691.0f) * 0.5f, ROW[2] + NAME);
    dots(knob(PORTA_TIME, -1, 691, 2, ""), POT);
    dots(knob(BEND_RANGE, -1, 762, 2, "BEND RANGE"), POT);

    header(807, 1239, 2, "ARPEGGIO");
    knob(-1, perfParam(ARP), 883, 2, "MODE", {"OFF", "UP", "DOWN", "U&D", "RND"}, nullptr, 180.0f);
    knob(-1, perfParam(ARP_RANGE), 1003, 2, "RANGE", {"1", "2", "3", "4"});
    knob(-1, perfParam(ARP_RATE), 1115, 2, "RATE", {"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"}, nullptr, 180.0f);
    text("HOLD", 1213, r3 - TITLE);
    mapKey(key(juce::Rectangle<float>(dim::keyW, dim::keyH).withCentre({1213.0f, r3}),
               [this] { proc.setValue(perfParam(HOLD), proc.value(perfParam(HOLD)) ? 0 : 1); },
               [this] { return proc.value(perfParam(HOLD)) != 0; }),
           perfParam(HOLD));

    header(1246, 1371, 2, "CLOCK");
    dots(knob(-1, perfParam(TEMPO), 1286, 2, ""), POT);
    namedLed("TEMPO", 1286, ROW[2] + NAME, [this] { return proc.beatLed.load() ? 1.0f : 0.0f; });
    twoWay(slide(-1, perfParam(HOST_SYNC), 1345, 2), "SYNC", "HOST", "INT");

    header(1378, 1603, 2, "CHORUS");
    knob(-1, perfParam(CHORUS), 1454, 2, "MODE", {"OFF", "I", "II", "I+II", "CE-1"}, nullptr, 180.0f);
    dots(knob(-1, perfParam(CE1_INTENSITY), 1565, 2, "INTENSITY"), POT);

    header(1610, RIGHT, 2, "DELAY");
    dots(knob(DELAY_LEVEL, -1, 1649, 2, "LEVEL"), POT);
    dots(knob(DELAY_TIME, -1, 1720, 2, "TIME"), POT);
    dots(knob(DELAY_FEEDBACK, -1, 1790, 2, "FEEDBACK"), POT);

    // ------------------------------------------------------------------ the keys ---
    // four cells between two rules: VOLUME, PATCH NUMBER, the LCD module, PATCH PRESET
    // and the part keys
    art([](juce::Graphics &g) {
        for (float y : {BLOCK_TOP, BLOCK_BOTTOM})
            drawRule(g, {{LEFT, y}, {RIGHT, y}}, dim::frameRule);
        for (float x : {236.5f, 698.0f, 1118.0f})
            drawRule(g, {{x, BLOCK_TOP}, {x, BLOCK_BOTTOM}});
    });
    const auto face = [](float cx) { return juce::Rectangle<float>(dim::keyW, dim::keyH).withCentre({cx, KEYS + dim::keyH * 0.5f}); };
    const auto soft = [](int i) { return juce::Rectangle<float>(dim::keyW, 16.0f).withCentre({740.0f + 56.0f * (float)i, SOFT + 8.0f}); };

    const juce::Point<float> volume(162.0f, KEYS + dim::keyH * 0.5f);
    namedLed("VOLUME", volume.x, GROUP, [this] { return proc.voicesNow.load() > 0 ? 1.0f : 0.0f; });
    add<Volume>(*this, volume);
    dots(volume, POT);

    bracket(face(271).getX(), face(663).getRight(), GROUP, "PATCH NUMBER", true);
    for (int k = 0; k < 8; k++) {
        const float x = 271.0f + 56.0f * (float)k;
        text(juce::String(k + 1), x, NUMBER);
        stepKeys(key(face(x), nullptr, [this, k] {
            if (seqMode)
                return stepLit(k);
            return proc.partProgram(proc.editPart.load()) == bank * 8 + k;
        }), k, [this, k] { patchKey(k); }, nullptr);
    }

    const auto bezel = juce::Rectangle<float>(712.0f, GROUP, 392.0f, KEYS + dim::keyH - GROUP);
    art([bezel](juce::Graphics &g) { drawLcdWindow(g, bezel); });
    lcd = add<Lcd>(*this, bezel);
    const char *const SOFT_KEYS[7] = {"BANK \xe2\x88\x92", "BANK +", "PREV", "NEXT", "WRITE", "IMPORT", "MENU"};
    for (int i = 0; i < 7; i++)
        text(juce::CharPointer_UTF8(SOFT_KEYS[i]), soft(i).getCentreX(), HINT);
    auto *bankPrev = static_cast<Key *>(key(soft(0), [this] {
        if (seqMode) {
            proc.setValue(perfParam(SEQ_PATTERN), (proc.value(perfParam(SEQ_PATTERN)) + NPATTERN - 1) % NPATTERN);
            return;
        }
        const int banks = (proc.programCount() + 7) / 8;
        bank = (bank + banks - 1) % banks;
        message("BANK " + juce::String(bank + 1));
    }, nullptr));
    auto *bankNext = static_cast<Key *>(key(soft(1), [this] {
        if (seqMode) {
            proc.setValue(perfParam(SEQ_PATTERN), (proc.value(perfParam(SEQ_PATTERN)) + 1) % NPATTERN);
            return;
        }
        const int banks = (proc.programCount() + 7) / 8;
        bank = (bank + 1) % banks;
        message("BANK " + juce::String(bank + 1));
    }, nullptr));
    bankPrev->onMenu = bankNext->onMenu = [this](juce::Component &c) {
        if (seqMode)
            proc.midiCc.showMenu(proc.param(perfParam(SEQ_PATTERN))->paramID, c);
    };
    auto *prev = (Key *)key(soft(2), [this] { stepPatch(-1); }, nullptr);
    auto *next = (Key *)key(soft(3), [this] { stepPatch(1); }, nullptr);
    prev->repeats = next->repeats = true;
    key(soft(4), [this] { writeDialog(); }, nullptr);
    key(soft(5), [this] { importPatches(); }, nullptr);
    key(soft(6), [this] { setupMenu(lcd->getScreenBounds()); }, nullptr);

    bracket(face(1146).getX(), face(1538).getRight(), GROUP, "PATCH PRESET", true);
    bracket(face(1146).getX(), face(1538).getRight(), HINT, "HOLD TO STORE", false);
    for (int k = 0; k < 8; k++) {
        const float x = 1146.0f + 56.0f * (float)k;
        text(juce::String(k + 1), x, NUMBER);
        stepKeys(key(face(x), nullptr, [this, k] {
            if (seqMode)
                return stepLit(8 + k);
            return lastPreset == k;
        }), 8 + k, nullptr, [this, k](bool held) {
            if (held)
                return;
            proc.recallPreset(k);
            lastPreset = k;
            bank = proc.partProgram(proc.editPart.load()) / 8;
            message("PATCH PRESET " + juce::String(k + 1));
        });
    }

    text("UPPER/", 1637, NUMBER - PITCH);
    text("LOWER", 1637, NUMBER);
    key(face(1637), [this] {
        if (proc.value(perfParam(KEY_MODE)) == KM_WHOLE) {
            message("LOWER: DUAL OR SPLIT");
            return;
        }
        proc.editPart = proc.editPart.load() == UPPER ? LOWER : UPPER;
        proc.markSessionStateDirty();
        bank = proc.partProgram(proc.editPart.load()) / 8;
        message(proc.editPart.load() == UPPER ? "UPPER PART" : "LOWER PART");
    }, [this] { return proc.editPart.load() == LOWER; });
    text("DUAL", 1693, NUMBER);
    mapKey(key(face(1693), [this] {
        const int mode = (proc.value(perfParam(KEY_MODE)) + 1) % NKEYMODE;
        proc.setValue(perfParam(KEY_MODE), mode);
        if (mode == KM_WHOLE)
            proc.editPart = UPPER;
        static const char *const MODES[NKEYMODE] = {"WHOLE", "DUAL", "SPLIT AT "};
        juce::String said = MODES[mode];
        if (mode == KM_SPLIT)
            said << juce::MidiMessage::getMidiNoteName(proc.value(perfParam(SPLIT_POINT)), true, true, 4);
        message(said);
    }, [this] { return proc.value(perfParam(KEY_MODE)) != KM_WHOLE; }), perfParam(KEY_MODE));
    text("SEQ", 1749, NUMBER);
    key(face(1749), [this] {
        seqMode = !seqMode;
        if (!seqMode)
            heldStep = -1;
        message(seqMode ? "SEQ: KEYS ARE STEPS" : "SEQ OFF");
    }, [this] { return seqMode; });
    text("PLAY", 1805, NUMBER);
    mapKey(key(face(1805), [this] { proc.setValue(perfParam(SEQ_PLAY), proc.value(perfParam(SEQ_PLAY)) ? 0 : 1); },
               [this] { return proc.value(perfParam(SEQ_PLAY)) != 0; }),
           perfParam(SEQ_PLAY));

    add<Jp08Wheel>(*this, PITCH_SLOT, true)->setComponentID("wheel:pitch");
    add<Jp08Wheel>(*this, MOD_SLOT, false)->setComponentID("wheel:mod");
    add<Jp08Keyboard>(proc.keyboardState, KB_WELL)->setComponentID("keyboard:jp08");
}

// ------------------------------------------------------------------------------- painting ---
void Panel::paintBackground(juce::Graphics &g)
{
    const juce::Rectangle<float> upperFace(EAR, 0.0f, (float)W - 2.0f * EAR, UPPER_H);
    const juce::Rectangle<float> lowerDeck(EAR, UPPER_H, (float)W - 2.0f * EAR, (float)H - UPPER_H);
    drawFace(g, upperFace);
    drawKeyboardDeck(g, lowerDeck, PITCH_SLOT, MOD_SLOT, KB_WELL);
    drawRackEar(g, {0.0f, 0.0f, EAR, (float)H}, true);
    drawRackEar(g, {upperFace.getRight(), 0.0f, EAR, (float)H}, false);
    for (auto &a : arts)
        a(g);
    drawLight(g, upperFace);
}

void Panel::paint(juce::Graphics &g)
{
    const float sc = g.getInternalContext().getPhysicalPixelScaleFactor();   // includes the panel's transform
    if (background.isNull() || std::abs(sc - backgroundScale) > 0.01f) {
        backgroundScale = sc;
        background = juce::Image(juce::Image::RGB, juce::jmax(1, (int)std::ceil(W * sc)), juce::jmax(1, (int)std::ceil(H * sc)), true);
        juce::Graphics bg(background);
        bg.addTransform(juce::AffineTransform::scale(sc));
        paintBackground(bg);
    }
    if (litFrame_.getWidth() != background.getWidth() || litFrame_.getHeight() != background.getHeight())
        litFrame_ = juce::Image(juce::Image::ARGB, background.getWidth(), background.getHeight(), false);
    const auto area = g.getClipBounds();
    {
        juce::Graphics frame(litFrame_);
        frame.reduceClipRegion(panelAreaIn(litFrame_, area));
        frame.drawImageAt(background, 0, 0);
    }
    addEmissiveBloom(litFrame_, bloomSrc_, bloomTmp_, *this, area, sc);
    const int srcH = juce::jlimit(1, litFrame_.getHeight(), (int)std::lround((float)visiblePanelHeight() * backgroundScale));
    g.drawImage(litFrame_, 0, 0, getWidth(), getHeight(), 0, 0, litFrame_.getWidth(), srcH);
}

void Panel::timerCallback()
{
    const int part = proc.editPart.load(), cur = proc.partProgram(part);
    if (cur != shownProgram) {                   // the program changed from outside: MIDI or the host
        shownProgram = cur;
        bank = cur / 8;
    }
    // Step input: a note played while a step key is held becomes its note.
    if (seqMode && heldStep >= 0 && proc.noteCount.load() != heldNotes) {
        heldNotes = proc.noteCount.load();
        const int index = proc.value(perfParam(SEQ_PATTERN));
        Pattern pt = proc.pattern(index);
        pt.note[heldStep] = (uint8_t)proc.lastNote.load();
        pt.velocity[heldStep] = (uint8_t)juce::jmax(1, proc.lastVelocity.load());
        if (pt.sw[heldStep] == ST_OFF)
            pt.sw[heldStep] = ST_ON;
        proc.setPattern(index, pt);
        shownStep = heldStep;
        stepWritten = true;
    }
    for (auto *l : live)
        l->poll();
    const juce::String l0 = lcdLine(0), l1 = lcdLine(1);
    if (l0 != shownLines[0] || l1 != shownLines[1]) {
        shownLines[0] = l0;
        shownLines[1] = l1;
        repaint(lcd->getBounds().expanded(BLOOM_REACH));
    }
}

void Panel::setKeyboardDeckVisible(bool visible)
{
    if (!visible)
        cancelPerformanceDrag();
    keyboardDeckVisible_ = visible;
    for (const char *id : {"wheel:pitch", "wheel:mod", "keyboard:jp08"}) {
        if (auto *c = findChildWithID(id))
            c->setVisible(visible);
    }
    setSize(W, visiblePanelHeight());
    repaint();
}

void Panel::cancelPerformanceDrag()
{
    for (const char *id : {"wheel:pitch", "wheel:mod"})
        if (auto *w = dynamic_cast<Jp08Wheel *>(findChildWithID(id)))
            w->cancelDrag();
    if (auto *kb = dynamic_cast<Jp08Keyboard *>(findChildWithID("keyboard:jp08")))
        kb->cancelDrag();
}

/* ============================================================================== the editor === */
Am08Editor::Am08Editor(Am08Processor &p) : AudioProcessorEditor(&p), proc(p), panel(p)
{
    // Keep Am08Panel as child 0 so OpenAm08Shot finds it via getChildComponent(0).
    addAndMakeVisible(panel);
    setLookAndFeel(&panel.getLookAndFeel());

    suite::SuiteToolbar::Callbacks tcb;
    tcb.onOpenBrowser = [this] { toggleBrowser(); };
    tcb.onPrevPatch = [this] { panel.stepPatch(-1); };
    tcb.onNextPatch = [this] { panel.stepPatch(1); };
    tcb.onUndo = [this] { proc.undo(); };
    tcb.onRedo = [this] { proc.redo(); };
    tcb.onSelectAb = [this](int slot) { proc.selectAbSlot(slot); };
    tcb.onCopyAb = [this] { proc.copyAbSlot(); };
    tcb.onPanic = [this] {
        panel.cancelPerformanceDrag();
        proc.command(Am08Processor::C_PANIC);
    };
    tcb.onMasterVolumeChanged = [this](float db) {
        auto s = proc.extendedSettings();
        s.rt.masterVolumeDb = db;
        proc.applyExtendedSettings(s);
    };
    tcb.onLimiterModeChanged = [this](int mode) {
        auto s = proc.extendedSettings();
        s.rt.limiterMode = mode;
        proc.applyExtendedSettings(s);
    };
    tcb.onMasterLockToggled = [this](bool locked) {
        auto s = proc.extendedSettings();
        s.rt.lockMasterSection = locked;
        proc.applyExtendedSettings(s);
    };
    tcb.onTogglePostFx = [this] {
        auto s = proc.extendedSettings();
        s.rt.postFx.enabled = !s.rt.postFx.enabled;
        proc.applyExtendedSettings(s);
    };
    tcb.onZoomSelected = [this](float scale) { applyScale(scale); };
    tcb.onToggleKeyboard = [this] { toggleKeyboard(); };
    tcb.onOpenSettings = [this] { toggleSettings(); };
    tcb.onRenderWav = [this] { return proc.renderPreviewWav(); };
    tcb.onRenderMidi = [this] { return proc.renderPatternMidiFile(); };

    toolbar_ = std::make_unique<suite::SuiteToolbar>(std::move(tcb), true, true, true);
    addAndMakeVisible(*toolbar_);
    addAndMakeVisible(hoverBar_);

    setWantsKeyboardFocus(proc.extendedSettings().qwertyCaptureEnabled);
    panel.setKeyboardDeckVisible(proc.extendedSettings().keyboardVisible);
    hoverBar_.setVisible(proc.extendedSettings().hoverBarEnabled);
    syncThemeAndChrome();

    const double W = Am08Panel::W;
    const double H = (double)panel.visiblePanelHeight();
    auto area = juce::Rectangle<int>(0, 0, 1920, 1080);
    if (auto *d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        area = d->userArea;
    const int chromeH = kTopBarH + (hoverBar_.isVisible() ? kBottomBarH : 0);
    const double fit = juce::jlimit(0.4, 1.6, juce::jmin((area.getWidth() - 40) / W, (area.getHeight() - 90 - chromeH) / H));
    setResizable(true, true);
    setResizeLimits((int)(W * 0.4), (int)(H * 0.4) + chromeH, (int)(W * 2.0), (int)(H * 2.0) + chromeH);
    double s = proc.uiScaleSet ? (double)proc.uiScale.load() : winsize::last("OpenAM-08", juce::jmin(fit, 0.75));
    s = juce::jlimit(0.4, fit, s);
    sized = true;
    setSize((int)std::lround(W * s), totalHeightForScale((float)s));
    if (toolbar_ != nullptr)
        toolbar_->setZoomPercent((int)std::lround(s * 100.0));
    timerCallback();
    startTimerHz(30);
}

Am08Editor::~Am08Editor()
{
    stopTimer();
    fileChooser_.reset();
    setLookAndFeel(nullptr);
}

int Am08Editor::totalHeightForScale(float scale) const noexcept
{
    const int chromeH = kTopBarH + (hoverBar_.isVisible() ? kBottomBarH : 0);
    return (int)std::lround((double)panel.visiblePanelHeight() * (double)scale) + chromeH;
}

void Am08Editor::applyScale(float scale)
{
    const double W = Am08Panel::W;
    const double H = (double)panel.visiblePanelHeight();
    const int chromeH = kTopBarH + (hoverBar_.isVisible() ? kBottomBarH : 0);
    double s = (double)scale;
    if (scale <= 0.0f) {
        auto area = juce::Rectangle<int>(0, 0, 1920, 1080);
        if (auto *d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            area = d->userArea;
        s = juce::jlimit(0.4, 2.0, juce::jmin((area.getWidth() - 40) / W, (area.getHeight() - 90 - chromeH) / H));
    }
    s = juce::jlimit(0.4, 2.0, s);
    setSize((int)std::lround(W * s), totalHeightForScale((float)s));
}

void Am08Editor::paint(juce::Graphics &g)
{
    g.fillAll(juce::Colour(0xff14161a));
}

void Am08Editor::resized()
{
    const int w = getWidth();
    const int h = getHeight();
    if (toolbar_ != nullptr) {
        // The toolbar controls need 853 px. A narrower editor scales the toolbar down.
        const float barScale = w > 0 ? std::min(1.0f, (float)w / 853.0f) : 1.0f;
        toolbar_->setBounds(0, 0, juce::roundToInt((float)w / barScale), kTopBarH);
        toolbar_->setTransform(juce::AffineTransform::scale(barScale));
    }
    const int bottomH = hoverBar_.isVisible() ? kBottomBarH : 0;
    if (bottomH > 0)
        hoverBar_.setBounds(0, h - bottomH, w, bottomH);

    const int availH = std::max(1, h - kTopBarH - bottomH);
    const float sx = (float)w / (float)Am08Panel::W;
    const float sy = (float)availH / (float)panel.visiblePanelHeight();
    const float s = std::min(sx, sy);
    const float drawW = (float)Am08Panel::W * s;
    const float drawH = (float)panel.visiblePanelHeight() * s;
    const float ox = std::floor(((float)w - drawW) * 0.5f);
    const float oy = (float)kTopBarH + std::floor(((float)availH - drawH) * 0.5f);
    panel.setBounds(0, 0, Am08Panel::W, panel.visiblePanelHeight());
    panel.setTransform(juce::AffineTransform::scale(s).translated(ox, oy));

    const auto overlayBounds = juce::Rectangle<int>(10, kTopBarH + 6, std::max(100, w - 20), std::max(100, availH - 12));
    if (browser_ != nullptr && browser_->isVisible())
        browser_->setBounds(overlayBounds);
    if (settings_ != nullptr && settings_->isVisible())
        settings_->setBounds(overlayBounds);

    if (!sized)
        return;
    if (toolbar_ != nullptr)
        toolbar_->setZoomPercent((int)std::lround(s * 100.0f));
    proc.uiScale = s;
    proc.uiScaleSet = true;
    winsize::remember("OpenAM-08", (double)s);
    proc.markSessionStateDirty();
}

void Am08Editor::syncThemeAndChrome()
{
    const auto theme = suite::ToolbarTheme::forTheme(proc.extendedSettings().theme, juce::Colour(0xffe07a2f));
    if (toolbar_ != nullptr)
        toolbar_->setTheme(theme);
    hoverBar_.setTheme(theme);
    if (browser_ != nullptr)
        browser_->setTheme(theme);
    if (settings_ != nullptr)
        settings_->setTheme(theme);
    tooltips.setEnabledState(proc.extendedSettings().tooltipsEnabled);
}

void Am08Editor::timerCallback()
{
    if (toolbar_ != nullptr) {
        const int part = proc.editPart.load();
        const juce::String pfx = (part == UPPER) ? "U: " : "L: ";
        toolbar_->setPatchDisplay(pfx + proc.programName(part), proc.edited(part));
        toolbar_->setUndoState(proc.canUndo(), proc.canRedo());
        toolbar_->setAbState(proc.activeAbSlot());
        const auto &rt = proc.extendedSettings().rt;
        toolbar_->setMasterState(rt.masterVolumeDb, rt.limiterMode, rt.lockMasterSection);
        toolbar_->setPostFxActive(rt.postFx.enabled);
        toolbar_->setKeyboardVisibleState(panel.isKeyboardDeckVisible());
        toolbar_->updateTelemetry(proc.peakL.load(std::memory_order_relaxed),
                                  proc.peakR.load(std::memory_order_relaxed),
                                  proc.limiterGrDb.load(std::memory_order_relaxed),
                                  proc.clipHold.exchange(false, std::memory_order_relaxed),
                                  proc.voicesNow.load(std::memory_order_relaxed),
                                  proc.cpuPercent.load(std::memory_order_relaxed));
    }
    updateHoverInfo();
}

void Am08Editor::updateHoverInfo()
{
    if (!hoverBar_.isVisible())
        return;
    if (proc.midiCc.isLearning()) {
        hoverBar_.setInfo(proc.midiCc.learningDisplayName(), "", -1, false, true,
                          "Listening for incoming MIDI CC (Esc or click banner to cancel)");
        return;
    }
    auto *under = juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse();
    if (under == nullptr || !isParentOf(under)) {
        hoverBar_.clearInfo();
        return;
    }
    for (auto *c = under; c != nullptr && c != this; c = c->getParentComponent()) {
        const auto id = c->getComponentID();
        if (auto *p = proc.apvts.getParameter(id)) {
            const float val = proc.midiCc.valueFor(id);
            const auto fmt = p->getText(p->convertTo0to1(val), 48);
            const int cc = proc.midiCc.assignment(id);
            const bool locked = proc.midiCc.isLocked(id);
            hoverBar_.setInfo(p->getName(64), fmt, cc, locked, proc.midiCc.isLearning(id), c->getDescription());
            return;
        }
        if (id == "unison_analog") {
            const int m = proc.extendedSettings().rt.unisonModel;
            const juce::String val = m == 1 ? "Analog (60%)" : (m == 2 ? "Analog Full" : "Classic");
            hoverBar_.setInfo("Unison Model", val, -1, false, false, c->getDescription());
            return;
        }
    }
    hoverBar_.clearInfo();
}

bool Am08Editor::keyPressed(const juce::KeyPress &key)
{
    if (dynamic_cast<juce::TextEditor *>(juce::Component::getCurrentlyFocusedComponent()) != nullptr)
        return false;
    if (key == juce::KeyPress::escapeKey) {
        if (proc.midiCc.isLearning()) { proc.midiCc.cancelLearn(); return true; }
        if (browser_ != nullptr && browser_->isVisible()) { browser_->setVisible(false); return true; }
        if (settings_ != nullptr && settings_->isVisible()) { settings_->setVisible(false); return true; }
        panel.cancelPerformanceDrag();
        proc.command(Am08Processor::C_PANIC);
        return true;
    }
    if ((browser_ != nullptr && browser_->isVisible()) || (settings_ != nullptr && settings_->isVisible()))
        return false;
    if (key.getModifiers().isCommandDown() && !key.getModifiers().isAltDown()) {
        if (key.getKeyCode() == 'z' || key.getKeyCode() == 'Z') {
            if (key.getModifiers().isShiftDown()) {
                proc.redo();
                return true;
            }
            proc.undo();
            return true;
        }
        if (key.getKeyCode() == 'y' || key.getKeyCode() == 'Y') {
            proc.redo();
            return true;
        }
    }
    return false;
}

bool Am08Editor::isInterestedInFileDrag(const juce::StringArray &files)
{
    for (const auto &f : files) {
        const auto ext = juce::File(f).getFileExtension().toLowerCase();
        if (ext == ".prm" || ext == ".fxp" || ext == ".zip" || ext == ".scl" || ext == ".tun" || ext == ".kbm")
            return true;
    }
    return false;
}

void Am08Editor::filesDropped(const juce::StringArray &files, int, int)
{
    for (const auto &path : files)
        proc.importPatchFile(juce::File(path));
    if (browser_ != nullptr)
        browser_->reload();
}

void Am08Editor::toggleKeyboard()
{
    const bool next = !panel.isKeyboardDeckVisible();
    auto s = proc.extendedSettings();
    s.keyboardVisible = next;
    proc.applyExtendedSettings(s);
    panel.setKeyboardDeckVisible(next);
    const float curScale = std::clamp(proc.uiScale.load(), 0.4f, 2.0f);
    setSize((int)std::lround((double)Am08Panel::W * (double)curScale), totalHeightForScale(curScale));
}

void Am08Editor::toggleBrowser()
{
    if (settings_ != nullptr)
        settings_->setVisible(false);
    if (browser_ == nullptr) {
        suite::PatchBrowserComponent::Callbacks cb;
        cb.onLoadPatch = [this](const suite::PatchRecord &rec) { proc.loadPatchRecord(rec); };
        cb.onAutoAudition = [this] { proc.triggerAutoAudition(); };
        cb.onStopAudition = [this] { proc.stopAutoAudition(); };
        cb.onSavePatch = [this](const juce::String &name, const juce::String &) {
            proc.writeProgram(name);
            if (browser_ != nullptr) browser_->reload();
        };
        cb.onSavePatchAs = cb.onSavePatch;
        cb.onRevertPatch = [this] { proc.revertPatch(); };
        cb.onInitPatch = [this] { proc.initPatch(); };
        cb.onMutatePatch = [this](float amt) { proc.mutatePatch(amt); };
        cb.onCopyPatch = [this] { proc.copyPatchClipboard(); };
        cb.onPastePatch = [this] { proc.pastePatchClipboard(); };
        cb.onImportFiles = [this] {
            fileChooser_ = std::make_unique<juce::FileChooser>("Import OpenAM-08 Patch / Pack", juce::File(), "*.PRM;*.prm;*.fxp;*.zip");
            fileChooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                      | juce::FileBrowserComponent::canSelectMultipleItems,
                [safe = juce::Component::SafePointer<Am08Editor>(this)](const juce::FileChooser &fc) {
                    if (safe == nullptr)
                        return;
                    for (const auto &f : fc.getResults()) safe->proc.importPatchFile(f);
                    if (safe->browser_ != nullptr) safe->browser_->reload();
                });
        };
        cb.onExportSyx = [this] {
            fileChooser_ = std::make_unique<juce::FileChooser>("Export OpenAM-08 .PRM", juce::File(), "*.PRM");
            fileChooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                [safe = juce::Component::SafePointer<Am08Editor>(this)](const juce::FileChooser &fc) {
                    if (safe == nullptr)
                        return;
                    if (fc.getResult() != juce::File()) safe->proc.exportCurrentPatchPrm(fc.getResult());
                });
        };
        cb.exportSyxLabel = "Exp .PRM";
        cb.onExportZip = [this] {
            fileChooser_ = std::make_unique<juce::FileChooser>("Export OpenAM-08 Pack (.zip)", juce::File(), "*.zip");
            fileChooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                [safe = juce::Component::SafePointer<Am08Editor>(this)](const juce::FileChooser &fc) {
                    if (safe == nullptr)
                        return;
                    if (fc.getResult() != juce::File()) safe->proc.exportPatchPackZip(fc.getResult());
                });
        };
        cb.onCreateUserBank = [this](const juce::String &n) { proc.createUserBank(n); if (browser_) browser_->reload(); };
        cb.onRenameUserBank = [this](const juce::String &id, const juce::String &n) { proc.renameUserBank(id, n); if (browser_) browser_->reload(); };
        cb.onDuplicateUserBank = [this](const juce::String &id) { proc.duplicateUserBank(id); if (browser_) browser_->reload(); };
        cb.onDeleteUserBank = [this](const juce::String &id) { proc.deleteUserBank(id); if (browser_) browser_->reload(); };
        cb.onRescan = [this] { proc.rescanUser(); };
        cb.onClose = [this] { resized(); };

        browser_ = std::make_unique<suite::PatchBrowserComponent>(proc.patchManager(), std::move(cb));
        addChildComponent(*browser_);
        syncThemeAndChrome();
    }
    const bool show = !browser_->isVisible();
    if (show) {
        proc.refreshPatchBanks();
        browser_->reload();
    }
    browser_->setVisible(show);
    if (show)
        browser_->toFront(true);
    resized();
}

void Am08Editor::toggleSettings()
{
    if (browser_ != nullptr)
        browser_->setVisible(false);
    const bool show = settings_ == nullptr || !settings_->isVisible();
    if (show) {
        suite::HardwareRomInfo hw;
        hw.isHardwareEmulator = false;
        suite::ExtendedSettingsDialog::Callbacks cb;
        cb.onSettingsChanged = [this](const suite::ExtendedSettings &s) {
            const bool kbChanged = (s.keyboardVisible != panel.isKeyboardDeckVisible());
            proc.applyExtendedSettings(s);
            setWantsKeyboardFocus(s.qwertyCaptureEnabled);
            hoverBar_.setVisible(s.hoverBarEnabled);
            syncThemeAndChrome();
            if (kbChanged) {
                panel.setKeyboardDeckVisible(s.keyboardVisible);
                const int chromeH = kTopBarH + (hoverBar_.isVisible() ? kBottomBarH : 0);
                const double W = Am08Panel::W;
                const double H = (double)panel.visiblePanelHeight();
                setResizeLimits((int)(W * 0.4), (int)(H * 0.4) + chromeH, (int)(W * 2.0), (int)(H * 2.0) + chromeH);
                const float curScale = std::clamp(proc.uiScale.load(), 0.4f, 2.0f);
                setSize((int)std::lround(W * (double)curScale), totalHeightForScale(curScale));
                return;
            }
            resized();
        };
        cb.onSaveDefaults = [this] { proc.extendedSettings().saveDefaults("OpenAM-08"); };
        cb.onLoadScala = [this](const juce::File &f) { proc.loadScalaFiles(f); };
        cb.onLoadKbm = [this](const juce::File &f) {
            if (proc.extendedSettings().sclFilePath.isNotEmpty())
                proc.loadScalaFiles(juce::File(proc.extendedSettings().sclFilePath), f);
        };
        cb.onLoadTun = [this](const juce::File &f) { proc.loadTunFile(f); };
        cb.onResetTuning = [this] { proc.resetMicrotuning(); };
        cb.onSaveCcProfile = [this](const juce::File &f) { proc.midiCc.saveProfile(f); };
        cb.onLoadCcProfile = [this](const juce::File &f) { proc.midiCc.loadProfile(f); };
        cb.onClose = [this] { resized(); };

        // OpenAM-08 does not read these settings.
        suite::ExtendedSettingsCapabilities caps;
        caps.showSafetyBuffer = false;
        caps.showTurboMidi = false;
        caps.showMulticore = false;
        caps.showOpenGl = false;
        caps.showMacros = false;
        caps.showNotePriority = false;
        caps.showAuthenticDac = false;
        caps.hasPanelQuality = true;
        settings_ = std::make_unique<suite::ExtendedSettingsDialog>(
            proc.extendedSettings(), &proc.midiCc, &proc.mtsClient(), hw, std::move(cb), "OpenAM-08", std::move(caps));
        addChildComponent(*settings_);
        syncThemeAndChrome();
    }
    settings_->setVisible(show);
    if (show)
        settings_->toFront(true);
    resized();
}
