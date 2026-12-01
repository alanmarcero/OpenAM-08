/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), AM-08 changes Alan Marcero */
/* AM-08's effects, after the voices:
 *   Chorus  the JUNO-106's (two bucket brigades swept in opposite directions by one triangle: I slow, II faster,
 *           I+II a fast shallow shimmer) and the BOSS CE-1's (one bucket brigade, its INTENSITY the sweep's depth;
 *           the wet in phase on the left, inverted on the right). Each wet path is darkened and rounded off as a
 *           bucket brigade's is. A new mode fades in.
 *   Delay   the JP-08's: LEVEL, TIME and FEEDBACK in 16 steps each, a plain digital echo, a little darker each repeat.
 * Estimates (not measured on hardware): the JUNO rates and depths are the JUNO-60's published circuit values (the
 * JUNO-106 uses the same circuit), the CE-1's rate and depth, and the JP-08 delay's times. */
#pragma once
#include "Dsp.h"
#include "Params.h"
#include <algorithm>
#include <vector>

namespace am
{
/* a delay line of a power of two, read at a fractional distance (cubic; FAKE5's) */
struct DLine {
    std::vector<float> b;
    int n = 1, w = 0;
    void alloc(int len)
    {
        n = 1;
        while (n < len + 4)
            n <<= 1;
        b.assign((size_t)n, 0.0f);
        w = 0;
    }
    void clear()
    {
        std::fill(b.begin(), b.end(), 0.0f);
        w = 0;
    }
    inline void push(float x)
    {
        b[(size_t)w] = x;
        w = (w + 1) & (n - 1);
    }
    inline float tap(int d) const { return b[(size_t)((w - 1 - d) & (n - 1))]; }
    inline float read(float d) const                 /* d samples back (>= 1), Hermite */
    {
        d = clampf(d, 1.0f, (float)(n - 4));
        int i = (int)d;
        float f = d - (float)i;
        float y0 = tap(i - 1), y1 = tap(i), y2 = tap(i + 1), y3 = tap(i + 2);
        float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }
};

/* a bucket brigade's tone: two one-poles (its anti-alias and reconstruction filters) and its gentle overload */
struct BbdTone {
    float a = 0.0f, b = 0.0f;
    inline float run(float x, float k)
    {
        a += k * (x - a);
        b += k * (a - b);
        return softT(b * 1.4f) * (1.0f / 1.4f);
    }
};

class Chorus
{
public:
    void prepare(float sampleRate)
    {
        sr = sampleRate;
        lineA.alloc((int)(0.03f * sr));
        lineB.alloc((int)(0.03f * sr));
        clear();
    }
    void clear()
    {
        lineA.clear();
        lineB.clear();
        toneA = toneB = BbdTone();
        ph = 0.0f;
        wet = 0.0f;
        shown = CH_OFF;
    }
    /* x: the voices (mono); out to L, R. intensity 0..1 (the CE-1's) */
    void process(const float *x, float *L, float *R, int n, int mode, float intensity)
    {
        if (mode != shown && wet < 1e-3f)
            shown = mode;                            /* (the old mode faded out: the new one comes in) */
        const bool on = shown != CH_OFF && shown == mode;
        const float fade = 1.0f - std::exp(-1.0f / (0.012f * sr));
        float rate = 0.513f, mid = 3.5e-3f, depth = 1.85e-3f, toneHz = 7500.0f;
        if (shown == CH_JUNO2)
            rate = 0.863f;
        if (shown == CH_JUNO12) {
            rate = 9.75f;
            mid = 3.39e-3f;
            depth = 0.17e-3f;
        }
        if (shown == CH_CE1) {
            rate = 0.65f;
            mid = 6.0e-3f;
            depth = 0.4e-3f + 2.6e-3f * intensity;
            toneHz = 5200.0f;
        }
        const float inc = rate / sr, k = 1.0f - std::exp(-2.0f * PI * toneHz / sr);
        for (int i = 0; i < n; i++) {
            wet += ((on ? 1.0f : 0.0f) - wet) * fade;
            ph += inc;
            ph -= std::floor(ph);
            const float tri = 1.0f - 4.0f * std::fabs(ph - 0.5f);   /* -1..1 */
            lineA.push(x[i]);
            lineB.push(x[i]);
            const float a = toneA.run(lineA.read((mid + depth * tri) * sr), k);
            if (shown == CH_CE1) {
                L[i] = 0.8f * (x[i] + wet * a);
                R[i] = 0.8f * (x[i] - wet * a);
                continue;
            }
            const float b = toneB.run(lineB.read((mid - depth * tri) * sr), k);
            L[i] = 0.8f * (x[i] + wet * a);
            R[i] = 0.8f * (x[i] + wet * b);
        }
        toneA.a = flushDn(toneA.a);
        toneA.b = flushDn(toneA.b);
        toneB.a = flushDn(toneB.a);
        toneB.b = flushDn(toneB.b);
    }

private:
    DLine lineA, lineB;
    BbdTone toneA, toneB;
    float sr = 44100.0f, ph = 0.0f, wet = 0.0f;
    int shown = CH_OFF;
};

class Delay
{
public:
    static constexpr float MAX_SEC = 1.0f;
    void prepare(float sampleRate)
    {
        sr = sampleRate;
        line.alloc((int)(MAX_SEC * sr) + 8);
        clear();
    }
    void clear()
    {
        line.clear();
        tone = 0.0f;
        timeNow = -1.0f;
    }
    /* level, time, feedback: the JP-08's 0..15 (level 0 or feedback 0: off) */
    void process(const float *x, float *L, float *R, int n, int level, int time, int feedback)
    {
        const float target = 0.02f * std::pow(45.0f, (float)time / 15.0f) * sr;   /* 20 ms to 0.9 s */
        if (timeNow < 0.0f)
            timeNow = target;
        const float glide = 1.0f - std::exp(-1.0f / (0.05f * sr)), k = 1.0f - std::exp(-2.0f * PI * 6000.0f / sr);
        const float lv = (float)(level * level) / 225.0f, fb = 0.85f * (float)feedback / 15.0f;
        for (int i = 0; i < n; i++) {
            timeNow += (target - timeNow) * glide;   /* (a new time bends the echo, as a tape's would, no click) */
            const float echo = line.read(timeNow);
            tone += k * (echo - tone);
            line.push(x[i] * lv + tone * fb);
            L[i] += echo;
            R[i] += echo;
        }
        tone = flushDn(tone);
    }

private:
    DLine line;
    float sr = 44100.0f, tone = 0.0f, timeNow = -1.0f;
};
} // namespace am
