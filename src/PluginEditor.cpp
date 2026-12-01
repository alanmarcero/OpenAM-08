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
constexpr double SHOW_FOR = 1.6;                       /* a touched control on the LCD: seconds */
/* the rows: their headers' tops, their legends, the sliders' travel, the knobs' centres */
struct RowGeo {
    float header, legend, top, bottom, knob;
};
constexpr RowGeo ROWS[3] = {{92, 128, 160, 284, 222}, {322, 358, 390, 514, 452}, {552, 588, 0, 0, 638}};
constexpr float KEY_Y = 762.0f, SMALL_Y = 840.0f;
constexpr float PAD = 0.18f;                           /* a knob's part of its component: room for its shadow */

/* ------------------------------------------------------------------------- a parameter's control --- */
/* a control of one parameter: a part's patch parameter (the part UPPER/LOWER shows) or a fixed one. A right click maps
 * a MIDI controller to it, the wheel steps it, a double click sets its default, the LCD shows it while it is touched */
class Control : public juce::Component, public Panel::Live
{
public:
    Control(Panel &pn, int patchParam, int fixedParam) : panel(pn), patch(patchParam), fixed(fixedParam) {}
    int index() const { return patch >= 0 ? partParam(panel.proc.editPart.load(), patch) : fixed; }
    juce::RangedAudioParameter *param() const { return panel.proc.param(index()); }
    const ParamDef &def() const { return paramDef(index()); }
    int get() const { return panel.proc.value(index()); }
    void set(int v)
    {
        auto *q = param();
        q->setValueNotifyingHost(q->convertTo0to1((float)juce::jlimit(def().lo, def().hi, v)));
        panel.touch(index());
    }
    float pos() const { return def().hi > def().lo ? (float)(get() - def().lo) / (float)(def().hi - def().lo) : 0.0f; }
    void poll() override
    {
        const int v = get(), i = index();
        if (v == shown && i == shownIndex)
            return;
        shown = v;
        shownIndex = i;
        repaint();
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        right = e.mods.isPopupMenu();
        if (right) {
            panel.proc.midiCc.showMenu(param()->paramID, *this);
            return;
        }
        param()->beginChangeGesture();
        startY = e.position.y;
        startV = get();
        press(e);
        panel.touch(index());
    }
    void mouseDrag(const juce::MouseEvent &e) override
    {
        if (!right && !e.mods.isPopupMenu())
            drag(e, startY - e.position.y);
    }
    void mouseUp(const juce::MouseEvent &) override
    {
        if (!right)
            param()->endChangeGesture();
        right = false;
    }
    void mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w) override
    {
        if (std::abs(w.deltaY) < 1e-6f)
            return;
        const int d = w.deltaY > 0 ? 1 : -1;
        const int span = def().hi - def().lo;
        param()->beginChangeGesture();
        set(get() + d * (span > 32 && !e.mods.isShiftDown() ? 4 : 1));
        param()->endChangeGesture();
    }
    void mouseDoubleClick(const juce::MouseEvent &e) override
    {
        if (e.mods.isPopupMenu())
            return;
        auto *q = param();
        q->beginChangeGesture();
        q->setValueNotifyingHost(q->getDefaultValue());
        q->endChangeGesture();
        panel.touch(index());
    }

protected:
    virtual void press(const juce::MouseEvent &) {}
    /* dy: how far the mouse went up since the press */
    virtual void drag(const juce::MouseEvent &e, float dy) = 0;

    Panel &panel;
    int patch, fixed, shown = std::numeric_limits<int>::min(), shownIndex = -1, startV = 0;
    float startY = 0.0f;
    bool right = false;
};

/* -------------------------------------------------------------------------------- a fader --- */
class Fader : public Control
{
public:
    using Control::Control;
    void paint(juce::Graphics &g) override { drawSliderCap(g, getLocalBounds().toFloat().reduced(0.0f, 18.0f), pos(), isMouseButtonDown()); }

private:
    void drag(const juce::MouseEvent &e, float dy) override
    {
        const float travel = ((float)getHeight() - 36.0f) * (e.mods.isShiftDown() ? 4.0f : 1.0f);
        set(startV + (int)std::lround(dy / travel * (float)(def().hi - def().lo)));
    }
};

/* --------------------------------------------------------------------------------- a knob --- */
/* a pot (steps 0) or a rotary switch of so many positions; its body drawn once at the screen's density */
class Knob : public Control
{
public:
    Knob(Panel &pn, int patchParam, int fixedParam, int steps) : Control(pn, patchParam, fixedParam), n(steps) {}
    void paint(juce::Graphics &g) override
    {
        const float sc = g.getInternalContext().getPhysicalPixelScaleFactor();
        const auto r = getLocalBounds().toFloat().reduced((float)getWidth() * PAD);
        if (body.isNull() || std::abs(sc - bodyScale) > 0.01f) {
            bodyScale = sc;
            const auto all = getLocalBounds().toFloat();
            body = juce::Image(juce::Image::ARGB, juce::jmax(1, (int)std::ceil(all.getWidth() * sc)),
                               juce::jmax(1, (int)std::ceil(all.getHeight() * sc)), true);
            juce::Graphics bg(body);
            bg.addTransform(juce::AffineTransform::scale(sc));
            drawKnob(bg, r);
        }
        g.drawImage(body, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
        drawKnobPointer(g, r, pos());
    }

private:
    void drag(const juce::MouseEvent &e, float dy) override
    {
        const int span = def().hi - def().lo;
        const float perStep = n > 0 ? 34.0f : 220.0f / (float)juce::jmax(1, span);
        set(startV + (int)std::lround(dy / (perStep * (e.mods.isShiftDown() ? 4.0f : 1.0f))));
    }
    int n;
    juce::Image body;
    float bodyScale = 0.0f;
};

/* ------------------------------------------------------------------------ a slide switch --- */
class Slide : public Control
{
public:
    using Control::Control;
    void paint(juce::Graphics &g) override
    {
        drawSwitch(g, getLocalBounds().toFloat().reduced(1.0f), def().hi - def().lo + 1, get() - def().lo);
    }

private:
    void press(const juce::MouseEvent &e) override
    {
        /* a click above the lever moves it up a position, below it down */
        const int n = def().hi - def().lo + 1;
        const float lever = (float)getHeight() * (1.0f - ((float)(get() - def().lo) + 0.5f) / (float)n);
        set(get() + (e.position.y < lever ? 1 : -1));
    }
    void drag(const juce::MouseEvent &e, float) override
    {
        const int n = def().hi - def().lo + 1;
        const float f = 1.0f - juce::jlimit(0.0f, 0.999f, e.position.y / (float)getHeight());
        set(def().lo + (int)(f * (float)n));
    }
};

/* ------------------------------------------------------------------------------ VOLUME --- */
class Volume : public juce::Component, public Panel::Live
{
public:
    explicit Volume(Panel &pn) : panel(pn), q(pn.proc.apvts.getParameter("volume")) {}
    void paint(juce::Graphics &g) override
    {
        const auto r = getLocalBounds().toFloat().reduced((float)getWidth() * PAD);
        drawKnob(g, r);
        drawKnobPointer(g, r, q->getValue());
    }
    void poll() override
    {
        if (std::abs(q->getValue() - shown) < 1e-5f)
            return;
        shown = q->getValue();
        repaint();
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        if (e.mods.isPopupMenu()) {
            panel.proc.midiCc.showMenu(q->paramID, *this);
            return;
        }
        start = q->getValue();
        q->beginChangeGesture();
    }
    void mouseDrag(const juce::MouseEvent &e) override
    {
        if (!e.mods.isPopupMenu())
            q->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, start - (float)e.getDistanceFromDragStartY() / 220.0f));
    }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (!e.mods.isPopupMenu())
            q->endChangeGesture();
    }
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w) override
    {
        q->beginChangeGesture();
        q->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, q->getValue() + w.deltaY * 0.05f));
        q->endChangeGesture();
    }

private:
    Panel &panel;
    juce::RangedAudioParameter *q;
    float shown = -1.0f, start = 0.0f;
};

/* --------------------------------------------------------------------------------- a key --- */
/* a key: lit as its lambda says. onDown on the press (shift held or not); held, it repeats it (repeats) or does
 * onHold once; onUp on the release (held: onHold was done) */
class Key : public juce::Component, public Panel::Live, private juce::Timer
{
public:
    Key(std::function<void(bool)> down, std::function<bool()> lit) : onDown(std::move(down)), isLit(std::move(lit)) {}
    std::function<void(bool)> onDown;
    std::function<void()> onHold;
    std::function<void(bool)> onUp;
    bool repeats = false;
    void paint(juce::Graphics &g) override { drawKey(g, getLocalBounds().toFloat().reduced(2.0f, 3.0f), shownLit, isMouseButtonDown(), isMouseOver()); }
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
        held = false;
        if (onDown)
            onDown(e.mods.isShiftDown());
        if (repeats || onHold != nullptr)
            startTimer(repeats ? 420 : 800);
        repaint();
    }
    void mouseUp(const juce::MouseEvent &) override
    {
        stopTimer();
        if (onUp)
            onUp(held);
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
        if (!repeats) {                          /* held: the second action, once */
            stopTimer();
            held = true;
            if (onHold)
                onHold();
            return;
        }
        startTimer(110);                         /* (held: on it runs) */
        if (onDown)
            onDown(false);
    }
    std::function<bool()> isLit;
    bool shownLit = false, held = false;
};

/* ------------------------------------------------------------------------------ a ribbon --- */
/* C1 bends the pitch (back to the middle when let go), C2 modulates (back to none) */
class Ribbon : public juce::Component, public Panel::Live
{
public:
    Ribbon(Panel &pn, bool pitchStrip) : panel(pn), pitch(pitchStrip) {}
    void paint(juce::Graphics &g) override { drawRibbon(g, getLocalBounds().toFloat().reduced(2.0f), value, touched, pitch); }
    void poll() override {}
    void mouseDown(const juce::MouseEvent &e) override
    {
        touched = true;
        mouseDrag(e);
    }
    void mouseDrag(const juce::MouseEvent &e) override
    {
        value = juce::jlimit(0.0f, 1.0f, 1.0f - (e.position.y - 30.0f) / ((float)getHeight() - 60.0f));
        send();
    }
    void mouseUp(const juce::MouseEvent &) override
    {
        touched = false;
        value = pitch ? 0.5f : 0.0f;
        send();
    }

private:
    void send()
    {
        auto m = juce::MidiMessage::controllerEvent(1, 1, (int)std::lround(value * 127.0f));
        if (pitch)
            m = juce::MidiMessage::pitchWheel(1, juce::jlimit(0, 16383, (int)std::lround(value * 16383.0f)));
        panel.proc.uiMidi.addMessageToQueue(m.withTimeStamp(juce::Time::getMillisecondCounterHiRes() * 0.001));
        repaint();
    }
    Panel &panel;
    bool pitch, touched = false;
    float value = 0.5f;
};

/* -------------------------------------------------------------------------------- an LED --- */
class Led : public juce::Component, public Panel::Live
{
public:
    explicit Led(std::function<float()> l) : level(std::move(l)) {}
    void paint(juce::Graphics &g) override { drawLed(g, getLocalBounds().toFloat().getCentre(), (float)getWidth() * 0.34f, shown); }
    void poll() override
    {
        const float v = level();
        if (std::abs(v - shown) > 0.02f) {
            shown = v;
            repaint();
        }
    }

private:
    std::function<float()> level;
    float shown = -1.0f;
};

/* --------------------------------------------------------------------------------- the LCD --- */
class Lcd : public juce::Component
{
public:
    explicit Lcd(Panel &pn) : panel(pn) {}
    void paint(juce::Graphics &g) override { drawLcd(g, getLocalBounds().toFloat(), panel.lcdLine(0), panel.lcdLine(1)); }
    void mouseDown(const juce::MouseEvent &) override { panel.patchMenu(getScreenBounds()); }
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w) override
    {
        if (w.deltaY != 0.0f)
            panel.stepPatch(w.deltaY > 0 ? -1 : 1);
    }

private:
    Panel &panel;
};

/* the stepped knobs' marks: icons (an Icon) or words */
const int LFO_ICONS[NLFOWAVE] = {IC_SINE, IC_TRI, IC_RSAW, IC_SQUARE, -1, IC_NOISE};
const int VCO1_ICONS[NOSC1WAVE] = {IC_SINE, IC_TRI, IC_SAW, IC_PULSE, IC_SQUARE, IC_NOISE};
const int VCO2_ICONS[NOSC2WAVE] = {IC_SINE, IC_SAW, IC_PULSE, IC_SINE, IC_SAW, IC_PULSE};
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
    build();
    bank = proc.getCurrentProgram() / 8;
    startTimerHz(30);
}

Panel::~Am08Panel()
{
    stopTimer();
    if (dialog != nullptr)
        delete dialog.getComponent();
    setLookAndFeel(nullptr);
}

/* ------------------------------------------------------------------------------- the LCD --- */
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
    const auto fit = [](juce::String a, const juce::String &b) {   /* a left, b right, in twenty */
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
    if (mode == KM_WHOLE) {
        paramText(perfParam(VOICES), proc.value(perfParam(VOICES)), t, sizeof t);
        return fit("WHOLE", juce::String(POLY_VOICES[proc.value(perfParam(VOICES))]) + "V  " +
                                juce::String(juce::roundToInt(proc.bpmNow.load())) + " BPM");
    }
    return fit(juce::String(mode == KM_DUAL ? "DUAL " : "SPLIT ") + "U:" + proc.programName(UPPER), "L:" + proc.programName(LOWER));
}

/* ----------------------------------------------------------------------------- the patches --- */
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
    k->onHold = [this, step] {                   /* a PATCH PRESET key held: the parts and key mode stored in it */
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
    for (int b = 0; b < 8; b++) {
        juce::PopupMenu sub;
        for (int k = 0; k < 8; k++)
            sub.addItem(1 + b * 8 + k, juce::String(b + 1) + "-" + juce::String(k + 1), true, cur == b * 8 + k);
        m.addSubMenu("BANK " + juce::String(b + 1), sub, true, nullptr, cur / 8 == b);
    }
    /* the user's: one submenu a folder */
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
        m.addSectionHeader("YOUR PATCHES");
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
    const auto choices = [this](int p) {                  /* a parameter's values as a submenu (ids p * 1000 + v) */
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
    w->enterModalState(true, juce::ModalCallbackFunction::create([this, w](int r) {
                           if (r == pfio::OPEN)
                               pfio::open(proc.patchFolder());
                           if (r == pfio::IMPORT)
                               juce::MessageManager::callAsync([sp = juce::Component::SafePointer<Panel>(this)] {
                                   if (sp != nullptr)
                                       sp->importPatches();
                               });
                           if (r != 1)
                               return;
                           const int at = pdlg::checked(proc.writeProgram(w->getTextEditorContents("name")), *this);
                           if (at < 0)
                               return;
                           bank = at / 8;
                           message("WRITTEN");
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
void Panel::text(const juce::String &s, float cx, float cy, float size, float w, juce::Colour c, juce::Justification j)
{
    texts.push_back({s, {cx - w * 0.5f, cy - size, w, size * 2.0f}, size, j, c});
}

void Panel::fader(int patch, float cx, float row, const juce::String &label)
{
    const RowGeo &g = ROWS[(int)row];
    auto *f = add<Fader>(*this, patch, -1);
    f->setBounds(juce::Rectangle<float>(cx - 22.0f, g.top - 18.0f, 44.0f, g.bottom - g.top + 36.0f).toNearestInt());
    slots.push_back({cx - 22.0f, g.top, 44.0f, g.bottom - g.top});
    text(label, cx, g.legend, 14.0f, 120.0f);
}

void Panel::knob(int patch, int fixed, float cx, float cy, float size, const juce::String &label, const juce::StringArray &marks,
                 const int *iconsOf)
{
    auto *k = add<Knob>(*this, patch, fixed, marks.size());
    k->setBounds(juce::Rectangle<float>(size, size).withCentre({cx, cy}).expanded(size * PAD / (1.0f - 2.0f * PAD)).toNearestInt());
    if (label.isNotEmpty())
        text(label, cx, cy - size * 0.5f - (marks.isEmpty() ? 16.0f : 34.0f), 14.0f, 130.0f);
    /* the marks round it: a word or an icon at each position, a dot at the pointer's end */
    const int n = marks.size();
    for (int i = 0; i < n; i++) {
        const float a = knobAngle(n > 1 ? (float)i / (float)(n - 1) : 0.0f);
        const juce::Point<float> c(cx, cy);
        dots.push_back(juce::Rectangle<float>(3.2f, 3.2f).withCentre(c.getPointOnCircumference(size * 0.5f + 5.0f, a)));
        const auto at = c.getPointOnCircumference(size * 0.5f + 19.0f, a);
        if (iconsOf != nullptr && iconsOf[i] >= 0) {
            icons.push_back({juce::Rectangle<float>(17.0f, 10.0f).withCentre(at), iconsOf[i]});
            continue;
        }
        text(marks[i], at.x + std::sin(a) * 9.0f, at.y + 6.0f, 12.0f, 70.0f);
    }
    if (n == 0)
        for (float f : {0.0f, 0.5f, 1.0f})
            dots.push_back(juce::Rectangle<float>(3.2f, 3.2f).withCentre(juce::Point<float>(cx, cy).getPointOnCircumference(size * 0.5f + 5.0f, knobAngle(f))));
}

void Panel::slide(int patch, int fixed, float cx, float cy, float h, const juce::StringArray &labelsTopDown, bool labelsLeft)
{
    auto *s = add<Slide>(*this, patch, fixed);
    s->setBounds(juce::Rectangle<float>(18.0f, h).withCentre({cx, cy}).toNearestInt());
    const int n = labelsTopDown.size();
    for (int i = 0; i < n; i++) {
        const float y = cy - h * 0.5f + 10.0f + (h - 20.0f) * (n > 1 ? (float)i / (float)(n - 1) : 0.5f);
        const float x = labelsLeft ? cx - 16.0f - 40.0f : cx + 14.0f;
        text(labelsTopDown[i], x + 20.0f, y + 6.0f, 12.5f, 40.0f, col::legend,
             labelsLeft ? juce::Justification::centredRight : juce::Justification::centredLeft);
    }
}

juce::Component *Panel::key(float cx, float cy, float w, float h, const juce::String &label, std::function<void()> press,
                            std::function<bool()> lit)
{
    auto *k = add<Key>([action = std::move(press)](bool) {
        if (action)
            action();
    }, std::move(lit));
    k->setBounds(juce::Rectangle<float>(w, h).withCentre({cx, cy}).toNearestInt());
    if (label.isNotEmpty())
        text(label, cx, cy - h * 0.5f - 15.0f, 13.0f, 120.0f);
    return k;
}

void Panel::build()
{
    const auto header = [this](float x0, float x1, int row, const juce::String &t) {
        headers.push_back({{x0, ROWS[row].header, x1 - x0, 18.0f}, t});
    };
    const float r1 = ROWS[0].knob, r2 = ROWS[1].knob, r3 = ROWS[2].knob;

    /* the ribbons, on the left as on the JP-08 */
    add<Ribbon>(*this, true)->setBounds(92, 92, 96, 574);
    add<Ribbon>(*this, false)->setBounds(204, 92, 96, 574);
    text("C1", 140, 682, 13.0f);
    text("C2", 252, 682, 13.0f);

    /* ------------------------------------------------------------------- row 1 --- */
    header(330, 592, 0, "LFO");
    fader(LFO_RATE, 366, 0, "RATE");
    fader(LFO_DELAY, 430, 0, "DELAY TIME");
    knob(LFO_WAVE, -1, 522, r1, 58, "", {"", "", "", "", "RND", ""}, LFO_ICONS);

    header(600, 980, 0, "VCO MOD");
    fader(OSC_LFO_MOD, 636, 0, "LFO MOD");
    fader(OSC_ENV_MOD, 700, 0, "ENV MOD");
    text("FREQ MOD", 790, ROWS[0].legend, 14.0f);
    slide(OSC_MOD_DST, -1, 772, r1, 92, {"VCO-1", "1+2", "VCO-2"});
    fader(PWM, 870, 0, "PULSE WIDTH MOD");
    slide(PWM_SRC, -1, 926, r1, 92, {"LFO", "M", "ENV-1"});

    header(988, 1278, 0, "VCO-1");
    fader(OSC1_XMOD, 1024, 0, "CROSS MOD");
    knob(OSC1_RANGE, -1, 1112, r1, 58, "", {"64", "32", "16", "8", "4", "2"});
    knob(OSC1_WAVE, -1, 1216, r1, 58, "", {"", "", "", "", "", ""}, VCO1_ICONS);

    header(1286, 1690, 0, "VCO-2");
    text("SYNC", 1318, ROWS[0].legend, 14.0f);
    slide(OSC2_SYNC, -1, 1318, r1, 62, {});
    text("ON", 1318, r1 - 44, 12.5f);
    text("OFF", 1318, r1 + 48, 12.5f);
    knob(OSC2_RANGE, -1, 1412, r1, 62, "", {});
    for (int s : {-36, -24, -12, 0, 12, 24}) {                /* the footages where the knob gives them */
        int v = 0;
        while (v < 255 && osc2Semitones(v) < s)
            v++;
        const float a = knobAngle((float)v / 255.0f);
        const auto at = juce::Point<float>(1412, r1).getPointOnCircumference(55.0f, a);
        static const char *const FEET[6] = {"64", "32", "16", "8", "4", "2"};
        text(FEET[(s + 36) / 12], at.x, at.y + 5.0f, 11.0f, 30.0f);
    }
    text("TUNE", 1514, ROWS[0].legend, 14.0f);
    knob(OSC2_TUNE, -1, 1514, r1, 50, "", {});
    text("-", 1490, r1 + 36, 14.0f, 20.0f);
    text("+", 1538, r1 + 36, 14.0f, 20.0f);
    knob(OSC2_WAVE, -1, 1618, r1, 56, "", {"", "", "", "", "", ""}, VCO2_ICONS);
    text("LOW FREQ", 1672, r1 + 60, 11.0f, 70.0f);

    header(1698, 1840, 0, "");
    text("VCO-1", 1769, ROWS[0].header + 4.0f, 10.0f, 60.0f, col::face);
    text("VCO-2", 1769, ROWS[0].header + 15.0f, 10.0f, 60.0f, col::face);
    text("SOURCE MIX", 1769, ROWS[0].legend, 14.0f);
    knob(MIX, -1, 1769, r1, 56, "", {});

    /* ------------------------------------------------------------------- row 2 --- */
    header(330, 418, 1, "HPF");
    fader(HPF, 374, 1, "CUTOFF");

    header(426, 928, 1, "VCF");
    fader(CUTOFF, 462, 1, "CUTOFF");
    fader(RESO, 524, 1, "RES");
    text("SLOPE", 594, ROWS[1].legend, 14.0f);
    slide(SLOPE, -1, 594, r2, 62, {});
    text("-12dB", 594, r2 - 44, 12.5f);
    text("-24dB", 594, r2 + 48, 12.5f);
    fader(FLT_LFO_MOD, 664, 1, "LFO MOD");
    fader(ENV_MOD, 728, 1, "ENV MOD");
    slide(ENV_MOD_SRC, -1, 796, r2, 62, {});
    text("ENV-1", 796, r2 - 44, 12.5f);
    text("ENV-2", 796, r2 + 48, 12.5f);
    fader(KEY_FOLLOW, 876, 1, "KEY FOLLOW");

    header(936, 1104, 1, "VCA");
    fader(AMP_LEVEL, 972, 1, "LEVEL");
    text("LFO MOD", 1050, ROWS[1].legend, 14.0f);
    slide(AMP_LFO_MOD, -1, 1062, r2, 92, {"3", "2", "1", "0"}, true);

    header(1112, 1454, 1, "ENV-1");
    fader(ENV1_A, 1148, 1, "A");
    fader(ENV1_D, 1208, 1, "D");
    fader(ENV1_S, 1268, 1, "S");
    fader(ENV1_R, 1328, 1, "R");
    slide(ENV1_POL, -1, 1404, r2, 62, {});
    icons.push_back({juce::Rectangle<float>(18.0f, 10.0f).withCentre({1404, r2 - 44}), 100});
    icons.push_back({juce::Rectangle<float>(18.0f, 10.0f).withCentre({1404, r2 + 44}), 101});

    header(1462, 1840, 1, "ENV-2");
    fader(ENV2_A, 1498, 1, "A");
    fader(ENV2_D, 1558, 1, "D");
    fader(ENV2_S, 1618, 1, "S");
    fader(ENV2_R, 1678, 1, "R");
    text("KEY FOLLOW", 1766, ROWS[1].legend, 14.0f);
    slide(ENV_KEY_FOLLOW, -1, 1752, r2, 92, {"1+2", "ENV-2", "ENV-1", "OFF"});

    /* ------------------------------------------------------------------- row 3 --- */
    header(330, 486, 2, "PORTAMENTO");
    slide(PORTA_SW, -1, 366, r3, 54, {});
    text("ON", 366, r3 - 40, 12.5f);
    text("OFF", 366, r3 + 44, 12.5f);
    knob(PORTA_TIME, -1, 438, r3, 46, "TIME");

    header(494, 590, 2, "BENDER");
    knob(BEND_RANGE, -1, 542, r3, 46, "RANGE");

    header(598, 766, 2, "ASSIGN");
    knob(ASSIGN, -1, 682, r3, 46, "", {"POLY1", "POLY2", "SOLO", "UNISON"});

    header(774, 1206, 2, "ARPEGGIO");
    knob(-1, perfParam(ARP), 836, r3, 44, "", {"OFF", "UP", "DOWN", "U&D", "RND"});
    knob(-1, perfParam(ARP_RANGE), 944, r3, 44, "", {"1", "2", "3", "4"});
    knob(-1, perfParam(ARP_RATE), 1056, r3, 44, "", {"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"});
    key(1160, r3 + 6, 44, 34, "HOLD", [this] { proc.setValue(perfParam(HOLD), proc.value(perfParam(HOLD)) ? 0 : 1); },
        [this] { return proc.value(perfParam(HOLD)) != 0; });

    header(1214, 1360, 2, "CLOCK");
    knob(-1, perfParam(TEMPO), 1262, r3, 46, "TEMPO");
    add<Led>([this] { return proc.beatLed.load() ? 1.0f : 0.0f; })->setBounds(1218, (int)ROWS[2].legend - 3, 14, 14);
    slide(-1, perfParam(HOST_SYNC), 1330, r3, 54, {});
    text("HOST", 1330, r3 - 40, 12.5f);
    text("INT", 1330, r3 + 44, 12.5f);

    header(1368, 1588, 2, "CHORUS");
    knob(-1, perfParam(CHORUS), 1430, r3, 44, "", {"OFF", "I", "II", "I+II", "CE-1"});
    knob(-1, perfParam(CE1_INTENSITY), 1534, r3, 46, "INTENSITY");

    header(1596, 1840, 2, "DELAY");
    knob(DELAY_LEVEL, -1, 1638, r3, 46, "LEVEL");
    knob(DELAY_TIME, -1, 1718, r3, 46, "TIME");
    knob(DELAY_FEEDBACK, -1, 1798, r3, 46, "FEEDBACK");

    /* ------------------------------------------------------------------ the keys --- */
    rules.push_back({82, 700, 1840, 700});
    for (float x : {692.0f, 1056.0f, 1560.0f})
        rules.push_back({x, 700, x, 866});
    text("PATCH NUMBER", 388, 712, 14.0f, 200.0f);
    rules.push_back({170, 712, 296, 712});
    rules.push_back({480, 712, 606, 712});
    key(118, KEY_Y, 48, 40, "BANK -", [this] {
        if (seqMode) {
            proc.setValue(perfParam(SEQ_PATTERN), (proc.value(perfParam(SEQ_PATTERN)) + NPATTERN - 1) % NPATTERN);
            return;
        }
        const int banks = (proc.programCount() + 7) / 8;
        bank = (bank + banks - 1) % banks;
        message("BANK " + juce::String(bank + 1));
    }, nullptr);
    for (int k = 0; k < 8; k++)
        stepKeys(key(178 + 60.0f * (float)k, KEY_Y, 48, 40, juce::String(k + 1), nullptr, [this, k] {
            if (seqMode)
                return stepLit(k);
            return proc.partProgram(proc.editPart.load()) == bank * 8 + k;
        }), k, [this, k] { patchKey(k); }, nullptr);
    key(658, KEY_Y, 48, 40, "BANK +", [this] {
        if (seqMode) {
            proc.setValue(perfParam(SEQ_PATTERN), (proc.value(perfParam(SEQ_PATTERN)) + 1) % NPATTERN);
            return;
        }
        const int banks = (proc.programCount() + 7) / 8;
        bank = (bank + 1) % banks;
        message("BANK " + juce::String(bank + 1));
    }, nullptr);
    key(178, SMALL_Y, 44, 26, "WRITE", [this] { writeDialog(); }, nullptr);
    key(238, SMALL_Y, 44, 26, "IMPORT", [this] { importPatches(); }, nullptr);
    key(298, SMALL_Y, 44, 26, "MENU", [this] { setupMenu(lcd->getScreenBounds()); }, nullptr);

    lcd = add<Lcd>(*this);
    lcd->setBounds(708, 720, 336, 76);
    auto *prev = (Key *)key(826, SMALL_Y, 44, 26, "PREV", [this] { stepPatch(-1); }, nullptr);
    auto *next = (Key *)key(926, SMALL_Y, 44, 26, "NEXT", [this] { stepPatch(1); }, nullptr);
    prev->repeats = next->repeats = true;

    text("PATCH PRESET", 1308, 712, 14.0f, 200.0f);
    rules.push_back({1090, 712, 1216, 712});
    rules.push_back({1400, 712, 1526, 712});
    for (int k = 0; k < 8; k++)
        stepKeys(key(1098 + 60.0f * (float)k, KEY_Y, 48, 40, juce::String(k + 1), nullptr, [this, k] {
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
    text("HOLD A PRESET KEY TO STORE", 1308, SMALL_Y + 4.0f, 11.0f, 300.0f, col::dim);

    key(1604, KEY_Y, 48, 40, "UPPER/LOWER", [this] {
        if (proc.value(perfParam(KEY_MODE)) == KM_WHOLE) {
            message("LOWER: DUAL OR SPLIT");
            return;
        }
        proc.editPart = proc.editPart.load() == UPPER ? LOWER : UPPER;
        bank = proc.partProgram(proc.editPart.load()) / 8;
        message(proc.editPart.load() == UPPER ? "UPPER PART" : "LOWER PART");
    }, [this] { return proc.editPart.load() == LOWER; });
    key(1664, KEY_Y, 48, 40, "DUAL", [this] {
        const int mode = (proc.value(perfParam(KEY_MODE)) + 1) % NKEYMODE;
        proc.setValue(perfParam(KEY_MODE), mode);
        if (mode == KM_WHOLE)
            proc.editPart = UPPER;
        static const char *const MODES[NKEYMODE] = {"WHOLE", "DUAL", "SPLIT AT "};
        juce::String said = MODES[mode];
        if (mode == KM_SPLIT)
            said << juce::MidiMessage::getMidiNoteName(proc.value(perfParam(SPLIT_POINT)), true, true, 4);
        message(said);
    }, [this] { return proc.value(perfParam(KEY_MODE)) != KM_WHOLE; });
    key(1724, KEY_Y, 48, 40, "SEQ", [this] {
        seqMode = !seqMode;
        message(seqMode ? "SEQ: KEYS ARE STEPS" : "SEQ OFF");
    }, [this] { return seqMode; });
    key(1784, KEY_Y, 48, 40, "PLAY", [this] { proc.setValue(perfParam(SEQ_PLAY), proc.value(perfParam(SEQ_PLAY)) ? 0 : 1); },
        [this] { return proc.value(perfParam(SEQ_PLAY)) != 0; });
    text("VOLUME", 1700, SMALL_Y + 4.0f, 13.0f, 100.0f, col::legend, juce::Justification::centredRight);
    add<Volume>(*this)->setBounds(juce::Rectangle<float>(52.0f, 52.0f).withCentre({1788.0f, SMALL_Y - 2.0f}).expanded(52.0f * PAD / (1.0f - 2.0f * PAD)).toNearestInt());
}

/* ------------------------------------------------------------------------------- painting --- */
void Panel::paintBackground(juce::Graphics &g, float sc)
{
    const float ear = 58.0f;
    drawFace(g, {ear, 0.0f, (float)W - 2.0f * ear, (float)H}, sc);
    drawRackEar(g, {0.0f, 0.0f, ear, (float)H});
    drawRackEar(g, {(float)W - ear, 0.0f, ear, (float)H});
    drawLogo(g, {1440.0f, 24.0f, 398.0f, 40.0f});
    drawLegend(g, "POLYPHONIC SYNTHESIZER", {92.0f, 30.0f, 400.0f, 30.0f}, 15.0f, juce::Justification::centredLeft, col::dim);
    drawRule(g, {330.0f, 78.0f, 1840.0f, 78.0f}, 1.6f);
    for (auto &h : headers)
        drawHeader(g, h.first, h.second);
    for (auto &s : slots)
        drawSliderSlot(g, s);
    for (auto &r : rules)
        drawRule(g, r);
    g.setColour(col::legend);
    for (auto &d : dots)
        g.fillEllipse(d);
    for (auto &ic : icons) {
        if (ic.shape >= 100) {                    /* ENV-1's polarity: the envelope's shape, up or upside down */
            juce::Path p;
            const auto r = ic.r;
            const auto at = [&r, up = ic.shape == 100](float x, float y) {
                return juce::Point<float>(r.getX() + x * r.getWidth(), up ? r.getBottom() - y * r.getHeight() : r.getY() + y * r.getHeight());
            };
            p.startNewSubPath(at(0.0f, 0.0f));
            p.lineTo(at(0.18f, 1.0f));
            p.lineTo(at(0.42f, 0.55f));
            p.lineTo(at(0.76f, 0.55f));
            p.lineTo(at(1.0f, 0.0f));
            g.strokePath(p, juce::PathStrokeType(1.6f));
            continue;
        }
        drawWaveIcon(g, ic.r, ic.shape, 1.5f);
    }
    /* VCO-2's LOW FREQ positions under their arc */
    juce::Path arc;
    arc.addCentredArc(1618.0f, ROWS[0].knob, 58.0f, 58.0f, 0.0f, knobAngle(0.5f) + 0.12f, knobAngle(1.0f) + 0.2f, true);
    g.strokePath(arc, juce::PathStrokeType(1.2f));
    juce::Path range;                             /* VCO-2's RANGE: a continuous knob, its arc as the JP-08's */
    range.addCentredArc(1412.0f, ROWS[0].knob, 42.0f, 42.0f, 0.0f, knobAngle(0.0f), knobAngle(1.0f), true);
    g.strokePath(range, juce::PathStrokeType(1.2f));
    for (auto &t : texts)
        drawLegend(g, t.s, t.r, t.size, t.j, t.c);
}

void Panel::paint(juce::Graphics &g)
{
    const float sc = g.getInternalContext().getPhysicalPixelScaleFactor();   /* (it includes the panel's transform) */
    if (background.isNull() || std::abs(sc - backgroundScale) > 0.01f) {
        backgroundScale = sc;
        background = juce::Image(juce::Image::RGB, juce::jmax(1, (int)std::ceil(W * sc)), juce::jmax(1, (int)std::ceil(H * sc)), true);
        juce::Graphics bg(background);
        bg.addTransform(juce::AffineTransform::scale(sc));
        paintBackground(bg, sc);
    }
    g.drawImage(background, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
}

void Panel::timerCallback()
{
    const int part = proc.editPart.load(), cur = proc.partProgram(part);
    if (cur != shownProgram) {                   /* (changed from outside: a program change, the host) */
        shownProgram = cur;
        bank = cur / 8;
    }
    /* step input: a note played while a step key is held is that step's note */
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
        lcd->repaint();
    }
}

/* ============================================================================== the editor === */
Am08Editor::Am08Editor(Am08Processor &p) : AudioProcessorEditor(&p), proc(p), panel(p)
{
    addAndMakeVisible(panel);
    panel.setBounds(0, 0, Am08Panel::W, Am08Panel::H);
    const double W = Am08Panel::W, H = Am08Panel::H;
    /* the window: never larger than the screen it opens on; the first time 1440 wide (0.75), after that as it was left
     * (FAKE5's) */
    auto area = juce::Rectangle<int>(0, 0, 1920, 1080);
    if (auto *d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        area = d->userArea;
    const double fit = juce::jlimit(0.4, 1.6, juce::jmin((area.getWidth() - 40) / W, (area.getHeight() - 90) / H));
    setResizable(true, true);
    setResizeLimits((int)(W * 0.4), (int)(H * 0.4), (int)(W * juce::jmax(0.5, fit)), (int)(H * juce::jmax(0.5, fit)));
    getConstrainer()->setFixedAspectRatio(W / H);
    double s = proc.uiScaleSet ? (double)proc.uiScale.load() : winsize::last("OpenAM-08", juce::jmin(fit, 0.75));
    s = juce::jlimit(0.4, fit, s);
    sized = true;
    setSize((int)std::lround(W * s), (int)std::lround(H * s));
}

void Am08Editor::resized()
{
    const float s = (float)getWidth() / (float)Am08Panel::W;
    panel.setTransform(juce::AffineTransform::scale(s));
    if (!sized)
        return;
    proc.uiScale = s;
    proc.uiScaleSet = true;
    winsize::remember("OpenAM-08", (double)s);
}
