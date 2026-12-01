/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), AM-08 changes Alan Marcero */
/* AM-08's engine: the Roland JP-08 (the Jupiter-8's voice as the JP-08 plays it) on FAKE5's band-limited oscillators
 * and half-bands. The curves of the knobs and the envelopes, the LFO's delay, the cutoff's range and the VCA's curve
 * are the JP-08's own, from its firmware's tables (decoded in enorrmann/roland-plugout-reveng, MIT).
 *
 *   voice      VCO-1 (sine, triangle, sawtooth, pulse, square, noise; RANGE 64' to 2'; CROSS MOD: VCO-2 into its
 *              frequency), VCO-2 (sine, sawtooth, pulse, each also at LOW FREQ; RANGE in semitones from 64' to 2',
 *              TUNE; SYNC: reset by VCO-1), the VCO modulator (LFO and ENV-1 into the pitch of VCO-1, VCO-2 or both;
 *              PULSE WIDTH by hand, LFO or ENV-1), SOURCE MIX, the HPF, the VCF (four stages, -24 or -12 dB,
 *              self-oscillating; ENV-1 or ENV-2, LFO, KEY FOLLOW), the VCA (LEVEL, the LFO in four steps) and two
 *              ADSRs (ENV-1 with its polarity, key follow on either or both)
 *   part       UPPER and LOWER, each with a patch, its own LFO (sine, triangle, sawtooth, square, random, noise; its
 *              DELAY TIME fading it in), portamento, bend range and assign mode: POLY1 (the voices in turn, release
 *              tails ring on), POLY2 (a key gets its own voice back), SOLO, UNISON
 *   keys       WHOLE (UPPER with every voice), DUAL (both parts on every key), SPLIT (LOWER under the split point,
 *              UPPER from it); in DUAL and SPLIT each part has half the voices, as on the JP-08
 *   ARPEGGIO   up, down, up and down, random over one to four octaves, at the tempo's rate (in SPLIT: the lower keys)
 *   SEQUENCER  the JP-08's 16 patterns: 16 steps on, off or tied, note, velocity, gate time; scale, last step, step
 *              order, off steps as rests or skipped, shuffle
 *   effects    the chorus (JUNO-106 I, II, I+II; CE-1) and the JP-08's delay (each part's LEVEL its send)
 *
 * The engine renders in chunks of 16 samples (the modulation's rate); notes land on the next chunk. All calls from
 * the audio thread. */
#pragma once
#include "Dsp.h"
#include "Fx.h"
#include "Params.h"

namespace am
{
constexpr int MAXV = 24, CH = 16, NKEYS = 32;

class Engine
{
public:
    Engine();
    void prepare(double sampleRate);
    void setPatch(int part, const Program &p);       /* a whole patch at once */
    void setParam(int p, int v);
    int param(int p) const { return P[p]; }

    void noteOn(int note, int velocity);
    void noteOff(int note);
    void bend(float v);                              /* -1..1: the C1 ribbon, the pitch wheel */
    void modWheel(float v);                          /* 0..1: the C2 ribbon, the mod wheel */
    void sustain(bool on);
    void allOff();
    void panic();
    /* the host's transport: playing, its position (quarters), its tempo (followed when HOST SYNC is on) */
    void host(bool playing, double ppq, double bpm);

    void render(float *L, float *R, int n);

    void setPattern(int i, const Pattern &p);
    const Pattern &pattern(int i) const { return pats[i]; }
    int seqStep() const { return P[perfParam(SEQ_PLAY)] ? seqShown : -1; }   /* the step playing (-1: stopped) */

    /* for the editor */
    int voicesSounding() const;
    float lfoValue(int part) const { return parts[part].lfoOut; }
    bool clockBeat() const { return pos - std::floor(pos) < 0.5; }
    float bpmNow() const { return bpmCur; }

private:
    enum { ES_IDLE, ES_ATT, ES_DEC, ES_REL };
    /* what a voice works out once a chunk and glides across it */
    enum { SM_INC1, SM_INC2, SM_G1, SM_G2, SM_U, SM_K, SM_HPF, SM_PWM, SM_LEVEL, NSM };
    struct Voice {
        int part = UPPER, key = -1, note = -1;       /* key: what plays it (a MIDI key, the line), -1 free */
        bool gate = false, used = false;
        float vel = 1.0f;                            /* the velocity's gain */
        float pitch = 60.0f, target = 60.0f, glide = 0.0f;
        float det = 0.0f;                            /* cents: UNISON's spread */
        Osc o1, o2;
        float o2now = 0.0f;                          /* VCO-2's value, for CROSS MOD */
        float env1 = 0.0f, env2 = 0.0f;
        uint8_t st1 = ES_IDLE, st2 = ES_IDLE;
        float hpLow = 0.0f, f[4] = {}, y4 = 0.0f;    /* the HPF's low part, the VCF's four stages, its output */
        HalfBand os1, os2;
        float sm[NSM] = {};
        bool smInit = false;
        float fade = 1.0f;                           /* (taken while it sounds: out quickly, then the new note) */
        int pendNote = -1, pendKey = -1, pendVel = 0;
        bool pendGlide = false;
        float drift = 0.0f, driftTo = 0.0f, own = 0.0f;
        int driftN = 0;
        uint32_t seed = 1, age = 0;
        float level = 0.0f;
    };
    struct Held {
        int16_t key;                                 /* a MIDI key, or the line's */
        int8_t note;
    };
    struct PartState {
        float lfoPh = 0.0f, lfoHeld = 0.0f, lfoOut = 0.0f, lfoFade = 0.0f;   /* the LFO, its DELAY TIME's fade */
        Held held[NKEYS];                            /* its keys held, in order (SOLO and UNISON play the last) */
        int nHeld = 0;
        int rotate = 0;                              /* POLY1's next voice */
        float lastPitch = 60.0f;
        int lastVel = 100;
    };

    int16_t P[NPARAM] = {};
    Voice V[MAXV];
    PartState parts[NPART];
    Pattern pats[NPATTERN];
    float sr = 44100.0f;
    const float *tab = nullptr;
    uint32_t ageN = 0, rnd = 0x9E3779B9u;
    float bendV = 0.0f, modV = 0.0f, bendS = 0.0f, modS = 0.0f;
    bool susOn = false;
    bool hostPlaying = false;
    double hostPpq = 0.0, hostBpm = 120.0;
    float outL[CH] = {}, outR[CH] = {}, partOut[NPART][CH] = {}, dry[CH] = {}, send[CH] = {};
    int gpos = CH;
    /* the keys held (from MIDI), in order, and their velocities */
    int8_t keys[NKEYS];
    int nKeys = 0;
    uint8_t keyVel[128] = {};
    bool holdKeys[128] = {};                         /* (HOLD: keys let go that still sound) */
    /* the clock */
    double pos = 0.0;
    float bpmCur = 120.0f;
    /* the arpeggio */
    long arpStepIdx = -1;
    int8_t arpNotes[NKEYS];
    int arpN = 0, arpI = -1, arpDir = 1, arpVel = 100;
    bool arpRunning = false, arpLatched = false;
    int lineNote = -1;                               /* the arpeggio's or sequencer's note sounding (-1 none) */
    /* the sequencer: its steps in the order they play, the step now, when the next comes, when its gate closes */
    int seqOrder[SEQ_STEPS * 2];
    int seqLen = 0, seqAt = -1, seqShown = -1, seqNote = -1;
    double seqNextAt = 0.0, seqGateOff = -1.0;
    bool seqTied = false;
    Chorus chorus;
    Delay delay;
    float dcL = 0, dcR = 0, dcxL = 0, dcxR = 0, dcK = 0.999f;

    /* the keys: to the parts their key mode gives them (the arpeggio's keys to it) */
    void keyDown(int note, int vel);
    void keyUp(int note);
    int partsOf(int note, int *out) const;           /* the parts a key plays (1 or 2) */
    bool arpOwns(int note) const;                    /* the arpeggio takes this key (it runs; in SPLIT the lower keys) */
    void voiceRange(int part, int &first, int &count) const;   /* the part's share of the voices */
    void partOn(int part, int key, int note, int vel);
    void partOff(int part, int key);
    void monoTo(int part, int note, int vel, bool legato);     /* SOLO and UNISON: the stack to this note (-1: off) */
    void polyOn(int part, int key, int note, int vel);
    int freeVoice(int part, int note);
    /* cont: the voice goes on legato (no new attack); glide: portamento from where the part was */
    void startVoice(Voice &v, int part, int key, int note, int vel, float det, bool cont, bool glide);
    void release(Voice &v);
    void lineOn(int note, int vel);                  /* the arpeggio's or the sequencer's note (to its parts) */
    void lineOff();
    void arpRebuild();
    void arpStep();
    void seqRebuild();
    void seqTick(double x);
    void clockChunk();
    void lfoChunk(int part);
    void chunk();
    void voiceChunk(Voice &v, float *out);
};
} // namespace am
