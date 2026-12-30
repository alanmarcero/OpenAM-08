/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alan Marcero (AM-08) */
// Engine tests, without JUCE.
//   engine_tests [--levels]   (--levels prints each factory patch's peak and RMS)
#include "Engine.h"
#include "UnisonAudio.h"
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
    float peak = 0.0f, rms = 0.0f, side = 0.0f;      // side: the RMS of L - R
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

// A plain test sound: two sawtooths, the filter open, full sustain.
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


// Pitch in Hz from the rising zero crossings over one second.
// bright: the RMS of the sample differences over the RMS; higher is brighter.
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

    {
        Program p;
        CHECK(!patchParse("hello\r\nworld", 12, p), "a file with no record reads as a patch");
        const char *odd = "CUTOFF          (300);\r\nRESONANCE       (77);\r\nSOMETHING NEW   (4);";
        CHECK(patchParse(odd, std::strlen(odd), p), "a patch with two known records is not read");
        CHECK(p.p[CUTOFF] == 255 && p.p[RESO] == 77 && p.p[OSC2_TUNE] == 128,
              "an odd patch: cutoff %d (300 is out of range), resonance %d, tune %d", p.p[CUTOFF], p.p[RESO], p.p[OSC2_TUNE]);
    }
    CHECK(osc2Semitones(0) == -36 && osc2Semitones(30) == -24 && osc2Semitones(91) == -12 && osc2Semitones(165) == 0 &&
              osc2Semitones(227) == 12 && osc2Semitones(255) == 24,
          "OSC2 RANGE: %d %d %d %d %d %d", osc2Semitones(0), osc2Semitones(30), osc2Semitones(91), osc2Semitones(165),
          osc2Semitones(227), osc2Semitones(255));

    // Tuning: A4 at 8' is 440 Hz; VCO-2 RANGE 165 is unison with VCO-1.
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

    // Every patch plays a chord (one note in SOLO and UNISON) at 44.1 and 96 kHz.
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
            const Stats b = play(e, sr, FACTORY[i].p[ENV2_R] > 180 ? 32.0f : 16.0f);
            CHECK(!a.nan && !b.nan, "%s @%g: NaN", FACTORY[i].name, sr);
            CHECK(a.peak < 1.6f, "%s @%g: peak %.2f", FACTORY[i].name, sr, a.peak);
            CHECK(a.rms > 0.002f, "%s @%g: too quiet (rms %.4f)", FACTORY[i].name, sr, a.rms);
            CHECK(e.voicesSounding() == 0, "%s @%g: %d voices still sound", FACTORY[i].name, sr, e.voicesSounding());
            if (levels && sr == 44100.0f)
                std::printf("%-5s  %-7s %5.3f  %5.3f\n", FACTORY[i].name, PATCH_PARAMS[ASSIGN].choice[FACTORY[i].p[ASSIGN]],
                            a.peak, a.rms);
        }

    // All 8 FACTORY_PRESETS slots (slot 6 is populated Dual 38/28; other 7 are PRESET_NONE=64 per JP-08 backup).
    for (int pi = 0; pi < NPRESET; pi++) {
        const PatchPreset &pr = FACTORY_PRESETS[pi];
        CHECK(pr.upper == PRESET_NONE || (pr.upper >= 0 && pr.upper < NFACTORY),
              "preset %d: invalid upper slot %d", pi + 1, pr.upper);
        CHECK(pr.lower == PRESET_NONE || (pr.lower >= 0 && pr.lower < NFACTORY),
              "preset %d: invalid lower slot %d", pi + 1, pr.lower);
        const int upperSlot = (pr.upper >= 0 && pr.upper < NFACTORY) ? pr.upper : 0;
        const int lowerSlot = (pr.lower >= 0 && pr.lower < NFACTORY) ? pr.lower : upperSlot;
        for (float sr : {44100.0f, 48000.0f, 96000.0f}) {
            Engine &e = *fresh(sr, FACTORY[upperSlot]);
            e.setPatch(LOWER, FACTORY[lowerSlot]);
            e.setParam(perfParam(KEY_MODE), pr.keyMode);
            const std::vector<int> notes = pr.keyMode == KM_SPLIT ? std::vector<int>{48, 72} : std::vector<int>{48, 55, 60, 64};
            for (int n : notes)
                e.noteOn(n, 100);
            const Stats a = play(e, sr, 1.5f);
            for (int n : notes)
                e.noteOff(n);
            const float tailSec = (FACTORY[upperSlot].p[ENV2_R] > 180 || FACTORY[lowerSlot].p[ENV2_R] > 180) ? 32.0f : 16.0f;
            const Stats b = play(e, sr, tailSec);
            CHECK(!a.nan && !b.nan, "preset %d (%s) @%g: NaN", pi + 1, pr.name, sr);
            CHECK(a.peak < 1.6f, "preset %d (%s) @%g: peak %.2f", pi + 1, pr.name, sr, a.peak);
            CHECK(a.rms > 0.002f, "preset %d (%s) @%g: too quiet (rms %.4f)", pi + 1, pr.name, sr, a.rms);
            CHECK(e.voicesSounding() == 0, "preset %d (%s) @%g: %d voices still sound", pi + 1, pr.name, sr,
                  e.voicesSounding());
        }
    }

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
        Engine &u = *fresh(SR, testPatch({{ASSIGN, AS_UNISON}, {OSC1_WAVE, W1_SINE}, {MIX, 0}, {ENV2_R, 20}}));
        u.noteOn(48, 100);
        play(u, SR, 0.1f);
        CHECK(u.voicesSounding() == 4, "UNISON: %d voices on one key (default 4)", u.voicesSounding());
        // JP-08 dynamic split UNISON: a 3-note chord divides 4 voices across all 3 keys; releasing keys releases only theirs.
        u.noteOn(52, 100);
        u.noteOn(55, 100);
        play(u, SR, 0.1f);
        CHECK(u.voicesSounding() == 4, "UNISON split 3-note chord: %d voices (4 wanted)", u.voicesSounding());
        u.noteOff(48);
        u.noteOff(52);
        play(u, SR, 0.5f);
        const float g3Hz = pitchOf(u, SR);
        CHECK(u.voicesSounding() == 1 && std::fabs(g3Hz - 196.0f) < 3.0f,
              "UNISON split after releasing C3+E3: %d voices at %.1f Hz (1 voice at ~196 Hz wanted)",
              u.voicesSounding(), g3Hz);
        u.noteOff(55);
        play(u, SR, 0.5f);
        CHECK(u.voicesSounding() == 0, "UNISON split after all keys up: %d voices", u.voicesSounding());
        // POLY2: a repeated key gets its own voice back.
        Engine &p2 = *fresh(SR, testPatch({{ASSIGN, AS_POLY2}, {ENV2_R, 200}}));
        p2.noteOn(60, 100);
        play(p2, SR, 0.1f);
        p2.noteOff(60);
        play(p2, SR, 0.05f);
        p2.noteOn(60, 100);
        play(p2, SR, 0.05f);
        CHECK(p2.voicesSounding() == 1, "POLY2: a key played again sounds on %d voices", p2.voicesSounding());
        // POLY1: a repeated key takes the next voice; the last voice's release continues.
        Engine &p1 = *fresh(SR, testPatch({{ASSIGN, AS_POLY1}, {ENV2_R, 200}}));
        p1.noteOn(60, 100);
        play(p1, SR, 0.1f);
        p1.noteOff(60);
        play(p1, SR, 0.05f);
        p1.noteOn(60, 100);
        play(p1, SR, 0.05f);
        CHECK(p1.voicesSounding() == 2, "POLY1: a key played again sounds on %d voices (its release rings on)",
              p1.voicesSounding());
        // SOLO uses low-note priority (Jupiter-8 owner's manual p.12).
        Engine &solo = *fresh(SR, testPatch({{ASSIGN, AS_SOLO}, {OSC1_WAVE, W1_SINE}, {MIX, 0}}));
        solo.noteOn(60, 100);
        solo.noteOn(67, 100);
        play(solo, SR, 0.2f);
        const float c4HeldG4 = pitchOf(solo, SR);
        solo.noteOff(60);
        play(solo, SR, 0.2f);
        const float g4Alone = pitchOf(solo, SR);
        solo.noteOn(60, 100);
        play(solo, SR, 0.2f);
        const float g4HeldC4 = pitchOf(solo, SR);
        CHECK(std::fabs(c4HeldG4 - 261.6f) < 2.0f && std::fabs(g4Alone - 392.0f) < 3.0f &&
                  std::fabs(g4HeldC4 - 261.6f) < 2.0f,
              "SOLO low-note priority: C4 then G4 %.1f Hz, C4 up %.1f Hz, C4 again %.1f Hz", c4HeldG4, g4Alone,
              g4HeldC4);
    }

    // VOICES 4 to 24: extra keys take the oldest voices.
    for (int vi = 0; vi < NVOICES; vi++) {
        Engine &e = *fresh(SR, testPatch({}));
        e.setParam(perfParam(VOICES), vi);
        for (int n = 36; n < 36 + 30; n++)
            e.noteOn(n, 100);
        play(e, SR, 0.2f);
        CHECK(e.voicesSounding() == POLY_VOICES[vi], "VOICES %d: %d sound for 30 keys", POLY_VOICES[vi], e.voicesSounding());
    }

    // DUAL: half the voices per part. SPLIT: LOWER below the split point.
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

    // Start 30 ms before a sixteenth or one sample past the midpoint, inside a partial DSP chunk.
    for (int lead : {1323, 2755}) {
        Engine &arp = *fresh(SR, testPatch({}));
        arp.setParam(perfParam(HOST_SYNC), 1);
        arp.setParam(perfParam(ARP_RATE), 3);
        arp.setParam(perfParam(ARP), ARP_UP);
        float left[6], right[6];
        arp.render(left, right, 3);
        arp.host(true, 0.25 - 2.0 * (lead + 6) / SR, 120.0);
        arp.beginRenderBlock();
        arp.render(left, right, 6);
        arp.noteOn(60, 100);
        play(arp, SR, 0.04f);
        CHECK(arp.midiOutEventsCount() == 1 && arp.midiOutEvents()[0].noteOn,
              "synced arp cut off or repeated the first key at the nearby clock edge");
        play(arp, SR, 0.04f);
        CHECK(arp.midiOutEventsCount() == 2 && !arp.midiOutEvents()[1].noteOn,
              "synced arp restarted before the first gate had finished");
        play(arp, SR, 0.12f);
        CHECK(arp.midiOutEventsCount() == 3 && !arp.midiOutEvents()[1].noteOn && arp.midiOutEvents()[2].noteOn,
              "synced arp missed the following sixteenth");
        arp.noteOff(60);
        arp.noteOn(60, 100);
        CHECK(arp.midiOutEventsCount() == 5 && !arp.midiOutEvents()[3].noteOn && arp.midiOutEvents()[4].noteOn,
              "synced arp lost a deliberate fast restrike");
    }

    // ARPEGGIO keeps a short sound going while the chord is held; HOLD keeps it after key-up.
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

    // Every pattern plays with no key held, then stops.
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
        // 120 BPM in sixteenths is eight steps per second.
        Engine &e = *fresh(SR, testPatch({}));
        e.setPattern(0, FACTORY_PATTERNS[0]);
        e.setParam(perfParam(HOST_SYNC), 0);
        e.setParam(perfParam(SEQ_PLAY), 1);
        play(e, SR, 1.0f + 0.5f / 8.0f);
        CHECK(e.seqStep() == 8, "the sequencer at 120 BPM: step %d after a second (8 wanted)", e.seqStep());
    }

    // The VCF self-oscillates at full RESONANCE. The 0.3 Hz VCO-2 under a high HPF adds no other sound.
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

    for (int mode : {CH_OFF, CH_JUNO1, CH_JUNO2, CH_JUNO12, CH_CE1}) {
        Engine &e = *fresh(SR, testPatch({}));
        e.setParam(perfParam(CHORUS), mode);
        e.noteOn(60, 100);
        const Stats s = play(e, SR, 1.0f);
        const bool wide = s.side > 0.01f * s.rms + 1e-5f;
        CHECK(!s.nan && wide == (mode != CH_OFF), "chorus %d: side %.4f against %.4f", mode, s.side, s.rms);
    }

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

    {
        CHECK(openam_unison::Settings{}.model == 1, "AnalogUnison default model should be 1 (Analog 60%%)");
        {
            const double p0 = openam_unison::pan(0, 2);
            const double p1 = openam_unison::pan(1, 2);
            CHECK(std::fabs(p0 + 0.70710678) < 1e-6 && std::fabs(p1 - 0.70710678) < 1e-6
                      && std::fabs((p0 * p0 + p1 * p1) * 0.5 - 0.5) < 1e-6,
                  "Analog 2-voice pan should be +/-0.70710678 (meanSq=0.500)");
        }
        const auto stack = [SR](int model, float body, int mix, bool sync) {
            auto &engine = *fresh(SR, testPatch({{ASSIGN, AS_UNISON}, {MIX, mix}, {OSC2_TUNE, 139}, {OSC2_SYNC, sync}}));
            engine.setParam(perfParam(UNISON_VOICES), 8);
            engine.setAnalogUnison(model, 1.0f, body);
            engine.noteOn(60, 100);
            std::vector<float> left(96000), right(96000);
            engine.render(left.data(), right.data(), 96000);
            return left;
        };
        const auto saw = stack(1, 1, 0, false);
        const double dip = unison_test::dipDb(saw);
        CHECK(dip > -7.0 && dip > unison_test::dipDb(stack(0, 1, 0, false)), "analog 08 dip %.2f", dip);
        CHECK(stack(1, 1, 128, false) == stack(1, 0, 128, false), "balanced VCOs must retain their beating");
        CHECK(stack(1, 1, 0, true) == stack(1, 0, 0, true), "oscillator sync should bypass Body");

        auto &held = *fresh(SR, testPatch({{ASSIGN, AS_UNISON}, {ENV2_R, 255}}));
        held.setAnalogUnison(1, 1, 1);
        held.setParam(perfParam(UNISON_VOICES), 4);
        held.noteOn(60, 100);
        play(held, SR, 0.1f);
        held.setParam(perfParam(UNISON_VOICES), 16);
        CHECK(!play(held, SR, 0.02f).nan && held.voicesSounding() == 16, "Analog expansion while held");
        held.setParam(perfParam(UNISON_VOICES), 4);
        CHECK(!play(held, SR, 0.02f).nan && held.voicesSounding() == 4, "Remove voices independently of release");
        held.noteOff(60);
        play(held, SR, 0.05f);
        CHECK(held.voicesSounding() == 4, "A real note-off still uses the patch release");
    }

    // Variable mono unison (2..24 voices), RMS balance, and live voice-count changes.
    {
        float rms4 = 0.0f, rms24 = 0.0f;
        for (int uv : {2, 4, 8, 12, 16, 24}) {
            Engine &e = *fresh(SR, testPatch({{ASSIGN, AS_UNISON}, {ENV2_R, 20}}));
            e.setParam(perfParam(UNISON_VOICES), uv);
            e.noteOn(60, 100);
            const Stats s = play(e, SR, 0.3f);
            CHECK(!s.nan && s.peak < 1.6f && s.rms > 0.01f, "mono unison %dV: peak %.3f rms %.4f", uv, s.peak, s.rms);
            CHECK(e.voicesSounding() == uv, "mono unison %dV: %d voices sounding", uv, e.voicesSounding());
            if (uv == 4)
                rms4 = s.rms;
            if (uv == 24)
                rms24 = s.rms;
            e.noteOff(60);
            play(e, SR, 0.5f);
            CHECK(e.voicesSounding() == 0, "mono unison %dV: %d voices after release", uv, e.voicesSounding());
        }
        CHECK(rms24 < rms4 * 1.8f && rms24 > rms4 * 0.5f, "unison RMS balance: 4V %.4f vs 24V %.4f", rms4, rms24);

        Engine &live = *fresh(SR, testPatch({{ASSIGN, AS_UNISON}, {ENV2_R, 20}}));
        live.setParam(perfParam(UNISON_VOICES), 4);
        live.noteOn(60, 100);
        play(live, SR, 0.1f);
        CHECK(live.voicesSounding() == 4, "live unison start: %d voices", live.voicesSounding());
        live.setParam(perfParam(UNISON_VOICES), 16);
        play(live, SR, 0.1f);
        CHECK(live.voicesSounding() == 16, "live unison expand to 16: %d voices", live.voicesSounding());
        live.setParam(perfParam(UNISON_VOICES), 3);
        play(live, SR, 0.5f);
        CHECK(live.voicesSounding() == 3, "live unison shrink to 3: %d voices", live.voicesSounding());
        live.noteOff(60);
        play(live, SR, 0.5f);
        CHECK(live.voicesSounding() == 0, "live unison after release: %d voices", live.voicesSounding());
    }

    // Unison detune: 0 ct vs 50 ct changes the rendered waveform, and live detune modulates cleanly.
    {
        const Program p = testPatch({{ASSIGN, AS_UNISON}, {OSC1_WAVE, W1_SINE}, {MIX, 0}});
        auto capture = [&](int detune) {
            Engine &e = *fresh(SR, p);
            e.setParam(perfParam(UNISON_VOICES), 8);
            e.setParam(perfParam(UNISON_DETUNE), detune);
            e.noteOn(69, 100);
            std::vector<float> L(16384), R(16384);
            e.render(L.data(), R.data(), (int)L.size());
            return L;
        };
        const std::vector<float> d0 = capture(0), d50 = capture(50);
        double diff = 0.0, ref = 0.0;
        for (size_t i = 0; i < d0.size(); i++) {
            const double delta = (double)d0[i] - (double)d50[i];
            diff += delta * delta;
            ref += (double)d0[i] * (double)d0[i];
        }
        CHECK(diff > 0.1 * ref, "unison detune 0 vs 50 ct: diff %.4f vs ref %.4f", diff, ref);

        Engine &mod = *fresh(SR, p);
        mod.setParam(perfParam(UNISON_VOICES), 8);
        mod.setParam(perfParam(UNISON_DETUNE), 0);
        mod.noteOn(69, 100);
        const Stats s0 = play(mod, SR, 0.2f);
        mod.setParam(perfParam(UNISON_DETUNE), 50);
        const Stats s1 = play(mod, SR, 0.2f);
        CHECK(!s0.nan && !s1.nan && s1.rms > 0.01f, "live unison detune modulation failed");
    }

    // Poly unison: chords, partial release, VOICES cap, pool stealing, HOLD, DUAL/SPLIT, live toggle.
    {
        Engine &e = *fresh(SR, testPatch({{ASSIGN, AS_UNISON}, {ENV2_R, 20}}));
        e.setParam(perfParam(UNISON_VOICES), 6);
        e.setParam(perfParam(UNISON_POLY), 1);
        for (int n : {48, 52, 55})
            e.noteOn(n, 100);
        const Stats chord = play(e, SR, 0.2f);
        CHECK(!chord.nan && chord.peak < 1.6f && e.voicesSounding() == 18, "poly unison 3-note 6V chord: %d voices",
              e.voicesSounding());
        e.noteOff(52);
        play(e, SR, 0.5f);
        CHECK(e.voicesSounding() == 12, "poly unison partial release: %d voices remain (12 wanted)", e.voicesSounding());
        e.noteOff(48);
        e.noteOff(55);
        play(e, SR, 0.5f);
        CHECK(e.voicesSounding() == 0, "poly unison full release: %d voices remain", e.voicesSounding());

        // VOICES cap (4 notes * 6 unison = 24 voices) with clean whole-note stealing.
        Engine &cap = *fresh(SR, testPatch({{ASSIGN, AS_UNISON}, {ENV2_R, 20}}));
        cap.setParam(perfParam(VOICES), 0);
        cap.setParam(perfParam(UNISON_VOICES), 6);
        cap.setParam(perfParam(UNISON_POLY), 1);
        for (int n : {48, 50, 52, 53, 55, 57}) {
            cap.noteOn(n, 100);
            play(cap, SR, 0.02f);
        }
        play(cap, SR, 0.1f);
        CHECK(cap.voicesSounding() == 24, "poly unison VOICES 4 cap: %d voices (24 wanted)", cap.voicesSounding());
        for (int n : {48, 50, 52, 53, 55, 57})
            cap.noteOff(n);
        play(cap, SR, 0.5f);
        CHECK(cap.voicesSounding() == 0, "poly unison VOICES 4 cap after release: %d voices", cap.voicesSounding());

        // Pool stealing at max 24 unison voices (VOICE_POOL / 24 = 8 note groups = 192 voices).
        Engine &big = *fresh(SR, testPatch({{ASSIGN, AS_UNISON}, {ENV2_R, 20}}));
        big.setParam(perfParam(UNISON_VOICES), 24);
        big.setParam(perfParam(UNISON_POLY), 1);
        for (int n = 48; n < 58; n++) {
            big.noteOn(n, 100);
            play(big, SR, 0.02f);
        }
        const Stats full = play(big, SR, 0.1f);
        CHECK(!full.nan && full.peak < 1.6f && big.voicesSounding() == VOICE_POOL,
              "poly unison 24V pool steal: %d voices, peak %.3f", big.voicesSounding(), full.peak);
        for (int n = 48; n < 58; n++)
            big.noteOff(n);
        play(big, SR, 0.5f);
        CHECK(big.voicesSounding() == 0, "poly unison 24V pool after release: %d voices", big.voicesSounding());

        // HOLD in poly unison.
        Engine &h = *fresh(SR, testPatch({{ASSIGN, AS_UNISON}, {ENV2_R, 20}}));
        h.setParam(perfParam(UNISON_VOICES), 4);
        h.setParam(perfParam(UNISON_POLY), 1);
        h.setParam(perfParam(HOLD), 1);
        h.noteOn(60, 100);
        h.noteOn(64, 100);
        play(h, SR, 0.1f);
        h.noteOff(60);
        h.noteOff(64);
        play(h, SR, 0.2f);
        CHECK(h.voicesSounding() == 8, "poly unison HOLD: %d voices kept", h.voicesSounding());
        h.setParam(perfParam(HOLD), 0);
        play(h, SR, 0.5f);
        CHECK(h.voicesSounding() == 0, "poly unison HOLD off: %d voices remain", h.voicesSounding());

        // DUAL and SPLIT in poly unison.
        Engine &dual = *fresh(SR, testPatch({{ASSIGN, AS_UNISON}, {ENV2_R, 20}}));
        dual.setParam(perfParam(KEY_MODE), KM_DUAL);
        dual.setParam(perfParam(UNISON_VOICES), 4);
        dual.setParam(perfParam(UNISON_POLY), 1);
        dual.noteOn(60, 100);
        dual.noteOn(64, 100);
        play(dual, SR, 0.1f);
        CHECK(dual.voicesSounding() == 16, "DUAL poly unison 2 notes x 4V x 2 parts: %d voices", dual.voicesSounding());
        dual.setParam(perfParam(UNISON_POLY), 0);
        play(dual, SR, 0.5f);
        CHECK(dual.voicesSounding() == 0, "toggle UNISON_POLY off: %d voices remain", dual.voicesSounding());

        Engine &sp = *fresh(SR, testPatch({{ASSIGN, AS_UNISON}, {ENV2_R, 20}}));
        sp.setPatch(LOWER, testPatch({{ASSIGN, AS_UNISON}, {AMP_LEVEL, 0}, {ENV2_R, 20}}));
        sp.setParam(perfParam(KEY_MODE), KM_SPLIT);
        sp.setParam(perfParam(UNISON_VOICES), 4);
        sp.setParam(perfParam(UNISON_POLY), 1);
        sp.noteOn(48, 100);
        const Stats spLow = play(sp, SR, 0.2f);
        sp.noteOff(48);
        play(sp, SR, 0.5f);
        sp.noteOn(72, 100);
        const Stats spHigh = play(sp, SR, 0.2f);
        CHECK(spLow.rms < 1e-4f && spHigh.rms > 0.01f && sp.voicesSounding() == 4,
              "SPLIT poly unison: low %.4f, high %.4f, voices %d", spLow.rms, spHigh.rms, sp.voicesSounding());
    }

    // Stereo unison pan spread: 0% is exact mono, 100% is wide stereo, live update works, non-unison stays mono.
    {
        Engine &m = *fresh(SR, testPatch({{ASSIGN, AS_UNISON}}));
        m.setParam(perfParam(UNISON_VOICES), 8);
        m.setParam(perfParam(UNISON_DETUNE), 15);
        m.setParam(perfParam(UNISON_SPREAD), 0);
        m.noteOn(60, 100);
        const Stats mono = play(m, SR, 0.4f);
        CHECK(!mono.nan && mono.side == 0.0f && mono.rms > 0.01f, "unison spread 0%%: side %.6f rms %.4f", mono.side,
              mono.rms);
        m.setParam(perfParam(UNISON_SPREAD), 100);
        const Stats wide = play(m, SR, 0.4f);
        CHECK(!wide.nan && wide.side > 0.1f * wide.rms, "unison spread 100%% live: side %.4f vs rms %.4f", wide.side,
              wide.rms);
        m.setAnalogUnison(1, 1, 1);
        m.setParam(perfParam(UNISON_SPREAD), 0);
        m.setStereoVoiceSpread(1.0f);
        const Stats global = play(m, SR, 0.4f);
        CHECK(!global.nan && global.side > 0.1f * global.rms, "Global spread should widen the Analog stack");

        Engine &poly = *fresh(SR, testPatch({{ASSIGN, AS_POLY1}}));
        poly.setParam(perfParam(UNISON_SPREAD), 100);
        poly.noteOn(60, 100);
        const Stats polyMono = play(poly, SR, 0.3f);
        CHECK(polyMono.side == 0.0f, "POLY1 with unison spread 100%%: side %.6f (0 wanted)", polyMono.side);
    }

    // Regressions: ZDF self-osc invariance, delay drain, prepare reset, >32 keys, OS bounds, hard-sync narrow pulse
    {
        auto selfOscPitch = [SR](int os) {
            Engine &e = *fresh(SR, testPatch({{OSC1_WAVE, W1_SINE}, {MIX, 0}, {CUTOFF, 195}, {RESO, 255},
                                              {HPF, 0}, {ENV_MOD, 0}, {KEY_FOLLOW, 0}, {ENV2_A, 0}, {ENV2_S, 255}}));
            e.setQualityOverride(os);
            e.noteOn(60, 1);
            play(e, SR, 0.35f);
            return pitchOf(e, SR);
        };
        const float f1 = selfOscPitch(1), f2 = selfOscPitch(2), f4 = selfOscPitch(4);
        const float ct14 = f1 > 0.0f && f4 > 0.0f ? 1200.0f * std::log2(f1 / f4) : 9999.0f;
        const float ct24 = f2 > 0.0f && f4 > 0.0f ? 1200.0f * std::log2(f2 / f4) : 9999.0f;
        CHECK(std::fabs(ct14) < 15.0f && std::fabs(ct24) < 15.0f,
              "ZDF self-osc OS drift: 1x=%.1f 2x=%.1f 4x=%.1f (%.1fct / %.1fct)", f1, f2, f4, ct14, ct24);

        Engine &d = *fresh(SR, testPatch({{CUTOFF, 255}, {ENV2_A, 0}, {ENV2_D, 15}, {ENV2_S, 0}, {ENV2_R, 10},
                                          {DELAY_LEVEL, 15}, {DELAY_TIME, 8}, {DELAY_FEEDBACK, 8}}));
        d.noteOn(60, 127);
        play(d, SR, 0.08f);
        d.noteOff(60);
        play(d, SR, 0.10f);
        d.setParam(partParam(UPPER, DELAY_LEVEL), 0);
        play(d, SR, 3.0f);
        d.setParam(partParam(UPPER, DELAY_LEVEL), 15);
        const Stats zombie = play(d, SR, 0.8f);
        CHECK(zombie.peak < 0.01f, "delay zombie echo after 3s drain: peak %.4f", zombie.peak);

        Engine &p = *fresh(SR, testPatch({{ASSIGN, AS_SOLO}}));
        p.noteOn(60, 127);
        play(p, SR, 0.05f);
        p.prepare(SR);
        p.noteOn(60, 127);
        const Stats afterPrep = play(p, SR, 0.08f);
        CHECK(afterPrep.rms > 0.01f, "prepare() mid-note silenced note 60 (rms %.5f)", afterPrep.rms);

        Engine &k = *fresh(SR, testPatch({{ENV2_R, 0}}));
        for (int n = 10; n < 60; n++) k.noteOn(n, 100);
        for (int n = 10; n < 60; n++) k.noteOff(n);
        play(k, SR, 0.4f);
        CHECK(k.voicesSounding() == 0, "50-key release hung %d voices", k.voicesSounding());

        for (int q : {-1, 0, 1, 2, 3, 4, 8, 16}) {
            Engine &eq = *fresh(SR, testPatch({}));
            eq.setQualityOverride(q);
            eq.noteOn(60, 100);
            const Stats st = play(eq, SR, 0.03f);
            CHECK(!st.nan && st.rms > 0.005f, "qualityOverride=%d bad (nan=%d rms=%.4f)", q, st.nan, st.rms);
        }

        const float *btab = blepTables();
        Osc osc;
        Wave w;
        w.set(SH_PULSE, 0.01f);
        double mph = 0.0;
        float maxHs = 0.0f;
        for (int i = 0; i < 4096; i++) {
            mph += 1300.0 / 44100.0;
            float rst = -1.0f;
            if (mph >= 1.0) { mph -= 1.0; rst = (float)(mph / (1300.0 / 44100.0)); }
            int wr = 0; float wd = 0.0f;
            const float s = osc.tick(btab, w, 4700.0f / 44100.0f, rst, wr, wd);
            if (i > 512) maxHs = std::max(maxHs, std::fabs(s));
        }
        CHECK(maxHs < 0.35f, "hard-sync narrow pulse spike %.3f", maxHs);

        auto noiseRms = [SR](int os) {
            Engine &e = *fresh(SR, testPatch({{OSC1_WAVE, W1_NOISE}, {MIX, 0}, {CUTOFF, 255}, {RESO, 0}, {HPF, 0},
                                              {ENV2_A, 0}, {ENV2_S, 255}, {AMP_LEVEL, 255}}));
            e.setQualityOverride(os);
            e.setParam(perfParam(CHORUS), CH_OFF);
            e.noteOn(60, 127);
            play(e, SR, 0.1f);
            return play(e, SR, 0.4f).rms;
        };
        const float n1 = noiseRms(1), n2 = noiseRms(2), n4 = noiseRms(4);
        CHECK(std::fabs(20.0f * std::log10(n4 / n1)) < 1.5f && std::fabs(20.0f * std::log10(n2 / n1)) < 1.5f,
              "noise OS drift: 1x=%.4f 2x=%.4f 4x=%.4f", n1, n2, n4);
    }

    // AM08-001: hardware-calibrated uncompensated exponential cross-mod (+310 ct at mid Sine, LOW FREQ centered).
    {
        auto measurePitch = [SR](const Program &p, float settleSec = 0.2f) {
            Engine &e = *fresh(SR, p);
            e.setParam(perfParam(CHORUS), CH_OFF);
            e.noteOn(69, 100);
            play(e, SR, settleSec);
            return pitchOf(e, SR);
        };
        const float sine128 = measurePitch(testPatch({{OSC1_WAVE, W1_SINE}, {OSC2_WAVE, W2_SINE}, {OSC2_RANGE, 165},
                                                      {OSC1_XMOD, 128}, {MIX, 0}}));
        const float sineCt = 1200.0f * std::log2(sine128 / 440.0f);
        CHECK(sineCt > 270.0f && sineCt < 350.0f,
              "XMOD sine x128 pitch shift: %.1f ct (expected ~+310 ct matching JP-08 hardware)", sineCt);

        // LOW FREQ VCO-2 at 1.02 Hz has randomized initial phase; over a full cycle, sqrt(fMin * fMax)
        // recovers the resting 440 Hz VCO-1 center frequency.
        Engine &lo = *fresh(SR, testPatch({{OSC1_WAVE, W1_SINE}, {OSC2_WAVE, W2_LO_SINE}, {OSC2_RANGE, 0},
                                           {OSC1_XMOD, 255}, {MIX, 0}, {ENV2_A, 0}, {ENV2_S, 255}}));
        lo.setParam(perfParam(CHORUS), CH_OFF);
        lo.noteOn(69, 100);
        play(lo, SR, 0.05f);
        const int win = (int)(SR * 1.5f);
        std::vector<float> L((size_t)win), R((size_t)win);
        lo.render(L.data(), R.data(), win);
        int prevZc = -1;
        float fMin = 1e9f, fMax = 0.0f;
        for (int i = 1; i < win; i++) {
            if (L[(size_t)i - 1] < 0.0f && L[(size_t)i] >= 0.0f) {
                if (prevZc >= 0) {
                    const float instHz = SR / (float)(i - prevZc);
                    fMin = std::min(fMin, instHz);
                    fMax = std::max(fMax, instHz);
                }
                prevZc = i;
            }
        }
        const float loCenterHz = (fMax > 0.0f && fMin < 1e8f) ? std::sqrt(fMin * fMax) : 0.0f;
        CHECK(loCenterHz > 0.0f && std::fabs(1200.0f * std::log2(loCenterHz / 440.0f)) < 65.0f,
              "XMOD W2_LO_SINE x255 center pitch: %.1fHz (min=%.1f max=%.1f)", loCenterHz, fMin, fMax);
    }

    // Hardware-calibrated JP-08 range-dependent noise color, noise+sync bypass, VCO-2 tune deadband, and VCA sustain curve.
    {
        auto noiseBright = [SR](int range) {
            Engine &nz = *fresh(SR, testPatch({{OSC1_RANGE, range}, {OSC1_WAVE, W1_NOISE}, {MIX, 0}, {CUTOFF, 255},
                                               {RESO, 0}, {HPF, 0}, {ENV2_A, 0}, {ENV2_S, 255}, {AMP_LEVEL, 255}}));
            nz.setParam(perfParam(CHORUS), CH_OFF);
            nz.noteOn(60, 127);
            play(nz, SR, 0.05f);
            float b = 0.0f;
            pitchOf(nz, SR, &b);
            return b;
        };
        const float pinkBright = noiseBright(3), whiteBright = noiseBright(0), redBright = noiseBright(5);
        CHECK(pinkBright < 0.7f && whiteBright > 0.8f && whiteBright > pinkBright && pinkBright > redBright,
              "JP-08 noise color by range: 64'=%.3f 8'=%.3f 2'=%.3f", whiteBright, pinkBright, redBright);

        // Shared global noise generator sums coherently across polyphonic voices (~+9.5 dB for 3 notes, vs +4.8 dB uncorrelated).
        auto noiseChordRms = [SR](int notes) {
            Engine &e = *fresh(SR, testPatch({{OSC1_RANGE, 0}, {OSC1_WAVE, W1_NOISE}, {MIX, 0}, {CUTOFF, 255},
                                              {RESO, 0}, {HPF, 0}, {ENV2_A, 0}, {ENV2_S, 255}, {AMP_LEVEL, 255}}));
            e.setParam(perfParam(CHORUS), CH_OFF);
            e.noteOn(48, 100);
            if (notes >= 2) e.noteOn(52, 100);
            if (notes >= 3) e.noteOn(55, 100);
            play(e, SR, 0.05f);
            return play(e, SR, 0.3f).rms;
        };
        const float nz1 = std::max(noiseChordRms(1), 1e-6f);
        const float nz2Db = 20.0f * std::log10(noiseChordRms(2) / nz1);
        const float nz3Db = 20.0f * std::log10(noiseChordRms(3) / nz1);
        CHECK(nz2Db > 4.5f && nz2Db < 6.5f && nz3Db > 7.5f && nz3Db < 10.5f,
              "shared VCO-1 noise sum: 2-note %+.2f dB, 3-note %+.2f dB", nz2Db, nz3Db);

        // ENV-1 -> VCF C1 diode toe: ENV1_S=50 (Patch 1-5) sits ~0.52 oct above base cutoff, not +1.12 oct linear.
        auto env1VcfHz = [SR](int s1) {
            Engine &e = *fresh(SR, testPatch({{OSC1_RANGE, 0}, {OSC1_WAVE, W1_NOISE}, {MIX, 0}, {CUTOFF, 84},
                                              {RESO, 255}, {HPF, 0}, {ENV_MOD, 255}, {ENV_MOD_SRC, ES_ENV1},
                                              {ENV1_A, 0}, {ENV1_D, 0}, {ENV1_S, s1}, {ENV2_A, 0}, {ENV2_S, 255}}));
            e.setParam(perfParam(CHORUS), CH_OFF);
            e.noteOn(60, 100);
            play(e, SR, 0.12f);
            return pitchOf(e, SR);
        };
        const float hz0 = env1VcfHz(0), hz50 = env1VcfHz(50), hz255 = env1VcfHz(255);
        const float frac50 = std::log2(hz50 / std::max(hz0, 1.0f)) / std::log2(hz255 / std::max(hz0, 1.0f));
        CHECK(frac50 > 0.06f && frac50 < 0.13f, "ENV1_S=50 VCF fraction: %.3f (want ~0.092, was 0.197)", frac50);

        // POLY1 portamento: first note has no phantom C4 swoop; returning to V0 keeps V0's pitch (per-voice glide).
        Engine &po = *fresh(SR, testPatch({{OSC1_WAVE, W1_SINE}, {MIX, 0}, {ASSIGN, AS_POLY1}, {PORTA_SW, 1},
                                           {PORTA_TIME, 128}, {ENV2_A, 0}, {ENV2_S, 255}, {ENV2_R, 10}}));
        po.setVintageDriftScale(0.0f);
        po.setParam(perfParam(CHORUS), CH_OFF);
        po.noteOn(48, 100);
        const float firstHz = pitchOf(po, SR);
        po.noteOn(55, 100);
        po.noteOff(48);
        play(po, SR, 0.5f);
        po.noteOff(55);
        play(po, SR, 0.15f);
        po.noteOn(48, 100);
        const float reC3Hz = pitchOf(po, SR);
        CHECK(std::fabs(1200.0f * std::log2(firstHz / 130.8128f)) < 5.0f &&
                  std::fabs(1200.0f * std::log2(reC3Hz / 130.8128f)) < 5.0f,
              "POLY1 portamento: first=%.1f Hz, V0 return C3=%.1f Hz (want 130.8 Hz)", firstHz, reC3Hz);

        // VCO-2 hard sync is inactive when VCO-1 is NOISE (matches JP-08 hardware on Patch 2-3 / 3-2 / 3-3).
        auto vco2Hz = [SR](int w1, int syncOn) {
            Engine &e = *fresh(SR, testPatch({{OSC1_RANGE, 3}, {OSC1_WAVE, w1}, {OSC2_SYNC, syncOn}, {OSC2_RANGE, 200},
                                              {OSC2_WAVE, W2_SINE}, {MIX, 255}, {CUTOFF, 255}, {RESO, 0}, {HPF, 0},
                                              {ENV2_A, 0}, {ENV2_S, 255}, {AMP_LEVEL, 255}}));
            e.setVintageDriftScale(0.0f);
            e.setParam(perfParam(CHORUS), CH_OFF);
            e.noteOn(60, 127);
            play(e, SR, 0.1f);
            return pitchOf(e, SR);
        };
        const float freeHz = vco2Hz(W1_NOISE, 0), noiseSyncHz = vco2Hz(W1_NOISE, 1), sawSyncHz = vco2Hz(W1_SAW, 1);
        CHECK(std::fabs(1200.0f * std::log2(noiseSyncHz / freeHz)) < 2.0f &&
                  std::fabs(1200.0f * std::log2(sawSyncHz / freeHz)) > 50.0f,
              "VCO-2 sync with VCO-1=NOISE: free=%.1f noiseSync=%.1f sawSync=%.1f Hz", freeHz, noiseSyncHz, sawSyncHz);

        // VCO-2 Fine Tune: symmetric 0-cent deadband across 120..135 and 0.5 ct/step outside (-60..+60 ct).
        auto tuneCt = [SR](int tuneVal) {
            Engine &e = *fresh(SR, testPatch({{OSC2_WAVE, W2_SINE}, {OSC2_RANGE, 165}, {OSC2_TUNE, tuneVal},
                                              {MIX, 255}, {CUTOFF, 255}, {ENV2_A, 0}, {ENV2_S, 255}}));
            e.setVintageDriftScale(0.0f);
            e.setParam(perfParam(CHORUS), CH_OFF);
            e.noteOn(72, 127);
            play(e, SR, 0.1f);
            return 1200.0f * std::log2(pitchOf(e, SR) / 523.2511f);
        };
        const float ct120 = tuneCt(120), ct135 = tuneCt(135), ct114 = tuneCt(114), ct142 = tuneCt(142), ct0 = tuneCt(0);
        CHECK(std::fabs(ct120) < 1.5f && std::fabs(ct135) < 1.5f && std::fabs(ct114 - (-3.0f)) < 1.5f &&
                  std::fabs(ct142 - 3.5f) < 1.5f && std::fabs(ct0 - (-60.0f)) < 1.5f,
              "VCO-2 tune curve: 120=%.2f 135=%.2f 114=%.2f 142=%.2f 0=%.2f ct", ct120, ct135, ct114, ct142, ct0);

        auto susRms = [SR](int s2) {
            Engine &e = *fresh(SR, testPatch({{OSC1_WAVE, W1_SAW}, {MIX, 0}, {CUTOFF, 255}, {RESO, 0}, {HPF, 0},
                                              {ENV2_A, 0}, {ENV2_D, 16}, {ENV2_S, s2}, {AMP_LEVEL, 255}}));
            e.setParam(perfParam(CHORUS), CH_OFF);
            e.noteOn(60, 127);
            play(e, SR, 0.25f);
            return play(e, SR, 0.2f).rms;
        };
        const float s128Db = 20.0f * std::log10(susRms(128) / std::max(susRms(255), 1e-6f));
        CHECK(s128Db > -15.0f && s128Db < -11.5f, "JP-08 ENV2_S=128 sustain %.2f dB (expected ~-13.4 dB)", s128Db);
    }

    // AM08-003: 1-pole TPT HPF preserves passband gain and -3 dB cutoff across OS rates.
    {
        auto hpfRelDb = [](float sr, int os, int note, int range, int hpf) {
            Engine &e = *fresh(sr, testPatch({{OSC1_WAVE, W1_SINE}, {OSC1_RANGE, range}, {MIX, 0},
                                              {HPF, hpf}, {CUTOFF, 255}, {RESO, 0}, {ENV_MOD, 0},
                                              {KEY_FOLLOW, 0}, {ENV2_A, 0}, {ENV2_S, 255}, {AMP_LEVEL, 255}}));
            e.setQualityOverride(os);
            e.setParam(perfParam(CHORUS), CH_OFF);
            e.noteOn(note, 127);
            play(e, sr, 0.05f);
            return play(e, sr, 0.25f).rms;
        };
        float passDb[3] = {};
        int idx = 0;
        for (int os : {1, 2, 4}) {
            const float passOn = hpfRelDb(44100.0f, os, 106, 5, 255); // ~14.9 kHz
            const float passOff = hpfRelDb(44100.0f, os, 106, 5, 0);
            const float fcOn = hpfRelDb(44100.0f, os, 107, 3, 255);   // ~3951 Hz (fc = 3886.2 Hz)
            const float fcOff = hpfRelDb(44100.0f, os, 107, 3, 0);
            const float pDb = 20.0f * std::log10(passOn / std::max(passOff, 1e-6f));
            const float fDb = 20.0f * std::log10(fcOn / std::max(fcOff, 1e-6f));
            passDb[idx++] = pDb;
            CHECK(pDb > -0.6f && pDb < 0.2f, "TPT HPF 44.1k os=%d passband %.2f dB", os, pDb);
            CHECK(std::fabs(fDb - (-2.94f)) < 0.35f, "TPT HPF 44.1k os=%d @3951Hz %.2f dB (want ~-2.94)", os, fDb);
        }
        const float spread = std::max(passDb[0], std::max(passDb[1], passDb[2])) -
                             std::min(passDb[0], std::min(passDb[1], passDb[2]));
        CHECK(spread < 0.25f, "TPT HPF 44.1k passband OS spread %.2f dB (was 2.11 dB)", spread);

        for (int os : {1, 4}) {
            const float passOn = hpfRelDb(96000.0f, os, 106, 5, 255);
            const float passOff = hpfRelDb(96000.0f, os, 106, 5, 0);
            const float fcOn = hpfRelDb(96000.0f, os, 107, 3, 255);
            const float fcOff = hpfRelDb(96000.0f, os, 107, 3, 0);
            const float pDb = 20.0f * std::log10(passOn / std::max(passOff, 1e-6f));
            const float fDb = 20.0f * std::log10(fcOn / std::max(fcOff, 1e-6f));
            CHECK(pDb > -0.6f && pDb < 0.2f && std::fabs(fDb - (-2.94f)) < 0.35f,
                  "TPT HPF 96k os=%d pass %.2f dB, @3951Hz %.2f dB", os, pDb, fDb);
        }
    }

    // AM08-004: hardware-calibrated PWM narrowing (pinches off near PWM=255) and PS_ENV1 honors ENV1_POL.
    {
        auto pulseRmsDb = [SR](int pwmVal) {
            Engine &e = *fresh(SR, testPatch({{OSC1_WAVE, W1_PULSE}, {MIX, 0}, {PWM_SRC, PS_MAN}, {PWM, pwmVal},
                                              {CUTOFF, 255}, {RESO, 0}, {HPF, 0}, {ENV2_A, 0}, {ENV2_S, 255}}));
            e.setParam(perfParam(CHORUS), CH_OFF);
            e.noteOn(60, 127);
            play(e, SR, 0.05f);
            return play(e, SR, 0.2f).rms;
        };
        const float sqRms = pulseRmsDb(0);
        const float r128 = pulseRmsDb(128);
        const float r191 = pulseRmsDb(191);
        const float r225 = pulseRmsDb(225);
        const float r255 = pulseRmsDb(255);
        const float db191 = 20.0f * std::log10(r191 / std::max(sqRms, 1e-6f));
        const float db255 = 20.0f * std::log10(r255 / std::max(sqRms, 1e-6f));
        CHECK(sqRms > r128 && r128 > r191 && r191 > r225 && r225 > r255 &&
                  db191 < -4.0f && db191 > -7.5f && db255 < -15.0f,
              "PWM PS_MAN hardware curve: rms 0=%.4f 128=%.4f 191=%.4f(%.1fdB) 225=%.4f 255=%.4f(%.1fdB)",
              sqRms, r128, r191, db191, r225, r255, db255);

        auto envDuty = [SR](int pol) {
            Engine &e = *fresh(SR, testPatch({{OSC1_WAVE, W1_PULSE}, {MIX, 0}, {PWM_SRC, PS_ENV1}, {PWM, 255},
                                              {ENV1_POL, pol}, {ENV1_A, 0}, {ENV1_D, 0}, {ENV1_S, 255},
                                              {CUTOFF, 255}, {RESO, 0}, {HPF, 0}, {ENV2_A, 0}, {ENV2_S, 255}}));
            e.setParam(perfParam(CHORUS), CH_OFF);
            e.noteOn(60, 127);
            play(e, SR, 0.3f);
            const int n = 8192;
            std::vector<float> bufL((size_t)n), bufR((size_t)n);
            e.render(bufL.data(), bufR.data(), n);
            int pos = 0;
            for (int i = 0; i < n; i++)
                if (bufL[(size_t)i] > 0.0f) pos++;
            return (float)pos / (float)n;
        };
        const float dutyNorm = envDuty(POL_NORMAL);
        const float dutyInv = envDuty(POL_INVERT);
        CHECK(dutyNorm < 0.15f && dutyInv > 0.80f,
              "PWM PS_ENV1 polarity: normal duty=%.3f, invert duty=%.3f", dutyNorm, dutyInv);
    }

    // AM08-005: a RESO change does not dip or overshoot the level.
    {
        auto levelSwing = [SR](int from, int to) {
            Engine &e = *fresh(SR, testPatch({{OSC1_WAVE, W1_SINE}, {MIX, 0}, {CUTOFF, 255}, {RESO, from},
                                              {ENV_MOD, 0}, {HPF, 0}, {KEY_FOLLOW, 0}, {ENV2_A, 0}, {ENV2_S, 255},
                                              {AMP_LEVEL, 255}}));
            e.setParam(perfParam(CHORUS), CH_OFF);
            e.noteOn(0, 127);                     // 8 Hz: almost constant for 48 samples
            const int n = 16000;
            std::vector<float> L((size_t)n), R((size_t)n);
            std::vector<float> upL((size_t)n), upR((size_t)n), loL((size_t)n), loR((size_t)n);
            e.renderMulti(L.data(), R.data(), upL.data(), upR.data(), loL.data(), loR.data(), n);
            const float before = upL[(size_t)n - 1];
            e.setParam(partParam(UPPER, RESO), to);
            e.renderMulti(L.data(), R.data(), upL.data(), upR.data(), loL.data(), loR.data(), 48);
            float lo = 1e9f, hi = -1e9f;
            for (int i = 0; i < 48; i++) {
                lo = std::min(lo, upL[(size_t)i] / before);
                hi = std::max(hi, upL[(size_t)i] / before);
            }
            return std::make_pair(lo, hi);
        };
        const auto down = levelSwing(128, 0), up = levelSwing(0, 128);
        CHECK(down.first > 0.99f && down.second > 1.1f,
              "RESO 128 to 0: level %.3f to %.3f (want no dip below 1, was 0.671)", down.first, down.second);
        CHECK(up.second < 1.01f && up.first < 0.95f,
              "RESO 0 to 128: level %.3f to %.3f (want no rise above 1, was 1.371)", up.first, up.second);
    }

    // AM08-006: PWM edges past a still phase are band-limited.
    {
        Osc o;
        o.clear();
        o.ph = 0.3f;
        Wave w;
        float prev = 0.0f, maxStep = 0.0f, total = 0.0f;
        for (int n = 0; n < 400; n++) {
            w.set(SH_PULSE, 0.485f - 0.001f * (float)n);   // the edge passes 0.3 at n = 185
            int wr = 0;
            float wd = 0.0f;
            const float y = o.tick(blepTables(), w, 0.0f, -1.0f, wr, wd);
            if (n > 20) {                                  // skip the ring's start-up
                maxStep = std::max(maxStep, std::fabs(y - prev));
                total += y - prev;
            }
            prev = y;
        }
        CHECK(maxStep < 1.5f && std::fabs(total + 1.242f) < 0.01f,
              "PWM edge past a still phase: %.3f in one sample, %.3f in all (want < 1.5 and -1.242, was 1.998)",
              maxStep, total);
    }

    // AM08-007: a switch to PULSE adds no PWM edge step.
    {
        Osc o;
        o.clear();
        o.ph = 0.4f;
        Wave w;
        float prev = 0.0f, maxStep = 0.0f, total = 0.0f;
        for (int n = 0; n < 200; n++) {
            w.set(n < 100 ? SH_SAW : SH_PULSE, n < 100 ? 0.485f : 0.3f);   // the phase is between the two widths
            int wr = 0;
            float wd = 0.0f;
            const float y = o.tick(blepTables(), w, 0.0f, -1.0f, wr, wd);
            if (n > 20) {                                  // skip the ring's start-up
                maxStep = std::max(maxStep, std::fabs(y - prev));
                total += y - prev;
            }
            prev = y;
        }
        CHECK(std::fabs(maxStep - 0.4f) < 0.01f && std::fabs(total + 0.4f) < 0.01f,
              "SAW to PULSE: %.3f in one sample, %.3f in all (want 0.4 and -0.4, the step between the waves)",
              maxStep, total);
    }

    // AM08-008: a DELAY LEVEL or FEEDBACK change does not click in the echoes.
    {
        auto stepRatio = [SR](int param, int from, int to) {
            Engine &e = *fresh(SR, testPatch({{OSC1_WAVE, W1_SINE}, {MIX, 0}, {ENV2_A, 0}, {ENV2_S, 255},
                                              {DELAY_LEVEL, 15}, {DELAY_TIME, 5}, {DELAY_FEEDBACK, 8}, {param, from}}));
            e.setParam(perfParam(CHORUS), CH_OFF);
            e.noteOn(57, 127);
            const int n = 64000;                  // whole chunks, so the change lands on a chunk boundary
            std::vector<float> L((size_t)n), R((size_t)n);
            e.render(L.data(), R.data(), n);
            // A click shows in the second difference. A 220 Hz sine has almost none.
            float before = 0.0f, after = 0.0f;
            for (int i = n - 8000; i < n; i++)
                before = std::max(before, std::fabs(L[(size_t)i] - 2.0f * L[(size_t)i - 1] + L[(size_t)i - 2]));
            e.setParam(partParam(UPPER, param), to);
            e.render(L.data(), R.data(), (int)SR);
            for (int i = 2; i < (int)SR; i++)
                after = std::max(after, std::fabs(L[(size_t)i] - 2.0f * L[(size_t)i - 1] + L[(size_t)i - 2]));
            return after / before;
        };
        const float level = stepRatio(DELAY_LEVEL, 15, 0), feedback = stepRatio(DELAY_FEEDBACK, 15, 0);
        CHECK(level < 1.5f && feedback < 1.5f,
              "delay change steps the output %.1fx (LEVEL 15 to 0) and %.1fx (FEEDBACK 15 to 0) (was 467.5x and 64.5x)",
              level, feedback);
    }

    // AM08-009: a CE-1 INTENSITY change does not jump the chorus delay taps.
    {
        Engine &e = *fresh(SR, testPatch({{OSC1_WAVE, W1_SINE}, {MIX, 0}, {ENV2_A, 0}, {ENV2_S, 255}}));
        e.setParam(perfParam(CHORUS), CH_CE1);
        e.setParam(perfParam(CE1_INTENSITY), 0);
        e.noteOn(57, 127);
        const int n = 64000;
        std::vector<float> L((size_t)n), R((size_t)n);
        e.render(L.data(), R.data(), n);
        float before = 0.0f, after = 0.0f;
        for (int i = n - 8000; i < n; i++)
            before = std::max(before, std::fabs(L[(size_t)i] - 2.0f * L[(size_t)i - 1] + L[(size_t)i - 2]));
        e.setParam(perfParam(CE1_INTENSITY), 127);
        e.render(L.data(), R.data(), (int)SR);
        for (int i = 2; i < (int)SR; i++)
            after = std::max(after, std::fabs(L[(size_t)i] - 2.0f * L[(size_t)i - 1] + L[(size_t)i - 2]));
        CHECK(after / before < 2.0f, "CE-1 INTENSITY 0 to 127 steps the output %.1fx (was 88.7x)", after / before);
    }

    // AM08-010: LFO NOISE has the same depth below 200 Hz at any sample rate.
    {
        // The tremolo depth: the standard deviation of the squared output, low-passed twice at 200 Hz.
        auto tremolo = [](float sr) {
            Engine &e = *fresh(sr, testPatch({{OSC1_RANGE, 5}, {OSC1_WAVE, W1_SINE}, {MIX, 0}, {ENV2_A, 0}, {ENV2_S, 255},
                                              {LFO_WAVE, LW_NOISE}, {LFO_DELAY, 0}, {AMP_LFO_MOD, 3}}));
            e.setParam(perfParam(CHORUS), CH_OFF);
            e.noteOn(69, 127);
            const int n = (int)sr * 2, from = n / 2;
            std::vector<float> L((size_t)n), R((size_t)n);
            e.render(L.data(), R.data(), n);
            const float k = 1.0f - std::exp(-2.0f * (float)M_PI * 200.0f / sr);
            float a = 0.0f, b = 0.0f;
            double sum = 0.0, sum2 = 0.0;
            for (int i = 0; i < n; i++) {
                a += (L[(size_t)i] * L[(size_t)i] - a) * k;
                b += (a - b) * k;
                if (i >= from) {
                    sum += b;
                    sum2 += (double)b * b;
                }
            }
            const double mean = sum / (n - from);
            return (float)std::sqrt(sum2 / (n - from) - mean * mean);
        };
        const float at44 = tremolo(44100.0f), r96 = tremolo(96000.0f) / at44, r192 = tremolo(192000.0f) / at44;
        CHECK(std::fabs(r96 - 1.0f) < 0.15f && std::fabs(r192 - 1.0f) < 0.15f,
              "LFO NOISE depth at 96 and 192 kHz: %.2f and %.2f of the 44.1 kHz depth (was 0.73 and 0.53)", r96, r192);

        // JP-08 LFO NOISE is smooth (~25 Hz low-passed) and scales linearly with LFO RATE.
        auto noiseStats = [SR](int rate, float &stepRatio) {
            Engine &e = *fresh(SR, testPatch({{LFO_WAVE, LW_NOISE}, {LFO_RATE, rate}, {LFO_DELAY, 0}}));
            e.noteOn(60, 100);
            float lBuf[CH], rBuf[CH];
            double sum2 = 0.0, diff2 = 0.0;
            float prev = 0.0f;
            int n = 0;
            for (int c = 0; c < 3000; c++) {
                e.render(lBuf, rBuf, CH);
                const float cur = e.lfoValue(UPPER);
                if (c >= 300) {
                    sum2 += (double)cur * cur;
                    diff2 += (double)(cur - prev) * (cur - prev);
                    n++;
                }
                prev = cur;
            }
            const float rms = (float)std::sqrt(sum2 / n);
            stepRatio = (float)std::sqrt(diff2 / std::max(sum2, 1e-12));
            return rms;
        };
        float sr0 = 0.0f, sr128 = 0.0f, sr255 = 0.0f;
        const float rms0 = noiseStats(0, sr0), rms128 = noiseStats(128, sr128), rms255 = noiseStats(255, sr255);
        CHECK(rms255 > rms128 && rms128 > 5.0f * rms0 && rms255 > 0.10f && rms255 < 0.25f &&
                  sr0 < 0.5f && sr128 < 0.5f && sr255 < 0.5f,
              "LFO NOISE rate scaling/smoothness: rms=%.4f/%.4f/%.4f step=%.3f/%.3f/%.3f",
              rms0, rms128, rms255, sr0, sr128, sr255);

        // JP-08 LFO DELAY quadratic rise: silent early, active by 0.45 s at DELAY 97.
        Engine &ld = *fresh(SR, testPatch({{LFO_WAVE, LW_SQUARE}, {LFO_RATE, 0}, {LFO_DELAY, 97}}));
        ld.noteOn(60, 100);
        play(ld, SR, 0.10f);
        const float early = ld.lfoValue(UPPER);
        play(ld, SR, 0.35f);
        const float mid = ld.lfoValue(UPPER);
        CHECK(early < 0.01f && mid > 0.10f, "LFO DELAY 97 curve: early=%.4f mid=%.4f", early, mid);
    }

    // AM08-011: a CUTOFF or RESO jump does not click.
    {
        // The largest second difference after the jump, over the larger of the steady values before and after.
        auto jumpRatio = [SR](int param, int from, int to, int cutoff, std::initializer_list<std::pair<int, int>> extra = {}) {
            Program p = testPatch({{OSC1_WAVE, W1_SINE}, {OSC2_WAVE, W2_SINE}, {MIX, 0}, {ENV2_A, 0}, {ENV2_S, 255},
                                   {CUTOFF, cutoff}, {KEY_FOLLOW, 0}, {param, from}});
            for (auto &x : extra)
                p.p[x.first] = (int16_t)x.second;
            Engine &e = *fresh(SR, p);
            e.setParam(perfParam(CHORUS), CH_OFF);
            e.noteOn(57, 127);
            const int n = 44096;
            std::vector<float> L((size_t)n), R((size_t)n);
            e.render(L.data(), R.data(), n);
            auto d2 = [&L](int a, int b) {
                float m = 0.0f;
                for (int i = a; i < b; i++)
                    m = std::max(m, std::fabs(L[(size_t)i] - 2.0f * L[(size_t)i - 1] + L[(size_t)i - 2]));
                return m;
            };
            const float before = d2(n - 4000, n);
            e.setParam(partParam(UPPER, param), to);
            e.render(L.data(), R.data(), 4410);
            return d2(2, 2410) / std::max(before, d2(2410, 4410));
        };
        const float reso = jumpRatio(RESO, 0, 200, 160), cutoff = jumpRatio(CUTOFF, 60, 220, 60);
        CHECK(reso < 4.0f && cutoff < 4.0f, "RESO 0 to 200 jump %.1fx, CUTOFF 60 to 220 jump %.1fx (was 51.1x and 58.0x)",
              reso, cutoff);
        const float envMod = jumpRatio(ENV_MOD, 0, 255, 60), hpf = jumpRatio(HPF, 0, 255, 255);
        CHECK(envMod < 4.0f && hpf < 4.0f, "ENV MOD 0 to 255 jump %.1fx, HPF 0 to 255 jump %.1fx (was 20.1x and 20.4x)",
              envMod, hpf);
        const float amp = jumpRatio(AMP_LEVEL, 255, 0, 255), mix = jumpRatio(MIX, 0, 255, 255);
        CHECK(amp < 4.0f && mix < 4.0f, "AMP LEVEL 255 to 0 jump %.1fx, MIX 0 to 255 jump %.1fx", amp, mix);
        // At the change, a sine LFO at RATE 122 is at its peak and at RATE 109 at its trough.
        const float fltLfo = jumpRatio(FLT_LFO_MOD, 0, 255, 120, {{LFO_WAVE, LW_SINE}, {LFO_RATE, 122}, {LFO_DELAY, 0}}),
                    ampLfo = jumpRatio(AMP_LFO_MOD, 0, 3, 255, {{LFO_WAVE, LW_SINE}, {LFO_RATE, 109}, {LFO_DELAY, 0}});
        CHECK(fltLfo < 4.0f && ampLfo < 4.0f, "VCF LFO MOD jump %.1fx, VCA LFO MOD jump %.1fx", fltLfo, ampLfo);
        const float slope = jumpRatio(SLOPE, SL_24, SL_12, 120, {{RESO, 100}});
        CHECK(slope < 4.0f, "SLOPE 24 to 12 dB jump %.1fx (was 800.0x)", slope);
    }

    // AM08-012: a patch or filter knob change with nothing sounding does not glide into the next note.
    {
        const Program a = testPatch({{CUTOFF, 30}, {RESO, 0}, {ENV_MOD, 0}, {HPF, 0}, {AMP_LEVEL, 255}, {MIX, 0},
                                     {FLT_LFO_MOD, 0}, {AMP_LFO_MOD, 0}, {SLOPE, SL_24}, {ENV2_A, 0}, {ENV2_S, 255}});
        const Program b = testPatch({{CUTOFF, 220}, {RESO, 220}, {ENV_MOD, 200}, {HPF, 120}, {AMP_LEVEL, 160}, {MIX, 200},
                                     {FLT_LFO_MOD, 180}, {AMP_LFO_MOD, 2}, {SLOPE, SL_12}, {ENV2_A, 0}, {ENV2_S, 255}});
        const int lead = 4096, n = 4410;
        std::vector<float> L((size_t)lead), R((size_t)lead), refL((size_t)n), outL((size_t)n), outR((size_t)n);
        static Engine ref;
        ref = Engine();
        ref.prepare(SR);
        ref.setPatch(UPPER, b);
        ref.setPatch(LOWER, b);
        ref.render(L.data(), R.data(), lead);
        ref.noteOn(57, 127);
        ref.render(refL.data(), outR.data(), n);
        auto maxDiff = [&](bool byKnob) {
            Engine &e = *fresh(SR, a);
            e.render(L.data(), R.data(), lead);
            for (int part = 0; part < NPART; part++) {
                if (byKnob) {
                    for (int q : {CUTOFF, RESO, ENV_MOD, HPF, AMP_LEVEL, MIX, FLT_LFO_MOD, AMP_LFO_MOD, SLOPE})
                        e.setParam(partParam(part, q), b.p[q]);
                } else {
                    e.setPatch(part, b);
                }
            }
            e.noteOn(57, 127);
            e.render(outL.data(), outR.data(), n);
            float m = 0.0f;
            for (int i = 0; i < n; i++)
                m = std::max(m, std::fabs(outL[(size_t)i] - refL[(size_t)i]));
            return m;
        };
        const float byPatch = maxDiff(false), byKnob = maxDiff(true);
        CHECK(byPatch < 1e-6f && byKnob < 1e-6f, "a new note differs from a fresh engine's by %.4f after setPatch, %.4f after setParam",
              byPatch, byKnob);

        // SPLIT: a held LOWER note does not stop the snap on UPPER.
        std::vector<float> upL((size_t)n), upR((size_t)n), loL((size_t)n), loR((size_t)n), refUp((size_t)n);
        auto splitRun = [&](Engine &e, bool change, float *up) {
            e.setParam(perfParam(KEY_MODE), KM_SPLIT);
            e.setParam(perfParam(SPLIT_POINT), 60);
            e.noteOn(36, 127);
            e.render(L.data(), R.data(), lead);
            if (change)
                e.setPatch(UPPER, b);
            e.noteOn(72, 127);
            e.renderMulti(outL.data(), outR.data(), up, upR.data(), loL.data(), loR.data(), n);
        };
        ref = Engine();
        ref.prepare(SR);
        ref.setPatch(UPPER, b);
        ref.setPatch(LOWER, a);
        splitRun(ref, false, refUp.data());
        splitRun(*fresh(SR, a), true, upL.data());
        float split = 0.0f;
        for (int i = 0; i < n; i++)
            split = std::max(split, std::fabs(upL[(size_t)i] - refUp[(size_t)i]));
        CHECK(split < 1e-6f, "SPLIT: a new UPPER note differs from a fresh engine's by %.4f", split);
    }

    // AM08-013: the master gain glides the same way at any host block size, with no step, and lands in 5 ms.
    {
        const int change = 511 * 4096, n = change + 4410;   // a block starts here at every size below
        auto gains = [change, n, SR](int block) {
            Glide g;
            g.prepare(SR, 0.005f);
            std::vector<float> out((size_t)n);
            for (int i = 0; i < n; i += block) {
                const float target = i < change ? 0.25f : 1.0f;
                for (int j = i; j < std::min(n, i + block); j++)
                    out[(size_t)j] = g.next(target);
            }
            return out;
        };
        const std::vector<float> one = gains(1);
        float maxStep = 0.0f;
        for (int i = 1; i < n; i++)
            maxStep = std::max(maxStep, std::fabs(one[(size_t)i] - one[(size_t)i - 1]));
        bool same = true;
        for (int block : {7, 64, 511, 4096})
            same = same && gains(block) == one;
        CHECK(same && maxStep < 0.004f, "master gain: %s at every block size, largest step %.4f (was 0.75)",
              same ? "the same" : "not the same", maxStep);
        const float landed = one[(size_t)change + (size_t)std::ceil(0.005f * SR)];
        CHECK(landed == 1.0f, "master gain: %.6f 5 ms after the change (must be exactly 1)", landed);
    }

    // AM08-014: a QUALITY switch does not glitch a held note.
    {
        auto held = [SR](bool toHigh) {
            Engine &e = *fresh(SR, testPatch({{OSC1_WAVE, W1_SAW}, {MIX, 0}, {ENV2_A, 0}, {ENV2_S, 255}}));
            e.setParam(perfParam(QUALITY), 0);
            e.noteOn(57, 127);
            std::vector<float> L(44096), R(44096);
            e.render(L.data(), R.data(), 44096);
            if (toHigh)
                e.setParam(perfParam(QUALITY), 1);
            e.render(L.data(), R.data(), 4410);
            L.resize(4410);
            return L;
        };
        const std::vector<float> same = held(false), switched = held(true);
        float diff = 0.0f;
        for (size_t i = 0; i < same.size(); i++)
            diff = std::max(diff, std::fabs(switched[i] - same[i]));
        CHECK(diff < 1e-6f, "ECO to HIGH on a held note changes it by %.4f", diff);
    }

    // AM08-015: a host loop shorter than 64 steps does not stop the sequencer on one note.
    {
        Engine &e = *fresh(SR, testPatch({{ENV2_S, 255}}));
        Pattern pt;
        patternInit(pt);
        for (int i = 0; i < SEQ_STEPS; i++) {
            pt.sw[i] = ST_ON;
            pt.note[i] = (uint8_t)(48 + i);
            pt.gate[i] = 50;
        }
        e.setPattern(0, pt);
        e.setParam(perfParam(HOST_SYNC), 1);
        e.setParam(perfParam(SEQ_PLAY), 1);
        std::vector<float> L(512), R(512);
        double ppq = 0.0;
        int run = 0, longest = 0, last = -2;
        for (int b = 0; b < 800; b++) {                  // about 4 passes of a 1-bar loop at 120 BPM
            e.host(true, ppq, 120.0);
            e.render(L.data(), R.data(), 512);
            ppq = std::fmod(ppq + 512.0 / SR * 2.0, 4.0);
            run = e.seqStep() == last ? run + 1 : 0;
            last = e.seqStep();
            longest = std::max(longest, run);
        }
        const float held = (float)longest * 512.0f / SR;
        CHECK(held < 0.25f, "a 1-bar host loop holds one sequencer step for %.2f s (a step is 0.125 s)", held);
    }

    // AM08-016: ENV-2 VCA release fades smoothly across 10 ms windows through deep tail to exact idle silence.
    {
        constexpr float kSr = 48000.0f;
        constexpr int kWin = 480;
        Engine &e = *fresh(kSr, testPatch({{OSC1_WAVE, W1_SAW}, {MIX, 0}, {CUTOFF, 255}, {RESO, 0},
                                           {HPF, 0}, {ENV_MOD, 0}, {ENV2_A, 0}, {ENV2_D, 0},
                                           {ENV2_S, 255}, {ENV2_R, 80}, {AMP_LEVEL, 255}}));
        e.setParam(perfParam(CHORUS), CH_OFF);
        e.noteOn(60, 127);
        play(e, kSr, 0.25f);
        std::vector<float> wL(kWin), wR(kWin);
        auto nextWinRms = [&]() {
            e.render(wL.data(), wR.data(), kWin);
            double acc = 0.0;
            int idx = 0;
            while (idx < kWin) {
                acc += (double)wL[(size_t)idx] * (double)wL[(size_t)idx];
                idx++;
            }
            return (float)std::sqrt(acc / (double)kWin);
        };
        float prevRms = nextWinRms();
        CHECK(prevRms > 0.05f, "AM08-016 sustained RMS too low: %.5f", prevRms);
        e.noteOff(60);
        bool cliff = false;
        bool steepStep = false;
        bool sawDeepTail = false;
        int w = 0;
        while (w < 250) {
            const float curRms = nextWinRms();
            if (prevRms > 0.012589f && curRms < 3.1623e-5f)
                cliff = true;
            if (prevRms > 1e-3f && curRms < prevRms * 0.316f)
                steepStep = true;
            if (curRms > 0.0f && curRms < 5e-4f)
                sawDeepTail = true;
            prevRms = curRms;
            w++;
        }
        CHECK(!cliff && !steepStep, "AM08-016 abrupt release cliff=%d steep=%d", (int)cliff, (int)steepStep);
        CHECK(sawDeepTail, "AM08-016 missed smooth deep tail (0 < rms < 5e-4)");
        CHECK(e.voicesSounding() == 0 && prevRms < 1e-6f,
              "AM08-016 did not reach idle silence (voices=%d endRms=%.3e)", e.voicesSounding(), prevRms);
    }

    // AM08-c2: the longest release ends. At key -42 its step per sample was under half a float step, so ENV-2 stalled.
    {
        Engine &e = *fresh(48000.0f, testPatch({{ENV2_S, 255}, {ENV2_R, 255}, {ENV_KEY_FOLLOW, KF_ENV2}}));
        e.setParam(perfParam(OCTAVE), -3);
        e.setParam(perfParam(TRANSPOSE), -6);
        e.noteOn(0, 100);
        play(e, 48000.0f, 1.0f);
        e.noteOff(0);
        float t = 0.0f;
        while (e.voicesSounding() > 0 && t < 1500.0f) {
            play(e, 48000.0f, 10.0f);
            t += 10.0f;
        }
        CHECK(e.voicesSounding() == 0, "AM08-c2 max release at key -42: %d voices still sound %.0f s after note-off",
              e.voicesSounding(), t);
    }

    // AM08-002: PORTA TIME 255 is a 1.52 s time constant (hardware-calibrated), so 20 s after C4 the glide is on C5.
    // In float at 192 kHz, its step fell under half a float step 3 cents short.
    {
        auto c5Hz = [](bool glide) {
            Engine &e = *fresh(192000.0f, testPatch({{OSC1_WAVE, W1_SINE}, {MIX, 0}, {PORTA_SW, glide},
                                                     {PORTA_TIME, 255}}));
            e.setVintageDriftScale(0.0f);
            e.noteOn(60, 100);
            play(e, 192000.0f, 0.1f);
            e.noteOff(60);
            e.noteOn(72, 100);
            play(e, 192000.0f, 20.0f);
            return pitchOf(e, 192000.0f);
        };
        const float cents = 1200.0f * std::log2(c5Hz(true) / c5Hz(false));
        CHECK(std::fabs(cents) < 1.0f, "AM08-002 PORTA TIME 255 at 192 kHz: the glide ends %.2f cents from C5", cents);
    }

    // AM08-017: JP-08 LFO SAW is a falling ramp (+1 to -1) and LFO NOISE drives the ~140 Hz VCF CV bus.
    {
        Engine &saw = *fresh(SR, testPatch({{OSC1_WAVE, W1_SINE}, {MIX, 0}, {LFO_WAVE, LW_SAW}, {LFO_RATE, 92},
                                            {LFO_DELAY, 0}, {OSC_LFO_MOD, 200}, {OSC_MOD_DST, MD_VCO1}}));
        saw.setVintageDriftScale(0.0f);
        saw.setParam(perfParam(CHORUS), CH_OFF);
        saw.noteOn(69, 100);
        play(saw, SR, 0.05f);
        const float earlyHz = pitchOf(saw, SR);
        const float lateHz = pitchOf(saw, SR);
        CHECK(earlyHz > lateHz * 1.15f, "AM08-017 falling LFO SAW pitch: early=%.1f Hz late=%.1f Hz", earlyHz, lateHz);

        auto vcfNoiseRms = [SR](int modDepth) {
            Engine &e = *fresh(SR, testPatch({{OSC1_WAVE, W1_SAW}, {MIX, 0}, {CUTOFF, 76}, {RESO, 196},
                                              {SLOPE, SL_24}, {LFO_WAVE, LW_NOISE}, {LFO_RATE, 255},
                                              {LFO_DELAY, 0}, {FLT_LFO_MOD, modDepth}, {ENV2_A, 0}, {ENV2_S, 255}}));
            e.setParam(perfParam(CHORUS), CH_OFF);
            e.noteOn(60, 100);
            play(e, SR, 0.10f);
            return play(e, SR, 0.60f).rms;
        };
        const float rmsOff = vcfNoiseRms(0), rmsOn = vcfNoiseRms(255);
        CHECK(rmsOn > rmsOff * 3.0f, "AM08-017 VCF LFO NOISE sweep RMS: off=%.4f on=%.4f", rmsOff, rmsOn);
    }

    // AM08-018: JP-08 VCO-2 -> VCO-1 Cross-Mod is unipolar upward on SAW and PULSE vs bipolar on SINE.
    {
        auto xmodMeanHz = [SR](int w2) {
            Engine &e = *fresh(SR, testPatch({{OSC1_WAVE, W1_SINE}, {OSC2_WAVE, w2}, {OSC2_RANGE, 0},
                                              {OSC1_XMOD, 96}, {MIX, 0}}));
            e.setVintageDriftScale(0.0f);
            e.setParam(perfParam(CHORUS), CH_OFF);
            e.noteOn(69, 100);
            play(e, SR, 0.05f);
            return pitchOf(e, SR);
        };
        const float hzSine = xmodMeanHz(W2_LO_SINE);
        const float hzSaw = xmodMeanHz(W2_LO_SAW);
        const float hzPulse = xmodMeanHz(W2_LO_PULSE);
        CHECK(hzSine < 540.0f && hzSaw > 880.0f && hzPulse > 950.0f,
              "AM08-018 XMOD polarity: sine=%.1f Hz saw=%.1f Hz pulse=%.1f Hz", hzSine, hzSaw, hzPulse);
    }

    if (fails == 0)
        std::printf("all engine tests passed\n");
    return fails == 0 ? 0 : 1;
}
