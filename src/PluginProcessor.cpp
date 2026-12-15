/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), AM-08 changes Alan Marcero */
#include "PluginProcessor.h"
#include "PanelDialog.h"
#include "PatchFolderIO.h"
#include "PluginEditor.h"
#include "Prm.h"

using namespace am;

namespace
{
// "JP08_PATCH38" in folder "MyBackup" lists as "MyBackup 5-6".
juce::String nameOf(const juce::File &f, const juce::File &root)
{
    auto stem = f.getFileNameWithoutExtension();
    auto dir = f.getParentDirectory();
    juce::String folder = dir == root ? juce::String() : dir.getFileName();
    const int slot = stem.startsWithIgnoreCase("JP08_PATCH") ? stem.substring(10).getIntValue() : 0;
    if (slot >= 1 && slot <= 64)
        stem = juce::String((slot - 1) / 8 + 1) + "-" + juce::String((slot - 1) % 8 + 1);
    return folder.isEmpty() ? stem : folder + " " + stem;
}

juce::String idOf(int p)
{
    const ParamDef &d = paramDef(p);
    if (p >= NPARTPATCH)
        return d.id;
    return juce::String(p < NPATCH ? "u_" : "l_") + d.id;
}
juce::String nameOfParam(int p)
{
    const ParamDef &d = paramDef(p);
    if (p >= NPARTPATCH)
        return d.name;
    return juce::String(p < NPATCH ? "Upper " : "Lower ") + d.name;
}

// The JP-08's CCs for UPPER (its MIDI implementation chart) are the default mappings.
// The JP-08 sends LOWER's CCs on the next channel; a right click maps them here.
const std::pair<int, int> JP08_CC[] = {
    {3, LFO_RATE},       {5, PORTA_TIME},   {9, LFO_DELAY},      {12, LFO_WAVE},      {13, OSC_LFO_MOD},
    {14, OSC_ENV_MOD},   {15, OSC_MOD_DST}, {16, PWM},           {17, PWM_SRC},       {18, OSC1_XMOD},
    {19, OSC1_RANGE},    {20, OSC1_WAVE},   {21, OSC2_SYNC},     {22, OSC2_RANGE},    {23, OSC2_TUNE},
    {24, OSC2_WAVE},     {25, MIX},         {26, HPF},           {27, SLOPE},         {28, ENV_MOD},
    {29, ENV_MOD_SRC},   {30, FLT_LFO_MOD}, {31, KEY_FOLLOW},    {35, AMP_LEVEL},     {46, AMP_LFO_MOD},
    {47, ENV1_A},        {52, ENV1_D},      {53, ENV1_S},        {54, ENV1_R},        {55, ENV1_POL},
    {56, ENV2_S},        {57, ENV_KEY_FOLLOW}, {65, PORTA_SW},   {71, RESO},          {72, ENV2_R},
    {73, ENV2_A},        {74, CUTOFF},      {75, ENV2_D},        {82, DELAY_TIME},    {83, DELAY_FEEDBACK},
    {86, ASSIGN},        {87, BEND_RANGE},  {91, DELAY_LEVEL},
};

juce::String slotName(int slot) { return slot >= 0 && slot < 64 ? juce::String(slot / 8 + 1) + "-" + juce::String(slot % 8 + 1) : juce::String(); }
} // namespace

/* ------------------------------------------------------------------------------- parameters --- */
juce::AudioProcessorValueTreeState::ParameterLayout Am08Processor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (int p = 0; p < NPARAM; p++) {
        const ParamDef &d = paramDef(p);
        layout.add(std::make_unique<juce::AudioParameterInt>(
            juce::ParameterID{idOf(p), 1}, nameOfParam(p), d.lo, d.hi, d.def,
            juce::AudioParameterIntAttributes().withStringFromValueFunction([p](int v, int) {
                char t[32];
                paramText(p, v, t, sizeof t);
                return juce::String(t);
            })));
    }
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"volume", 1}, "Volume", juce::NormalisableRange<float>(0.0f, 1.0f), 0.7f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) {
            return v <= 0.0001f ? juce::String("-inf") : juce::String(20.0f * std::log10(v * v * 2.0f), 1) + " dB";
        })));
    return layout;
}

Am08Processor::Am08Processor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "AM08", createLayout()),
      patches(pdlg::docsOrAppData().getChildFile("OpenAM-08").getChildFile("Patches"))
{
    for (int p = 0; p < NPARAM; p++) {
        params[p] = apvts.getParameter(idOf(p));
        raw[p] = apvts.getRawParameterValue(idOf(p));
    }
    for (auto &l : lfoNow)
        l.store(0.0f);
    for (auto &s : pendingSet)
        s.store(false);
    for (const auto &m : JP08_CC)
        midiCc.assignCc(idOf(partParam(UPPER, m.second)), m.first);
    for (int i = 0; i < NPRESET; i++)
        presets[(size_t)i] = {slotName(FACTORY_PRESETS[i].upper), slotName(FACTORY_PRESETS[i].lower),
                              FACTORY_PRESETS[i].keyMode};
    for (int i = 0; i < NPATTERN; i++)
        patterns[(size_t)i] = FACTORY_PATTERNS[i];
    loadUserPrograms();
    applyProgram(UPPER, FACTORY[0], true);
    applyProgram(LOWER, FACTORY[0], true);
    lastSession.initialize();
    startTimerHz(30);
}

Am08Processor::~Am08Processor()
{
    stopTimer();
    lastSession.shutdown();
}

int Am08Processor::value(int p) const { return (int)std::lround(midiCc.valueFor(raw[p])); }
void Am08Processor::setValue(int p, int v)
{
    auto *q = params[p];
    v = juce::jlimit(paramDef(p).lo, paramDef(p).hi, v);
    q->beginChangeGesture();
    q->setValueNotifyingHost(q->convertTo0to1((float)v));
    q->endChangeGesture();
}

void Am08Processor::command(Cmd c, int v)
{
    int s1, n1, s2, n2;
    fifo.prepareToWrite(1, s1, n1, s2, n2);
    if (n1 + n2 > 0)
        cmds[(size_t)(n1 > 0 ? s1 : s2)] = {(int)c, v};
    fifo.finishedWrite(n1 + n2);
}

/* ------------------------------------------------------------------------------- programs --- */
void Am08Processor::applyProgram(int part, const Program &p, bool toHost)
{
    Program kept = p;
    for (int i = 0; i < NPATCH; i++) {
        const int idx = partParam(part, i);
        if (midiCc.isLocked(params[idx]->paramID))
            kept.p[i] = (int16_t)value(idx);
    }
    {
        juce::SpinLock::ScopedLockType lock(progLock);
        pending[part] = kept;
        live[part] = kept;
    }
    pendingSet[part].store(true);
    if (toHost)
        for (int i = 0; i < NPATCH; i++) {
            auto *q = params[partParam(part, i)];
            if (!midiCc.isLocked(q->paramID))
                q->setValueNotifyingHost(q->convertTo0to1((float)kept.p[i]));
        }
}

const Program *Am08Processor::storedProgram(int index) const
{
    if (index >= 0 && index < NFACTORY)
        return &FACTORY[index];
    if (index >= NFACTORY && index < programCount())
        return &userPrograms[(size_t)(index - NFACTORY)];
    return nullptr;
}

void Am08Processor::selectProgram(int part, int index)
{
    const Program *p = storedProgram(index);
    if (p == nullptr)
        return;
    program[part] = index;
    applyProgram(part, *p, true);
    updateHostDisplay(ChangeDetails().withProgramChanged(true).withNonParameterStateChanged(true));
    lastSession.markDirty();
}

const juce::String Am08Processor::getProgramName(int index)
{
    const Program *p = storedProgram(index);
    return p == nullptr ? juce::String() : juce::String(p->name);
}

juce::String Am08Processor::programName(int part) const
{
    juce::SpinLock::ScopedLockType lock(progLock);
    return juce::String(live[part].name);
}

Program Am08Processor::currentProgram(int part) const
{
    Program p;
    {
        juce::SpinLock::ScopedLockType lock(progLock);
        p = live[part];
    }
    for (int i = 0; i < NPATCH; i++)
        p.p[i] = (int16_t)value(partParam(part, i));
    return p;
}

bool Am08Processor::edited(int part) const
{
    const Program *s = storedProgram(program[part]);
    if (s == nullptr)
        return false;
    for (int i = 0; i < NPATCH; i++)
        if (value(partParam(part, i)) != s->p[i])
            return true;
    return false;
}

// --------------------------------------------------------------------------- presets and patterns ---
void Am08Processor::recallPreset(int i)
{
    const PresetSlot &pr = presets[(size_t)juce::jlimit(0, NPRESET - 1, i)];
    for (int part = 0; part < NPART; part++) {
        const juce::String &want = part == UPPER ? pr.upper : pr.lower;
        for (int k = 0; want.isNotEmpty() && k < programCount(); k++)
            if (getProgramName(k) == want) {
                selectProgram(part, k);
                break;
            }
    }
    if (!midiCc.isLocked(params[perfParam(KEY_MODE)]->paramID))
        setValue(perfParam(KEY_MODE), pr.keyMode);
}

void Am08Processor::storePreset(int i)
{
    const int mode = value(perfParam(KEY_MODE));
    presets[(size_t)juce::jlimit(0, NPRESET - 1, i)] = {getProgramName(program[UPPER]),
                                                          mode == KM_WHOLE ? juce::String() : getProgramName(program[LOWER]), mode};
    updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
    lastSession.markDirty();
}

Pattern Am08Processor::pattern(int i) const
{
    juce::SpinLock::ScopedLockType lock(progLock);
    return patterns[(size_t)juce::jlimit(0, NPATTERN - 1, i)];
}

void Am08Processor::setPattern(int i, const Pattern &p)
{
    {
        juce::SpinLock::ScopedLockType lock(progLock);
        patterns[(size_t)juce::jlimit(0, NPATTERN - 1, i)] = p;
    }
    patternsChanged.fetch_add(1);
    updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
    lastSession.markDirty();
}

// ------------------------------------------------------------------------------- the patch folder ---
void Am08Processor::setPatchFolder(const juce::File &folder)
{
    patches = folder;
    loadUserPrograms();
}

void Am08Processor::loadUserPrograms()
{
    std::vector<Program> progs;
    std::vector<juce::File> found;
    auto root = patchFolder();
    auto files = root.findChildFiles(juce::File::findFiles, true, "*.PRM;*.prm");
    // Natural order puts JP08_PATCH2 before JP08_PATCH10.
    std::sort(files.begin(), files.end(), [](const juce::File &a, const juce::File &b) {
        return a.getFullPathName().compareNatural(b.getFullPathName()) < 0;
    });
    for (auto &f : files) {
        juce::MemoryBlock mb;
        if (f.getFileName().startsWith("._") || f.getSize() > 65536 || !f.loadFileAsData(mb))
            continue;
        Program p;
        std::snprintf(p.name, NAME_LEN, "%s", nameOf(f, root).substring(0, NAME_LEN - 1).toRawUTF8());
        if (patchParse((const char *)mb.getData(), mb.getSize(), p)) {
            progs.push_back(p);
            found.push_back(f);
        }
    }
    juce::SpinLock::ScopedLockType lock(progLock);
    userPrograms.swap(progs);
    userFiles.swap(found);
}

void Am08Processor::rescanUser()
{
    const juce::String cur[NPART] = {getProgramName(program[UPPER]), getProgramName(program[LOWER])};
    loadUserPrograms();
    for (int part = 0; part < NPART; part++)
        for (int i = programCount(); --i >= 0 && getProgramName(program[part]) != cur[part];)
            if (getProgramName(i) == cur[part])
                program[part] = i;
    updateHostDisplay(ChangeDetails().withProgramChanged(true));
}

int Am08Processor::writeProgram(const juce::String &name)
{
    auto clean = juce::File::createLegalFileName(name.trim()).substring(0, NAME_LEN - 1);
    if (clean.isEmpty())
        return -1;
    auto folder = patchFolder();
    folder.createDirectory();
    auto file = folder.getChildFile(clean + ".PRM");
    const int part = editPart.load();
    Program p = currentProgram(part);
    std::memset(p.stored, ' ', STORED_LEN);
    std::memcpy(p.stored, clean.toRawUTF8(), (size_t)juce::jmin(STORED_LEN, (int)clean.getNumBytesAsUTF8()));
    const std::string text = patchWrite(p);
    if (!file.replaceWithData(text.data(), text.size()))
        return -1;
    {
        juce::SpinLock::ScopedLockType lock(progLock);
        std::snprintf(live[part].name, NAME_LEN, "%s", clean.toRawUTF8());
    }
    loadUserPrograms();
    for (size_t i = 0; i < userFiles.size(); i++)
        if (userFiles[i] == file) {
            program[part] = NFACTORY + (int)i;
            updateHostDisplay(ChangeDetails().withProgramChanged(true));
            return program[part];
        }
    return -1;
}

juce::String Am08Processor::importBackup(const juce::Array<juce::File> &files)
{
    constexpr int MAXBYTES = 65536;
    pfio::Result r;
    int nPresets = 0, nPatterns = 0;
    PatchPreset imported[NPRESET];
    for (auto &pr : imported)
        pr.keyMode = -1;                            // -1: not in the import
    juce::String bank;                              // the backup's folder name
    const auto take = [&](const juce::String &name, const juce::MemoryBlock &mb, const juce::File &dest) {
        const auto stem = name.upToLastOccurrenceOf(".", false, false).toUpperCase();
        const int n = stem.getTrailingIntValue();
        if (stem.startsWith("JP08_PATPRE") && n >= 1 && n <= NPRESET) {
            PatchPreset pr;
            if (presetParse((const char *)mb.getData(), mb.getSize(), pr)) {
                imported[n - 1] = pr;
                nPresets++;
            }
            return;
        }
        if (stem.startsWith("BQ_PTN") && n >= 1 && n <= NPATTERN) {
            Pattern pt;
            if (patternParse((const char *)mb.getData(), mb.getSize(), pt)) {
                setPattern(n - 1, pt);
                nPatterns++;
            }
            return;
        }
        Program p;
        if (!patchParse((const char *)mb.getData(), mb.getSize(), p)) {
            r.other++;
            return;
        }
        pfio::put(dest, name, mb, r);
    };
    for (const auto &f : files) {
        if (!f.hasFileExtension("zip")) {
            juce::MemoryBlock mb;
            if (f.getSize() > MAXBYTES || !f.hasFileExtension("prm") || !f.loadFileAsData(mb)) {
                r.other++;
                continue;
            }
            take(f.getFileName(), mb, patchFolder());
            continue;
        }
        juce::ZipFile zip(f);
        bank = juce::File::createLegalFileName(f.getFileNameWithoutExtension());
        const auto dest = patchFolder().getChildFile(bank);
        dest.createDirectory();
        for (int i = 0; i < zip.getNumEntries(); i++) {
            const auto *e = zip.getEntry(i);
            // Only the file name: a zip path cannot write outside the folder.
            const auto name = e->filename.replaceCharacter('\\', '/').fromLastOccurrenceOf("/", false, false);
            if (name.isEmpty())
                continue;
            if (!name.endsWithIgnoreCase(".prm") || name.startsWith("._") || e->isSymbolicLink ||
                e->filename.contains("__MACOSX") || e->uncompressedSize > MAXBYTES) {
                r.other++;
                continue;
            }
            std::unique_ptr<juce::InputStream> in(zip.createStreamForEntry(i));
            juce::MemoryBlock mb;
            if (in == nullptr || in->readIntoMemoryBlock(mb, MAXBYTES) == 0) {
                r.failed++;
                continue;
            }
            take(name, mb, dest);
        }
        if (dest.findChildFiles(juce::File::findFiles, false).isEmpty())
            dest.deleteFile();
    }
    if (r.added > 0)
        rescanUser();
    // A backup's presets use its own patches ("MyBackup 5-6"), else the factory slots.
    for (int i = 0; i < NPRESET; i++) {
        const PatchPreset &pr = imported[i];
        if (pr.keyMode < 0)
            continue;
        const auto named = [&](int slot) {
            const juce::String own = bank + " " + slotName(slot);
            for (int k = NFACTORY; bank.isNotEmpty() && slotName(slot).isNotEmpty() && k < programCount(); k++)
                if (getProgramName(k) == own)
                    return own;
            return slotName(slot);
        };
        presets[(size_t)i] = {named(pr.upper), named(pr.lower), pr.keyMode};
    }
    juce::String s = pfio::summary(r, "patch");
    if (nPresets + nPatterns > 0)
        s << "\n" << nPresets << " patch presets and " << nPatterns << " patterns loaded.";
    return s;
}

/* ------------------------------------------------------------------------------- the block --- */
bool Am08Processor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void Am08Processor::prepareToPlay(double sampleRate, int)
{
    uiMidi.reset(sampleRate);
    engine.prepare(sampleRate);
    for (int part = 0; part < NPART; part++) {
        const Program cur = currentProgram(part);   // takes progLock itself, so call it outside the lock
        {
            juce::SpinLock::ScopedLockType lock(progLock);
            pending[part] = cur;
        }
        pendingSet[part].store(true);
    }
    for (int i = NPARTPATCH; i < NPARAM; i++)   // resend the performance parameters
        sent[i] = -1;
    patternsSent = patternsChanged.load() - 1;
    lastGain = -1.0f;
}

void Am08Processor::handleMidi(const juce::MidiMessage &m)
{
    if (m.isNoteOn()) {
        engine.noteOn(m.getNoteNumber(), m.getVelocity());
        lastNote.store(m.getNoteNumber());
        lastVelocity.store(m.getVelocity());
        noteCount.fetch_add(1);
        return;
    }
    if (m.isNoteOff())
        engine.noteOff(m.getNoteNumber());
    if (m.isPitchWheel()) {
        const float bend = (float)(m.getPitchWheelValue() - 8192) / 8192.0f;
        engine.bend(bend);
        pitchBendNow.store(bend, std::memory_order_relaxed);
    }
    if (m.isSustainPedalOn() || m.isSustainPedalOff())
        engine.sustain(m.isSustainPedalOn());
    if (m.isAllNotesOff() || m.isAllSoundOff())
        engine.allOff();
    if (m.isProgramChange())
        programChange(m.getProgramChangeNumber());
    if (!m.isController())
        return;
    switch (m.getControllerNumber()) {
    case 0: bankMsb = m.getControllerValue(); break;
    case 32: bankLsb = m.getControllerValue(); break;
    case 1: {
        const float mw = (float)m.getControllerValue() / 127.0f;
        engine.modWheel(mw);
        modWheelNow.store(mw, std::memory_order_relaxed);
        break;
    }
    default: break;
    }
}

void Am08Processor::programChange(int pc)
{
    const int index = (bankMsb * 128 + bankLsb) * 128 + pc;
    const int part = editPart.load();
    Program p;
    if (index < NFACTORY)
        p = FACTORY[index];
    if (index >= NFACTORY) {
        juce::SpinLock::ScopedTryLockType lock(progLock);   // skip a user patch while the list reloads
        if (!lock.isLocked() || index - NFACTORY >= (int)userPrograms.size())
            return;
        p = userPrograms[(size_t)(index - NFACTORY)];
    }
    for (int i = 0; i < NPATCH; i++) {
        const int idx = partParam(part, i);
        if (midiCc.isLocked(params[idx]->paramID))
            p.p[i] = (int16_t)value(idx);
    }
    engine.setPatch(part, p);                    // the sound changes at this sample
    for (int i = 0; i < NPATCH; i++)
        sent[partParam(part, i)] = p.p[i];
    pcPart.store(part);
    pcProgram.store(index);
    pcSeq.fetch_add(1);
}

void Am08Processor::timerCallback()
{
    const uint32_t seq = pcSeq.load();
    const int index = pcProgram.exchange(-1);
    if (index >= 0 && index < programCount())
        selectProgram(pcPart.load(), index);
    pcDone.store(seq);
}

void Am08Processor::sendParams()
{
    // Skip that part's values until the host catches up with the program change.
    const bool pcWaiting = pcSeq.load() != pcDone.load();
    const int waitingPart = pcPart.load();
    for (int i = 0; i < NPARAM; i++) {
        if (pcWaiting && i < NPARTPATCH && i / NPATCH == waitingPart)
            continue;
        const int v = value(i);
        if (v != sent[i]) {
            engine.setParam(i, v);
            sent[i] = (int16_t)v;
        }
    }
}

void Am08Processor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    float *L = buffer.getWritePointer(0), *R = buffer.getWritePointer(buffer.getNumChannels() > 1 ? 1 : 0);

    for (int part = 0; part < NPART; part++) {
        if (!pendingSet[part].exchange(false))
            continue;
        Program p;
        {
            juce::SpinLock::ScopedLockType lock(progLock);
            p = pending[part];
        }
        engine.setPatch(part, p);
        for (int i = 0; i < NPATCH; i++)
            sent[partParam(part, i)] = p.p[i];
    }
    const uint32_t pc = patternsChanged.load();
    if (pc != patternsSent) {
        juce::SpinLock::ScopedTryLockType lock(progLock);
        if (lock.isLocked()) {
            for (int i = 0; i < NPATTERN; i++)
                engine.setPattern(i, patterns[(size_t)i]);
            patternsSent = pc;
        }
    }
    sendParams();

    /* the panel's commands */
    {
        int s1, n1, s2, n2;
        fifo.prepareToRead(fifo.getNumReady(), s1, n1, s2, n2);
        for (int i = 0; i < n1 + n2; i++)
            if (cmds[(size_t)(i < n1 ? s1 + i : s2 + i - n1)].c == C_PANIC) {
                engine.panic();
                keyboardState.allNotesOff(0);
            }
        fifo.finishedRead(n1 + n2);
    }

    /* the host's tempo and position */
    double bpm = 120.0, ppq = 0.0;
    bool playing = false;
    if (auto *ph = getPlayHead())
        if (auto pos = ph->getPosition()) {
            if (auto b = pos->getBpm())
                bpm = *b;
            playing = pos->getIsPlaying();
            if (auto q = pos->getPpqPosition())
                ppq = *q;
        }
    engine.host(playing, ppq, bpm);

    uiMidi.removeNextBlockOfMessages(midi, n);
    keyboardState.processNextMidiBuffer(midi, 0, n, true);
    int done = 0;
    for (const auto meta : midi) {
        const int at = juce::jlimit(0, n, meta.samplePosition);
        if (at > done) {
            engine.render(L + done, R + done, at - done);
            done = at;
        }
        const auto m = meta.getMessage();
        handleMidi(m);
        if (m.isController() && midiCc.applyCc(m.getControllerNumber(), m.getControllerValue()))
            sendParams();                        // a mapped CC changes the sound at this sample
    }
    if (n > done)
        engine.render(L + done, R + done, n - done);

    /* for the editor */
    voicesNow.store(engine.voicesSounding(), std::memory_order_relaxed);
    seqStepNow.store(engine.seqStep(), std::memory_order_relaxed);
    beatLed.store(engine.clockBeat(), std::memory_order_relaxed);
    bpmNow.store(engine.bpmNow(), std::memory_order_relaxed);
    for (int part = 0; part < NPART; part++)
        lfoNow[part].store(engine.lfoValue(part), std::memory_order_relaxed);

    const float vol = apvts.getRawParameterValue("volume")->load();
    const float gain = vol * vol * 2.0f;
    if (lastGain < 0.0f)
        lastGain = gain;
    for (int c = 0; c < juce::jmin(2, buffer.getNumChannels()); c++)
        buffer.applyGainRamp(c, 0, n, lastGain, gain);
    lastGain = gain;
    for (int c = 2; c < buffer.getNumChannels(); c++)
        buffer.clear(c, 0, n);
}

/* ------------------------------------------------------------------------------ state --- */
void Am08Processor::getStateInformation(juce::MemoryBlock &destData)
{
    auto state = apvts.copyState();
    state.setProperty("upperProgram", program[UPPER], nullptr);
    state.setProperty("lowerProgram", program[LOWER], nullptr);
    state.setProperty("editPart", editPart.load(), nullptr);
    state.setProperty("uiScale", (double)uiScale.load(), nullptr);
    state.setProperty("uiScaleSet", uiScaleSet.load(), nullptr);
    midiCc.writeState(state);
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    for (int part = 0; part < NPART; part++) {
        auto *pg = xml->createNewChildElement(part == UPPER ? "UPPER" : "LOWER");
        pg->setAttribute("name", programName(part));
        pg->addTextElement(juce::String(patchWrite(currentProgram(part))));
    }
    for (const auto &pr : presets) {
        auto *e = xml->createNewChildElement("PRESET");
        e->setAttribute("upper", pr.upper);
        e->setAttribute("lower", pr.lower);
        e->setAttribute("keyMode", pr.keyMode);
    }
    for (int i = 0; i < NPATTERN; i++)
        xml->createNewChildElement("PATTERN")->addTextElement(juce::String(patternWrite(pattern(i))));
    copyXmlToBinary(*xml, destData);
}

void Am08Processor::setStateInformation(const void *data, int sizeInBytes)
{
    if (lastSession.shouldIgnoreIncomingState())
        return;

    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (!xml || !xml->hasTagName(apvts.state.getType()))
        return;

    {
        auto suppressDirty = lastSession.suppressMarkingDirty();

        Program parts[NPART];
        bool hasPatch[NPART] = {false, false};
        for (int part = 0; part < NPART; part++)
            if (auto *pg = xml->getChildByName(part == UPPER ? "UPPER" : "LOWER")) {
                std::snprintf(parts[part].name, NAME_LEN, "%s", pg->getStringAttribute("name").substring(0, NAME_LEN - 1).toRawUTF8());
                const auto text = pg->getAllSubText().toStdString();
                hasPatch[part] = patchParse(text.data(), text.size(), parts[part]);
                xml->removeChildElement(pg, true);
            }
        int pi = 0, ti = 0;
        while (auto *e = xml->getChildByName("PRESET")) {
            if (pi < NPRESET)
                presets[(size_t)pi++] = {e->getStringAttribute("upper"), e->getStringAttribute("lower"),
                                         juce::jlimit(0, NKEYMODE - 1, e->getIntAttribute("keyMode", KM_WHOLE))};
            xml->removeChildElement(e, true);
        }
        while (auto *e = xml->getChildByName("PATTERN")) {
            const auto text = e->getAllSubText().toStdString();
            Pattern pt;
            if (ti < NPATTERN && patternParse(text.data(), text.size(), pt)) {
                {
                    juce::SpinLock::ScopedLockType lock(progLock);
                    patterns[(size_t)ti] = pt;
                }
                patternsChanged.fetch_add(1);
            }
            ti++;
            xml->removeChildElement(e, true);
        }
        auto state = juce::ValueTree::fromXml(*xml);
        midiCc.restoreState(state);
        state.removeChild(state.getChildWithName("MidiCcMappings"), nullptr);
        state.removeChild(state.getChildWithName("LockedParams"), nullptr);
        program[UPPER] = juce::jlimit(0, juce::jmax(0, programCount() - 1), (int)state.getProperty("upperProgram", 0));
        program[LOWER] = juce::jlimit(0, juce::jmax(0, programCount() - 1), (int)state.getProperty("lowerProgram", 0));
        editPart = juce::jlimit(0, NPART - 1, (int)state.getProperty("editPart", UPPER));
        uiScale = (float)(double)state.getProperty("uiScale", 0.75);
        uiScaleSet = (bool)state.getProperty("uiScaleSet", false);
        apvts.replaceState(state);
        for (int part = 0; part < NPART; part++) {
            if (!hasPatch[part])
                continue;
            for (int i = 0; i < NPATCH; i++)         // the state holds the values; the patch holds the names
                parts[part].p[i] = (int16_t)value(partParam(part, i));
            applyProgram(part, parts[part], false);
        }
    }

    lastSession.onExternalStateRestored();
}

juce::AudioProcessorEditor *Am08Processor::createEditor() { return new Am08Editor(*this); }

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new Am08Processor(); }
