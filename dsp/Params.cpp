/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), AM-08 changes Alan Marcero */
#include "Params.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>

namespace am
{
const int POLY_VOICES[NVOICES] = {4, 8, 12, 16, 20, 24};

static const char *const ONOFF[] = {"OFF", "ON"};
static const char *const LFOWAVE[NLFOWAVE] = {"SINE", "TRIANGLE", "SAW", "SQUARE", "RANDOM", "NOISE"};
static const char *const MODDST[NMODDST] = {"VCO-2", "VCO-1+2", "VCO-1"};
static const char *const PWMSRC[NPWMSOURCE] = {"ENV-1", "MANUAL", "LFO"};
static const char *const RANGE[NRANGE] = {"64'", "32'", "16'", "8'", "4'", "2'"};
static const char *const OSC1WAVE[NOSC1WAVE] = {"SINE", "TRIANGLE", "SAW", "PULSE", "SQUARE", "NOISE"};
static const char *const OSC2WAVE[NOSC2WAVE] = {"SINE", "SAW", "PULSE", "LO SINE", "LO SAW", "LO PULSE"};
static const char *const SLOPES[NSLOPE] = {"-24 DB", "-12 DB"};
static const char *const ENVSRC[NENVSRC] = {"ENV-2", "ENV-1"};
static const char *const POLARITY[NPOLARITY] = {"INVERT", "NORMAL"};
static const char *const AMPLFO[NAMPLFO] = {"0", "1", "2", "3"};
static const char *const KEYFOLLOW[NKEYFOLLOW] = {"OFF", "ENV-1", "ENV-2", "ENV-1+2"};
static const char *const ASSIGNS[NASSIGN] = {"POLY1", "POLY2", "SOLO", "UNISON"};
static const char *const KEYMODES[NKEYMODE] = {"WHOLE", "DUAL", "SPLIT"};
static const char *const ARPS[NARP] = {"OFF", "UP", "DOWN", "UP&DOWN", "RANDOM"};
static const char *const ARPRANGE[] = {"1 OCT", "2 OCT", "3 OCT", "4 OCT"};
static const char *const ARPRATES[NARPRATE] = {"1/4", "1/8", "1/8 T", "1/16", "1/16 T", "1/32"};
static const char *const SEQORDER[NSEQORDER] = {"NORMAL", "EVEN/ODD REV", "ODD ONLY", "EVEN ONLY", "ODD>EVEN",
                                                "EVEN>ODD", "RANDOM"};
static const char *const OFFSTEP[] = {"REST", "SKIP"};
static const char *const CHORUSES[NCHORUS] = {"OFF", "JUNO I", "JUNO II", "JUNO I+II", "CE-1"};
static const char *const QUALITIES[] = {"ECO", "HIGH"};
static const char *const UNISON_MODES[] = {"MONO", "POLY"};
static const char *const VOICE_COUNTS[NVOICES] = {"4 VOICES", "8 VOICES", "12 VOICES", "16 VOICES", "20 VOICES", "24 VOICES"};

#define N(id, name, prm, def) {id, name, prm, 0, 255, def, K_NUM, nullptr}
#define C(id, name, prm, n, def, list) {id, name, prm, 0, (n) - 1, def, K_CHOICE, list}

// The JP-08 firmware's defaults. A file without the record gets the default.
const ParamDef PATCH_PARAMS[NPATCH] = {
    N("lfo_rate", "LFO Rate", "LFO RATE", 0),
    N("lfo_delay", "LFO Delay Time", "LFO DELAY TIME", 0),
    C("lfo_wave", "LFO Wave", "LFO WAVE", NLFOWAVE, LW_SINE, LFOWAVE),
    N("vco_lfo_mod", "VCO LFO Mod", "OSC LFO MOD", 0),
    N("vco_env_mod", "VCO Env Mod", "OSC ENV MOD", 0),
    C("freq_mod", "Freq Mod", "OSC FREQ MOD DST", NMODDST, MD_VCO2, MODDST),
    N("pwm", "Pulse Width Mod", "PWM", 0),
    C("pwm_src", "PWM Source", "PWM SOURCE", NPWMSOURCE, PS_ENV1, PWMSRC),
    N("cross_mod", "Cross Mod", "OSC1 CROSS MOD", 0),
    C("vco1_range", "VCO-1 Range", "OSC1 RANGE", NRANGE, 0, RANGE),
    C("vco1_wave", "VCO-1 Wave", "OSC1 WAVE", NOSC1WAVE, W1_SINE, OSC1WAVE),
    C("sync", "Sync", "OSC2 SYNC", 2, 0, ONOFF),
    {"vco2_range", "VCO-2 Range", "OSC2 RANGE", 0, 255, 0, K_RANGE2, nullptr},
    {"vco2_tune", "VCO-2 Tune", "OSC2 TUNE", 0, 255, 128, K_TUNE2, nullptr},
    C("vco2_wave", "VCO-2 Wave", "OSC2 WAVE", NOSC2WAVE, W2_SINE, OSC2WAVE),
    N("source_mix", "Source Mix", "MIX BALANCE", 0),
    N("hpf", "HPF Cutoff", "HPF", 0),
    N("cutoff", "VCF Cutoff", "CUTOFF", 255),
    N("res", "VCF Resonance", "RESONANCE", 0),
    C("slope", "VCF Slope", "FLT LPF SLOPE", NSLOPE, SL_12, SLOPES),
    N("vcf_env_mod", "VCF Env Mod", "FLT ENV MOD", 0),
    C("vcf_env_src", "VCF Env Source", "FLT ENV MOD SRC", NENVSRC, ES_ENV2, ENVSRC),
    N("vcf_lfo_mod", "VCF LFO Mod", "FLT LFO MOD", 0),
    N("key_follow", "VCF Key Follow", "FLT KEY FOLLOW", 0),
    N("vca_level", "VCA Level", "AMP LEVEL", 255),
    C("vca_lfo_mod", "VCA LFO Mod", "AMP LFO MOD", NAMPLFO, 0, AMPLFO),
    N("env1_a", "ENV-1 Attack", "ENV1 ATTACK", 0),
    N("env1_d", "ENV-1 Decay", "ENV1 DECAY", 0),
    N("env1_s", "ENV-1 Sustain", "ENV1 SUSTAIN", 255),
    N("env1_r", "ENV-1 Release", "ENV1 RELEASE", 0),
    C("env1_pol", "ENV-1 Polarity", "ENV1 POLARITY", NPOLARITY, POL_INVERT, POLARITY),
    N("env2_a", "ENV-2 Attack", "ENV2 ATTACK", 0),
    N("env2_d", "ENV-2 Decay", "ENV2 DECAY", 0),
    N("env2_s", "ENV-2 Sustain", "ENV2 SUSTAIN", 255),
    N("env2_r", "ENV-2 Release", "ENV2 RELEASE", 0),
    C("env_key_follow", "Env Key Follow", "ENV2 KEY FOLLOW", NKEYFOLLOW, KF_OFF, KEYFOLLOW),
    {"delay_level", "Delay Level", "DELAY LEVEL", 0, 15, 0, K_NUM, nullptr},
    {"delay_time", "Delay Time", "DELAY TIME", 0, 15, 0, K_NUM, nullptr},
    {"delay_feedback", "Delay Feedback", "DELAY FEEDBACK", 0, 15, 0, K_NUM, nullptr},
    C("porta", "Portamento", "PORTA SW", 2, 0, ONOFF),
    N("porta_time", "Portamento Time", "PORTA TIME", 100),
    C("assign", "Assign Mode", "ASSIGN MODE", NASSIGN, AS_POLY1, ASSIGNS),
    {"bend_range", "Bend Range", "BEND RANGE", 0, 24, 2, K_NUM, nullptr},
};

const ParamDef PERF_PARAMS[NPERF] = {
    C("key_mode", "Key Mode", nullptr, NKEYMODE, KM_WHOLE, KEYMODES),
    {"split_point", "Split Point", nullptr, 24, 108, 60, K_NOTE, nullptr},
    C("arp", "Arpeggio", nullptr, NARP, ARP_OFF, ARPS),
    C("arp_range", "Arpeggio Range", nullptr, 4, 0, ARPRANGE),
    C("arp_rate", "Arpeggio Rate", nullptr, NARPRATE, AR_16, ARPRATES),
    {"tempo", "Tempo", nullptr, 40, 300, 120, K_BPM, nullptr},
    C("host_sync", "Host Sync", nullptr, 2, 1, ONOFF),
    C("seq_play", "Sequencer Play", nullptr, 2, 0, ONOFF),
    {"seq_pattern", "Sequencer Pattern", nullptr, 0, NPATTERN - 1, 0, K_INDEX, nullptr},
    {"seq_shuffle", "Shuffle", nullptr, -4, 4, 0, K_SIGNED, nullptr},
    C("seq_order", "Step Order", nullptr, NSEQORDER, SO_NORMAL, SEQORDER),
    C("seq_off_step", "Off Step", nullptr, 2, 0, OFFSTEP),
    C("hold", "Hold", nullptr, 2, 0, ONOFF),
    C("chorus", "Chorus", nullptr, NCHORUS, CH_OFF, CHORUSES),
    {"ce1_intensity", "CE-1 Intensity", nullptr, 0, 127, 64, K_NUM, nullptr},
    {"octave", "Octave Shift", nullptr, -3, 3, 0, K_SIGNED, nullptr},
    {"transpose", "Transpose", nullptr, -6, 5, 0, K_SIGNED, nullptr},
    {"master_tune", "Master Tune", nullptr, 433, 448, 440, K_HZ, nullptr},
    C("voices", "Voices", nullptr, NVOICES, NVOICES - 1, VOICE_COUNTS),
    C("quality", "Quality", nullptr, 2, 1, QUALITIES),
    {"unison_voices", "Unison Voices", nullptr, 2, 24, 4, K_NUM, nullptr},
    {"unison_detune", "Unison Detune", nullptr, 0, 50, 8, K_CT, nullptr},
    C("unison_poly", "Unison Mode", nullptr, 2, 0, UNISON_MODES),
    {"unison_spread", "Unison Spread", nullptr, 0, 100, 0, K_PCT, nullptr},
};

const ParamDef &paramDef(int p)
{
    if (p < NPARTPATCH)
        return PATCH_PARAMS[p % NPATCH];
    return PERF_PARAMS[p - NPARTPATCH];
}

// The JP-08's OSC2 RANGE table, as measured in enorrmann/roland-plugout-reveng (MIT).
// Each entry counts the knob values for one semitone, -36 to +24; the octave detents get more.
static const uint8_t SEMI_RUN[61] = {3, 2, 3, 2, 3, 2, 2, 3, 2, 3, 2, 2, 6, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 4, 8, 6,
                                     6, 6, 6, 6, 7, 6, 6, 6, 6, 6, 6, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 4, 4, 2, 3, 2,
                                     3, 2, 2, 3, 2, 3, 2, 2, 2};
int osc2Semitones(int v)
{
    static const std::array<int8_t, 256> table = [] {
        std::array<int8_t, 256> t{};
        size_t at = 0;
        for (int s = 0; s < 61; s++)
            for (int k = 0; k < SEMI_RUN[s]; k++)
                t[at++] = (int8_t)(s - 36);
        return t;
    }();
    return table[(size_t)std::clamp(v, 0, 255)];
}

void paramText(int p, int v, char *out, int n)
{
    static const char *const NOTES[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    const ParamDef &d = paramDef(p);
    const size_t len = (size_t)n;
    v = std::clamp(v, d.lo, d.hi);
    switch (d.kind) {
    case K_CHOICE: std::snprintf(out, len, "%s", d.choice[v]); return;
    case K_SIGNED: std::snprintf(out, len, v > 0 ? "+%d" : "%d", v); return;
    case K_BPM: std::snprintf(out, len, "%d BPM", v); return;
    case K_NOTE: std::snprintf(out, len, "%s%d", NOTES[v % 12], v / 12 - 1); return;
    case K_HZ: std::snprintf(out, len, "%d HZ", v); return;
    case K_INDEX: std::snprintf(out, len, "%d", v + 1); return;
    case K_CT: std::snprintf(out, len, "%d CT", v); return;
    case K_PCT: std::snprintf(out, len, "%d%%", v); return;
    case K_TUNE2: std::snprintf(out, len, "%+d CENT", (int)((float)(v - 128) * 60.0f / 127.5f)); return;
    case K_RANGE2: {
        const int s = osc2Semitones(v), oct = (s + 36 + 6) / 12;   // the nearest footage; 0 is 64'
        const int rest = s - (oct - 3) * 12;
        if (rest == 0) {
            std::snprintf(out, len, "%s", RANGE[oct]);
            return;
        }
        std::snprintf(out, len, "%s %+d", RANGE[std::min(oct, NRANGE - 1)], rest);
        return;
    }
    case K_NUM:
    default: std::snprintf(out, len, "%d", v);
    }
}

void programInit(Program &p)
{
    std::memset(&p, 0, sizeof p);
    std::snprintf(p.name, NAME_LEN, "INIT");
    std::memset(p.stored, ' ', STORED_LEN);
    for (int i = 0; i < NPATCH; i++)
        p.p[i] = (int16_t)PATCH_PARAMS[i].def;
}

void presetInit(PatchPreset &p)
{
    p.upper = p.lower = PRESET_NONE;
    p.keyMode = KM_WHOLE;
    std::memset(p.name, ' ', PRESET_NAME_LEN);
    p.name[PRESET_NAME_LEN] = 0;
}

void patternInit(Pattern &p)
{
    std::memset(&p, 0, sizeof p);
    p.scale = SS_16;
    p.lastStep = SEQ_STEPS - 1;
    for (int i = 0; i < SEQ_STEPS; i++) {
        p.note[i] = 60;
        p.velocity[i] = 100;
        p.gate[i] = 80;
    }
    std::memset(p.name, ' ', PATTERN_NAME_LEN);
}
} // namespace am
