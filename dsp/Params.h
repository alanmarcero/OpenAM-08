/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), AM-08 changes Alan Marcero */
/* AM-08's parameters. A patch is the JP-08's, in its backup file's order and units: the sliders and knobs 0..255, every
 * switch its stored position (counted from the switch's bottom position, the rotary ones clockwise), so a .PRM file
 * reads in and writes out unchanged. The instrument has two parts, UPPER and LOWER, each playing a patch; the
 * performance controls (key mode, arpeggio, sequencer, chorus, tempo, tuning, voices) come after the two patches: the
 * JP-08 keeps them outside a patch too. */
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
constexpr int NRANGE = 6;                            /* OSC1 RANGE: 64' to 2' (3 = 8') */
constexpr int NAMPLFO = 4;                           /* AMP LFO MOD: 0 to 3 */
/* the performance */
enum KeyMode { KM_WHOLE, KM_DUAL, KM_SPLIT, NKEYMODE };
enum Arp { ARP_OFF, ARP_UP, ARP_DOWN, ARP_UD, ARP_RANDOM, NARP };
enum ArpRate { AR_4, AR_8, AR_8T, AR_16, AR_16T, AR_32, NARPRATE };
enum SeqOrder { SO_NORMAL, SO_REVERSE, SO_ODD, SO_EVEN, SO_ODD_EVEN, SO_EVEN_ODD, SO_RANDOM, NSEQORDER };
enum ChorusMode { CH_OFF, CH_JUNO1, CH_JUNO2, CH_JUNO12, CH_CE1, NCHORUS };
constexpr int NVOICES = 6;
extern const int POLY_VOICES[NVOICES];               /* VOICES: 4 to 24 in fours (the JP-08 has 4) */

/* ------------------------------------------------------------- the parameters --- */
/* a patch: the backup file's 43 lines */
enum PatchParam {
    LFO_RATE, LFO_DELAY, LFO_WAVE, OSC_LFO_MOD, OSC_ENV_MOD, OSC_MOD_DST, PWM, PWM_SRC,
    OSC1_XMOD, OSC1_RANGE, OSC1_WAVE, OSC2_SYNC, OSC2_RANGE, OSC2_TUNE, OSC2_WAVE, MIX,
    HPF, CUTOFF, RESO, SLOPE, ENV_MOD, ENV_MOD_SRC, FLT_LFO_MOD, KEY_FOLLOW, AMP_LEVEL, AMP_LFO_MOD,
    ENV1_A, ENV1_D, ENV1_S, ENV1_R, ENV1_POL, ENV2_A, ENV2_D, ENV2_S, ENV2_R, ENV_KEY_FOLLOW,
    DELAY_LEVEL, DELAY_TIME, DELAY_FEEDBACK, PORTA_SW, PORTA_TIME, ASSIGN, BEND_RANGE,
    NPATCH
};
/* the performance: not in a patch */
enum PerfParam {
    KEY_MODE, SPLIT_POINT, ARP, ARP_RANGE, ARP_RATE, TEMPO, HOST_SYNC, SEQ_PLAY, SEQ_PATTERN, SEQ_SHUFFLE,
    SEQ_ORDER, SEQ_OFF_STEP, HOLD, CHORUS, CE1_INTENSITY, OCTAVE, TRANSPOSE, MASTER_TUNE, VOICES, QUALITY,
    NPERF
};
enum Part { UPPER, LOWER, NPART };
constexpr int NPARTPATCH = (int)NPART * (int)NPATCH;   /* the two parts' patch parameters: first in the engine's list */
constexpr int NPARAM = NPARTPATCH + (int)NPERF;
/* the engine's index of a part's patch parameter, of a performance parameter */
constexpr int partParam(int part, int p) { return part * (int)NPATCH + p; }
constexpr int perfParam(int q) { return NPARTPATCH + q; }

enum Kind : uint8_t { K_NUM, K_CHOICE, K_SIGNED, K_BPM, K_NOTE, K_HZ, K_RANGE2, K_TUNE2, K_INDEX };

struct ParamDef {
    const char *id;     /* the host's id, after the part's "u_" or "l_" (stable: saved projects) */
    const char *name;   /* the host's and the display's name */
    const char *prm;    /* its record in a backup file (nullptr: not in a patch) */
    int lo, hi, def;
    Kind kind;
    const char *const *choice;
};

extern const ParamDef PATCH_PARAMS[NPATCH];
extern const ParamDef PERF_PARAMS[NPERF];
/* any parameter by the engine's index (a part's patch parameter or a performance one) */
const ParamDef &paramDef(int p);

/* the value as the display shows it */
void paramText(int p, int v, char *out, int n);

/* OSC2 RANGE: the JP-08's own table, 0..255 to semitones -36..+24 from 8' (wider steps at the octaves) */
int osc2Semitones(int v);

/* a patch: the name it is listed under, the name its file stores (PATCH_NAME, 16 characters) and its values */
constexpr int NAME_LEN = 32, STORED_LEN = 16;
struct Program {
    char name[NAME_LEN];
    char stored[STORED_LEN + 1];
    int16_t p[NPATCH];
};
void programInit(Program &p);   /* every value at the JP-08's own default (what a file without the record gets) */

/* a patch preset (JP08_PATPRE): the two parts' patch numbers (0-63 the 64 slots, 64 none) and the key mode */
constexpr int PRESET_NONE = 64, NPRESET = 8, PRESET_NAME_LEN = 32;
struct PatchPreset {
    int upper, lower, keyMode;
    char name[PRESET_NAME_LEN + 1];
};
void presetInit(PatchPreset &p);

/* a sequencer pattern (BQ_PTN): 16 steps, each off (0), on (1) or tied to the next (2), with its note, velocity and
 * gate time (percent); SCALE the step's length, LASTSTEP the pattern's last step (0-15) */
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
