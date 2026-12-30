/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), AM-08 changes Alan Marcero */
#include "PluginProcessor.h"
#include "PanelDialog.h"
#include "PatchFolderIO.h"
#include "PluginEditor.h"
#include "Prm.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

using namespace am;

namespace
{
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

std::unique_ptr<juce::AudioParameterInt> makeIntParam(int p)
{
    const ParamDef &d = paramDef(p);
    auto fmt = [p](int v) {
        char t[32];
        paramText(p, v, t, sizeof t);
        return juce::String(t);
    };
    return std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{idOf(p), 1}, nameOfParam(p), d.lo, d.hi, d.def,
        juce::AudioParameterIntAttributes()
            .withStringFromValueFunction([fmt](int v, int) { return fmt(v); })
            .withValueFromStringFunction([lo = d.lo, hi = d.hi, def = d.def, fmt](const juce::String &s) {
                return MidiCcMapping::parseFormattedIntParam(lo, hi, def, fmt, s);
            }));
}
} // namespace

/* ------------------------------------------------------------------------------- parameters --- */
juce::AudioProcessorValueTreeState::ParameterLayout Am08Processor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    auto upperGrp = std::make_unique<juce::AudioProcessorParameterGroup>("grp_upper", "Upper Layer", " | ");
    for (int p = 0; p < NPATCH; ++p)
        upperGrp->addChild(makeIntParam(p));
    layout.add(std::move(upperGrp));

    auto lowerGrp = std::make_unique<juce::AudioProcessorParameterGroup>("grp_lower", "Lower Layer", " | ");
    for (int p = NPATCH; p < NPARTPATCH; ++p)
        lowerGrp->addChild(makeIntParam(p));
    layout.add(std::move(lowerGrp));

    auto perfGrp = std::make_unique<juce::AudioProcessorParameterGroup>("grp_perf", "Performance & System", " | ");
    for (int p = NPARTPATCH; p < NPARAM; ++p)
        perfGrp->addChild(makeIntParam(p));
    layout.add(std::move(perfGrp));

    auto masterGrp = std::make_unique<juce::AudioProcessorParameterGroup>("grp_master", "Master", " | ");
    masterGrp->addChild(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"volume", 1}, "Volume", juce::NormalisableRange<float>(0.0f, 1.0f), 0.7f,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction([](float v, int) {
                if (v <= 0.0001f)
                    return juce::String("-inf");
                const float db = 20.0f * std::log10(v * v * 2.0f);
                return juce::String(std::abs(db) < 0.05f ? 0.0f : db, 1) + " dB";
            })
            .withValueFromStringFunction([](const juce::String &s) {
                const auto t = s.trim();
                if (t.startsWithIgnoreCase("-inf"))
                    return 0.0f;
                const double db = static_cast<double>(t.getFloatValue());
                if (db <= -140.0)
                    return 0.0f;
                return juce::jlimit(0.0f, 1.0f, static_cast<float>(std::sqrt(0.5 * std::pow(10.0, db / 20.0))));
            })));
    layout.add(std::move(masterGrp));
    return layout;
}

Am08Processor::Am08Processor()
    : AudioProcessor(BusesProperties()
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Upper", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Lower", juce::AudioChannelSet::stereo(), false)),
      apvts(*this, nullptr, "AM08", createLayout()),
      patches(pdlg::docsOrAppData().getChildFile("OpenAM-08").getChildFile("Patches"))
{
    for (int p = 0; p < NPARAM; p++) {
        params[p] = apvts.getParameter(idOf(p));
        raw[p] = apvts.getRawParameterValue(idOf(p));
        ccEntries_[p] = midiCc.findEntry(raw[p]);
    }
    ccVolume_ = midiCc.findEntry("volume");
    midiCc.setOverrideClearedHook([](void *ctx, const juce::RangedAudioParameter *param) noexcept {
        auto *self = static_cast<Am08Processor *>(ctx);
        if (param == nullptr || (self->ccVolume_ != nullptr && param == &self->ccVolume_->parameter))
            self->ccVolScale_.store(1.0f, std::memory_order_relaxed);
    }, this);
    for (auto &l : lfoNow)
        l.store(0.0f);
    for (const auto &m : JP08_CC)
        midiCc.assignCc(idOf(partParam(UPPER, m.second)), m.first);
    for (int i = 0; i < NPRESET; i++)
        presets[(size_t)i] = {slotName(FACTORY_PRESETS[i].upper), slotName(FACTORY_PRESETS[i].lower),
                              FACTORY_PRESETS[i].keyMode};
    for (int i = 0; i < NPATTERN; i++)
        patterns[(size_t)i] = FACTORY_PATTERNS[i];

    (void)suite::StandaloneAudioBridge::instance();
    extendedSettings_.qwertyCaptureEnabled = (wrapperType == wrapperType_Standalone);
    extendedSettings_.rt.vintageDrift = 0.5f;
    if (wrapperType != wrapperType_Undefined)
        extendedSettings_.loadDefaults("OpenAM-08");

    publishPatterns();
    loadUserPrograms();
    applyProgram(UPPER, FACTORY[0], true);
    applyProgram(LOWER, FACTORY[0], true);
    if (wrapperType != wrapperType_Undefined)
        patchManager_.loadDatabase();
    refreshPatchBanks();
    publishRtSettings();
    publishTuningTable();

    const auto seed = capturePatchSnapshot();
    undoMgr_.reset(seed);
    abSlots_.captureCurrentIntoActive(seed);

    lastSession.initialize();
    if (juce::MessageManager::getInstanceWithoutCreating() != nullptr)
        startTimerHz(30);
    syncLatencyIfNeeded();
}

Am08Processor::~Am08Processor()
{
    stopTimer();
    lastSession.shutdown();
}

int Am08Processor::value(int p) const { return (int)std::lround(MidiCcMapping::valueForEntry(ccEntries_[p])); }
void Am08Processor::setValue(int p, int v)
{
    auto *q = params[p];
    v = juce::jlimit(paramDef(p).lo, paramDef(p).hi, v);
    q->beginChangeGesture();
    q->setValueNotifyingHost(q->convertTo0to1((float)v));
    q->endChangeGesture();
    recordUndoCheckpoint({});
}

void Am08Processor::command(Cmd c, int v)
{
    cmdQueue_.push({(int)c, v});
}

/* ------------------------------------------------------------------------------- programs --- */
void Am08Processor::applyProgram(int part, const Program &p, bool toHost, bool toEngine)
{
    Program kept = p;
    for (int i = 0; i < NPATCH; i++) {
        const int idx = partParam(part, i);
        if (midiCc.isLocked(params[idx]->paramID))
            kept.p[i] = (int16_t)value(idx);
    }
    {
        std::lock_guard<std::mutex> lock(liveMutex_);
        live[part] = kept;
    }
    if (toEngine)
        patchQueue_.push({part, kept});
    if (toHost) {
        for (int i = 0; i < NPATCH; i++) {
            auto *q = params[partParam(part, i)];
            if (!midiCc.isLocked(q->paramID))
                q->setValueNotifyingHost(q->convertTo0to1((float)kept.p[i]));
        }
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
    if (!applyingSnapshot_)
        recordUndoCheckpoint("Program");
    updateHostDisplay(ChangeDetails().withProgramChanged(true).withNonParameterStateChanged(true));
    lastSession.markDirty();
}

void Am08Processor::copyLayer(int fromPart, int toPart)
{
    if (fromPart < 0 || fromPart >= NPART || toPart < 0 || toPart >= NPART || fromPart == toPart)
        return;
    const Program src = currentProgram(fromPart);
    program[toPart] = program[fromPart];
    applyProgram(toPart, src, true);
    recordUndoCheckpoint("Copy Layer");
    updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
    lastSession.markDirty();
}

void Am08Processor::swapLayers()
{
    const Program up = currentProgram(UPPER);
    const Program lo = currentProgram(LOWER);
    std::swap(program[UPPER], program[LOWER]);
    applyProgram(UPPER, lo, true);
    applyProgram(LOWER, up, true);
    recordUndoCheckpoint("Swap Layers");
    updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
    lastSession.markDirty();
}

const juce::String Am08Processor::getProgramName(int index)
{
    const Program *p = storedProgram(index);
    return p == nullptr ? juce::String() : juce::String(p->name);
}

juce::String Am08Processor::programName(int part) const
{
    std::lock_guard<std::mutex> lock(liveMutex_);
    return juce::String(live[part].name);
}

Program Am08Processor::currentProgram(int part) const
{
    Program p;
    {
        std::lock_guard<std::mutex> lock(liveMutex_);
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
    if (!midiCc.isLocked(params[perfParam(KEY_MODE)]->paramID)) {
        setValue(perfParam(KEY_MODE), pr.keyMode);
        if (pr.keyMode == KM_WHOLE)
            editPart.store(UPPER, std::memory_order_relaxed);
    }
}

void Am08Processor::storePreset(int i)
{
    const int mode = value(perfParam(KEY_MODE));
    presets[(size_t)juce::jlimit(0, NPRESET - 1, i)] = {getProgramName(program[UPPER]),
                                                          mode == KM_WHOLE ? juce::String() : getProgramName(program[LOWER]), mode};
    updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
    lastSession.markDirty();
}

void Am08Processor::publishPatterns()
{
    PatternSetPod pod;
    {
        std::lock_guard<std::mutex> lock(liveMutex_);
        pod.patterns = patterns;
        pod.generation = ++patternGen_;
    }
    patternBuf_.publish(pod);
}

Pattern Am08Processor::pattern(int i) const
{
    std::lock_guard<std::mutex> lock(liveMutex_);
    return patterns[(size_t)juce::jlimit(0, NPATTERN - 1, i)];
}

void Am08Processor::setPattern(int i, const Pattern &p)
{
    {
        std::lock_guard<std::mutex> lock(liveMutex_);
        patterns[(size_t)juce::jlimit(0, NPATTERN - 1, i)] = p;
    }
    publishPatterns();
    updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
    lastSession.markDirty();
}

// ------------------------------------------------------------------------------- the patch folder ---
void Am08Processor::publishUserBankSnapshot()
{
    UserBankSnapshot snap;
    snap.count = std::min((int)userPrograms.size(), UserBankSnapshot::kMaxUserPatches);
    for (int i = 0; i < snap.count; ++i)
        snap.progs[(size_t)i] = userPrograms[(size_t)i];
    userBankSnap_.publish(snap);
}

void Am08Processor::setPatchFolder(const juce::File &folder)
{
    patches = folder;
    loadUserPrograms();
    refreshPatchBanks();
}

void Am08Processor::loadUserPrograms()
{
    std::vector<Program> progs;
    std::vector<juce::File> found;
    auto root = patchFolder();
    const auto zipCache = patchManager_.zipCacheDirectory();
    const auto files = suite::PatchBankManager::collectPatchFiles(root, ".prm", zipCache, true);
    for (const auto &f : files) {
        juce::MemoryBlock mb;
        if (f.getFileName().startsWith("._") || f.getSize() > 65536 || !f.loadFileAsData(mb))
            continue;
        Program p;
        const bool fromZip = (zipCache != juce::File() && f.isAChildOf(zipCache));
        std::snprintf(p.name, NAME_LEN, "%s",
                      nameOf(f, fromZip ? f.getParentDirectory() : root).substring(0, NAME_LEN - 1).toRawUTF8());
        if (patchParse((const char *)mb.getData(), mb.getSize(), p)) {
            progs.push_back(p);
            found.push_back(f);
        }
    }
    userPrograms.swap(progs);
    userFiles.swap(found);
    publishUserBankSnapshot();
}

void Am08Processor::rescanUser()
{
    const juce::String cur[NPART] = {getProgramName(program[UPPER]), getProgramName(program[LOWER])};
    loadUserPrograms();
    for (int part = 0; part < NPART; part++)
        for (int i = programCount(); --i >= 0 && getProgramName(program[part]) != cur[part];)
            if (getProgramName(i) == cur[part])
                program[part] = i;
    refreshPatchBanks();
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
        std::lock_guard<std::mutex> lock(liveMutex_);
        std::snprintf(live[part].name, NAME_LEN, "%s", clean.toRawUTF8());
    }
    loadUserPrograms();
    refreshPatchBanks();
    for (size_t i = 0; i < userFiles.size(); i++)
        if (userFiles[i] == file) {
            program[part] = NFACTORY + (int)i;
            updateHostDisplay(ChangeDetails().withProgramChanged(true));
            lastSession.markDirty();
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
        pr.keyMode = -1;
    juce::String bank;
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

/* ----------------------------------------------------------- commercial suite & tuning --- */
void Am08Processor::publishRtSettings()
{
    rtSettingsBuf_.publish(extendedSettings_.rt);
    auto *mm = juce::MessageManager::getInstanceWithoutCreating();
    if (mm == nullptr || mm->isThisTheMessageThread())
        syncLatencyIfNeeded();
}

void Am08Processor::publishTuningTable()
{
    TuningCentsPod pod{};
    const double a4Cents = 1200.0 * std::log2(std::clamp(extendedSettings_.rt.masterTuneA4Hz, 415.0, 466.0) / 440.0);
    pod.masterCents = static_cast<float>(a4Cents + extendedSettings_.rt.masterTuneCents);
    for (int n = 0; n < 128; ++n) {
        const double hz = tuningTable_.noteToHz(n, &mtsClient_);
        // The engine adds masterCents, so the offsets start from the master-tuned A4.
        const double eqHz = 440.0 * std::pow(2.0, ((static_cast<double>(n) - 69.0) * 100.0 + pod.masterCents) / 1200.0);
        pod.cents[(size_t)n] = static_cast<float>(1200.0 * std::log2(std::max(1e-6, hz / eqHz)));
    }
    tuningBuf_.publish(pod);
}

void Am08Processor::syncLatencyIfNeeded()
{
    const auto mode = static_cast<suite::SafetyLimiter::Mode>(
        std::clamp(extendedSettings_.rt.limiterMode, 0, 3));
    const int desired = (mode == suite::SafetyLimiter::Mode::Lookahead && !extendedSettings_.rt.zeroLatencyMode)
                            ? suite::SafetyLimiter::kLookaheadSamples
                            : 0;
    if (desired == reportedLatency_)
        return;
    reportedLatency_ = desired;
    setLatencySamples(desired);
}

void Am08Processor::applyExtendedSettings(const suite::ExtendedSettings &s)
{
    extendedSettings_ = s;
    if (!tuningTable_.isCustomLoaded())
        tuningTable_.resetTo12Tet(s.rt.masterTuneA4Hz, s.rt.masterTuneCents);
    publishRtSettings();
    publishTuningTable();
    lastSession.markDirty();
}

bool Am08Processor::loadScalaFiles(const juce::File &scl, const juce::File &kbm)
{
    if (!scl.existsAsFile())
        return false;
    const std::string sclText = scl.loadFileAsString().toStdString();
    const std::string kbmText = kbm.existsAsFile() ? kbm.loadFileAsString().toStdString() : std::string{};
    if (!tuningTable_.loadSclText(sclText, kbmText))
        return false;
    extendedSettings_.sclFilePath = scl.getFullPathName();
    extendedSettings_.kbmFilePath = kbm.existsAsFile() ? kbm.getFullPathName() : juce::String{};
    publishTuningTable();
    lastSession.markDirty();
    return true;
}

bool Am08Processor::loadTunFile(const juce::File &tun)
{
    if (!tun.existsAsFile())
        return false;
    if (!tuningTable_.loadTunText(tun.loadFileAsString().toStdString()))
        return false;
    extendedSettings_.tunFilePath = tun.getFullPathName();
    publishTuningTable();
    lastSession.markDirty();
    return true;
}

void Am08Processor::resetMicrotuning()
{
    tuningTable_.resetTo12Tet(extendedSettings_.rt.masterTuneA4Hz, extendedSettings_.rt.masterTuneCents);
    extendedSettings_.sclFilePath.clear();
    extendedSettings_.kbmFilePath.clear();
    extendedSettings_.tunFilePath.clear();
    publishTuningTable();
    lastSession.markDirty();
}

void Am08Processor::refreshPatchBanks()
{
    std::vector<suite::BankRecord> banks;
    suite::BankRecord factoryBank;
    factoryBank.id = "factory";
    factoryBank.name = "Alan M JP-08";
    factoryBank.kind = suite::BankKind::Factory;
    factoryBank.readOnly = true;
    factoryBank.originalIndex = 0;

    for (int i = 0; i < NFACTORY; ++i) {
        suite::PatchRecord rec;
        rec.uri = "factory::" + juce::String(i);
        rec.bankId = factoryBank.id;
        rec.bankIndex = 0;
        rec.slotIndex = i;
        rec.name = FACTORY[i].name;
        rec.nativeCategory = (FACTORY[i].p[ASSIGN] == AS_UNISON) ? "Unison"
                           : (FACTORY[i].p[ASSIGN] == AS_SOLO) ? "Solo" : "Poly";
        rec.stdCategory = suite::mapNativeCategoryToStandard(rec.nativeCategory, rec.name);
        rec.contentHash = suite::fnv1a64(FACTORY[i].p, sizeof(FACTORY[i].p));
        rec.readOnly = true;
        factoryBank.patches.push_back(std::move(rec));
    }
    banks.push_back(std::move(factoryBank));

    const auto root = patchFolder();
    suite::BankRecord userRoot;
    userRoot.id = "user_root";
    userRoot.name = "User Patches";
    userRoot.kind = suite::BankKind::User;
    userRoot.readOnly = false;
    userRoot.originalIndex = 1;
    userRoot.folderPath = root;

    const auto zipCache = patchManager_.zipCacheDirectory();
    std::map<juce::String, suite::BankRecord> subBanks;
    for (size_t i = 0; i < userPrograms.size() && i < userFiles.size(); ++i) {
        const auto &f = userFiles[i];
        const auto parent = f.getParentDirectory();
        const bool fromZip = (zipCache != juce::File() && f.isAChildOf(zipCache));
        suite::PatchRecord rec;
        rec.name = userPrograms[i].name;
        rec.slotIndex = NFACTORY + (int)i;
        rec.nativeCategory = (userPrograms[i].p[ASSIGN] == AS_UNISON) ? "Unison" : "Poly";
        rec.stdCategory = suite::mapNativeCategoryToStandard(rec.nativeCategory, rec.name);
        rec.contentHash = suite::fnv1a64(userPrograms[i].p, sizeof(userPrograms[i].p));
        rec.readOnly = fromZip;
        rec.sourceFile = f;

        if (fromZip) {
            const auto bid = juce::String("user_zip");
            auto &b = subBanks[bid];
            if (b.id.isEmpty()) {
                b.id = bid;
                b.name = "ZIP Archives";
                b.kind = suite::BankKind::User;
                b.readOnly = true;
                b.folderPath = zipCache;
            }
            rec.bankId = bid;
            rec.uri = bid + "::" + juce::String((int)i) + "::" + f.getFileNameWithoutExtension();
            b.patches.push_back(std::move(rec));
        } else if (parent == root) {
            rec.bankId = userRoot.id;
            rec.bankIndex = 1;
            rec.uri = "user_root::" + f.getFileNameWithoutExtension();
            userRoot.patches.push_back(std::move(rec));
        } else {
            const auto folderName = parent.getFileName();
            const auto bid = "user_" + folderName;
            auto &b = subBanks[bid];
            if (b.id.isEmpty()) {
                b.id = bid;
                b.name = folderName;
                b.kind = suite::BankKind::User;
                b.readOnly = false;
                b.folderPath = parent;
            }
            rec.bankId = bid;
            rec.uri = bid + "::" + f.getFileNameWithoutExtension();
            b.patches.push_back(std::move(rec));
        }
    }
    banks.push_back(std::move(userRoot));
    if (root.isDirectory()) {
        for (const auto &dir : root.findChildFiles(juce::File::findDirectories, false)) {
            const auto bid = "user_" + dir.getFileName();
            if (subBanks.find(bid) == subBanks.end()) {
                suite::BankRecord empty;
                empty.id = bid;
                empty.name = dir.getFileName();
                empty.kind = suite::BankKind::User;
                empty.readOnly = false;
                empty.folderPath = dir;
                subBanks[bid] = std::move(empty);
            }
        }
    }
    int idx = 2;
    for (auto &kv : subBanks) {
        kv.second.originalIndex = idx++;
        banks.push_back(std::move(kv.second));
    }
    for (const auto &src : patchManager_.externalSources()) {
        if (!src.enabled)
            continue;
        const juce::File target(src.path);
        if (!target.exists())
            continue;
        suite::BankRecord extBank;
        extBank.id = "ext_" + src.id;
        extBank.name = target.getFileNameWithoutExtension();
        extBank.kind = suite::BankKind::User;
        extBank.readOnly = true;
        extBank.originalIndex = idx++;
        extBank.folderPath = target;
        const auto files = suite::PatchBankManager::collectPatchFiles(target, ".prm", zipCache, true);
        int slot = 0;
        for (const auto &f : files) {
            juce::MemoryBlock mb;
            if (f.getFileName().startsWith("._") || f.getSize() > 65536 || !f.loadFileAsData(mb))
                continue;
            Program p;
            std::snprintf(p.name, NAME_LEN, "%s", f.getFileNameWithoutExtension().substring(0, NAME_LEN - 1).toRawUTF8());
            if (!patchParse((const char *)mb.getData(), mb.getSize(), p))
                continue;
            suite::PatchRecord rec;
            rec.uri = extBank.id + "::" + juce::String(slot++) + "::" + f.getFileNameWithoutExtension();
            rec.bankId = extBank.id;
            rec.bankIndex = extBank.originalIndex;
            rec.slotIndex = -1;
            rec.name = p.name;
            rec.nativeCategory = (p.p[ASSIGN] == AS_UNISON) ? "Unison" : "Poly";
            rec.stdCategory = suite::mapNativeCategoryToStandard(rec.nativeCategory, rec.name);
            rec.contentHash = suite::fnv1a64(p.p, sizeof(p.p));
            rec.readOnly = true;
            rec.sourceFile = f;
            extBank.patches.push_back(std::move(rec));
        }
        banks.push_back(std::move(extBank));
    }
    patchManager_.setBanks(std::move(banks));
}

bool Am08Processor::loadPatchRecord(const suite::PatchRecord &rec)
{
    const int part = editPart.load();
    if (rec.slotIndex >= 0 && rec.slotIndex < programCount()) {
        selectProgram(part, rec.slotIndex);
        patchManager_.recordRecent(rec.uri);
        return true;
    }
    if (rec.sourceFile.existsAsFile()) {
        const bool ok = importPatchFile(rec.sourceFile);
        if (ok)
            patchManager_.recordRecent(rec.uri);
        return ok;
    }
    return false;
}

bool Am08Processor::importPatchFile(const juce::File &file)
{
    if (!file.existsAsFile())
        return false;
    const auto ext = file.getFileExtension().toLowerCase();
    if (ext == ".scl")
        return loadScalaFiles(file);
    if (ext == ".kbm")
        return loadScalaFiles(juce::File(extendedSettings_.sclFilePath), file);
    if (ext == ".tun")
        return loadTunFile(file);
    if (ext == ".zip") {
        juce::Array<juce::File> list;
        list.add(file);
        importBackup(list);
        return true;
    }
    if (ext == ".fxp") {
        juce::String name;
        juce::MemoryBlock chunk;
        if (!suite::PatchBankManager::readFxpChunk(file, name, chunk))
            return false;
        return applyPatchSnapshot(chunk);
    }
    juce::MemoryBlock mb;
    if (!file.loadFileAsData(mb) || mb.getSize() == 0)
        return false;
    Program p;
    std::snprintf(p.name, NAME_LEN, "%s", file.getFileNameWithoutExtension().substring(0, NAME_LEN - 1).toRawUTF8());
    if (!patchParse((const char *)mb.getData(), mb.getSize(), p))
        return false;
    applyProgram(editPart.load(), p, true);
    recordUndoCheckpoint("Import PRM");
    return true;
}

bool Am08Processor::exportCurrentPatchPrm(const juce::File &destPrm)
{
    destPrm.getParentDirectory().createDirectory();
    const std::string text = patchWrite(currentProgram(editPart.load()));
    return destPrm.replaceWithData(text.data(), text.size());
}

bool Am08Processor::exportPatchPackZip(const juce::File &destZip)
{
    std::vector<juce::File> files = userFiles;
    if (patchManager_.databaseFile().existsAsFile())
        files.push_back(patchManager_.databaseFile());
    if (files.empty()) {
        const auto tmp = juce::File::getSpecialLocation(juce::File::tempDirectory)
                             .getChildFile(juce::File::createLegalFileName(programName(editPart.load())) + ".PRM");
        exportCurrentPatchPrm(tmp);
        files.push_back(tmp);
        const bool ok = suite::PatchBankManager::exportFilesToZip(destZip, files);
        tmp.deleteFile();
        return ok;
    }
    return suite::PatchBankManager::exportFilesToZip(destZip, files);
}

bool Am08Processor::createUserBank(const juce::String &name)
{
    const auto clean = juce::File::createLegalFileName(name.trim());
    if (clean.isEmpty())
        return false;
    if (!patchFolder().getChildFile(clean).createDirectory())
        return false;
    refreshPatchBanks();
    return true;
}

bool Am08Processor::renameUserBank(const juce::String &bankId, const juce::String &newName)
{
    const auto clean = juce::File::createLegalFileName(newName.trim());
    if (clean.isEmpty() || bankId == "factory" || bankId == "user_root")
        return false;
    for (const auto &b : patchManager_.banks()) {
        if (b.id != bankId || b.readOnly || !b.folderPath.isDirectory())
            continue;
        const auto dst = b.folderPath.getSiblingFile(clean);
        if (dst.exists() || !b.folderPath.moveFileTo(dst))
            return false;
        rescanUser();
        return true;
    }
    return false;
}

bool Am08Processor::duplicateUserBank(const juce::String &bankId)
{
    if (bankId == "factory")
        return false;
    for (const auto &b : patchManager_.banks()) {
        if (b.id != bankId || !b.folderPath.isDirectory())
            continue;
        const auto dst = patchFolder().getNonexistentChildFile(b.name + " Copy", "");
        if (!b.folderPath.copyDirectoryTo(dst))
            return false;
        rescanUser();
        return true;
    }
    return false;
}

bool Am08Processor::deleteUserBank(const juce::String &bankId)
{
    if (bankId == "factory" || bankId == "user_root")
        return false;
    for (const auto &b : patchManager_.banks()) {
        if (b.id != bankId || b.readOnly || !b.folderPath.isDirectory())
            continue;
        if (!b.folderPath.deleteRecursively())
            return false;
        rescanUser();
        return true;
    }
    return false;
}

void Am08Processor::initPatch()
{
    Program p;
    programInit(p);
    std::snprintf(p.name, NAME_LEN, "Init");
    applyProgram(editPart.load(), p, true);
    recordUndoCheckpoint("Init Patch");
}

void Am08Processor::revertPatch()
{
    const int part = editPart.load();
    if (const Program *s = storedProgram(program[part])) {
        applyProgram(part, *s, true);
        recordUndoCheckpoint("Revert Patch");
    }
}

void Am08Processor::mutatePatch(float amount01)
{
    const juce::String prefix = (editPart.load() == UPPER) ? "u_" : "l_";
    suite::PatchBankManager::mutateApvtsParameters(
        apvts, amount01,
        [this](const juce::String &id) { return midiCc.isLocked(id); },
        [&prefix](const juce::String &id) { return !id.startsWith(prefix); },
        static_cast<uint32_t>(juce::Time::getHighResolutionTicks()));
    recordUndoCheckpoint("Mutate");
}

void Am08Processor::copyPatchClipboard() { patchClipboard_ = capturePatchSnapshot(); }
bool Am08Processor::pastePatchClipboard()
{
    if (patchClipboard_.getSize() == 0)
        return false;
    const bool ok = applyPatchSnapshot(patchClipboard_, true);
    if (ok)
        recordUndoCheckpoint("Paste Patch");
    return ok;
}

void Am08Processor::triggerAutoAudition() { command(C_AUDITION, 60); }
void Am08Processor::stopAutoAudition() { command(C_STOP_AUDITION); }

juce::MemoryBlock Am08Processor::capturePatchSnapshot()
{
    auto state = apvts.copyState();
    state.setProperty("upperProgram", program[UPPER], nullptr);
    state.setProperty("lowerProgram", program[LOWER], nullptr);
    state.setProperty("upperName", programName(UPPER), nullptr);
    state.setProperty("lowerName", programName(LOWER), nullptr);
    state.setProperty("editPart", editPart.load(), nullptr);
    juce::MemoryBlock mb;
    if (auto xml = state.createXml())
        copyXmlToBinary(*xml, mb);
    return mb;
}

bool Am08Processor::applyPatchSnapshot(const juce::MemoryBlock &mb, bool preserveLocked)
{
    if (mb.getSize() == 0)
        return false;
    auto xml = getXmlFromBinary(mb.getData(), (int)mb.getSize());
    if (xml == nullptr || !xml->hasTagName(apvts.state.getType()))
        return false;
    auto state = juce::ValueTree::fromXml(*xml);
    std::vector<std::pair<juce::RangedAudioParameter *, float>> preserved;
    if (preserveLocked) {
        const bool lockMaster = extendedSettings_.rt.lockMasterSection;
        for (auto *p : getParameters()) {
            if (auto *ranged = dynamic_cast<juce::RangedAudioParameter *>(p)) {
                const auto id = ranged->getParameterID();
                if (midiCc.isLocked(id) || (lockMaster && id == "volume"))
                    preserved.emplace_back(ranged, ranged->getValue());
            }
        }
    }
    applyingSnapshot_ = true;
    program[UPPER] = juce::jlimit(0, juce::jmax(0, programCount() - 1), (int)state.getProperty("upperProgram", program[UPPER]));
    program[LOWER] = juce::jlimit(0, juce::jmax(0, programCount() - 1), (int)state.getProperty("lowerProgram", program[LOWER]));
    editPart.store(juce::jlimit(0, NPART - 1, (int)state.getProperty("editPart", editPart.load())));
    const juce::String uName = state.getProperty("upperName", programName(UPPER)).toString();
    const juce::String lName = state.getProperty("lowerName", programName(LOWER)).toString();
    apvts.replaceState(state);
    for (const auto &[ranged, val] : preserved)
        ranged->setValueNotifyingHost(val);
    for (int part = 0; part < NPART; ++part) {
        Program p = currentProgram(part);
        const auto &nm = part == UPPER ? uName : lName;
        std::snprintf(p.name, NAME_LEN, "%s", nm.substring(0, NAME_LEN - 1).toRawUTF8());
        applyProgram(part, p, false);
    }
    applyingSnapshot_ = false;
    lastSession.markDirty();
    return true;
}

void Am08Processor::recordUndoCheckpoint(const juce::String &label)
{
    if (applyingSnapshot_)
        return;
    undoMgr_.pushSnapshot(capturePatchSnapshot(), label);
}

bool Am08Processor::undo()
{
    juce::MemoryBlock snap;
    if (!undoMgr_.undo(snap))
        return false;
    return applyPatchSnapshot(snap);
}

bool Am08Processor::redo()
{
    juce::MemoryBlock snap;
    if (!undoMgr_.redo(snap))
        return false;
    return applyPatchSnapshot(snap);
}

void Am08Processor::selectAbSlot(int slot)
{
    abSlots_.selectSlot(
        slot,
        [this] { return capturePatchSnapshot(); },
        [this](const juce::MemoryBlock &mb) { applyPatchSnapshot(mb); });
}

void Am08Processor::copyAbSlot()
{
    abSlots_.copyActiveToOther([this] { return capturePatchSnapshot(); });
}

juce::File Am08Processor::renderPreviewWav()
{
    constexpr double sr = 44100.0;
    constexpr int totalSamples = 44100 * 2;
    am::Engine offline;
    offline.prepare(sr);
    const auto &rt = extendedSettings_.rt;
    offline.setAnalogUnison(rt.unisonModel, rt.unisonVintage, rt.unisonBody);
    if (rt.unisonModel) {
        offline.setVintageDriftScale(rt.vintageDrift * 2.0f);
        offline.setStereoVoiceSpread(rt.voiceSpread);
    }
    offline.setPatch(UPPER, currentProgram(UPPER));
    offline.setPatch(LOWER, currentProgram(LOWER));
    for (int i = NPARTPATCH; i < NPARAM; ++i)
        offline.setParam(i, value(i));
    juce::AudioBuffer<float> buf(2, totalSamples);
    buf.clear();
    offline.noteOn(60, 100, 1);
    offline.render(buf.getWritePointer(0), buf.getWritePointer(1), 44100);
    offline.noteOff(60, 1);
    offline.render(buf.getWritePointer(0) + 44100, buf.getWritePointer(1) + 44100, 44100);
    const float vol = midiCc.valueFor("volume");
    buf.applyGain(vol * vol * 2.0f);
    return suite::WavDragButton::writeTempWav("OpenAM-08-" + programName(editPart.load()), buf, sr);
}

juce::File Am08Processor::renderPatternMidiFile()
{
    const int idx = juce::jlimit(0, NPATTERN - 1, value(perfParam(SEQ_PATTERN)));
    const Pattern pt = pattern(idx);
    juce::MidiMessageSequence seq;
    const int stepTicks = 120;
    for (int i = 0; i < SEQ_STEPS; ++i) {
        if (pt.sw[i] == ST_OFF)
            continue;
        const double start = (double)i * stepTicks;
        const double dur = (pt.sw[i] == ST_TIE) ? stepTicks * 1.05 : stepTicks * 0.8;
        const uint8_t vel = (uint8_t)std::clamp((int)pt.velocity[i], 1, 127);
        seq.addEvent(juce::MidiMessage::noteOn(1, (int)pt.note[i], vel), start);
        seq.addEvent(juce::MidiMessage::noteOff(1, (int)pt.note[i]), start + dur);
    }
    seq.updateMatchedPairs();
    const double bpm = value(perfParam(HOST_SYNC)) != 0 && bpmNow.load(std::memory_order_relaxed) > 1.0f
                           ? static_cast<double>(bpmNow.load(std::memory_order_relaxed))
                           : static_cast<double>(value(perfParam(TEMPO)));
    return suite::MidiDragButton::writeTempMidi("OpenAM-08-pattern-" + juce::String(idx + 1), seq, bpm, 480);
}

/* ------------------------------------------------------------------------------- the block --- */
bool Am08Processor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    for (int b = 1; b < layouts.outputBuses.size(); ++b) {
        const auto &cs = layouts.outputBuses[b];
        if (!cs.isDisabled() && cs != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
}

void Am08Processor::resetAuxDelay() noexcept
{
    auxUpL_.fill(0.0f);
    auxUpR_.fill(0.0f);
    auxLoL_.fill(0.0f);
    auxLoR_.fill(0.0f);
    auxDelayPos_ = 0;
}

void Am08Processor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    preparedRate_ = sampleRate;
    monoScratchR_.assign(static_cast<size_t>(std::max(16384, samplesPerBlock)), 0.0f);
    uiMidi.reset(sampleRate);
    engine.prepare(sampleRate);
    postFx_.prepare(sampleRate);
    safetyLimiter_.prepare(sampleRate);
    resetAuxDelay();
    prevAuxLookahead_ = false;
    for (int part = 0; part < NPART; part++)
        patchQueue_.push({part, currentProgram(part)});
    for (int i = NPARTPATCH; i < NPARAM; i++)
        sent[i] = -1;
    patternsAppliedGen_ = 0;
    gainGlide_.prepare(sampleRate, 0.005f);
    ccVolScale_ = 1.0f;
    ccExprScale_ = 1.0f;
    syncLatencyIfNeeded();
}

void Am08Processor::reset()
{
    engine.panic();
    keyboardState.reset();
    postFx_.reset();
    safetyLimiter_.reset();
    resetAuxDelay();
    prevAuxLookahead_ = false;
}

void Am08Processor::handleMidi(const juce::MidiMessage &m, bool ccConsumed)
{
    const int ch = m.getChannel();
    const bool mpeMember = audioRt_.mpeEnabled && ((audioRt_.mpeLowerZone && ch >= 2 && ch <= 1 + audioRt_.mpeMemberChannels)
                                                   || (!audioRt_.mpeLowerZone && ch <= 15 && ch >= 16 - audioRt_.mpeMemberChannels));
    if (m.isNoteOn()) {
        int note = m.getNoteNumber();
        const auto st = static_cast<suite::ScaleLockType>(audioRt_.scaleLockType);
        if (st != suite::ScaleLockType::Off)
            note = suite::applyScaleLock(note, audioRt_.scaleLockRoot, st);
        const int vel = suite::shapeVelocity127(m.getVelocity(), audioRt_.velocityCurve);
        engine.noteOn(note, vel, ch);
        lastNote.store(note, std::memory_order_relaxed);
        lastVelocity.store(vel, std::memory_order_relaxed);
        noteCount.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    if (m.isNoteOff()) {
        int note = m.getNoteNumber();
        const auto st = static_cast<suite::ScaleLockType>(audioRt_.scaleLockType);
        if (st != suite::ScaleLockType::Off)
            note = suite::applyScaleLock(note, audioRt_.scaleLockRoot, st);
        engine.noteOff(note, ch);
        return;
    }
    if (m.isPitchWheel()) {
        const float bend = (float)(m.getPitchWheelValue() - 8192) / 8192.0f;
        if (mpeMember) {
            engine.mpePitchBend(ch, bend);
        } else {
            engine.bend(bend);
            pitchBendNow.store(bend, std::memory_order_relaxed);
        }
        return;
    }
    if (m.isChannelPressure()) {
        const float p = suite::shapeCurve01((float)m.getChannelPressureValue() / 127.0f, audioRt_.aftertouchCurve);
        if (mpeMember)
            engine.mpePressure(ch, p);
        else
            engine.channelPressure(p);
        return;
    }
    if (m.isAftertouch()) {
        const float p = suite::shapeCurve01((float)m.getAfterTouchValue() / 127.0f, audioRt_.aftertouchCurve);
        engine.polyAftertouch(m.getNoteNumber(), p);
        return;
    }
    if (m.isProgramChange()) {
        if (!audioRt_.ignoreProgramChange)
            programChange(m.getProgramChangeNumber());
        return;
    }
    if (!m.isController())
        return;

    const int cc = m.getControllerNumber();
    const int val = m.getControllerValue();
    if (cc == 120) {
        engine.panic();
        keyboardState.reset();
        return;
    }
    if (cc == 123) {
        engine.allOff();
        return;
    }
    if (cc == 121) {
        engine.resetControllers();
        ccVolScale_ = 1.0f;
        ccExprScale_ = 1.0f;
        pitchBendNow.store(0.0f, std::memory_order_relaxed);
        modWheelNow.store(0.0f, std::memory_order_relaxed);
        midiCc.clearPerformance();
        sendParams();
        return;
    }
    if (ccConsumed)
        return;
    if (cc == 0) { bankMsb = val; return; }
    if (cc == 32) { bankLsb = val; return; }

    if (cc == 64) {
        const bool down = audioRt_.sustainInverted ? (val < 64) : (val >= 64);
        engine.sustain(down);
        return;
    }
    if (cc == 1) {
        const float mw = (float)val / 127.0f;
        engine.modWheel(mw);
        modWheelNow.store(mw, std::memory_order_relaxed);
        return;
    }
    if (cc == 7) { ccVolScale_ = (float)val / 127.0f; return; }
    if (cc == 11) { ccExprScale_ = (float)val / 127.0f; return; }
    if (cc == 74 && mpeMember)
        engine.mpeSlide(ch, (float)val / 127.0f);
}

void Am08Processor::programChange(int pc)
{
    const int index = (bankMsb * 128 + bankLsb) * 128 + pc;
    const int part = editPart.load(std::memory_order_relaxed);
    Program p;
    if (index >= 0 && index < NFACTORY) {
        p = FACTORY[index];
    } else if (index >= NFACTORY) {
        const auto &snap = userBankSnap_.read();
        const int uIdx = index - NFACTORY;
        if (uIdx < 0 || uIdx >= snap.count)
            return;
        p = snap.progs[(size_t)uIdx];
    } else {
        return;
    }
    for (int i = 0; i < NPATCH; i++) {
        const int idx = partParam(part, i);
        if (midiCc.isLocked(params[idx]->paramID))
            p.p[i] = (int16_t)value(idx);
        else
            midiCc.clearOverride(params[idx]->paramID);
    }
    engine.setPatch(part, p);
    for (int i = 0; i < NPATCH; i++)
        sent[partParam(part, i)] = p.p[i];
    pcPart.store(part, std::memory_order_relaxed);
    pcProgram.store(index, std::memory_order_release);
    pcSeq.fetch_add(1, std::memory_order_acq_rel);
}

void Am08Processor::timerCallback()
{
    // WHOLE plays only UPPER. Menus and automation set it without the DUAL key, which also selects UPPER.
    if (value(perfParam(KEY_MODE)) == KM_WHOLE)
        editPart.store(UPPER, std::memory_order_relaxed);
    const uint32_t seq = pcSeq.load(std::memory_order_acquire);
    const int index = pcProgram.exchange(-1, std::memory_order_acq_rel);
    if (index >= 0 && index < programCount())
        selectProgram(pcPart.load(std::memory_order_relaxed), index);
    pcDone.store(seq, std::memory_order_release);
    syncLatencyIfNeeded();
}

void Am08Processor::sendParams()
{
    const bool pcWaiting = pcSeq.load(std::memory_order_acquire) != pcDone.load(std::memory_order_acquire);
    const int waitingPart = pcPart.load(std::memory_order_relaxed);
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

// A host bypass drops MIDI, so a note-off or pedal-up sent then is lost. The first bypassed block releases every note and the pedal.
void Am08Processor::processBlockBypassed(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
    if (!bypassed_) {
        engine.allOff();
        engine.sustain(false);
    }
    bypassed_ = true;
    // The on-screen keyboard still follows MIDI, so a note-off sent now releases its key.
    keyboardState.processNextMidiBuffer(midi, 0, buffer.getNumSamples(), false);
    buffer.clear();
}

void Am08Processor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
    juce::ScopedNoDenormals noDenormals;
    bypassed_ = false;
    const auto t0 = std::chrono::steady_clock::now();
    const int n = buffer.getNumSamples();
    const int totalBufCh = buffer.getNumChannels();
    if (n <= 0 || totalBufCh <= 0)
        return;

    // Bounds-check every bus pointer directly against buffer.getNumChannels() so 1-ch buffers never read OOB.
    const int bus0Ch = getChannelCountOfBus(false, 0);
    const int mainCh = std::min(totalBufCh, std::max(1, bus0Ch));
    const bool isStereoMain = (mainCh > 1);
    float *L = buffer.getWritePointer(0);
    float *R = isStereoMain ? buffer.getWritePointer(1) : nullptr;
    const bool useMonoScratch = (!isStereoMain && n <= static_cast<int>(monoScratchR_.size()));
    if (useMonoScratch)
        R = monoScratchR_.data();

    float *upL = nullptr, *upR = nullptr, *loL = nullptr, *loR = nullptr;
    int chOff = bus0Ch;
    const int bus1Ch = (getBusCount(false) > 1) ? getChannelCountOfBus(false, 1) : 0;
    if (getBusCount(false) > 1 && getBus(false, 1)->isEnabled() && bus1Ch >= 2 && chOff + 2 <= totalBufCh) {
        upL = buffer.getWritePointer(chOff);
        upR = buffer.getWritePointer(chOff + 1);
    }
    chOff += bus1Ch;
    const int bus2Ch = (getBusCount(false) > 2) ? getChannelCountOfBus(false, 2) : 0;
    if (getBusCount(false) > 2 && getBus(false, 2)->isEnabled() && bus2Ch >= 2 && chOff + 2 <= totalBufCh) {
        loL = buffer.getWritePointer(chOff);
        loR = buffer.getWritePointer(chOff + 1);
    }

    // Wait-free RT settings & tuning
    const auto &rt = rtSettingsBuf_.read();
    // A change here would misread the held notes' note-offs and the pedal-up, so it releases them all.
    if (rt.midiChannelFilter != audioRt_.midiChannelFilter || rt.mpeEnabled != audioRt_.mpeEnabled
        || rt.scaleLockType != audioRt_.scaleLockType || rt.scaleLockRoot != audioRt_.scaleLockRoot
        || rt.sustainInverted != audioRt_.sustainInverted) {
        engine.allOff();
        engine.sustain(false);
    }
    audioRt_ = rt;
    const auto &tun = tuningBuf_.read();
    engine.setMpeConfig(audioRt_.mpeEnabled, static_cast<float>(audioRt_.mpePitchBendRange));
    engine.setMasterTuneCents(tun.masterCents);
    engine.setTuningCents(tun.cents.data());
    engine.setVintageDriftScale(audioRt_.vintageDrift * 2.0f);
    engine.setAnalogUnison(audioRt_.unisonModel, audioRt_.unisonVintage, audioRt_.unisonBody);
    engine.setStereoVoiceSpread(audioRt_.voiceSpread);
    engine.setPolyphonyLimitOverride(audioRt_.polyphonyLimit);
    engine.setVoiceStealMode(audioRt_.voiceStealPriority);
    engine.setPitchBendRangeOverride(audioRt_.pitchBendRangeOverride);
    const int qIdx = isNonRealtime() ? audioRt_.offlineQuality : audioRt_.realtimeQuality;
    engine.setQualityOverride(qIdx == 0 ? 1 : (qIdx == 1 ? 2 : (qIdx == 2 ? 4 : 0)));

    // Lock-free SPSC part patch updates
    PartPatchCmd pcmd;
    while (patchQueue_.pop(pcmd)) {
        if (pcmd.part >= 0 && pcmd.part < NPART) {
            engine.setPatch(pcmd.part, pcmd.prog);
            for (int i = 0; i < NPATCH; i++)
                sent[partParam(pcmd.part, i)] = pcmd.prog.p[i];
        }
    }

    // Wait-free pattern set updates
    const auto &patPod = patternBuf_.read();
    if (patPod.generation != patternsAppliedGen_) {
        for (int i = 0; i < NPATTERN; i++)
            engine.setPattern(i, patPod.patterns[(size_t)i]);
        patternsAppliedGen_ = patPod.generation;
    }
    sendParams();

    // Lock-free SPSC commands
    Command cmd{};
    while (cmdQueue_.pop(cmd)) {
        if (cmd.c == C_PANIC) {
            engine.panic();
            engine.bend(0.0f);
            pitchBendNow.store(0.0f, std::memory_order_relaxed);
            postFx_.reset();
            safetyLimiter_.reset();
            resetAuxDelay();
            prevAuxLookahead_ = false;
            keyboardState.reset();
            midiCc.clearPerformance();
            ccVolScale_ = 1.0f;
            ccExprScale_ = 1.0f;
            auditionSamplesLeft_ = 0;
        }
        if (cmd.c == C_AUDITION) {
            if (auditionSamplesLeft_ > 0)
                engine.noteOff(auditionNote_, 1);
            auditionNote_ = cmd.v > 0 ? cmd.v : 60;
            engine.noteOn(auditionNote_, 100, 1);
            auditionSamplesLeft_ = std::max(1, (int)(preparedRate_ * 0.35));
        }
        if (cmd.c == C_STOP_AUDITION && auditionSamplesLeft_ > 0) {
            engine.noteOff(auditionNote_, 1);
            auditionSamplesLeft_ = 0;
        }
    }

    if (auditionSamplesLeft_ > 0) {
        auditionSamplesLeft_ -= n;
        if (auditionSamplesLeft_ <= 0) {
            auditionSamplesLeft_ = 0;
            engine.noteOff(auditionNote_, 1);
        }
    }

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

    auto renderSpan = [&](int start, int count) {
        if (count <= 0)
            return;
        if (R != nullptr) {
            engine.renderMulti(L + start, R + start,
                               upL ? upL + start : nullptr, upR ? upR + start : nullptr,
                               loL ? loL + start : nullptr, loR ? loR + start : nullptr,
                               count);
            return;
        }
        const int scratchCap = static_cast<int>(monoScratchR_.size());
        int pos = 0;
        while (pos < count) {
            const int chunk = scratchCap > 0 ? std::min(count - pos, scratchCap) : (count - pos);
            float *tmpR = scratchCap > 0 ? monoScratchR_.data() : (L + start + pos);
            engine.renderMulti(L + start + pos, tmpR,
                               upL ? upL + start + pos : nullptr, upR ? upR + start + pos : nullptr,
                               loL ? loL + start + pos : nullptr, loR ? loR + start + pos : nullptr,
                               chunk);
            if (tmpR != L + start + pos) {
                for (int i = 0; i < chunk; ++i)
                    L[start + pos + i] = 0.5f * (L[start + pos + i] + tmpR[i]);
            }
            pos += chunk;
        }
    };

    const int chFilter = audioRt_.midiChannelFilter;
    int done = 0;
    for (const auto meta : midi) {
        const int at = juce::jlimit(0, n, meta.samplePosition);
        if (at > done) {
            renderSpan(done, at - done);
            done = at;
        }
        const auto m = meta.getMessage();
        if (chFilter > 0 && !audioRt_.mpeEnabled && m.getChannel() > 0 && m.getChannel() != chFilter)
            continue;
        // Phase 0 fix: evaluate midiCc BEFORE built-in handleMidi so remapped CCs never double-trigger
        bool ccConsumed = false;
        if (m.isController()) {
            const int ccNum = m.getControllerNumber();
            const bool allowBankCc = (ccNum != 0 && ccNum != 32) || midiCc.isLearning() || midiCc.hasMapping(ccNum);
            if (ccNum != 120 && ccNum != 121 && ccNum != 123 && allowBankCc) {
                ccConsumed = midiCc.applyCc(ccNum, m.getControllerValue());
                if (ccConsumed)
                    sendParams();
            }
        }
        handleMidi(m, ccConsumed);
    }
    if (n > done)
        renderSpan(done, n - done);

    // Live Arp/Seq MIDI output
    midi.clear();
    const int nOut = engine.midiOutEventsCount();
    const auto *outEv = engine.midiOutEvents();
    for (int i = 0; i < nOut; ++i) {
        const int pos = juce::jlimit(0, std::max(0, n - 1), outEv[i].sampleOffset);
        if (outEv[i].noteOn)
            midi.addEvent(juce::MidiMessage::noteOn(1, outEv[i].note, (juce::uint8)outEv[i].velocity), pos);
        else
            midi.addEvent(juce::MidiMessage::noteOff(1, outEv[i].note), pos);
    }
    engine.beginRenderBlock();                   // after the copy, so a note-off sent before rendering is kept

    if (R != nullptr) {
        postFx_.process(L, R, n, audioRt_.postFx, bpm);
    } else {
        const int scratchCap = static_cast<int>(monoScratchR_.size());
        int pos = 0;
        while (pos < n) {
            const int chunk = scratchCap > 0 ? std::min(n - pos, scratchCap) : (n - pos);
            float *tmpR = scratchCap > 0 ? monoScratchR_.data() : (L + pos);
            if (tmpR != L + pos)
                std::memcpy(tmpR, L + pos, static_cast<size_t>(chunk) * sizeof(float));
            postFx_.process(L + pos, tmpR, chunk, audioRt_.postFx, bpm);
            if (tmpR != L + pos) {
                for (int i = 0; i < chunk; ++i)
                    L[pos + i] = 0.5f * (L[pos + i] + tmpR[i]);
            }
            pos += chunk;
        }
    }

    // Read MidiCcMapping::valueForEntry(ccVolume_) instead of raw APVTS so mapped Volume CC works!
    const float vol = MidiCcMapping::valueForEntry(ccVolume_);
    const float gain = vol * vol * 2.0f * ccVolScale_.load(std::memory_order_relaxed) * ccExprScale_;
    for (int i = 0; i < n; ++i) {
        const float g = gainGlide_.next(gain);
        if (isStereoMain) {
            L[i] *= g;
            R[i] *= g;
        } else if (useMonoScratch) {
            L[i] = 0.5f * (L[i] + R[i]) * g;
        } else {
            L[i] *= g;
        }
        if (upL && upR) {
            upL[i] *= g;
            upR[i] *= g;
        }
        if (loL && loR) {
            loL[i] *= g;
            loR[i] *= g;
        }
    }

    const auto limMode = suite::SafetyLimiter::effectiveMode(audioRt_.limiterMode, audioRt_.zeroLatencyMode);
    const bool auxLookahead = (limMode == suite::SafetyLimiter::Mode::Lookahead);
    if (auxLookahead && !prevAuxLookahead_)
        resetAuxDelay();
    prevAuxLookahead_ = auxLookahead;
    if (auxLookahead) {
        const bool hasUp = (upL != nullptr && upR != nullptr);
        const bool hasLo = (loL != nullptr && loR != nullptr);
        if (hasUp || hasLo) {
            constexpr int mask = kAuxDelaySize - 1;
            int pos = auxDelayPos_;
            for (int i = 0; i < n; ++i) {
                const float ul = hasUp ? upL[i] : 0.0f;
                const float ur = hasUp ? upR[i] : 0.0f;
                const float ll = hasLo ? loL[i] : 0.0f;
                const float lr = hasLo ? loR[i] : 0.0f;
                if (hasUp) {
                    upL[i] = auxUpL_[static_cast<size_t>(pos)];
                    upR[i] = auxUpR_[static_cast<size_t>(pos)];
                }
                if (hasLo) {
                    loL[i] = auxLoL_[static_cast<size_t>(pos)];
                    loR[i] = auxLoR_[static_cast<size_t>(pos)];
                }
                auxUpL_[static_cast<size_t>(pos)] = ul;
                auxUpR_[static_cast<size_t>(pos)] = ur;
                auxLoL_[static_cast<size_t>(pos)] = ll;
                auxLoR_[static_cast<size_t>(pos)] = lr;
                pos = (pos + 1) & mask;
            }
            auxDelayPos_ = pos;
        } else {
            resetAuxDelay();
        }
    }
    safetyLimiter_.setMode(limMode);
    safetyLimiter_.setMasterVolumeDb(audioRt_.masterVolumeDb);
    safetyLimiter_.setCeilingDb(audioRt_.limiterCeilingDb);
    safetyLimiter_.process(L, isStereoMain ? R : nullptr, n);

    auto &bridge = suite::StandaloneAudioBridge::instance();
    bridge.mixMetronomeIfEnabled(L, isStereoMain ? R : nullptr, n, preparedRate_);
    const float *tapPtrs[2] = {L, isStereoMain ? R : L};
    bridge.tapAudioBlock(tapPtrs, 2, n);

    voicesNow.store(engine.voicesSounding(), std::memory_order_relaxed);
    seqStepNow.store(engine.seqStep(), std::memory_order_relaxed);
    beatLed.store(engine.clockBeat(), std::memory_order_relaxed);
    bpmNow.store(engine.bpmNow(), std::memory_order_relaxed);
    for (int part = 0; part < NPART; part++)
        lfoNow[part].store(engine.lfoValue(part), std::memory_order_relaxed);

    peakL.store(safetyLimiter_.peakL(), std::memory_order_relaxed);
    peakR.store(safetyLimiter_.peakR(), std::memory_order_relaxed);
    limiterGrDb.store(safetyLimiter_.gainReductionDb(), std::memory_order_relaxed);
    if (safetyLimiter_.clipped())
        clipHold.store(true, std::memory_order_relaxed);

    const double elapsedUs = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
    const double budgetUs = (static_cast<double>(n) / std::max(8000.0, preparedRate_)) * 1.0e6;
    if (budgetUs > 0.0)
        cpuPercent.store(static_cast<float>(std::clamp(elapsedUs * 100.0 / budgetUs, 0.0, 100.0)), std::memory_order_relaxed);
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
    if (auto ext = extendedSettings_.toXml())
        xml->addChildElement(ext.release());
    abSlots_.captureCurrentIntoActive(capturePatchSnapshot());
    if (auto abXml = abSlots_.toXml())
        xml->addChildElement(abXml.release());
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
        const bool prevLock = extendedSettings_.rt.lockMasterSection;
        const float prevMasterDb = extendedSettings_.rt.masterVolumeDb;
        const int prevLimiterMode = extendedSettings_.rt.limiterMode;
        const float prevCeilingDb = extendedSettings_.rt.limiterCeilingDb;
        auto *volParam = apvts.getParameter("volume");
        const float prevVolNorm = volParam != nullptr ? volParam->getValue() : 0.7f;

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
        bool patternsModified = false;
        while (auto *e = xml->getChildByName("PATTERN")) {
            const auto text = e->getAllSubText().toStdString();
            Pattern pt;
            if (ti < NPATTERN && patternParse(text.data(), text.size(), pt)) {
                std::lock_guard<std::mutex> lock(liveMutex_);
                patterns[(size_t)ti] = pt;
                patternsModified = true;
            }
            ti++;
            xml->removeChildElement(e, true);
        }
        if (patternsModified)
            publishPatterns();
        if (auto *ext = xml->getChildByName("OpenAMExtendedSettings")) {
            extendedSettings_.fromXml(ext);
            if (prevLock) {
                extendedSettings_.rt.lockMasterSection = true;
                extendedSettings_.rt.masterVolumeDb = prevMasterDb;
                extendedSettings_.rt.limiterMode = prevLimiterMode;
                extendedSettings_.rt.limiterCeilingDb = prevCeilingDb;
            }
            if (!tuningTable_.isCustomLoaded())
                tuningTable_.resetTo12Tet(extendedSettings_.rt.masterTuneA4Hz, extendedSettings_.rt.masterTuneCents);
            publishRtSettings();
            publishTuningTable();
            xml->removeChildElement(ext, true);
        } else {
            extendedSettings_.rt.unisonModel = 0;
            extendedSettings_.rt.unisonVintage = 1.0f;
            extendedSettings_.rt.unisonBody = 1.0f;
            publishRtSettings();
        }
        if (auto *abEl = xml->getChildByName("OpenAMAbCompare")) {
            abSlots_.fromXml(abEl);
            xml->removeChildElement(abEl, true);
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
        if (prevLock && volParam != nullptr)
            volParam->setValueNotifyingHost(prevVolNorm);
        for (int part = 0; part < NPART; part++) {
            if (!hasPatch[part])
                continue;
            for (int i = 0; i < NPATCH; i++)
                parts[part].p[i] = (int16_t)value(partParam(part, i));
            applyProgram(part, parts[part], false);
        }
        const auto restoredSnap = capturePatchSnapshot();
        undoMgr_.reset(restoredSnap);
        if (!abSlots_.isSlotValid(abSlots_.activeSlot()))
            abSlots_.captureCurrentIntoActive(restoredSnap);
    }

    lastSession.onExternalStateRestored();
}

juce::AudioProcessorEditor *Am08Processor::createEditor() { return new Am08Editor(*this); }

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new Am08Processor(); }
