/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), AM-08 changes Alan Marcero */
// A patch uses the JP-08 backup file's order and units, so a .PRM file reads and writes back unchanged.
// Sliders and knobs are 0..255.
// Switches store their position, counted from the bottom; rotary switches count clockwise.
#pragma once
#include <cstdint>

namespace am
{
/* ------------------------------------------------------------------ choices --- */
enum LfoWave { LW_SINE, LW_TRI, LW_SAW, LW_SQUARE, LW_RANDOM, LW_NOISE, NLFOWAVE };
enum ModDst { MD_VCO2, MD_BOTH, MD_VCO1, NMODDST };
enum PwmSource { PS_ENV1, PS_MAN, PS_LFO, NPWMSOURCE };
enum Osc1Wave { W1_SINE, W1_TRI, W1_SAW, W1_PULSE, W1_SQUARE, W1_NOISE, NOSC1WAVE };
enum Osc2Wave { W2_SINE, W2_SAW, W2_PULSE, W2_LO_SINE, W2_LO_SAW, W2_LO_PULSE, NOSC2WAVE };
enum Slope { SL_24, SL_12, NSLOPE };
enum EnvSrc { ES_ENV2, ES_ENV1, NENVSRC };
enum Polarity { POL_INVERT, POL_NORMAL, NPOLARITY };
enum EnvKeyFollow { KF_OFF, KF_ENV1, KF_ENV2, KF_BOTH, NKEYFOLLOW };
enum Assign { AS_POLY1, AS_POLY2, AS_SOLO, AS_UNISON, NASSIGN };
constexpr int NRANGE = 6;                            // OSC1 RANGE: 64' to 2' (3 = 8')
constexpr int NAMPLFO = 4;
enum KeyMode { KM_WHOLE, KM_DUAL, KM_SPLIT, NKEYMODE };
enum Arp { ARP_OFF, ARP_UP, ARP_DOWN, ARP_UD, ARP_RANDOM, NARP };
enum ArpRate { AR_4, AR_8, AR_8T, AR_16, AR_16T, AR_32, NARPRATE };
enum SeqOrder { SO_NORMAL, SO_REVERSE, SO_ODD, SO_EVEN, SO_ODD_EVEN, SO_EVEN_ODD, SO_RANDOM, NSEQORDER };
enum ChorusMode { CH_OFF, CH_JUNO1, CH_JUNO2, CH_JUNO12, CH_CE1, NCHORUS };
constexpr int NVOICES = 6;
extern const int POLY_VOICES[NVOICES];               // 4 to 24 voices; the JP-08 has 4

/* ------------------------------------------------------------- the parameters --- */
enum PatchParam {
    LFO_RATE, LFO_DELAY, LFO_WAVE, OSC_LFO_MOD, OSC_ENV_MOD, OSC_MOD_DST, PWM, PWM_SRC,
    OSC1_XMOD, OSC1_RANGE, OSC1_WAVE, OSC2_SYNC, OSC2_RANGE, OSC2_TUNE, OSC2_WAVE, MIX,
    HPF, CUTOFF, RESO, SLOPE, ENV_MOD, ENV_MOD_SRC, FLT_LFO_MOD, KEY_FOLLOW, AMP_LEVEL, AMP_LFO_MOD,
    ENV1_A, ENV1_D, ENV1_S, ENV1_R, ENV1_POL, ENV2_A, ENV2_D, ENV2_S, ENV2_R, ENV_KEY_FOLLOW,
    DELAY_LEVEL, DELAY_TIME, DELAY_FEEDBACK, PORTA_SW, PORTA_TIME, ASSIGN, BEND_RANGE,
    NPATCH
};
// Not in a patch, as on the JP-08.
enum PerfParam {
    KEY_MODE, SPLIT_POINT, ARP, ARP_RANGE, ARP_RATE, TEMPO, HOST_SYNC, SEQ_PLAY, SEQ_PATTERN, SEQ_SHUFFLE,
    SEQ_ORDER, SEQ_OFF_STEP, HOLD, CHORUS, CE1_INTENSITY, OCTAVE, TRANSPOSE, MASTER_TUNE, VOICES, QUALITY,
    UNISON_VOICES, UNISON_DETUNE, UNISON_POLY, UNISON_SPREAD,
    NPERF
};
enum Part { UPPER, LOWER, NPART };
constexpr int NPARTPATCH = (int)NPART * (int)NPATCH;
constexpr int NPARAM = NPARTPATCH + (int)NPERF;
constexpr int partParam(int part, int p) { return part * (int)NPATCH + p; }
constexpr int perfParam(int q) { return NPARTPATCH + q; }

enum Kind : uint8_t { K_NUM, K_CHOICE, K_SIGNED, K_BPM, K_NOTE, K_HZ, K_RANGE2, K_TUNE2, K_INDEX, K_CT, K_PCT };

struct ParamDef {
    const char *id;     // the host ID after "u_" or "l_"; keep it stable for saved projects
    const char *name;
    const char *prm;    // the .PRM record name; nullptr when not in a patch
    int lo, hi, def;
    Kind kind;
    const char *const *choice;
};

extern const ParamDef PATCH_PARAMS[NPATCH];
extern const ParamDef PERF_PARAMS[NPERF];
// p: the engine's parameter index.
const ParamDef &paramDef(int p);

void paramText(int p, int v, char *out, int n);

// OSC2 RANGE: 0..255 to semitones from 8', -36..+24.
int osc2Semitones(int v);

// name: the listed name. stored: the file's PATCH_NAME, 16 characters.
constexpr int NAME_LEN = 32, STORED_LEN = 16;
struct Program {
    char name[NAME_LEN];
    char stored[STORED_LEN + 1];
    int16_t p[NPATCH];
};
void programInit(Program &p);

// A patch preset (JP08_PATPRE); upper and lower are slots 0-63.
constexpr int PRESET_NONE = 64, NPRESET = 8, PRESET_NAME_LEN = 32;
struct PatchPreset {
    int upper, lower, keyMode;
    char name[PRESET_NAME_LEN + 1];
};
void presetInit(PatchPreset &p);

// A sequencer pattern (BQ_PTN). gate is a percentage of the step; scale sets the step length.
constexpr int SEQ_STEPS = 16, NPATTERN = 16, PATTERN_NAME_LEN = 32;
enum StepSwitch : uint8_t { ST_OFF, ST_ON, ST_TIE };
enum SeqScale { SS_32, SS_16, SS_8T, SS_16T, NSEQSCALE };
struct Pattern {
    int scale, lastStep;
    uint8_t sw[SEQ_STEPS], note[SEQ_STEPS], velocity[SEQ_STEPS], gate[SEQ_STEPS];
    char name[PATTERN_NAME_LEN + 1];
};
void patternInit(Pattern &p);
} // namespace am
