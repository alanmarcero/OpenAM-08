/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), AM-08 changes Alan Marcero */
/* The engine models the JP-08's Jupiter-8 voice with FAKE5's band-limited oscillators and half-bands.
 *
 * In DUAL and SPLIT, each part gets half the voices, as on the JP-08.
 *
 * The engine renders in chunks of 16 samples (the modulation's rate); notes land on the next chunk. All calls from
 * the audio thread. */
#pragma once
#include "Dsp.h"
#include "AnalogUnison.h"
#include "Fx.h"
#include "Params.h"

namespace am
{
constexpr int MAXV = 24, VOICE_POOL = 192, CH = 16, NKEYS = 128;

class Engine
{
public:
    Engine();
    void prepare(double sampleRate);
    void setPatch(int part, const Program &p);
    void setParam(int p, int v);
    int param(int p) const { return P[p]; }

    void noteOn(int note, int velocity, int channel = 1);
    void noteOff(int note, int channel = 1);
    void bend(float v);                              // -1..1, from the pitch wheel
    void modWheel(float v);                          // 0..1, from the mod wheel
    void sustain(bool on);
    void channelPressure(float v01);
    void polyAftertouch(int note, float v01);
    void mpePitchBend(int channel, float normNeg1To1);
    void mpeSlide(int channel, float v01);
    void mpePressure(int channel, float v01);
    void setMpeConfig(bool enabled, float bendRangeSemitones = 48.0f);
    void setMasterTuneCents(float cents);
    void setTuningCents(const float *cents128);
    void setVintageDriftScale(float scale0To2);
    void setAnalogUnison(int model, float vintage, float body);
    void setStereoVoiceSpread(float spread01);
    void setPolyphonyLimitOverride(int limit);
    void setVoiceStealMode(int mode);
    void setPitchBendRangeOverride(int semitones);
    void setQualityOverride(int osFactor);
    void resetControllers();
    void allOff();
    void panic();
    // HOST SYNC follows the host's position and tempo.
    void host(bool playing, double ppq, double bpm);

    void render(float *L, float *R, int n);
    void renderMulti(float *L, float *R, float *upL, float *upR, float *loL, float *loR, int n);

    struct MidiOutEvent {
        int sampleOffset = 0;
        int note = 0;
        int velocity = 100;
        bool noteOn = false;
    };
    void beginRenderBlock() { midiOutCount = 0; blockRenderPos = 0; }
    int midiOutEventsCount() const { return midiOutCount; }
    const MidiOutEvent *midiOutEvents() const { return midiOutBuf; }

    void setPattern(int i, const Pattern &p);
    const Pattern &pattern(int i) const { return pats[i]; }
    int seqStep() const { return P[perfParam(SEQ_PLAY)] ? seqShown : -1; }

    /* for the editor */
    int voicesSounding() const;
    float lfoValue(int part) const { return parts[part].lfoOut; }
    bool clockBeat() const { return pos - std::floor(pos) < 0.5; }
    float bpmNow() const { return bpmCur; }

private:
    enum { ES_IDLE, ES_ATT, ES_DEC, ES_REL };
    // Per-chunk values that a voice ramps across the chunk.
    enum { SM_INC1, SM_INC2, SM_G1, SM_G2, SM_U, SM_K, SM_COMP, SM_SLOPE, SM_HPF, SM_PWM, SM_LEVEL, SM_PANL, SM_PANR,
           SM_FLTLFO, SM_TREM, SM_OSCLFO, SM_MODW, NSM };
    struct Voice {
        int part = UPPER, key = -1, note = -1;       // key: a MIDI key, K_LINE or K_STACK; -1 when free
        bool gate = false, used = false;
        float vel = 1.0f;
        // Double, like env1: in float, the longest glide stalls short of its note at 192 kHz.
        double pitch = 60.0;
        float target = 60.0f, glide = 0.0f;
        int uniIdx = 0, uniCount = 1;                // position in a UNISON stack (uniCount == 1 otherwise)
        uint32_t groupId = 0;                        // shared by all voices of one poly-unison note
        Osc o1, o2;
        openam_unison::Body body;
        openam_unison::Transition transition;
        float join = 1.0f;
        uint64_t idleSamples = 0;
        // Double: in float, a step under half a float step rounds to zero, and the longest times stall.
        double env1 = 0.0, env2 = 0.0;
        uint8_t st1 = ES_IDLE, st2 = ES_IDLE;
        float hpLow = 0.0f, f[4] = {}, y4 = 0.0f;    // hpLow: the HPF's low-pass state
        float lastWc = -1.0f, lastG = 0.0f, prevG = -1.0f;
        HalfBand os1, os2;
        float sm[NSM] = {};
        bool smInit = false;
        int os = 1;                                  // the oversampling, set at the note's first chunk
        float fade = 1.0f;                           // voice steal: fade out, then start pendNote
        int pendNote = -1, pendKey = -1, pendVel = 0, pendPart = UPPER;
        int pendUniIdx = 0, pendUniCount = 1;
        uint32_t pendGroupId = 0;
        bool pendGlide = false;
        float drift = 0.0f, driftTo = 0.0f, own = 0.0f;
        int driftN = 0;
        uint32_t seed = 1, age = 0;
        float level = 0.0f;
        int midiCh = 1;
        float polyAt = 0.0f;
        float mpeBend = 0.0f;
        float mpeSlide = 0.0f;
        float mpePress = 0.0f;
        float spreadPan = 0.0f;
    };
    struct Held {
        int16_t key;                                 // a MIDI key or K_LINE
        int8_t note;
    };
    struct PartState {
        float lfoPh = 0.0f, lfoHeld = 0.0f, lfoOut = 0.0f, lfoFade = 0.0f;   // lfoFade: the DELAY TIME fade-in
        float noise = 0.0f, noisePrev = 0.0f, noiseFast = 0.0f, lfoLp = 0.0f, rndLp = 0.0f;
        float lfoFastBuf[CH] = {}, lfoSlowBuf[CH] = {}, lfoSinBuf[CH] = {};
        uint32_t nzSeed = 1u, lfoNzSeed = 1u;
        float nzLp = 0.0f, nzLp2 = 0.0f;                                     // shared VCO-1 noise generator state
        // The smoothed knobs (see chunk()). resS -1 makes the next chunk snap them.
        float cutS = 0.0f, resS = -1.0f, envS = 0.0f, hpfS = 0.0f, ampS = 0.0f, mix1S = 0.0f, mix2S = 0.0f;
        float fltLfoS = 0.0f, tremS = 0.0f, slopeS = 0.0f, pol1S = 1.0f;
        Held held[NKEYS];                            // in press order; see monoHeld()
        int nHeld = 0;
        float lastPitch = -1.0f;
        float nextPitch = -1.0f;
        int lastVel = 100;
    };

    int16_t P[NPARAM] = {};
    Voice V[VOICE_POOL];
    PartState parts[NPART];
    Pattern pats[NPATTERN];
    float sr = 44100.0f;
    const float *tab = nullptr;
    uint32_t ageN = 0, groupSeq = 0, rnd = 0x9E3779B9u;
    float bendV = 0.0f, modV = 0.0f, bendS = 0.0f, modS = 0.0f;
    bool susOn = false;
    bool hostPlaying = false;
    double hostPpq = 0.0, hostBpm = 120.0;
    float outL[CH] = {}, outR[CH] = {}, partOutL[NPART][CH] = {}, partOutR[NPART][CH] = {};
    float partNoise[NPART][CH * 4] = {};
    int partNoiseOs[NPART] = {4, 4};
    float dryL[CH] = {}, dryR[CH] = {}, send[CH] = {};
    int gpos = CH;
    // The held MIDI keys, in press order.
    int8_t keys[NKEYS];
    int nKeys = 0;
    uint8_t keyVel[128] = {};
    bool holdKeys[128] = {};                         // released keys that HOLD or the pedal still holds
    /* the clock */
    double pos = 0.0;
    float bpmCur = 120.0f;
    long arpStepIdx = -1;
    double arpGateOff = 0.0;
    int8_t arpNotes[NKEYS];
    int arpN = 0, arpI = -1, arpDir = 1, arpVel = 100;
    bool arpRunning = false, arpLatched = false;
    int lineNote = -1;                               // the sounding arpeggiator or sequencer note, or -1
    // seqNextAt and seqGateOff count in steps.
    int seqOrder[SEQ_STEPS * 2];
    int seqLen = 0, seqAt = -1, seqShown = -1, seqNote = -1;
    double seqNextAt = 0.0, seqGateOff = -1.0;
    bool seqTied = false;
    Chorus chorus;
    Delay delay;
    float sendLv[NPART] = {-1.0f, -1.0f};            // each part's smoothed DELAY LEVEL, -1 before the first chunk
    float dcL = 0, dcR = 0, dcxL = 0, dcxR = 0, dcK = 0.999f;
    float chPressureV = 0.0f;
    bool mpeOn = false;
    float mpeBendSemi = 48.0f;
    float mpeChBend[16] = {};
    float mpeChSlide[16] = {};
    float mpeChPress[16] = {};
    int curNoteCh = 1;
    float masterTuneCents = 0.0f;
    float tuningCents[128] = {};
    openam_unison::Settings unison;
    double analogTime = 0.0;
    float vintageDriftScale = 1.0f;
    float stereoVoiceSpread = 0.0f;
    int polyLimitOverride = 0;
    int voiceStealMode = 0;
    int bendRangeOverride = 0;
    int qualityOverride = 0;
    MidiOutEvent midiOutBuf[64] = {};
    int midiOutCount = 0;
    int blockRenderPos = 0;
    void pushMidiOut(int note, int vel, bool on);

    void keyDown(int note, int vel);
    void keyUp(int note);
    int partsOf(int note, int *out) const;           // returns the part count, 1 or 2
    bool arpOwns(int note) const;                    // in SPLIT, only the keys below the split point
    void voiceRange(int part, int &first, int &count) const;
    void poolRange(int part, int &first, int &count) const;
    void partOn(int part, int key, int note, int vel);
    void partOff(int part, int key);
    const Held *monoHeld(int part) const;            // the held key that SOLO plays; null when none
    void monoTo(int part, int note, int vel, bool legato);     // SOLO and single-key UNISON: the stack to note; -1 releases it
    void polyOn(int part, int key, int note, int vel);
    void polyUnisonOn(int part, int key, int note, int vel);
    int freeVoice(int part, int note);
    // cont: legato, with no new attack.
    void assignRoles(int part, int note, int count, int first, const int *indices, bool legato, int (&roles)[MAXV]);
    void startVoice(Voice &v, int part, int key, int note, int vel, int uniIdx, int uniCount, uint32_t groupId, bool cont, bool glide);
    void release(Voice &v);
    void lineOn(int note, int vel);                  // the arpeggiator or sequencer note
    void lineOff();
    void arpRebuild();
    void arpStep();
    void seqRebuild();
    void seqTick(double x);
    void clockChunk();
    void lfoChunk(int part);
    bool partSilent(int part) const;                 // no voice of the part sounds
    void chunk();
    void voiceChunk(Voice &v, float *outL, float *outR);
};
} // namespace am
