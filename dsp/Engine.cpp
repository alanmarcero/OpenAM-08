/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), AM-08 changes Alan Marcero */
#include "Engine.h"
#include <algorithm>
#include <vector>

namespace am
{
/* ------------------------------------------------------------------ tables --- */
const float *blepTables()
{
    /* A Kaiser-windowed sinc (cutoff 0.9 of Nyquist, beta 8) over 16 samples, integrated once (the
     * band-limited step) and its residual once more (the ramp's), 1024 points a sample. Made once, shared */
    static const std::vector<float> t = [] {
        constexpr size_t H = BL_H, OS = BL_OS, N = BL_N, SPAN = 2 * H * OS;
        const double fc = 0.9, beta = 8.0, pi = 3.14159265358979323846;
        auto i0 = [](double x) {
            double s = 1, term = 1;
            for (int k = 1; k < 60; k++) {
                term *= (x / (2 * k)) * (x / (2 * k));
                s += term;
            }
            return s;
        };
        const auto at = [=](size_t i) { return -(double)H + (double)i / (double)OS; };
        std::vector<double> h(N), B(N), R(N);
        for (size_t i = 0; i < N; i++) {
            const double x = at(i), r = x / (double)H;
            const double w = std::fabs(r) <= 1 ? i0(beta * std::sqrt(1 - r * r)) / i0(beta) : 0;
            const double sc = std::fabs(x) < 1e-12 ? 1.0 : std::sin(pi * fc * x) / (pi * fc * x);
            h[i] = fc * sc * w;
        }
        double acc = 0;
        B[0] = 0;
        for (size_t i = 1; i < N; i++)
            B[i] = (acc += 0.5 * (h[i - 1] + h[i]) / (double)OS);
        const double total = B[SPAN];
        for (size_t i = 0; i < N; i++)
            B[i] /= total;
        acc = 0;
        R[0] = 0;
        for (size_t i = 1; i < N; i++) {
            const double x0 = at(i - 1), x1 = at(i);
            double e0 = B[i - 1] - (x0 >= 0 ? 1.0 : 0.0);
            const double e1 = B[i] - (x1 >= 0 ? 1.0 : 0.0);
            if (x0 < 0 && x1 >= 0)
                e0 = B[i - 1];
            R[i] = (acc += 0.5 * (e0 + e1) / (double)OS);
        }
        const double drift = R[SPAN];
        std::vector<float> out(2 * N);
        for (size_t i = 0; i < N; i++) {
            out[i] = (float)B[i];
            out[N + i] = (float)(R[i] - drift * std::min(1.0, (double)i / (double)SPAN));
        }
        out[N - 1] = 1.0f;
        out[2 * N - 1] = 0.0f;
        return out;
    }();
    return t.data();
}

namespace
{
// The JP-08's curves, from measured tables (Emil Norrmann, MIT, bq_jp08_tables.h).
// Times are time constants in seconds.
// ATTACK stops growing at 1.31 s from about 192, the JP-08's attack floor (0 -> ~4 ms t10-90).
const float T_ATTACK[33] = {0.0018f, 0.0022f, 0.0028f, 0.0036f, 0.0050739f, 0.0078269f, 0.011781f,
                          0.017348f, 0.025042f, 0.035497f, 0.049481f, 0.067905f, 0.091833f, 0.12248f, 0.16119f,
                          0.20941f, 0.26866f, 0.3404f, 0.42598f, 0.52653f, 0.64275f, 0.77487f, 0.92246f, 1.0844f,
                          1.2589f, 1.314f, 1.314f, 1.314f, 1.314f, 1.314f, 1.314f, 1.314f, 1.314f};
const float T_DECAY[33] = {0.0022562f, 0.004256f, 0.0072298f, 0.011672f, 0.018071f, 0.027017f, 0.039214f, 0.05549f,
                         0.076815f, 0.10432f, 0.13931f, 0.18331f, 0.23809f, 0.30569f, 0.38852f, 0.48938f, 0.61163f,
                         0.75923f, 0.93702f, 1.1509f, 1.408f, 1.7177f, 2.0917f, 2.5451f, 3.0985f, 3.7795f, 4.6271f,
                         5.698f, 7.0777f, 8.9017f, 11.399f, 14.99f, 19.684f};
const float T_RELEASE[33] = {0.0022562f, 0.0045142f, 0.0080827f, 0.013682f, 0.022115f, 0.034391f, 0.051751f,
                           0.075701f, 0.10804f, 0.1509f, 0.20676f, 0.27851f, 0.36945f, 0.48337f, 0.62455f, 0.7978f,
                           1.0085f, 1.2628f, 1.5672f, 1.9292f, 2.3569f, 2.8593f, 3.446f, 4.1278f, 4.9163f, 5.8238f,
                           6.8641f, 8.0516f, 9.4023f, 10.933f, 12.662f, 14.608f, 16.505f};
const float T_PORTA[33] = {0.00014635f, 0.0023317f, 0.0048213f, 0.0076394f, 0.010814f, 0.014376f, 0.018363f,
                         0.022817f, 0.027785f, 0.033323f, 0.039492f, 0.046366f, 0.054025f, 0.062565f, 0.072092f,
                         0.082732f, 0.094626f, 0.10794f, 0.12286f, 0.13961f, 0.15844f, 0.17964f, 0.20356f, 0.2306f,
                         0.26121f, 0.29594f, 0.33542f, 0.38039f, 0.43173f, 0.49047f, 0.55781f, 0.6352f, 0.71249f};
const float T_LFO_DELAY[33] = {0.00084609f, 0.010579f, 0.020045f, 0.029521f, 0.03929f, 0.049636f, 0.060842f,
                             0.073189f, 0.086961f, 0.10244f, 0.11991f, 0.13966f, 0.16196f, 0.1871f, 0.21536f,
                             0.24704f, 0.2824f, 0.32171f, 0.3653f, 0.41342f, 0.46638f, 0.52444f, 0.58781f, 0.65693f,
                             0.73202f, 0.81323f, 0.90107f, 0.99563f, 1.0973f, 1.2066f, 1.3232f, 1.4476f, 1.5636f};
const float T_HPF_HZ[33] = {1.1288f, 11.37f, 28.107f, 50.248f, 77.846f, 110.96f, 149.68f, 194.09f, 244.29f, 300.42f,
                          362.6f, 431.01f, 505.82f, 587.22f, 675.44f, 770.73f, 873.36f, 983.64f, 1101.9f, 1228.6f,
                          1364.0f, 1508.7f, 1663.2f, 1828.1f, 2004.1f, 2191.8f, 2392.2f, 2606.2f, 2835.0f, 3079.6f,
                          3341.7f, 3622.9f, 3886.2f};
const float T_LFO_HZ[33] = {0.043739f, 0.043743f, 0.043834f, 0.044365f, 0.046127f, 0.050482f, 0.059487f, 0.076002f,
                          0.10379f, 0.14761f, 0.21333f, 0.30797f, 0.43983f, 0.61855f, 0.85519f, 1.1623f, 1.5541f,
                          2.0462f, 2.6563f, 3.4035f, 4.3091f, 5.396f, 6.6894f, 8.2162f, 10.006f, 12.089f, 14.501f,
                          17.276f, 20.453f, 24.072f, 28.178f, 32.814f, 37.345f};
// ENV MOD in octaves of cutoff at a full envelope.
const float T_ENV_OCT[33] = {0.0f, 0.16637f, 0.3357f, 0.50797f, 0.68319f, 0.86136f, 1.0425f, 1.2265f, 1.4136f, 1.6035f,
                           1.7964f, 1.9923f, 2.1911f, 2.3929f, 2.5976f, 2.8053f, 3.0159f, 3.2294f, 3.4459f, 3.6654f,
                           3.8878f, 4.1131f, 4.3415f, 4.5727f, 4.8069f, 5.0441f, 5.2842f, 5.5272f, 5.7732f, 6.0222f,
                           6.274f, 6.5289f, 6.5491f};
// Polynomials in v / 255, lowest power first. CUTOFF_POLY gives 0..1; the pitch and LFO_FILTER curves give octaves.
const float CUTOFF_POLY[6] = {7.77359e-08f, 0.224686f, 2.24473f, -1.35083f, -0.118542f, -3.79091e-05f};
const float MIX_POLY[6] = {0.000771018f, 1.76463f, -0.549049f, -0.715777f, 0.911949f, -0.408548f};
const float LFO_PITCH_POLY[6] = {-7.13467e-05f, 0.258873f, 0.265047f, 0.338105f, -0.0615137f, 0.199475f};
const float ENV_PITCH_POLY[6] = {-0.00137948f, 2.89013f, 0.410015f, 0.274752f, -0.272766f, 0.0994411f};
const float LFO_FILTER_POLY[6] = {0.00489649f, 0.976069f, 2.57881f, -4.44708f, 5.62441f, -2.5011f};
const float AMP_LFO_DEPTH[NAMPLFO] = {0.0f, 0.11f, 0.21f, 0.985f};

template <const float (&K)[33], bool Log> inline float knotsLut(int v)
{
    static const std::vector<float> lut = [] {
        std::vector<float> out(256);
        for (int val = 0; val < 256; val++) {
            const int i = std::min(val / 8, 31), x0 = i * 8, x1 = i == 31 ? 255 : x0 + 8;
            const float f = (float)(val - x0) / (float)(x1 - x0);
            if (!Log || K[i] <= 0.0f)
                out[(size_t)val] = K[i] + f * (K[i + 1] - K[i]);
            else
                out[(size_t)val] = K[i] * std::pow(K[i + 1] / K[i], f);
        }
        return out;
    }();
    return lut[(size_t)std::clamp(v, 0, 255)];
}
inline float poly(const float *c, int v)
{
    const float x = (float)v * (1.0f / 255.0f);
    return ((((c[5] * x + c[4]) * x + c[3]) * x + c[2]) * x + c[1]) * x + c[0];
}

// log2(Hz) of the JP-08's cutoff over octave units -3..11, in 1/16 steps.
// Floor 20 Hz and open-filter blend to 26 kHz above u = 10 match JP-08 hardware across CC 74 = 0..127.
constexpr int CUT_N = 16 * 15 + 2;
const float *cutoffTable()
{
    static const std::vector<float> t = [] {
        std::vector<float> out(CUT_N);
        for (int i = 0; i < CUT_N; i++) {
            const double u = std::min(-3.0 + i / 16.0, 11.0);
            const double tw = std::tan(std::exp(0.6931472 * u - 3.292449) * 0.007836163);
            const double hzAtan = 44100.0 / 3.14159265358979 * std::atan(2.0 * tw / (1.0 - tw));
            const double openBlend = std::clamp((u - 10.0) / 0.8, 0.0, 1.0);
            const double hz = std::max(20.0, hzAtan + openBlend * openBlend * (26000.0 - hzAtan));
            out[(size_t)i] = (float)std::log2(hz);
        }
        return out;
    }();
    return t.data();
}

enum { K_LINE = 1000, K_STACK = 2000 };      // the arpeggiator or sequencer key; the SOLO and UNISON key
constexpr float VOICE_GAIN = 0.8333333f, DRIVE = 0.30f, RES_MAX = 4.038f, FB_KT = 0.14f, FB_KW = 0.13f;
constexpr float SQRT2 = 1.41421356f;
// Hardware-measured JP-08 VCO-1 noise color by OSC1 RANGE (64' white -> 8' pink -> 2' red), note-independent.
struct NoiseSpec {
    float f1, g1, f2, g2;
};
constexpr NoiseSpec NOISE_SPEC[NRANGE] = {
    { 15.0f,  0.000f, 7186.2f, 0.752f},
    { 77.3f,  2.453f, 5992.0f, 0.647f},
    { 77.7f,  5.649f, 5578.6f, 0.474f},
    {130.0f,  5.913f, 5541.8f, 0.268f},
    {108.5f,  8.411f, 2584.8f, 0.162f},
    { 93.8f, 11.643f,  300.0f, 0.061f},
};
// Hardware-measured 16-step JP-08 delay wet send (includes Chorus's 0.8x dry scaling).
constexpr float DELAY_SEND[16] = {
    0.0f,    0.0257f, 0.0360f, 0.0496f, 0.0675f, 0.0904f, 0.1192f, 0.1548f,
    0.1981f, 0.2496f, 0.3098f, 0.3787f, 0.4560f, 0.5407f, 0.6315f, 0.7265f,
};
const float ARP_STEPS_PER_BEAT[NARPRATE] = {1, 2, 3, 4, 6, 8};
const float SEQ_STEPS_PER_BEAT[NSEQSCALE] = {8, 4, 3, 6};

inline double coefOf(double sec, double rate) { return 1.0 - std::exp(-1.0 / (std::max(sec, 1e-5) * rate)); }

float uniNorm(int idx, int count)
{
    if (count <= 1)
        return 0.0f;
    return 2.0f * (float)idx / (float)(count - 1) - 1.0f;
}

// Alternates L/R symmetrically around the center so pitch detune is not tilted to one side.
float uniPan(int idx, int count)
{
    if (count <= 1)
        return 0.0f;
    const int mirror = idx < count / 2 ? idx : count - 1 - idx;
    return uniNorm(idx, count) * ((mirror & 1) ? -1.0f : 1.0f);
}

// Unity per voice up to 4-voice mono unison (matching JP-08 hardware), then 1/sqrt(N) above 4.
float uniGain(int count, bool poly)
{
    if (count <= 1)
        return 1.0f;
    return minf(1.0f, (poly ? SQRT2 : 2.0f) / std::sqrt((float)count));
}
} // namespace

/* ------------------------------------------------------------------- setup --- */
Engine::Engine()
{
    for (int i = 0; i < NPARAM; i++)
        P[i] = (int16_t)paramDef(i).def;
    tab = blepTables();
    cutoffTable();
    uint32_t s = 0x51F15EEDu;
    for (int i = 0; i < VOICE_POOL; i++) {
        V[i].seed = 0x1234567u + 7919u * (uint32_t)i;
        V[i].own = rndF(s) * 1.0f;                  // each voice's fixed detune, -1..1 cent
        V[i].o1.ph = 0.5f + 0.5f * rndF(s);
        V[i].o2.ph = 0.5f + 0.5f * rndF(s);
    }
    for (int p = 0; p < NPART; p++)
        parts[p].nzSeed = 0x1234567u + 7919u * (uint32_t)p;
    parts[UPPER].lfoNzSeed = 0x6C666F31u;
    parts[LOWER].lfoNzSeed = 0x6C666F31u + 7919u;
    for (int i = 0; i < NPATTERN; i++)
        patternInit(pats[i]);
    seqRebuild();
}

void Engine::prepare(double sampleRate)
{
    analogTime = 0.0;
    sr = sampleRate > 1.0 ? (float)sampleRate : 44100.0f;
    for (auto &v : V) {
        const uint32_t s = v.seed;
        const float own = v.own, p1 = v.o1.ph, p2 = v.o2.ph;
        v = Voice();
        v.seed = s;
        v.own = own;
        v.o1.ph = p1;
        v.o2.ph = p2;
    }
    nKeys = 0;
    std::memset(keyVel, 0, sizeof keyVel);
    std::fill(holdKeys, holdKeys + 128, false);
    for (auto &ps : parts) {
        ps.lfoPh = ps.lfoHeld = ps.lfoOut = ps.lfoFade = ps.noise = 0.0f;
        ps.noisePrev = ps.noiseFast = ps.lfoLp = ps.rndLp = 0.0f;
        std::memset(ps.lfoFastBuf, 0, sizeof ps.lfoFastBuf);
        std::memset(ps.lfoSlowBuf, 0, sizeof ps.lfoSlowBuf);
        std::memset(ps.lfoSinBuf, 0, sizeof ps.lfoSinBuf);
        ps.nzLp = ps.nzLp2 = 0.0f;
        ps.resS = -1.0f;
        ps.nHeld = 0;
        ps.lastPitch = ps.nextPitch = -1.0f;
    }
    arpN = 0;
    arpI = -1;
    arpDir = 1;
    arpStepIdx = -1;
    arpRunning = arpLatched = false;
    lineNote = seqNote = -1;
    seqAt = seqShown = -1;
    seqTied = false;
    seqGateOff = -1.0;
    seqNextAt = -1e9;
    pos = 0.0;
    susOn = false;
    bendS = bendV = modS = modV = chPressureV = 0.0f;
    std::memset(mpeChBend, 0, sizeof mpeChBend);
    std::memset(mpeChSlide, 0, sizeof mpeChSlide);
    std::memset(mpeChPress, 0, sizeof mpeChPress);
    std::memset(outL, 0, sizeof outL);
    std::memset(outR, 0, sizeof outR);
    std::memset(partOutL, 0, sizeof partOutL);
    std::memset(partOutR, 0, sizeof partOutR);
    chorus.prepare(sr);
    delay.prepare(sr);
    dcK = std::exp(-2.0f * PI * 8.0f / sr);
    dcL = dcR = dcxL = dcxR = 0.0f;
    gpos = CH;
    midiOutCount = 0;
    blockRenderPos = 0;
}

void Engine::setPatch(int part, const Program &p)
{
    const bool assign = p.p[ASSIGN] != P[partParam(part, ASSIGN)];
    for (int i = 0; i < NPATCH; i++)
        P[partParam(part, i)] = (int16_t)clampf((float)p.p[i], (float)PATCH_PARAMS[i].lo, (float)PATCH_PARAMS[i].hi);
    if (partSilent(part)) {
        parts[part].resS = -1.0f;                    // the part is silent, so the next chunk snaps the smoothed knobs
        parts[part].lastPitch = parts[part].nextPitch = -1.0f;
        int first, count;
        poolRange(part, first, count);
        for (int i = first; i < first + count; i++)
            V[i].used = false;
    }
    if (assign)
        allOff();
}

void Engine::setParam(int p, int v)
{
    if (p < 0 || p >= NPARAM)
        return;
    const int old = P[p];
    P[p] = (int16_t)clampf((float)v, (float)paramDef(p).lo, (float)paramDef(p).hi);
    if (P[p] == old)
        return;
    if (p < NPARTPATCH && partSilent(p / NPATCH))
        parts[p / NPATCH].resS = -1.0f;              // the part is silent, so a smoothed knob snaps instead of gliding
    // These parameters change where keys go: release every key so none sticks.
    const int q = p - NPARTPATCH;
    if (p == partParam(UPPER, ASSIGN) || p == partParam(LOWER, ASSIGN) || q == KEY_MODE || q == SPLIT_POINT ||
        q == VOICES || q == ARP || q == SEQ_PLAY || q == UNISON_POLY)
        allOff();
    if (q == UNISON_VOICES && !P[perfParam(UNISON_POLY)]) {
        for (int part = 0; part < NPART; part++)
            if (P[partParam(part, ASSIGN)] == AS_UNISON && parts[part].nHeld > 0)
                monoTo(part, parts[part].held[parts[part].nHeld - 1].note, parts[part].lastVel, true);
    }
    switch (q) {
    case SEQ_PLAY:
        seqRebuild();
        seqAt = seqShown = -1;
        seqGateOff = -1.0;
        seqNextAt = -1e9;
        if (P[p] && !(P[perfParam(HOST_SYNC)] && hostPlaying))
            pos = 0.0;
        break;
    case SEQ_PATTERN:
    case SEQ_ORDER:
    case SEQ_OFF_STEP: seqRebuild(); break;
    case HOLD:
        if (!P[p] && !susOn)
            sustain(false);
        break;
    default: break;
    }
}

void Engine::setPattern(int i, const Pattern &p)
{
    if (i < 0 || i >= NPATTERN)
        return;
    pats[i] = p;
    if (i == P[perfParam(SEQ_PATTERN)])
        seqRebuild();
}

/* ------------------------------------------------------------------- notes --- */
void Engine::noteOn(int note, int velocity, int channel)
{
    curNoteCh = std::clamp(channel, 1, 16);
    keyDown(std::clamp(note, 0, 127), std::clamp(velocity, 1, 127));
}
void Engine::noteOff(int note, int /*channel*/) { keyUp(std::clamp(note, 0, 127)); }

void Engine::channelPressure(float v01) { chPressureV = clampf(v01, 0.0f, 1.0f); }
void Engine::polyAftertouch(int note, float v01)
{
    const float v = clampf(v01, 0.0f, 1.0f);
    for (auto &voice : V)
        if (voice.note == note)
            voice.polyAt = v;
}
void Engine::mpePitchBend(int channel, float normNeg1To1)
{
    const int idx = std::clamp(channel, 1, 16) - 1;
    const float b = clampf(normNeg1To1, -1.0f, 1.0f);
    mpeChBend[idx] = b;
    for (auto &voice : V)
        if (voice.midiCh == idx + 1)
            voice.mpeBend = b;
}
void Engine::mpeSlide(int channel, float v01)
{
    const int idx = std::clamp(channel, 1, 16) - 1;
    const float s = clampf(v01, 0.0f, 1.0f);
    mpeChSlide[idx] = s;
    for (auto &voice : V)
        if (voice.midiCh == idx + 1)
            voice.mpeSlide = s;
}
void Engine::mpePressure(int channel, float v01)
{
    const int idx = std::clamp(channel, 1, 16) - 1;
    const float p = clampf(v01, 0.0f, 1.0f);
    mpeChPress[idx] = p;
    for (auto &voice : V)
        if (voice.midiCh == idx + 1)
            voice.mpePress = p;
}
void Engine::setMpeConfig(bool enabled, float bendRangeSemitones)
{
    mpeOn = enabled;
    mpeBendSemi = clampf(bendRangeSemitones, 1.0f, 96.0f);
}
void Engine::setMasterTuneCents(float cents) { masterTuneCents = clampf(cents, -1200.0f, 1200.0f); }
void Engine::setTuningCents(const float *cents128)
{
    if (!cents128) {
        std::memset(tuningCents, 0, sizeof tuningCents);
        return;
    }
    std::memcpy(tuningCents, cents128, sizeof tuningCents);
}
void Engine::setVintageDriftScale(float scale0To2) { vintageDriftScale = clampf(scale0To2, 0.0f, 2.5f); }
void Engine::setStereoVoiceSpread(float spread01) { stereoVoiceSpread = clampf(spread01, 0.0f, 1.0f); }
void Engine::setPolyphonyLimitOverride(int limit) { polyLimitOverride = std::clamp(limit, 0, MAXV); }
void Engine::setVoiceStealMode(int mode) { voiceStealMode = std::clamp(mode, 0, 3); }
void Engine::setPitchBendRangeOverride(int semitones) { bendRangeOverride = std::clamp(semitones, 0, 48); }
void Engine::setQualityOverride(int osFactor)
{
    qualityOverride = osFactor <= 0 ? 0 : osFactor == 1 ? 1 : osFactor == 2 ? 2 : 4;
}
void Engine::resetControllers()
{
    bendV = bendS = 0.0f;
    modV = modS = 0.0f;
    chPressureV = 0.0f;
    std::memset(mpeChBend, 0, sizeof mpeChBend);
    std::memset(mpeChSlide, 0, sizeof mpeChSlide);
    std::memset(mpeChPress, 0, sizeof mpeChPress);
    for (auto &v : V)
        v.polyAt = v.mpeBend = v.mpeSlide = v.mpePress = 0.0f;
    sustain(false);
}
void Engine::pushMidiOut(int note, int vel, bool on)
{
    if (note < 0 || note > 127 || midiOutCount >= 64)
        return;
    midiOutBuf[midiOutCount++] = {blockRenderPos, note, std::clamp(vel, 1, 127), on};
}

int Engine::partsOf(int note, int *out) const
{
    switch (P[perfParam(KEY_MODE)]) {
    case KM_DUAL:
        out[0] = UPPER;
        out[1] = LOWER;
        return 2;
    case KM_SPLIT: out[0] = note < P[perfParam(SPLIT_POINT)] ? LOWER : UPPER; return 1;
    default: out[0] = UPPER; return 1;
    }
}

bool Engine::arpOwns(int note) const
{
    if (P[perfParam(ARP)] == ARP_OFF || P[perfParam(SEQ_PLAY)])
        return false;
    return P[perfParam(KEY_MODE)] != KM_SPLIT || note < P[perfParam(SPLIT_POINT)];
}

void Engine::voiceRange(int part, int &first, int &count) const
{
    const int n = polyLimitOverride > 0 ? polyLimitOverride : POLY_VOICES[P[perfParam(VOICES)]];
    if (P[perfParam(KEY_MODE)] == KM_WHOLE) {
        first = 0;
        count = part == UPPER ? n : 0;
        return;
    }
    first = part == UPPER ? 0 : VOICE_POOL / 2;
    count = std::max(1, n / 2);
}

void Engine::poolRange(int part, int &first, int &count) const
{
    if (P[perfParam(KEY_MODE)] == KM_WHOLE) {
        first = 0;
        count = part == UPPER ? VOICE_POOL : 0;
        return;
    }
    first = part == UPPER ? 0 : VOICE_POOL / 2;
    count = VOICE_POOL / 2;
}

void Engine::keyDown(int note, int vel)
{
    for (int i = 0; i < nKeys; i++)
        if (keys[i] == note)
            return;
    const bool arpHeld = std::any_of(keys, keys + nKeys, [this](int k) { return arpOwns(k); });
    if (nKeys < NKEYS)
        keys[nKeys++] = (int8_t)note;
    keyVel[note] = (uint8_t)vel;
    holdKeys[note] = false;
    if (arpOwns(note)) {
        if (arpLatched && !arpHeld) {            // a new chord replaces the notes that HOLD keeps
            arpLatched = arpRunning = false;
            arpN = 0;
        }
        arpRebuild();
        arpVel = vel;
        if (!arpRunning && arpN > 0) {
            arpRunning = true;
            arpI = -1;
            const bool followHost = P[perfParam(HOST_SYNC)] && hostPlaying;
            if (!followHost)
                pos = 0.0;
            const double start = followHost ? hostPpq + blockRenderPos * hostBpm / (60.0 * sr) : 0.0;
            const double step = start * ARP_STEPS_PER_BEAT[P[perfParam(ARP_RATE)]];
            arpStepIdx = (long)std::floor(step);
            arpGateOff = step + 0.5;
            arpStep();
        }
        return;
    }
    int ps[2];
    for (int k = 0, n = partsOf(note, ps); k < n; k++)
        partOn(ps[k], note, note, vel);
}

void Engine::keyUp(int note)
{
    const int at = (int)(std::find(keys, keys + nKeys, (int8_t)note) - keys);
    if (at == nKeys)
        return;
    for (int i = at; i < nKeys - 1; i++)
        keys[i] = keys[i + 1];
    nKeys--;
    const bool held = P[perfParam(HOLD)] || susOn;
    if (arpOwns(note)) {
        if (held) {
            arpLatched = true;                   // HOLD: the notes continue after key-up
            return;
        }
        arpRebuild();
        if (arpN == 0) {
            arpRunning = false;
            lineOff();
        }
        return;
    }
    if (held) {
        holdKeys[note] = true;
        return;
    }
    int ps[2];
    for (int k = 0, n = partsOf(note, ps); k < n; k++)
        partOff(ps[k], note);
}

void Engine::partOn(int part, int key, int note, int vel)
{
    PartState &ps = parts[part];
    if (ps.nHeld == 0)
        ps.lfoFade = 0.0f;                       // the first key restarts the DELAY TIME fade
    Held *end = std::remove_if(ps.held, ps.held + ps.nHeld, [key](const Held &h) { return h.key == key; });
    ps.nHeld = (int)(end - ps.held);
    const bool legato = ps.nHeld > 0;
    if (ps.nHeld < NKEYS)
        ps.held[ps.nHeld++] = {(int16_t)key, (int8_t)note};
    ps.lastVel = vel;
    const int assign = P[partParam(part, ASSIGN)];
    if (assign == AS_SOLO) {
        if (monoHeld(part)->key == key)
            monoTo(part, note, vel, legato);
        return;
    }
    if (assign == AS_UNISON && !P[perfParam(UNISON_POLY)]) {
        if (!legato) {
            monoTo(part, note, vel, false);
            return;
        }
        // Hardware-measured JP-08 UNISON dynamically splits the unison voice pool across held keys.
        int first, poolCount;
        poolRange(part, first, poolCount);
        if (poolCount == 0)
            return;
        const int n = std::min(poolCount, (int)P[perfParam(UNISON_VOICES)]);
        const int want = std::max(1, n / std::min(ps.nHeld, n));
        int chosen[MAXV];
        bool taken[MAXV] = {};
        int nChosen = 0;
        for (int i = first; nChosen < want && i < first + n; i++) {
            if (!V[i].gate && V[i].used && V[i].note == note && !taken[i - first]) {
                taken[i - first] = true;
                chosen[nChosen++] = i;
            }
        }
        for (int i = first; nChosen < want && i < first + n; i++) {
            if (!V[i].gate && V[i].st2 == ES_IDLE && !taken[i - first]) {
                taken[i - first] = true;
                chosen[nChosen++] = i;
            }
        }
        while (nChosen < want) {
            int best = -1;
            for (int i = first; i < first + n; i++) {
                if (V[i].gate || taken[i - first])
                    continue;
                if (best < 0 || V[i].age < V[best].age)
                    best = i;
            }
            if (best < 0)
                break;
            taken[best - first] = true;
            chosen[nChosen++] = best;
        }
        while (nChosen < want) {
            int best = -1, bestCount = 0;
            for (int i = first; i < first + n; i++) {
                if (!V[i].gate || taken[i - first])
                    continue;
                int owned = 0;
                for (int j = first; j < first + n; j++)
                    if (V[j].gate && !taken[j - first] && V[j].key == V[i].key)
                        owned++;
                if (best < 0 || owned > bestCount) {
                    best = i;
                    bestCount = owned;
                    continue;
                }
                if (owned == bestCount && (owned > 1 ? i > best : V[i].age < V[best].age))
                    best = i;
            }
            if (best < 0)
                break;
            taken[best - first] = true;
            chosen[nChosen++] = best;
        }
        if (nChosen == 0)
            return;
        int roles[MAXV];
        assignRoles(part, note, nChosen, 0, chosen, false, roles);
        const bool porta = P[partParam(part, PORTA_SW)] != 0;
        for (int j = 0; j < nChosen; j++)
            startVoice(V[chosen[j]], part, key, note, vel, roles[j], nChosen, 0, false, porta);
        // Re-index unison slots on surviving held keys so split chords stay centered and in tune.
        for (int i = first; i < first + n; i++) {
            if (!V[i].gate || V[i].key == key)
                continue;
            int ord = 0, cnt = 0;
            for (int j = first; j < first + n; j++) {
                if (!V[j].gate || V[j].key != V[i].key)
                    continue;
                if (j < i)
                    ord++;
                cnt++;
            }
            V[i].uniIdx = ord;
            V[i].uniCount = cnt;
        }
        ps.lastPitch = (float)note;
        ps.nextPitch = -1.0f;
        return;
    }
    if (assign == AS_UNISON) {
        polyUnisonOn(part, key, note, vel);
        return;
    }
    polyOn(part, key, note, vel);
}

void Engine::partOff(int part, int key)
{
    PartState &ps = parts[part];
    const Held *sounding = monoHeld(part);
    const bool wasSounding = sounding && sounding->key == key;
    Held *end = std::remove_if(ps.held, ps.held + ps.nHeld, [key](const Held &h) { return h.key == key; });
    ps.nHeld = (int)(end - ps.held);
    const int assign = P[partParam(part, ASSIGN)];
    if (assign == AS_SOLO) {
        if (!wasSounding)
            return;
        if (const Held *next = monoHeld(part)) {
            monoTo(part, next->note, ps.lastVel, true);
            return;
        }
        monoTo(part, -1, 0, false);
        return;
    }
    for (auto &v : V) {
        if (v.pendKey == key && v.pendPart == part) {
            v.pendNote = v.pendKey = -1;         // released before its note started
            v.pendGroupId = 0;
        }
        if (v.part == part && v.key == key && v.gate)
            release(v);
    }
}

// SOLO uses low-note priority (Jupiter-8 owner's manual p.12).
const Engine::Held *Engine::monoHeld(int part) const
{
    const PartState &ps = parts[part];
    if (ps.nHeld == 0)
        return nullptr;
    return std::min_element(ps.held, ps.held + ps.nHeld, [](const Held &a, const Held &b) { return a.note < b.note; });
}

void Engine::monoTo(int part, int note, int vel, bool legato)
{
    int first, poolCount;
    poolRange(part, first, poolCount);
    if (poolCount == 0)
        return;
    const bool uni = P[partParam(part, ASSIGN)] == AS_UNISON;
    const int n = uni ? std::min(poolCount, (int)P[perfParam(UNISON_VOICES)]) : 1;
    const int stackKey = uni && parts[part].nHeld > 0 ? parts[part].held[parts[part].nHeld - 1].key : K_STACK;
    const auto &lead = V[first];
    const bool resize = uni && unison.model && legato && note >= 0 && lead.gate
                        && lead.uniCount != n && std::max(n, lead.uniCount) >= 4;
    int roles[MAXV];
    assignRoles(part, note, n, first, nullptr, legato, roles);
    const int scan = std::min(poolCount, MAXV);
    const bool porta = P[partParam(part, PORTA_SW)] != 0;
    for (int j = 0; j < scan; j++) {
        Voice &v = V[first + j];
        const bool mine = (uni ? v.key >= 0 : v.key == K_STACK) && v.part == part && v.gate;
        if (j >= n || note < 0) {
            if (mine) {
                release(v);
                if (resize)
                    v.fade = 0.9999f;
            }
            continue;
        }
        startVoice(v, part, stackKey, note, vel, roles[j], n, 0, legato && mine, porta);
        if (resize && !mine) {
            v.pitch = lead.pitch;
            v.st1 = lead.st1;
            v.st2 = lead.st2;
            v.env1 = lead.env1;
            v.env2 = lead.env2;
            v.join = 0.0f;
        }
    }
    if (note >= 0) {
        parts[part].lastPitch = (float)note;
        parts[part].nextPitch = -1.0f;
    }
}

void Engine::polyOn(int part, int key, int note, int vel)
{
    const int i = freeVoice(part, note);
    if (i < 0)
        return;
    Voice &v = V[i];
    const bool glide = P[partParam(part, PORTA_SW)] != 0;
    if (v.st2 != ES_IDLE && v.level > 0.001f && !(v.key == key && v.note == note)) {
        v.pendNote = note;                       // steal: fade out in 4.5 ms, then play this note
        v.pendKey = key;
        v.pendVel = vel;
        v.pendPart = part;
        v.pendUniIdx = 0;
        v.pendUniCount = 1;
        v.pendGroupId = 0;
        v.pendGlide = glide;
        v.gate = false;
        v.age = ++ageN;
        if (v.fade >= 1.0f)
            v.fade = 0.9999f;
        return;
    }
    startVoice(v, part, key, note, vel, 0, 1, 0, false, glide);
    parts[part].nextPitch = (float)note;
}

void Engine::polyUnisonOn(int part, int key, int note, int vel)
{
    int first, poolCount, polyFirst, polyCount;
    poolRange(part, first, poolCount);
    voiceRange(part, polyFirst, polyCount);
    if (poolCount == 0 || polyCount == 0)
        return;
    const int uv = std::min(poolCount, (int)P[perfParam(UNISON_VOICES)]);
    const int maxGroups = std::max(1, std::min(polyCount, poolCount / uv));

    struct GroupInfo {
        uint32_t id;
        uint32_t age;
        bool held;
    };
    GroupInfo groups[VOICE_POOL / 2];
    int nGroups = 0;
    for (int i = first; i < first + poolCount; i++) {
        const Voice &v = V[i];
        const bool pending = v.pendNote >= 0 && v.pendGroupId != 0;
        const bool active = !pending && (v.gate || v.st2 != ES_IDLE) && v.groupId != 0;
        if (!pending && !active)
            continue;
        const uint32_t gid = pending ? v.pendGroupId : v.groupId;
        const bool held = pending || v.gate;
        int at = -1;
        for (int g = 0; g < nGroups; g++) {
            if (groups[g].id == gid) {
                at = g;
                break;
            }
        }
        if (at >= 0) {
            groups[at].held = groups[at].held || held;
            groups[at].age = std::min(groups[at].age, v.age);
            continue;
        }
        if (nGroups < VOICE_POOL / 2)
            groups[nGroups++] = {gid, v.age, held};
    }

    int chosen[MAXV];
    int nChosen = 0;
    const auto alreadyChosen = [&](int idx) {
        for (int c = 0; c < nChosen; c++)
            if (chosen[c] == idx)
                return true;
        return false;
    };
    const auto pickOldestGroup = [&]() -> uint32_t {
        int best = -1;
        for (int g = 0; g < nGroups; g++) {
            if (best < 0) {
                best = g;
                continue;
            }
            if (groups[g].held != groups[best].held) {
                if (!groups[g].held)
                    best = g;
                continue;
            }
            if (groups[g].age < groups[best].age)
                best = g;
        }
        if (best < 0)
            return 0;
        const uint32_t gid = groups[best].id;
        groups[best] = groups[--nGroups];
        return gid;
    };
    const auto evictGroup = [&](uint32_t gid) {
        for (int i = first; i < first + poolCount; i++) {
            Voice &v = V[i];
            const bool match = (v.pendNote >= 0 && v.pendGroupId == gid) ||
                               (v.pendNote < 0 && v.groupId == gid && (v.gate || v.st2 != ES_IDLE));
            if (!match)
                continue;
            if (nChosen < uv && !alreadyChosen(i)) {
                chosen[nChosen++] = i;
                continue;
            }
            v.pendNote = v.pendKey = -1;
            v.pendGroupId = 0;
            v.groupId = 0;
            v.key = -1;
            v.gate = false;
            if (v.st2 != ES_IDLE && v.level > 0.001f) {
                if (v.fade >= 1.0f)
                    v.fade = 0.9999f;
                continue;
            }
            v.st1 = v.st2 = ES_IDLE;
            v.env1 = v.env2 = v.level = 0.0f;
        }
    };

    while (nGroups >= maxGroups) {
        const uint32_t gid = pickOldestGroup();
        if (gid == 0)
            break;
        evictGroup(gid);
    }
    for (int i = first; nChosen < uv && i < first + poolCount; i++) {
        const Voice &v = V[i];
        if (!v.gate && v.pendNote < 0 && v.st2 == ES_IDLE && !alreadyChosen(i))
            chosen[nChosen++] = i;
    }
    for (int i = first; nChosen < uv && i < first + poolCount; i++) {
        const Voice &v = V[i];
        if (!v.gate && v.pendNote < 0 && v.groupId == 0 && !alreadyChosen(i))
            chosen[nChosen++] = i;
    }
    while (nChosen < uv && nGroups > 0) {
        const uint32_t gid = pickOldestGroup();
        if (gid == 0)
            break;
        evictGroup(gid);
    }
    if (nChosen == 0)
        return;

    if (++groupSeq == 0)
        ++groupSeq;
    const uint32_t gid = groupSeq;
    const bool glide = P[partParam(part, PORTA_SW)] != 0;
    int roles[MAXV];
    assignRoles(part, note, nChosen, 0, chosen, false, roles);
    for (int j = 0; j < nChosen; j++) {
        Voice &v = V[chosen[j]];
        if (v.st2 != ES_IDLE && v.level > 0.001f) {
            v.pendNote = note;
            v.pendKey = key;
            v.pendVel = vel;
            v.pendPart = part;
            v.pendUniIdx = roles[j];
            v.pendUniCount = nChosen;
            v.pendGroupId = gid;
            v.pendGlide = glide;
            v.gate = false;
            v.age = ++ageN;
            if (v.fade >= 1.0f)
                v.fade = 0.9999f;
            continue;
        }
        startVoice(v, part, key, note, vel, roles[j], nChosen, gid, false, glide);
    }
    parts[part].nextPitch = (float)note;
}

int Engine::freeVoice(int part, int note)
{
    int first, count;
    voiceRange(part, first, count);
    if (count == 0)
        return -1;
    const auto idle = [](const Voice &v) { return !v.gate && v.pendNote < 0; };
    const bool poly2 = P[partParam(part, ASSIGN)] == AS_POLY2;
    // POLY2: a repeated key reuses its own voice even while releasing.
    if (poly2) {
        for (int i = first; i < first + count; i++)
            if (idle(V[i]) && V[i].note == note && V[i].used && V[i].part == part)
                return i;
    }
    // Hardware-verified JP-08 POLY1/POLY2: lowest-index silent voice first, else oldest releasing voice.
    int bestRel = -1;
    uint32_t bestAge = 0xFFFFFFFFu;
    for (int i = first; i < first + count; i++) {
        const Voice &v = V[i];
        if (!idle(v))
            continue;
        if (v.st2 == ES_IDLE)
            return i;
        if (v.age < bestAge) {
            bestRel = i;
            bestAge = v.age;
        }
    }
    if (bestRel >= 0)
        return bestRel;
    int victim = first;
    if (voiceStealMode == 1) {
        for (int i = first; i < first + count; i++)
            if (V[i].level < V[victim].level)
                victim = i;
        return victim;
    }
    if (voiceStealMode == 2) {
        for (int i = first; i < first + count; i++)
            if (V[i].note < V[victim].note)
                victim = i;
        return victim;
    }
    if (voiceStealMode == 3) {
        for (int i = first; i < first + count; i++)
            if (V[i].note > V[victim].note)
                victim = i;
        return victim;
    }
    for (int i = first; i < first + count; i++)
        if (V[i].age < V[victim].age)
            victim = i;
    return victim;
}

void Engine::setAnalogUnison(int model, float vintage, float body)
{
    unison = {model, clampf(vintage, 0.0f, 1.0f), clampf(body, 0.0f, 1.0f)};
}

void Engine::assignRoles(int part, int note, int count, int first, const int *indices, bool legato, int (&roles)[MAXV])
{
    const int16_t *q = P + part * NPATCH;
    const bool analog = unison.model && count >= 4 && note >= 0;
    const bool sameStack = analog && legato && !indices && V[first].uniCount == count;
    bool select = analog && !legato && !q[PORTA_SW] && !q[OSC2_SYNC] && !q[OSC1_XMOD] &&
                  q[OSC1_WAVE] != W1_NOISE && q[MIX] < 80;
    const float hz = 440.0f * fexp2((float)(note - 69 + 12 * (q[OSC1_RANGE] - 3)) / 12.0f);
    float phases[MAXV];
    for (int j = 0; j < count; ++j) {
        Voice &v = V[indices ? indices[j] : first + j];
        roles[j] = sameStack ? v.uniIdx : j;
        if (!analog || v.gate || v.st2 != ES_IDLE || v.pendNote >= 0) {
            select = false;
            continue;
        }
        const double samples = static_cast<double>(v.idleSamples);
        const double a = v.o1.ph + samples * (v.used ? v.sm[SM_INC1] * (float)v.os : hz / sr);
        const double b = v.o2.ph + samples * (v.used ? v.sm[SM_INC2] * (float)v.os : hz / sr);
        v.o1.ph = static_cast<float>(a - std::floor(a));
        v.o2.ph = static_cast<float>(b - std::floor(b));
        phases[j] = v.o1.ph;
    }
    if (select)
        openam_unison::chooseSlots(roles, phases, count, hz, P[perfParam(UNISON_DETUNE)], unison, ageN + 1);
}

void Engine::startVoice(Voice &v, int part, int key, int note, int vel, int uniIdx, int uniCount, uint32_t groupId, bool cont, bool glide)
{
    const int assign = P[partParam(part, ASSIGN)];
    const bool perVoicePitch = assign <= AS_POLY2 || (assign == AS_UNISON && !P[perfParam(UNISON_POLY)]);
    const bool ownPitch = cont || (perVoicePitch && v.used);
    float from = (float)note;
    if (ownPitch)
        from = (float)v.pitch;
    if (!ownPitch && parts[part].lastPitch >= 0.0f)
        from = parts[part].lastPitch;
    v.part = part;
    v.key = key;
    v.note = note;
    v.idleSamples = 0;
    v.join = 1.0f;
    v.uniIdx = uniIdx;
    v.uniCount = uniCount;
    v.groupId = groupId;
    v.midiCh = curNoteCh;
    v.polyAt = 0.0f;
    v.mpeBend = mpeOn ? mpeChBend[curNoteCh - 1] : 0.0f;
    v.mpeSlide = mpeOn ? mpeChSlide[curNoteCh - 1] : 0.0f;
    v.mpePress = mpeOn ? mpeChPress[curNoteCh - 1] : 0.0f;
    const int voiceIdx = (int)(&v - V);
    v.spreadPan = ((voiceIdx & 1) ? 1.0f : -1.0f) * (0.35f + 0.65f * ((float)((voiceIdx >> 1) & 3) / 3.0f));
    v.target = (float)note;
    v.gate = true;
    v.fade = 1.0f;
    v.pendNote = v.pendKey = -1;
    v.pendGroupId = 0;
    v.vel = (float)(vel * vel) * (1.0f / (127.0f * 127.0f));
    v.pitch = glide ? from : (float)note;
    v.glide = 0.0f;
    if (glide)
        v.glide = (float)coefOf(knotsLut<T_PORTA, true>(P[partParam(part, PORTA_TIME)]) * 2.14, sr / (float)CH);
    v.used = true;
    if (cont)                                    // legato: keep the envelopes running
        return;
    v.age = ++ageN;
    if (v.st2 == ES_IDLE) {
        v.env1 = v.env2 = 0.0f;
        v.hpLow = 0.0f;
        v.prevG = -1.0f;
        v.body = {};
        v.smInit = false;                        // a silent voice skips the ramp
    }
    v.st1 = v.st2 = ES_ATT;                      // attack from the current level, like an analog envelope
}

void Engine::release(Voice &v)
{
    v.gate = false;
    if (v.st1 != ES_IDLE)
        v.st1 = ES_REL;
    if (v.st2 != ES_IDLE)
        v.st2 = ES_REL;
}

void Engine::sustain(bool on)
{
    susOn = on;
    if (on || P[perfParam(HOLD)])
        return;
    // Release the notes that no key holds.
    if (arpLatched) {
        arpLatched = false;
        arpRebuild();
        if (arpN == 0) {
            arpRunning = false;
            lineOff();
        }
    }
    int ps[2];
    for (int n = 0; n < 128; n++) {
        if (!holdKeys[n])
            continue;
        holdKeys[n] = false;
        for (int k = 0, c = partsOf(n, ps); k < c; k++)
            partOff(ps[k], n);
    }
}

void Engine::bend(float v) { bendV = clampf(v, -1.0f, 1.0f); }
void Engine::modWheel(float v) { modV = clampf(v, 0.0f, 1.0f); }

void Engine::allOff()
{
    nKeys = 0;
    arpN = 0;
    arpI = -1;
    arpRunning = arpLatched = false;
    lineOff();
    seqNote = -1;
    seqTied = false;
    std::fill(holdKeys, holdKeys + 128, false);
    for (auto &ps : parts)
        ps.nHeld = 0;
    for (auto &v : V) {
        v.pendNote = v.pendKey = -1;
        v.pendGroupId = 0;
        release(v);
    }
}

void Engine::panic()
{
    analogTime = 0.0;
    allOff();
    for (auto &v : V) {
        v.st1 = v.st2 = ES_IDLE;
        v.env1 = v.env2 = v.level = 0.0f;
        v.key = -1;
        v.uniIdx = 0;
        v.uniCount = 1;
        v.groupId = 0;
        v.fade = 1.0f;
        v.hpLow = 0.0f;
        v.prevG = -1.0f;
        v.f[0] = v.f[1] = v.f[2] = v.f[3] = v.y4 = 0.0f;
        v.os1 = {};
        v.os2 = {};
        v.smInit = false;
    }
    for (auto &ps : parts)
        ps.nzLp = ps.nzLp2 = 0.0f;
    chorus.clear();
    delay.clear();
    dcL = dcR = dcxL = dcxR = 0.0f;
    bendS = bendV = 0.0f;
    modS = modV = 0.0f;
    chPressureV = 0.0f;
    std::memset(mpeChBend, 0, sizeof mpeChBend);
    std::memset(mpeChSlide, 0, sizeof mpeChSlide);
    std::memset(mpeChPress, 0, sizeof mpeChPress);
    susOn = false;
    gpos = CH;
}

void Engine::host(bool playing, double ppq, double bpm)
{
    if (bpm > 10.0)
        hostBpm = bpm;
    hostPlaying = playing;
    hostPpq = ppq;
    if (P[perfParam(HOST_SYNC)] && playing)
        pos = ppq;
}

// ------------------------------------------------------- the arpeggiator and the sequencer ---
void Engine::lineOn(int note, int vel)
{
    // In SPLIT, arpeggiator notes play on LOWER, even above the split point.
    int ps[2];
    int n = partsOf(note, ps);
    if (!P[perfParam(SEQ_PLAY)] && P[perfParam(KEY_MODE)] == KM_SPLIT) {
        ps[0] = LOWER;
        n = 1;
    }
    lineOff();
    for (int k = 0; k < n; k++)
        partOn(ps[k], K_LINE, note, vel);
    lineNote = note;
    pushMidiOut(note, vel, true);
}

void Engine::lineOff()
{
    if (lineNote < 0)
        return;
    pushMidiOut(lineNote, 0, false);
    for (int p = 0; p < NPART; p++)
        partOff(p, K_LINE);
    lineNote = -1;
}

void Engine::arpRebuild()
{
    if (arpLatched && !std::any_of(keys, keys + nKeys, [this](int k) { return arpOwns(k); }))
        return;                                  /* (held: the notes stay) */
    arpN = 0;
    for (int i = 0; i < nKeys; i++)
        if (arpOwns(keys[i]))
            arpNotes[arpN++] = keys[i];
    std::sort(arpNotes, arpNotes + arpN);
}

void Engine::arpStep()
{
    if (arpN == 0)
        return;
    const int total = arpN * (P[perfParam(ARP_RANGE)] + 1);
    switch (P[perfParam(ARP)]) {
    case ARP_DOWN: arpI = arpI <= 0 || arpI >= total ? total - 1 : arpI - 1; break;
    case ARP_RANDOM: arpI = (int)(rndU(rnd) % (uint32_t)total); break;
    case ARP_UD:                                 // C E G E C E G: each end plays once
        if (total == 1 || arpI < 0 || arpI >= total) {
            arpI = 0;
            arpDir = 1;
            break;
        }
        arpI += arpDir;
        if (arpI >= total) {
            arpI = total - 2;
            arpDir = -1;
        }
        if (arpI < 0) {
            arpI = 1;
            arpDir = 1;
        }
        break;
    default: arpI = arpI + 1 >= total ? 0 : arpI + 1;
    }
    int note = arpNotes[arpI % arpN] + 12 * (arpI / arpN);
    while (note > 127)
        note -= 12;
    lineOn(note, arpVel);
}

void Engine::seqRebuild()
{
    const Pattern &pt = pats[P[perfParam(SEQ_PATTERN)]];
    const int last = std::min(std::max(pt.lastStep, 0), SEQ_STEPS - 1);
    const int order = P[perfParam(SEQ_ORDER)];
    int list[SEQ_STEPS * 2], n = 0;
    const auto addEvery = [&](int from) {        // every other step; from = 0 gives steps 1, 3, 5, ...
        for (int s = from; s <= last; s += 2)
            list[n++] = s;
    };
    switch (order) {
    case SO_REVERSE:
        for (int s = 0; s <= last; s += 2) {
            if (s + 1 <= last)
                list[n++] = s + 1;
            list[n++] = s;
        }
        break;
    case SO_ODD: addEvery(0); break;
    case SO_EVEN: addEvery(1); break;
    case SO_ODD_EVEN:
        addEvery(0);
        addEvery(1);
        break;
    case SO_EVEN_ODD:
        addEvery(1);
        addEvery(0);
        break;
    default:
        for (int s = 0; s <= last; s++)
            list[n++] = s;
    }
    // SKIP leaves out the off steps. REST plays them as rests.
    const bool skip = P[perfParam(SEQ_OFF_STEP)] != 0;
    seqLen = 0;
    for (int i = 0; i < n; i++)
        if (!skip || pt.sw[list[i]] != ST_OFF)
            seqOrder[seqLen++] = list[i];
    if (seqAt >= seqLen)
        seqAt = -1;
}

void Engine::seqTick(double x)
{
    if (seqLen == 0)
        return;
    const Pattern &pt = pats[P[perfParam(SEQ_PATTERN)]];
    const double swing = (double)P[perfParam(SEQ_SHUFFLE)] * (1.0 / 12.0);   // delays or advances the off-beat steps
    if (seqNextAt < x - 64.0 || seqNextAt > x + 2.0) {
        seqNextAt = std::floor(x);                // a start, a host jump or a loop back: restart from here
        seqAt = -1;
    }
    if (seqGateOff >= 0.0 && x >= seqGateOff && !seqTied) {
        lineOff();
        seqGateOff = -1.0;
    }
    while (x >= seqNextAt) {
        const double start = seqNextAt;
        const long count = (long)std::floor(start - swing + 0.5) + 1;   // the next step's number
        seqNextAt = (double)count + (count % 2 != 0 ? swing : 0.0);
        seqAt = seqAt + 1 >= seqLen ? 0 : seqAt + 1;
        int at = seqAt;
        if (P[perfParam(SEQ_ORDER)] == SO_RANDOM)
            at = (int)(rndU(rnd) % (uint32_t)seqLen);
        const int step = seqOrder[at];
        seqShown = step;
        if (pt.sw[step] == ST_OFF) {
            if (!seqTied)
                lineOff();
            seqTied = false;
            seqGateOff = -1.0;
            continue;
        }
        const int note = std::min((int)pt.note[step], 127);
        if (!(seqTied && note == seqNote && lineNote >= 0))
            lineOn(note, std::max(1, std::min((int)pt.velocity[step], 127)));
        seqNote = note;
        seqTied = pt.sw[step] == ST_TIE;
        seqGateOff = start + 0.01 * (double)std::min(std::max((int)pt.gate[step], 1), 100) * (seqNextAt - start);
    }
}

void Engine::clockChunk()
{
    const float dt = (float)CH / sr;
    bpmCur = P[perfParam(HOST_SYNC)] ? (float)hostBpm : (float)P[perfParam(TEMPO)];
    pos += (double)(dt * bpmCur / 60.0f);
    if (P[perfParam(SEQ_PLAY)]) {
        seqTick(pos * SEQ_STEPS_PER_BEAT[std::min(std::max(pats[P[perfParam(SEQ_PATTERN)]].scale, 0), NSEQSCALE - 1)]);
        return;
    }
    if (!arpRunning)
        return;
    const double x = pos * ARP_STEPS_PER_BEAT[P[perfParam(ARP_RATE)]];
    const long s = (long)std::floor(x);
    if (s != arpStepIdx) {
        // A late key-down already played this beat. Give it the full half-step gate.
        const bool alreadyPlayed = s == arpStepIdx + 1 && (double)s <= arpGateOff;
        arpStepIdx = s;
        if (!alreadyPlayed) {
            arpStep();
            arpGateOff = (double)s + 0.5;
            return;
        }
    }
    if (x >= arpGateOff)
        lineOff();
}

void Engine::lfoChunk(int part)
{
    PartState &ps = parts[part];
    const int16_t *Q = P + part * NPATCH;
    const int wave = Q[LFO_WAVE];
    const float dt = (float)CH / sr, dt1 = 1.0f / sr;
    const float inc = knotsLut<T_LFO_HZ, true>(Q[LFO_RATE]) * dt1;
    // Hardware-measured JP-08 ~950 Hz CV-bus edge pole on periodic LFO shapes and ~450 Hz S&H buffer pole.
    const float kCv = 1.0f - std::exp(-2.0f * PI * 950.0f * dt1);
    const float kRnd = 1.0f - std::exp(-2.0f * PI * 450.0f * dt1);
    const float kDelay = 1.0f - std::exp(-dt1 / knotsLut<T_LFO_DELAY, true>(Q[LFO_DELAY]));
    const float rate01 = (float)Q[LFO_RATE] * (1.0f / 255.0f);
    const float kNzFast = 1.0f - std::exp(-2.0f * PI * 140.0f * dt1);
    const float gNzFast = 0.64f * std::sqrt(2.0f / kNzFast - 1.0f) * (0.065f + 0.935f * std::sqrt(rate01));
    float nzSlow = ps.noisePrev, nzSlowStep = 0.0f;
    if (wave == LW_NOISE) {
        // VCA tremolo and editor metering keep the ~25 Hz smooth tap; VCO and VCF use the ~140 Hz CV bus.
        const float k = 1.0f - std::exp(-2.0f * PI * 25.0f * dt);
        const float gain = 0.295f * std::sqrt(2.0f / k - 1.0f);
        ps.noise = flushDn(ps.noise + k * (rndF(rnd) - ps.noise));
        const float nzTarget = clampf(ps.noise * gain * (0.065f + 0.935f * rate01), -1.0f, 1.0f);
        nzSlowStep = (nzTarget - nzSlow) * (1.0f / (float)CH);
        ps.noisePrev = nzTarget;
    }
    int s = 0;
    std::generate_n(ps.lfoFastBuf, CH, [&] {
        const float p0 = ps.lfoPh;
        float p1 = p0 + inc;
        const bool wrapped = p1 >= 1.0f;
        if (wrapped) {
            p1 -= fastFloorF(p1);
            ps.lfoHeld = rndF(rnd);
        }
        ps.lfoPh = p1;
        const float sine = sinTurn(p1);
        float per = sine;
        if (wave == LW_TRI)
            per = 1.0f - 4.0f * std::fabs(p1 - 0.5f);
        if (wave == LW_SAW) {
            per = 1.0f - (p0 + p1);
            if (wrapped && inc > 1e-12f)
                per = (p1 * (1.0f - p1) - (1.0f - p0) * p0) / inc;
        }
        if (wave == LW_SQUARE) {
            per = p1 < 0.5f ? 1.0f : -1.0f;
            if (!wrapped && p0 < 0.5f && p1 >= 0.5f && inc > 1e-12f)
                per = (1.0f - p0 - p1) / inc;
            if (wrapped && p0 >= 0.5f && inc > 1e-12f)
                per = (p0 + p1 - 1.0f) / inc;
        }
        ps.lfoLp = flushDn(ps.lfoLp + kCv * (per - ps.lfoLp));
        ps.rndLp = flushDn(ps.rndLp + kRnd * (ps.lfoHeld - ps.rndLp));
        ps.noiseFast = flushDn(ps.noiseFast + kNzFast * (rndF(ps.lfoNzSeed) - ps.noiseFast));
        float fast = ps.lfoLp;
        if (wave == LW_RANDOM)
            fast = ps.rndLp;
        if (wave == LW_NOISE)
            fast = 1.15f * softT(ps.noiseFast * gNzFast * (1.0f / 1.15f));
        float slow = fast;
        if (wave == LW_NOISE) {
            nzSlow += nzSlowStep;
            slow = nzSlow;
        }
        ps.lfoFade = 1.0f - (1.0f - ps.lfoFade) * (1.0f - kDelay);
        const float fadeIn = maxf(5.0f * ps.lfoFade - 4.0f, 0.0f);
        const float fade = fadeIn * fadeIn;
        const int idx = s++;
        ps.lfoSinBuf[idx] = sine;
        ps.lfoSlowBuf[idx] = slow * fade;
        return fast * fade;
    });
    ps.lfoOut = ps.lfoSlowBuf[CH - 1];
}

/* --------------------------------------------------------------- the voice --- */
void Engine::voiceChunk(Voice &v, float *outL, float *outR)
{
    const int16_t *Q = P + v.part * NPATCH;
    const PartState &ps = parts[v.part];
    const float dt = (float)CH / sr;

    v.pitch = v.glide > 0.0f ? v.pitch + (v.target - v.pitch) * v.glide : v.target;
    const bool analog = unison.model && v.uniCount >= 4;
    const auto card = static_cast<uint32_t>(&v - V);
    const auto trim = [&](uint32_t lane) {
        if (!analog)
            return 0.0f;
        return unison.vintage * openam_unison::trim(card, lane);
    };
    if (--v.driftN <= 0) {
        v.driftTo = rndF(v.seed) * 1.2f;
        v.driftN = (int)((0.3f + 0.5f * (float)(rndU(v.seed) & 1023u) / 1023.0f) / dt);
    }
    v.drift += (v.driftTo - v.drift) * (1.0f - std::exp(-dt / 0.4f));

    // modS: the mod wheel's vibrato (applied per-sample via SM_MODW and lfoSinBuf).
    const int dst = Q[OSC_MOD_DST];
    const bool to1 = dst != MD_VCO2, to2 = dst != MD_VCO1;
    const float key = (float)v.pitch + 12.0f * (float)P[perfParam(OCTAVE)] + (float)P[perfParam(TRANSPOSE)];
    const float position = analog ? unison.detune(v.uniIdx, v.uniCount) : uniNorm(v.uniIdx, v.uniCount);
    const float det = position * (float)P[perfParam(UNISON_DETUNE)];
    float cardPitch = (v.drift + v.own) * vintageDriftScale;
    float differential = 0.0f;
    if (analog) {
        const float common = 0.65f * openam_unison::wander(card, analogTime);
        const float offset = 0.35f * openam_unison::wander(card + VOICE_POOL, analogTime);
        cardPitch = 0.9f * trim(0) + 0.24f * trim(1) * ((float)v.pitch - 60.0f) / 12.0f +
                    common * vintageDriftScale * unison.vintage;
        differential = 0.01f * (0.55f * trim(2) + offset * vintageDriftScale * unison.vintage);
    }
    const float bendRange = bendRangeOverride > 0 ? (float)bendRangeOverride : (float)Q[BEND_RANGE];
    const int clampedNote = std::clamp(v.note, 0, 127);
    const float microCents = masterTuneCents + tuningCents[clampedNote];
    const float mpeBendOffset = mpeOn ? (v.mpeBend * mpeBendSemi) : 0.0f;
    const float base = key + bendS * bendRange + mpeBendOffset + (det + cardPitch + microCents) * 0.01f;
    const float lfoPitchOct = poly(LFO_PITCH_POLY, Q[OSC_LFO_MOD]);
    const float pol1 = ps.pol1S;
    const float envSemis = poly(ENV_PITCH_POLY, Q[OSC_ENV_MOD]) * 12.0f * pol1;
    const float tuneHz = (float)P[perfParam(MASTER_TUNE)];
    // Hardware-measured JP-08 VCO-2 fine tune: 0-cent deadband across 120..135, exact 0.5 ct/step outside (-60..+60 ct).
    const int tuneRaw = Q[OSC2_TUNE];
    const float tune2 = (float)(std::min(tuneRaw - 120, 0) + std::max(tuneRaw - 135, 0)) * 0.005f;
    const float hz1 = tuneHz * fexp2((base + differential + 12.0f * (float)(Q[OSC1_RANGE] - 3) - 69.0f) / 12.0f);
    const bool low = Q[OSC2_WAVE] >= W2_LO_SINE;
    // Hardware-measured JP-08 LOW FREQ range: 1.02 Hz at -36 st up to ~32.6 Hz at +24 st, without key follow.
    const float semis2 = (float)osc2Semitones(Q[OSC2_RANGE]) + tune2;
    const float hz2 = (low ? 1.02f : tuneHz) * fexp2((low ? semis2 + 36.0f : base - differential + semis2 - 69.0f) / 12.0f);
    // A voice keeps its oversampling until its next note, so a QUALITY switch does not glitch it.
    if (!v.smInit) {
        v.os = qualityOverride > 0 ? qualityOverride : (P[perfParam(QUALITY)] ? 4 : 2); // for the VCOs and VCF: HIGH 4x, ECO 2x
        if (sr > 80000.0f && v.os > 1)
            v.os = std::max(1, v.os / 2);
        if (sr > 160000.0f)
            v.os = 1;
    }
    const int os = v.os;
    const float fos = sr * (float)os;

    // The VCF cutoff, in the JP-08's octave units.
    const float res = ps.resS * (1.0f + 0.012f * trim(3));
    const float atExpr = maxf(chPressureV, maxf(v.polyAt, mpeOn ? v.mpePress : 0.0f));
    const float slideExpr = mpeOn ? v.mpeSlide : 0.0f;
    const float uBase = ps.cutS + 0.105f + minf((1.0f - res) * 0.5f, 0.075f) +
                        1.2f * (float)Q[KEY_FOLLOW] * (1.0f / 255.0f) * (key - 60.0f) / 12.0f +
                        atExpr * 1.6f + slideExpr * 2.2f;
    const bool fromEnv1 = Q[ENV_MOD_SRC] == ES_ENV1;
    const float envOct = ps.envS * (fromEnv1 ? pol1 : 1.0f);

    // Hardware-measured JP-08 relative waveform levels (vs Saw = 1.0): Sine 0.854, Pulse/Square 1.063.
    const int w1 = Q[OSC1_WAVE], w2 = Q[OSC2_WAVE] % 3;
    static constexpr float W1_GAIN[NOSC1WAVE] = {0.854f, 1.0f, 1.0f, 1.063f, 1.063f, 1.0f};
    static constexpr float W2_GAIN[3] = {0.854f, 1.0f, 1.063f};

    // Per-chunk targets, ramped across the chunk to avoid zipper noise.
    float tgt[NSM];
    tgt[SM_INC1] = minf(hz1 / fos, 0.45f);
    tgt[SM_INC2] = minf(hz2 / fos, 0.45f);
    tgt[SM_G1] = ps.mix1S * W1_GAIN[w1];
    tgt[SM_G2] = ps.mix2S * W2_GAIN[w2];
    tgt[SM_U] = uBase + 0.022f * trim(4);
    tgt[SM_K] = RES_MAX * std::pow(res, 1.088f);
    tgt[SM_COMP] = 1.0f + 0.621f * res;          // matches JP-08 passband drop vs resonance (-9.6 dB at max res)
    tgt[SM_SLOPE] = ps.slopeS;                   // the 12 dB output's share, so a SLOPE change crossfades the outputs
    const float hpG = std::tan(minf(PI * ps.hpfS / fos, 1.414f));
    tgt[SM_HPF] = hpG / (1.0f + hpG);
    const int src = Q[PWM_SRC];
    tgt[SM_PWM] = 1.19f * (float)Q[PWM] * (1.0f / 255.0f);
    tgt[SM_LEVEL] = ps.ampS * v.vel *
                    uniGain(v.uniCount, P[perfParam(UNISON_POLY)] != 0) * (1.0f + 0.046f * trim(5));
    tgt[SM_FLTLFO] = ps.fltLfoS;
    tgt[SM_TREM] = ps.tremS;
    tgt[SM_OSCLFO] = lfoPitchOct;
    tgt[SM_MODW] = modS * (0.5f / 12.0f);
    if (analog)
        tgt[SM_PWM] = clampf(tgt[SM_PWM] + 0.01f * trim(6), 0.0f, 1.2f);
    const float placement = analog ? openam_unison::pan(v.uniIdx, v.uniCount) : uniPan(v.uniIdx, v.uniCount);
    const float uPan = placement * (float)P[perfParam(UNISON_SPREAD)] * 0.01f;
    const float pan = analog ? uPan + (placement - uPan) * stereoVoiceSpread
                             : clampf(uPan + (uPan == 0.0f ? v.spreadPan * stereoVoiceSpread : 0.0f), -1.0f, 1.0f);
    const float theta = (pan + 1.0f) * (PI * 0.25f);
    tgt[SM_PANL] = pan == 0.0f ? 1.0f : std::cos(theta) * 1.41421356f;
    tgt[SM_PANR] = pan == 0.0f ? 1.0f : std::sin(theta) * 1.41421356f;

    // KEY FOLLOW shortens the envelopes up the keyboard. The amount is an estimate.
    const int kf = Q[ENV_KEY_FOLLOW];
    const float follow = fexp2(-(key - 60.0f) / 24.0f);
    const float f1 = (kf == KF_ENV1 || kf == KF_BOTH ? follow : 1.0f) * (1.0f + 0.035f * trim(7));
    const float f2 = (kf == KF_ENV2 || kf == KF_BOTH ? follow : 1.0f) * (1.0f + 0.035f * trim(8));
    const double kA1 = coefOf(knotsLut<T_ATTACK, true>(Q[ENV1_A]) * f1, sr), kA2 = coefOf(knotsLut<T_ATTACK, true>(Q[ENV2_A]) * f2, sr);
    const double kD1 = coefOf(knotsLut<T_DECAY, true>(Q[ENV1_D]) * 0.856 * f1, sr), kD2 = coefOf(knotsLut<T_DECAY, true>(Q[ENV2_D]) * f2, sr);
    const double kR1 = coefOf(knotsLut<T_RELEASE, true>(Q[ENV1_R]) * 0.90 * f1, sr);
    const double kR2 = coefOf(knotsLut<T_RELEASE, true>(Q[ENV2_R]) * 0.90 * f2, sr);
    // The JP-08's SUSTAIN curve: square below 25, linear above. The decay aims at 0.87 of it.
    const int s1 = Q[ENV1_S], s2 = Q[ENV2_S];
    const float S1 = 0.87f * (s1 < 25 ? 0.00016f * (float)(s1 * s1) : (float)s1 / 255.0f);
    const float S2 = 0.87f * (s2 < 25 ? 0.00016f * (float)(s2 * s2) : (float)s2 / 255.0f);
    const float steal = 1.0f / (0.0045f * sr);

    // On JP-08 hardware, VCO-2 hard sync is inactive while VCO-1 is set to NOISE. The square is a 48.5% pulse.
    const bool noise1 = w1 == W1_NOISE, sync = Q[OSC2_SYNC] != 0 && !noise1;
    if (analog || std::fabs(v.body.gain) > 1e-5f) {
        const float pitch1 = base + 12.0f * (float)(Q[OSC1_RANGE] - 3);
        const auto focus = openam_unison::Focus::forPair(pitch1, base + semis2, ps.mix1S, ps.mix2S, unison.body);
        const float rootHz = tuneHz * fexp2((focus.pitch - det * 0.01f - 69.0f) / 12.0f);
        const bool bypass = !analog || low || sync || noise1 || Q[OSC1_XMOD] || Q[OSC_ENV_MOD];
        v.body.tune(rootHz / sr, v.uniIdx, v.uniCount, bypass ? 0.0f : focus.amount,
                    v.smInit ? 1.0f / (0.004f * sr) : 1.0f);
    }
    const bool shapeBody = v.body.target != 0.0f || std::fabs(v.body.gain) > 1e-5f;
    // Hardware-measured JP-08 Cross-Mod: bipolar +/-2.43 oct on Sine vs unipolar 0..+6.13 / +6.38 oct on Saw and Pulse.
    static constexpr float XMOD_OCT[3] = {2.42536f, 6.130f, 6.384f};
    const float xmod = XMOD_OCT[w2] * (float)Q[OSC1_XMOD] * (1.0f / 255.0f);
    const bool pulse1 = w1 == W1_PULSE, pulse2 = w2 == W2_PULSE;
    static const Shape SHAPE1[NOSC1WAVE] = {SH_SINE, SH_TRI, SH_SAW, SH_PULSE, SH_PULSE, SH_SAW};
    static const Shape SHAPE2[3] = {SH_SINE, SH_SAW, SH_PULSE};
    Wave wv1, wv2;
    wv1.set(SHAPE1[w1], 0.485f);
    wv2.set(SHAPE2[w2], 0.485f);
    const float *cut = cutoffTable();

    const float ramp = v.transition.advance(analog ? v.uniCount : 0, dt, !v.smInit);
    if (ramp < 1.0f) {
        for (int i : {SM_PANL, SM_PANR, SM_LEVEL})
            tgt[i] = v.sm[i] + ramp * (tgt[i] - v.sm[i]);
    }
    if (!v.smInit) {
        std::memcpy(v.sm, tgt, sizeof tgt);
        v.smInit = true;
    }
    float cur[NSM], stp[NSM];
    for (int i = 0; i < NSM; i++) {
        cur[i] = v.sm[i];
        stp[i] = (tgt[i] - v.sm[i]) * (1.0f / (float)CH);
        v.sm[i] = tgt[i];
    }

    const int nzOs = partNoiseOs[v.part];
    const float *const nzBuf = partNoise[v.part];
    float lvl = 0.0f;
    for (int s = 0; s < CH; s++) {
        for (int i = 0; i < NSM; i++)
            cur[i] += stp[i];
        // The JP-08's envelopes: attack aims at 1.05 and stops at 0.8925; release decays exponentially to silence.
        switch (v.st1) {
        case ES_ATT:
            v.env1 = 1.05f - (1.05f - v.env1) * (1.0f - kA1);
            if (v.env1 >= 0.8925f)
                v.st1 = ES_DEC;
            break;
        case ES_DEC: v.env1 += (S1 - v.env1) * kD1; break;
        case ES_REL: v.env1 *= (1.0 - kR1); break;
        default: break;
        }
        switch (v.st2) {
        case ES_ATT:
            v.env2 = 1.05 - (1.05 - v.env2) * (1.0 - kA2);
            if (v.env2 >= 0.8925)
                v.st2 = ES_DEC;
            break;
        case ES_DEC: v.env2 += (S2 - v.env2) * kD2; break;
        case ES_REL:
            v.env2 *= (1.0 - kR2);
            if (v.env2 <= 0.007)
                v.st1 = v.st2 = ES_IDLE;
            break;
        default: break;
        }
        const float e1 = (float)v.env1, e2 = (float)v.env2;
        // Hardware-calibrated JP-08 VCA curve on ENV-2 with C1 cubic tail below e2 = 0.143299.
        const float rawVca = (e2 >= 0.143299f) ? (0.9037f * e2 * e2 * e2 + 0.2807f * e2 * e2 + 0.2510f * e2 - 0.02590f)
                                               : (6.284036f * e2 * e2 * e2);
        const float tremGain = 1.0f - cur[SM_TREM] * 0.5f * (1.0f - ps.lfoSlowBuf[s]);
        float vca = rawVca * (1.0f / 1.064175f) * cur[SM_LEVEL] * tremGain;
        if (v.join < 1.0f) {
            v.join = minf(1.0f, v.join + steal);
            vca *= v.join * v.join * (3.0f - 2.0f * v.join);
        }
        if (v.fade < 1.0f) {                     /* taken: out on a smooth curve, then the note it was taken for */
            v.fade -= steal;
            if (v.fade <= 0.0f) {
                v.fade = 1.0f;
                v.env1 = v.env2 = 0.0f;
                v.st1 = v.st2 = ES_IDLE;
                v.key = -1;
                v.groupId = 0;
                if (v.pendNote >= 0) {
                    const int n = v.pendNote, k = v.pendKey, vl = v.pendVel, pt = v.pendPart;
                    const int ui = v.pendUniIdx, uc = v.pendUniCount;
                    const uint32_t gid = v.pendGroupId;
                    const bool gl = v.pendGlide;
                    startVoice(v, pt, k, n, vl, ui, uc, gid, false, gl);
                }
                continue;
            }
            const float f = v.fade;
            vca *= f * f * (3.0f - 2.0f * f);
        }

        const float lfoF = ps.lfoFastBuf[s];
        const float modOct = cur[SM_MODW] * ps.lfoSinBuf[s];
        const float penv = Q[OSC_ENV_MOD] > 0 ? envSemis * e1 * (1.0f / 12.0f) : 0.0f;
        const float lfoModOct = cur[SM_OSCLFO] * lfoF;
        const float oct1 = modOct + (to1 ? lfoModOct + penv : 0.0f);
        const float mod2 = low ? 0.0f : modOct;
        const float env2 = low ? 0.0f : penv;
        const float oct2 = mod2 + (to2 ? lfoModOct + env2 : 0.0f);
        float inc1 = cur[SM_INC1], inc2 = cur[SM_INC2];
        if (oct1 != 0.0f)
            inc1 *= fexp2(oct1);
        if (oct2 != 0.0f)
            inc2 *= fexp2(oct2);
        float pwmMod = src == PS_ENV1 ? pol1 * e1 : 1.0f;
        if (src == PS_LFO)
            pwmMod = 0.5f + 0.5f * lfoF;
        const float pw = 0.5f * (0.97f - 0.9f * cur[SM_PWM] * pwmMod);
        if (pulse1)
            wv1.set(SH_PULSE, pw);
        if (pulse2)
            wv2.set(SH_PULSE, pw);
        // Above 11 octave units the JP-08's cutoff almost stops.
        // Hardware-measured JP-08 VCF envelope C1 diode toe (d0 = 0.118: <= 0.06 oct error across ENV1_S 0..255).
        const float uEnv = (fromEnv1 ? e1 : e2) * (1.0f / 0.87f);
        const float vcfEnv = (uEnv >= 0.236f) ? ((uEnv - 0.118f) * (0.87f / 0.882f))
                                              : (uEnv * uEnv * (0.87f / (4.0f * 0.118f * 0.882f)));
        float uc = cur[SM_U] + cur[SM_FLTLFO] * lfoF + envOct * vcfEnv;
        if (uc > 11.0f)
            uc = 11.0f + 0.001f * (uc - 11.0f);
        const float cx = clampf((uc + 3.0f) * 16.0f, 0.0f, (float)(CUT_N - 2) - 0.001f);
        const int ci = (int)cx;
        const float hz = minf(fexp2(cut[ci] + (cx - (float)ci) * (cut[ci + 1] - cut[ci])), 0.45f * fos);
        const float wc = minf(PI * hz / fos, 1.414f);
        if (wc != v.lastWc) {
            v.lastWc = wc;
            v.lastG = std::tan(wc);
        }
        const float G = v.lastG;
        const float gStart = v.prevG < 0.0f ? G : v.prevG;
        const float gStep = (G - gStart) * (1.0f / (float)os);
        v.prevG = G;
        float gSub = gStart;
        const float hzSq = hz * hz;
        const float k = cur[SM_K] * (hzSq / (hzSq + 28.0f)), hp = cur[SM_HPF];
        float yos[4];
        for (int q = 0; q < os; q++) {
            gSub += gStep;
            const float inv1pG = 1.0f / (1.0f + gSub), g = gSub * inv1pG;
            const float g2 = g * g, g3 = g2 * g, g4 = g2 * g2;
            const float invLin = 1.0f / (1.0f + k * g4);
            // CROSS MOD: VCO-2's last value modulates VCO-1's frequency. SYNC: VCO-1 resets VCO-2.
            int wr1, wr2;
            float wd1 = 0.0f, wd2 = 0.0f;
            float i1 = minf(inc1, 0.45f);
            if (xmod > 0.0f) {
                float xmTap = v.o2.ph;
                if (w2 == W2_SINE)
                    xmTap = sinTurn(v.o2.ph);
                if (w2 == W2_PULSE)
                    xmTap = v.o2.ph < wv2.pw ? 1.0f : -0.0115f;
                i1 = minf(inc1 * fexp2(xmod * xmTap), 0.45f);
            }
            float o1 = v.o1.tick(tab, wv1, i1, -1.0f, wr1, wd1);
            const float o2 = v.o2.tick(tab, wv2, minf(inc2, 0.45f), sync && wr1 ? wd1 : -1.0f, wr2, wd2);
            if (noise1)
                o1 = nzBuf[s * nzOs + (q * nzOs) / os];
            const float mix = cur[SM_G1] * o1 + cur[SM_G2] * o2;
            const float hpV = (mix - v.hpLow) * hp;
            const float hpLp = v.hpLow + hpV;
            v.hpLow = hpLp + hpV;
            // Zero-delay-feedback (TPT) 4-pole ladder with BA662 feedback knee and cubic input saturation.
            const float xin = (mix - hpLp) * DRIVE + 2e-5f * rndF(v.seed);
            float u = 0.0f;
            if (k < 1e-5f) {
                const float zc = clampf(xin, -1.5f, 1.5f);
                u = zc - (4.0f / 27.0f) * zc * zc * zc;
            } else {
                const float S = (g3 * v.f[0] + g2 * v.f[1] + g * v.f[2] + v.f[3]) * inv1pG;
                float y4 = std::fabs(k * v.y4) > FB_KT ? v.y4 : (g4 * xin + S) * invLin;
                for (int it = 0; it < 3; it++) {
                    const float ky = k * y4, aky = std::fabs(ky);
                    float fb = ky, dFb = k;
                    if (aky > FB_KT) {
                        const float x = minf((aky - FB_KT) * (1.0f / FB_KW), 3.0f);
                        const float x2 = x * x, den = 1.0f / (27.0f + 9.0f * x2);
                        const float sat = FB_KT + FB_KW * (x * (27.0f + x2) * den);
                        fb = ky >= 0.0f ? sat : -sat;
                        dFb = k * 9.0f * (9.0f - x2) * (9.0f - x2) * den * den;
                    }
                    const float z = xin - fb;
                    const float zc = clampf(z, -1.5f, 1.5f);
                    u = zc - (4.0f / 27.0f) * zc * zc * zc;
                    const float err = g4 * u + S - y4;
                    if (std::fabs(err) < 1e-5f || it == 2)
                        break;
                    const float du = std::fabs(z) < 1.5f ? (1.0f - (4.0f / 9.0f) * zc * zc) : 0.0f;
                    y4 -= err / (-dFb * du * g4 - 1.0f);
                }
            }
            float y2 = 0.0f;
            for (int st = 0; st < 4; st++) {
                const float a = (u - v.f[st]) * g, y = a + v.f[st];
                v.f[st] = y + a;
                u = y;
                if (st == 1)
                    y2 = y;
            }
            v.y4 = u;
            yos[q] = (y2 * cur[SM_SLOPE] + u * (1.0f - cur[SM_SLOPE])) * cur[SM_COMP];
        }
        float y = yos[0];
        if (os == 2)
            y = v.os1.down(yos[0], yos[1]);
        if (os == 4) {
            const float d0 = v.os2.down(yos[0], yos[1]);
            const float d1 = v.os2.down(yos[2], yos[3]);
            y = v.os1.down(d0, d1);
        }
        float signal = softT(y * 0.8f) * (1.0f / 0.8f);
        if (shapeBody)
            signal = v.body.process(signal);
        const float o = signal * vca * VOICE_GAIN;
        lvl = maxf(lvl, vca);
        outL[s] += o * cur[SM_PANL];
        outR[s] += o * cur[SM_PANR];
    }
    v.level = lvl;
    // Free the voice after its release ends.
    if (!v.gate && v.pendNote < 0 && v.st2 == ES_IDLE) {
        v.env1 = v.env2 = 0.0f;
        v.key = -1;
        v.groupId = 0;
    }
    for (float &f : v.f)
        f = flushDn(f);
    v.y4 = flushDn(v.y4);
    v.hpLow = flushDn(v.hpLow);
    v.os1.flush();
    v.os2.flush();
}

/* ------------------------------------------------------------------ render --- */
void Engine::chunk()
{
    const float dt = (float)CH / sr, kc = 1.0f - std::exp(-dt / 0.005f);
    analogTime += dt;
    bendS = flushDn(bendS + (bendV - bendS) * kc);
    modS = flushDn(modS + (modV - modS) * kc);
    clockChunk();
    int chunkOs = P[perfParam(QUALITY)] ? 4 : 2;
    if (qualityOverride > 0)
        chunkOs = qualityOverride;
    if (sr > 80000.0f && chunkOs > 1)
        chunkOs = std::max(1, chunkOs / 2);
    if (sr > 160000.0f)
        chunkOs = 1;
    for (int p = 0; p < NPART; p++) {
        lfoChunk(p);
        // These knobs glide for 5 ms, so a jump does not click. resS -1 snaps them.
        PartState &ps = parts[p];
        if (ps.nextPitch >= 0.0f) {
            ps.lastPitch = ps.nextPitch;
            ps.nextPitch = -1.0f;
        }
        const int16_t *Q = P + p * NPATCH;
        partNoiseOs[p] = chunkOs;
        if (Q[OSC1_WAVE] == W1_NOISE) {
            const float fos = sr * (float)chunkOs;
            const NoiseSpec &nz = NOISE_SPEC[std::clamp((int)Q[OSC1_RANGE], 0, NRANGE - 1)];
            const float nzScale = std::sqrt(fos * (1.0f / 176400.0f));
            const float nzK1 = 1.0f - std::exp(-2.0f * PI * nz.f1 / fos);
            const float nzK2 = 1.0f - std::exp(-2.0f * PI * nz.f2 / fos);
            for (int n = 0; n < CH * chunkOs; n++) {
                const float wn = rndF(ps.nzSeed) * nzScale;
                ps.nzLp += nzK1 * (wn - ps.nzLp);
                ps.nzLp2 += nzK2 * (wn - ps.nzLp2);
                partNoise[p][n] = nz.g1 * ps.nzLp + nz.g2 * ps.nzLp2;
            }
            ps.nzLp = flushDn(ps.nzLp);
            ps.nzLp2 = flushDn(ps.nzLp2);
        }
        const float cut = 10.625f * poly(CUTOFF_POLY, Q[CUTOFF]), res = (float)Q[RESO] * (1.0f / 255.0f);
        const float k = ps.resS < 0.0f ? 1.0f : kc;
        ps.cutS += (cut - ps.cutS) * k;
        ps.resS += (res - ps.resS) * k;
        ps.envS += (knotsLut<T_ENV_OCT, false>(Q[ENV_MOD]) - ps.envS) * k;
        ps.hpfS += (knotsLut<T_HPF_HZ, true>(Q[HPF]) - ps.hpfS) * k;
        ps.ampS += ((float)Q[AMP_LEVEL] * (1.0f / 255.0f) - ps.ampS) * k;
        ps.mix1S += (poly(MIX_POLY, 255 - Q[MIX]) - ps.mix1S) * k;
        ps.mix2S += (poly(MIX_POLY, Q[MIX]) - ps.mix2S) * k;
        ps.fltLfoS += (poly(LFO_FILTER_POLY, Q[FLT_LFO_MOD]) - ps.fltLfoS) * k;
        ps.tremS += (AMP_LFO_DEPTH[Q[AMP_LFO_MOD]] - ps.tremS) * k;
        ps.slopeS += ((Q[SLOPE] == SL_12 ? 1.0f : 0.0f) - ps.slopeS) * k;
        ps.pol1S += ((Q[ENV1_POL] == POL_NORMAL ? 1.0f : -1.0f) - ps.pol1S) * k;
        std::memset(partOutL[p], 0, sizeof partOutL[p]);
        std::memset(partOutR[p], 0, sizeof partOutR[p]);
    }
    for (auto &v : V) {
        if (v.key < 0 && v.st2 == ES_IDLE && v.pendNote < 0) {
            v.level = 0.0f;
            v.idleSamples += CH;
            if (v.used && v.glide > 0.0f)
                v.pitch += (v.target - v.pitch) * v.glide;
            continue;
        }
        voiceChunk(v, partOutL[v.part], partOutR[v.part]);
    }
    // The part with the higher DELAY LEVEL sets TIME and FEEDBACK.
    const int dl0 = P[partParam(UPPER, DELAY_LEVEL)], dl1 = P[partParam(LOWER, DELAY_LEVEL)];
    const int lead = dl1 > dl0 ? LOWER : UPPER;
    const float s0 = DELAY_SEND[std::clamp(dl0, 0, 15)], s1 = DELAY_SEND[std::clamp(dl1, 0, 15)];
    // DELAY LEVEL glides for 10 ms, so a change does not click.
    const float ks = sendLv[UPPER] < 0.0f ? 1.0f : 1.0f - std::exp(-1.0f / (0.01f * sr));
    for (int i = 0; i < CH; i++) {
        sendLv[UPPER] += (s0 - sendLv[UPPER]) * ks;
        sendLv[LOWER] += (s1 - sendLv[LOWER]) * ks;
        dryL[i] = partOutL[UPPER][i] + partOutL[LOWER][i];
        dryR[i] = partOutR[UPPER][i] + partOutR[LOWER][i];
        send[i] = 0.5f * (partOutL[UPPER][i] + partOutR[UPPER][i]) * sendLv[UPPER] +
                  0.5f * (partOutL[LOWER][i] + partOutR[LOWER][i]) * sendLv[LOWER];
    }
    chorus.process(dryL, dryR, outL, outR, CH, P[perfParam(CHORUS)], (float)P[perfParam(CE1_INTENSITY)] / 127.0f);
    const bool hasSend = dl0 + dl1 > 0 || sendLv[UPPER] + sendLv[LOWER] > 1e-6f;
    if (hasSend || delay.hasTail())
        delay.process(send, outL, outR, CH, 15, P[partParam(lead, DELAY_TIME)], P[partParam(lead, DELAY_FEEDBACK)], hasSend);
    // An 8 Hz DC blocker, then a soft clip on the output.
    for (int i = 0; i < CH; i++) {
        const float xl = outL[i], xr = outR[i];
        dcL = xl - dcxL + dcK * dcL;
        dcR = xr - dcxR + dcK * dcR;
        dcxL = xl;
        dcxR = xr;
        outL[i] = softT(dcL * 0.8f) * 1.25f;
        outR[i] = softT(dcR * 0.8f) * 1.25f;
    }
    dcL = flushDn(dcL);
    dcR = flushDn(dcR);
}

void Engine::render(float *L, float *R, int n)
{
    renderMulti(L, R, nullptr, nullptr, nullptr, nullptr, n);
}

void Engine::renderMulti(float *L, float *R, float *upL, float *upR, float *loL, float *loR, int n)
{
    while (n > 0) {
        if (gpos >= CH) {
            chunk();
            gpos = 0;
        }
        const int k = std::min(CH - gpos, n);
        std::memcpy(L, outL + gpos, sizeof(float) * (size_t)k);
        std::memcpy(R, outR + gpos, sizeof(float) * (size_t)k);
        if (upL != nullptr) { std::memcpy(upL, partOutL[UPPER] + gpos, sizeof(float) * (size_t)k); upL += k; }
        if (upR != nullptr) { std::memcpy(upR, partOutR[UPPER] + gpos, sizeof(float) * (size_t)k); upR += k; }
        if (loL != nullptr) { std::memcpy(loL, partOutL[LOWER] + gpos, sizeof(float) * (size_t)k); loL += k; }
        if (loR != nullptr) { std::memcpy(loR, partOutR[LOWER] + gpos, sizeof(float) * (size_t)k); loR += k; }
        gpos += k;
        blockRenderPos += k;
        L += k;
        R += k;
        n -= k;
    }
}

int Engine::voicesSounding() const
{
    return (int)std::count_if(V, V + VOICE_POOL, [](const Voice &v) { return v.key >= 0 && v.st2 != ES_IDLE; });
}

bool Engine::partSilent(int part) const
{
    return std::none_of(V, V + VOICE_POOL, [part](const Voice &v) { return v.part == part && v.key >= 0 && v.st2 != ES_IDLE; });
}
} // namespace am
