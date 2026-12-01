/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alan Marcero (AM-08) */
/* AM-08's engine, alone: the 88 backup files read and written back byte for byte, every patch played at two sample
 * rates, the assign modes, VOICES, the key modes, the arpeggio, the sequencer's patterns, the filter's
 * self-oscillation, the chorus and the delay, and the block size never changing the sound.   engine_tests [--levels] */
#include "Engine.h"
#include "Presets.h"
#include "Prm.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace am;

static int fails = 0;
#define CHECK(c, ...)                                                                                                   \
    do {                                                                                                                \
        if (!(c)) {                                                                                                     \
            std::printf("FAIL: " __VA_ARGS__);                                                                          \
            std::printf("\n");                                                                                          \
            fails++;                                                                                                    \
        }                                                                                                               \
    } while (0)

struct Stats {
    float peak = 0.0f, rms = 0.0f, side = 0.0f;      /* side: the RMS of L - R */
    bool nan = false;
};

static Stats play(Engine &e, float sr, float seconds, int block = 512)
{
    Stats s;
    const int n = (int)(sr * seconds);
    std::vector<float> L((size_t)block), R((size_t)block);
    double sum = 0.0, side = 0.0;
    for (int done = 0; done < n; done += block) {
        const int k = std::min(block, n - done);
        e.render(L.data(), R.data(), k);
        for (int i = 0; i < k; i++) {
            if (!std::isfinite(L[(size_t)i]) || !std::isfinite(R[(size_t)i]))
                s.nan = true;
            s.peak = std::max(s.peak, std::max(std::fabs(L[(size_t)i]), std::fabs(R[(size_t)i])));
            sum += (double)L[(size_t)i] * L[(size_t)i];
            side += (double)(L[(size_t)i] - R[(size_t)i]) * (L[(size_t)i] - R[(size_t)i]);
        }
    }
    s.rms = n > 0 ? (float)std::sqrt(sum / n) : 0.0f;
    s.side = n > 0 ? (float)std::sqrt(side / n) : 0.0f;
    return s;
}

static std::string readFile(const std::string &path)
{
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static std::string patchPath(const char *name, int n)
{
    char path[512];
    std::snprintf(path, sizeof path, "%s/%s%d.PRM", AM_PATCH_DIR, name, n);
    return path;
}

/* a plain sound to test with: a sawtooth through the open filter, the envelope's sustain full */
static Program testPatch(std::initializer_list<std::pair<int, int>> kv)
{
    Program p;
    programInit(p);
    p.p[OSC1_RANGE] = 3;
    p.p[OSC1_WAVE] = W1_SAW;
    p.p[OSC2_RANGE] = 165;
    p.p[OSC2_WAVE] = W2_SAW;
    p.p[MIX] = 128;
    p.p[ENV1_POL] = POL_NORMAL;
    p.p[ENV_MOD_SRC] = ES_ENV1;
    for (auto &x : kv)
        p.p[x.first] = (int16_t)x.second;
    return p;
}

static Engine *fresh(float sr, const Program &p)
{
    static Engine e;
    e = Engine();
    e.prepare(sr);
    e.setPatch(UPPER, p);
    e.setPatch(LOWER, p);
    return &e;
}


/* the pitch of what plays (Hz, from the rising zero crossings over a second) and its brightness (the RMS of the
 * difference between samples against the RMS: higher is brighter) */
static float pitchOf(Engine &e, float sr, float *bright = nullptr)
{
    const int n = (int)sr;
    std::vector<float> L((size_t)n), R((size_t)n);
    e.render(L.data(), R.data(), n);
    int first = -1, last = -1, count = 0;
    double sum = 0.0, diff = 0.0;
    for (int i = 1; i < n; i++) {
        sum += (double)L[(size_t)i] * L[(size_t)i];
        diff += (double)(L[(size_t)i] - L[(size_t)i - 1]) * (L[(size_t)i] - L[(size_t)i - 1]);
        if (L[(size_t)i - 1] < 0.0f && L[(size_t)i] >= 0.0f) {
            if (first < 0)
                first = i;
            last = i;
            count++;
        }
    }
    if (bright)
        *bright = (float)std::sqrt(diff / std::max(sum, 1e-12));
    return count > 1 ? (float)(count - 1) * sr / (float)(last - first) : 0.0f;
}

int main(int argc, char **argv)
{
    const bool levels = argc > 1 && std::strcmp(argv[1], "--levels") == 0;
    const float SR = 44100.0f;

    /* the backup: 64 patches named by slot, 8 presets, 16 patterns, each written back byte for byte */
    CHECK(NFACTORY == 64, "the factory bank has %d patches", NFACTORY);
    int same = 0;
    for (int i = 0; i < NFACTORY; i++) {
        char want[8];
        std::snprintf(want, sizeof want, "%d-%d", i / 8 + 1, i % 8 + 1);
        CHECK(std::strcmp(FACTORY[i].name, want) == 0, "patch %d is named %s", i, FACTORY[i].name);
        const std::string file = readFile(patchPath("JP08_PATCH", i + 1));
        CHECK(!file.empty() && patchWrite(FACTORY[i]) == file, "JP08_PATCH%d: not written back byte for byte", i + 1);
        same += !file.empty() && patchWrite(FACTORY[i]) == file;
    }
    for (int i = 0; i < NPRESET; i++) {
        const std::string file = readFile(patchPath("JP08_PATPRE", i + 1));
        CHECK(!file.empty() && presetWrite(FACTORY_PRESETS[i]) == file, "JP08_PATPRE%d: not written back", i + 1);
        same += !file.empty() && presetWrite(FACTORY_PRESETS[i]) == file;
    }
    for (int i = 0; i < NPATTERN; i++) {
        const std::string file = readFile(patchPath("BQ_PTN", i + 1));
        CHECK(!file.empty() && patternWrite(FACTORY_PATTERNS[i]) == file, "BQ_PTN%d: not written back", i + 1);
        same += !file.empty() && patternWrite(FACTORY_PATTERNS[i]) == file;
    }
    CHECK(same == 88, "%d of the 88 backup files written back byte for byte", same);
    CHECK(FACTORY_PRESETS[5].upper == 38 && FACTORY_PRESETS[5].lower == 28 && FACTORY_PRESETS[5].keyMode == KM_DUAL,
          "patch preset 6: upper %d, lower %d, key mode %d", FACTORY_PRESETS[5].upper, FACTORY_PRESETS[5].lower,
          FACTORY_PRESETS[5].keyMode);
    CHECK(FACTORY_PATTERNS[14].scale == SS_16T && FACTORY_PATTERNS[14].lastStep == 11 && FACTORY_PATTERNS[5].sw[2] == ST_TIE,
          "pattern 15: scale %d, last step %d; pattern 6 step 3: %d", FACTORY_PATTERNS[14].scale,
          FACTORY_PATTERNS[14].lastStep, FACTORY_PATTERNS[5].sw[2]);

    /* the JP-08 reader's rules: a file without a record is none, a record missing or out of range gets the default */
    {
        Program p;
        CHECK(!patchParse("hello\r\nworld", 12, p), "a file with no record reads as a patch");
        const char *odd = "CUTOFF          (300);\r\nRESONANCE       (77);\r\nSOMETHING NEW   (4);";
        CHECK(patchParse(odd, std::strlen(odd), p), "a patch with two known records is not read");
        CHECK(p.p[CUTOFF] == 255 && p.p[RESO] == 77 && p.p[OSC2_TUNE] == 128,
              "an odd patch: cutoff %d (300 is out of range), resonance %d, tune %d", p.p[CUTOFF], p.p[RESO], p.p[OSC2_TUNE]);
    }
    /* OSC2 RANGE: the JP-08's semitone table, its detents at the octaves */
    CHECK(osc2Semitones(0) == -36 && osc2Semitones(30) == -24 && osc2Semitones(91) == -12 && osc2Semitones(165) == 0 &&
              osc2Semitones(227) == 12 && osc2Semitones(255) == 24,
          "OSC2 RANGE: %d %d %d %d %d %d", osc2Semitones(0), osc2Semitones(30), osc2Semitones(91), osc2Semitones(165),
          osc2Semitones(227), osc2Semitones(255));

    /* tuning: A4 at 8' is 440 Hz, a range up doubles it, VCO-2's RANGE 165 is VCO-1's unison, MASTER TUNE moves it */
    {
        const Program sine = testPatch({{OSC1_WAVE, W1_SINE}, {MIX, 0}});
        Engine &e = *fresh(SR, sine);
        e.noteOn(69, 100);
        play(e, SR, 0.2f);
        const float a4 = pitchOf(e, SR);
        Engine &up = *fresh(SR, testPatch({{OSC1_WAVE, W1_SINE}, {MIX, 0}, {OSC1_RANGE, 4}}));
        up.noteOn(69, 100);
        play(up, SR, 0.2f);
        const float a5 = pitchOf(up, SR);
        Engine &two = *fresh(SR, testPatch({{OSC2_WAVE, W2_SINE}, {MIX, 255}, {OSC2_RANGE, 165}}));
        two.noteOn(69, 100);
        play(two, SR, 0.2f);
        const float a4two = pitchOf(two, SR);
        Engine &t433 = *fresh(SR, sine);
        t433.setParam(perfParam(MASTER_TUNE), 433);
        t433.noteOn(69, 100);
        play(t433, SR, 0.2f);
        const float low = pitchOf(t433, SR);
        CHECK(std::fabs(a4 - 440.0f) < 2.0f && std::fabs(a5 - 880.0f) < 4.0f && std::fabs(a4two - 440.0f) < 2.0f &&
                  std::fabs(low - 433.0f) < 2.0f,
              "tuning: A4 %.1f, 4' %.1f, VCO-2 %.1f, MASTER TUNE 433 %.1f", a4, a5, a4two, low);
    }
    /* the CUTOFF knob opens the filter in order (a sawtooth gets brighter all the way up) */
    {
        float last = 0.0f;
        bool rising = true;
        for (int c : {40, 80, 120, 160, 200, 240}) {
            Engine &e = *fresh(SR, testPatch({{CUTOFF, c}, {MIX, 0}}));
            e.noteOn(48, 100);
            play(e, SR, 0.2f);
            float bright = 0.0f;
            pitchOf(e, SR, &bright);
            rising = rising && bright > last;
            last = bright;
        }
        CHECK(rising, "the cutoff knob does not brighten the sound in order");
    }

    /* every patch: a chord (one note in SOLO and UNISON) at 44.1 and 96 kHz: no NaN, no runaway, not silent, quiet
     * after its release */
    if (levels)
        std::printf("patch  assign   peak    rms\n");
    for (int i = 0; i < NFACTORY; i++)
        for (float sr : {44100.0f, 96000.0f}) {
            Engine &e = *fresh(sr, FACTORY[i]);
            const bool poly = FACTORY[i].p[ASSIGN] <= AS_POLY2;
            const std::vector<int> notes = poly ? std::vector<int>{48, 55, 60, 64} : std::vector<int>{45};
            for (int n : notes)
                e.noteOn(n, 100);
            const Stats a = play(e, sr, 1.5f);
            for (int n : notes)
                e.noteOff(n);
            const Stats b = play(e, sr, 16.0f);
            CHECK(!a.nan && !b.nan, "%s @%g: NaN", FACTORY[i].name, sr);
            CHECK(a.peak < 1.6f, "%s @%g: peak %.2f", FACTORY[i].name, sr, a.peak);
            CHECK(a.rms > 0.002f, "%s @%g: too quiet (rms %.4f)", FACTORY[i].name, sr, a.rms);
            CHECK(e.voicesSounding() == 0, "%s @%g: %d voices still sound", FACTORY[i].name, sr, e.voicesSounding());
            if (levels && sr == 44100.0f)
                std::printf("%-5s  %-7s %5.3f  %5.3f\n", FACTORY[i].name, PATCH_PARAMS[ASSIGN].choice[FACTORY[i].p[ASSIGN]],
                            a.peak, a.rms);
        }

    /* the assign modes, 24 voices: POLY1 and POLY2 a voice a key, SOLO one, UNISON every voice on one key */
    {
        const int chord[4] = {48, 55, 60, 64};
        for (int mode : {AS_POLY1, AS_POLY2, AS_SOLO}) {
            Engine &e = *fresh(SR, testPatch({{ASSIGN, mode}}));
            for (int n : chord)
                e.noteOn(n, 100);
            play(e, SR, 0.1f);
            const int want = mode == AS_SOLO ? 1 : 4;
            CHECK(e.voicesSounding() == want, "%s: %d voices for a chord of 4", PATCH_PARAMS[ASSIGN].choice[mode],
                  e.voicesSounding());
        }
        Engine &u = *fresh(SR, testPatch({{ASSIGN, AS_UNISON}}));
        u.noteOn(60, 100);
        play(u, SR, 0.1f);
        CHECK(u.voicesSounding() == 24, "UNISON: %d voices on one key", u.voicesSounding());
        /* POLY2: a key played again gets its own voice back (no other voice is taken) */
        Engine &p2 = *fresh(SR, testPatch({{ASSIGN, AS_POLY2}, {ENV2_R, 200}}));
        p2.noteOn(60, 100);
        play(p2, SR, 0.1f);
        p2.noteOff(60);
        play(p2, SR, 0.05f);
        p2.noteOn(60, 100);
        play(p2, SR, 0.05f);
        CHECK(p2.voicesSounding() == 1, "POLY2: a key played again sounds on %d voices", p2.voicesSounding());
        /* POLY1: the next voice in turn, while the last one's release rings on */
        Engine &p1 = *fresh(SR, testPatch({{ASSIGN, AS_POLY1}, {ENV2_R, 200}}));
        p1.noteOn(60, 100);
        play(p1, SR, 0.1f);
        p1.noteOff(60);
        play(p1, SR, 0.05f);
        p1.noteOn(60, 100);
        play(p1, SR, 0.05f);
        CHECK(p1.voicesSounding() == 2, "POLY1: a key played again sounds on %d voices (its release rings on)",
              p1.voicesSounding());
    }

    /* VOICES: 4 to 24; more keys than voices take the oldest */
    for (int vi = 0; vi < NVOICES; vi++) {
        Engine &e = *fresh(SR, testPatch({}));
        e.setParam(perfParam(VOICES), vi);
        for (int n = 36; n < 36 + 30; n++)
            e.noteOn(n, 100);
        play(e, SR, 0.2f);
        CHECK(e.voicesSounding() == POLY_VOICES[vi], "VOICES %d: %d sound for 30 keys", POLY_VOICES[vi], e.voicesSounding());
    }

    /* the key modes: DUAL two voices a key and half the voices each part; SPLIT LOWER under the split point */
    {
        Engine &d = *fresh(SR, testPatch({}));
        d.setParam(perfParam(KEY_MODE), KM_DUAL);
        d.noteOn(60, 100);
        play(d, SR, 0.1f);
        CHECK(d.voicesSounding() == 2, "DUAL: %d voices for one key", d.voicesSounding());
        Engine &d4 = *fresh(SR, testPatch({}));
        d4.setParam(perfParam(VOICES), 0);
        d4.setParam(perfParam(KEY_MODE), KM_DUAL);
        for (int n : {48, 52, 55})
            d4.noteOn(n, 100);
        play(d4, SR, 0.1f);
        CHECK(d4.voicesSounding() == 4, "DUAL with 4 voices: %d sound for three keys", d4.voicesSounding());

        Program quiet = testPatch({{AMP_LEVEL, 0}});
        Engine &s = *fresh(SR, testPatch({}));
        s.setPatch(LOWER, quiet);
        s.setParam(perfParam(KEY_MODE), KM_SPLIT);
        s.noteOn(48, 100);
        const Stats low = play(s, SR, 0.3f);
        s.noteOff(48);
        play(s, SR, 1.0f);
        s.noteOn(72, 100);
        const Stats high = play(s, SR, 0.3f);
        CHECK(low.rms < 1e-4f && high.rms > 0.01f, "SPLIT: a low key on the silent LOWER %.4f, a high key on UPPER %.4f",
              low.rms, high.rms);
    }

    /* the arpeggio: a short sound held as a chord dies away, arpeggiated it goes on; HOLD keeps it after the keys */
    {
        const Program pluck = testPatch({{ENV2_D, 40}, {ENV2_S, 0}, {ENV2_R, 20}});
        Engine &plain = *fresh(SR, pluck);
        for (int n : {48, 52, 55})
            plain.noteOn(n, 100);
        play(plain, SR, 1.0f);
        const Stats still = play(plain, SR, 1.0f);
        Engine &arp = *fresh(SR, pluck);
        arp.setParam(perfParam(HOST_SYNC), 0);
        arp.setParam(perfParam(ARP), ARP_UP);
        for (int n : {48, 52, 55})
            arp.noteOn(n, 100);
        play(arp, SR, 1.0f);
        const Stats running = play(arp, SR, 1.0f);
        CHECK(still.rms < 0.002f && running.rms > 0.004f, "ARPEGGIO: a held chord %.4f, arpeggiated %.4f", still.rms,
              running.rms);
        arp.setParam(perfParam(HOLD), 1);
        for (int n : {48, 52, 55})
            arp.noteOff(n);
        const Stats held = play(arp, SR, 1.0f);
        arp.setParam(perfParam(HOLD), 0);
        play(arp, SR, 1.0f);
        const Stats after = play(arp, SR, 0.5f);
        CHECK(held.rms > 0.004f && after.rms < 0.002f, "ARPEGGIO HOLD: held %.4f, after %.4f", held.rms, after.rms);
    }

    /* the sequencer: every pattern plays with no key held, its steps go round at the tempo, and it stops */
    for (int pt = 0; pt < NPATTERN; pt++) {
        Engine &e = *fresh(SR, testPatch({}));
        for (int i = 0; i < NPATTERN; i++)
            e.setPattern(i, FACTORY_PATTERNS[i]);
        e.setParam(perfParam(HOST_SYNC), 0);
        e.setParam(perfParam(SEQ_PATTERN), pt);
        e.setParam(perfParam(SEQ_PLAY), 1);
        const Stats s = play(e, SR, 2.0f);
        const int step = e.seqStep();
        CHECK(!s.nan && s.rms > 0.005f, "pattern %d: rms %.4f", pt + 1, s.rms);
        CHECK(step >= 0 && step <= FACTORY_PATTERNS[pt].lastStep, "pattern %d: step %d", pt + 1, step);
        e.setParam(perfParam(SEQ_PLAY), 0);
        play(e, SR, 3.0f);
        CHECK(e.voicesSounding() == 0, "pattern %d: %d voices after STOP", pt + 1, e.voicesSounding());
    }
    {
        /* 120 BPM in sixteenths: eight steps a second */
        Engine &e = *fresh(SR, testPatch({}));
        e.setPattern(0, FACTORY_PATTERNS[0]);
        e.setParam(perfParam(HOST_SYNC), 0);
        e.setParam(perfParam(SEQ_PLAY), 1);
        play(e, SR, 1.0f + 0.5f / 8.0f);
        CHECK(e.seqStep() == 8, "the sequencer at 120 BPM: step %d after a second (8 wanted)", e.seqStep());
    }

    /* the VCF rings on its own at full RESONANCE (VCO-2 a 0.3 Hz LFO under a high HPF: nothing else gets through) */
    {
        const Program ring = testPatch({{MIX, 255}, {OSC2_WAVE, W2_LO_SINE}, {OSC2_RANGE, 0}, {HPF, 255}, {CUTOFF, 150},
                                        {RESO, 255}});
        Engine &e = *fresh(SR, ring);
        e.noteOn(60, 127);
        play(e, SR, 1.0f);
        const Stats on = play(e, SR, 1.0f);
        Engine &q = *fresh(SR, testPatch({{MIX, 255}, {OSC2_WAVE, W2_LO_SINE}, {OSC2_RANGE, 0}, {HPF, 255}, {CUTOFF, 150}}));
        q.noteOn(60, 127);
        play(q, SR, 1.0f);
        const Stats off = play(q, SR, 1.0f);
        CHECK(on.rms > 0.02f && off.rms < 0.002f, "self-oscillation: RES 255 %.4f, RES 0 %.4f", on.rms, off.rms);
    }

    /* the chorus: OFF leaves the voices in the middle, JUNO and CE-1 spread them */
    for (int mode : {CH_OFF, CH_JUNO1, CH_JUNO2, CH_JUNO12, CH_CE1}) {
        Engine &e = *fresh(SR, testPatch({}));
        e.setParam(perfParam(CHORUS), mode);
        e.noteOn(60, 100);
        const Stats s = play(e, SR, 1.0f);
        const bool wide = s.side > 0.01f * s.rms + 1e-5f;
        CHECK(!s.nan && wide == (mode != CH_OFF), "chorus %d: side %.4f against %.4f", mode, s.side, s.rms);
    }

    /* the delay: a short note comes back after it has died away */
    {
        const Program blip = testPatch({{ENV2_D, 30}, {ENV2_S, 0}, {ENV2_R, 10}, {DELAY_LEVEL, 15}, {DELAY_TIME, 10},
                                        {DELAY_FEEDBACK, 8}});
        Engine &e = *fresh(SR, blip);
        e.noteOn(60, 127);
        play(e, SR, 0.05f);
        e.noteOff(60);
        play(e, SR, 0.2f);
        const Stats echo = play(e, SR, 1.0f);
        Program dry = blip;
        dry.p[DELAY_LEVEL] = 0;
        Engine &d = *fresh(SR, dry);
        d.noteOn(60, 127);
        play(d, SR, 0.05f);
        d.noteOff(60);
        play(d, SR, 0.2f);
        const Stats none = play(d, SR, 1.0f);
        CHECK(echo.rms > 0.003f && none.rms < 1e-4f, "delay: echoes %.4f, without %.4f", echo.rms, none.rms);
    }

    /* the block size never changes the sound */
    {
        std::vector<float> ref;
        for (int block : {512, 1, 7, 64, 333}) {
            Engine &e = *fresh(SR, FACTORY[10]);
            e.setParam(perfParam(CHORUS), CH_JUNO1);
            e.noteOn(60, 100);
            e.noteOn(67, 90);
            std::vector<float> L(8192), R(8192);
            for (int done = 0; done < 8192; done += block)
                e.render(L.data() + done, R.data() + done, std::min(block, 8192 - done));
            if (ref.empty()) {
                ref = L;
                continue;
            }
            bool equal = true;
            for (size_t i = 0; i < L.size(); i++)
                equal = equal && L[i] == ref[i];
            CHECK(equal, "block %d: not the same sound as block 512", block);
        }
    }

    if (fails == 0)
        std::printf("all engine tests passed\n");
    return fails == 0 ? 0 : 1;
}
