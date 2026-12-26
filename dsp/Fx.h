/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), AM-08 changes Alan Marcero */
// The JUNO and CE-1 chorus rates and depths are published circuit values; JP-08 delay times/feedback are hardware-measured.
#pragma once
#include "Dsp.h"
#include "Params.h"
#include <algorithm>
#include <vector>

namespace am
{
// FAKE5's delay line.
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
        if (b.empty())
            return;
        b[(size_t)w] = x;
        w = (w + 1) & (n - 1);
    }
    inline float tap(int d) const { return b.empty() ? 0.0f : b[(size_t)((w - 1 - d) & (n - 1))]; }
    inline float read(float d) const                 /* d samples back (>= 1), Hermite */
    {
        if (b.size() < 4)
            return 0.0f;
        d = clampf(d, 1.0f, (float)(n - 4));
        int i = (int)d;
        float f = d - (float)i;
        float y0 = tap(i - 1), y1 = tap(i), y2 = tap(i + 1), y3 = tap(i + 2);
        float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }
};

// The BBD's anti-alias and reconstruction filters (two one-poles) and its soft overload.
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
        fade = 1.0f - std::exp(-1.0f / (0.012f * sr));
        kJuno = 1.0f - std::exp(-2.0f * PI * 7500.0f / sr);
        kCe1 = 1.0f - std::exp(-2.0f * PI * 5200.0f / sr);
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
        depthNow = -1.0f;
        shown = CH_OFF;
    }
    // inL/inR: the stereo voice mix. intensity: the CE-1's, 0..1.
    void process(const float *inL, const float *inR, float *L, float *R, int n, int mode, float intensity)
    {
        if (mode != shown && wet < 1e-3f)
            shown = mode;                            // switch once the old mode fades out
        const bool on = shown != CH_OFF && shown == mode;
        if (!on && shown == CH_OFF && wet == 0.0f) {
            for (int i = 0; i < n; i++) {
                L[i] = 0.8f * inL[i];
                R[i] = 0.8f * inR[i];
            }
            return;
        }
        float rate = 0.513f, mid = 3.5e-3f, depth = 1.85e-3f;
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
        }
        const float inc = rate / sr, k = (shown == CH_CE1) ? kCe1 : kJuno;
        if (depthNow < 0.0f)
            depthNow = depth;
        for (int i = 0; i < n; i++) {
            wet += ((on ? 1.0f : 0.0f) - wet) * fade;
            depthNow += (depth - depthNow) * fade;   // a new INTENSITY glides, so the taps do not jump
            ph += inc;
            if (ph >= 1.0f)
                ph -= 1.0f;
            const float tri = 1.0f - 4.0f * std::fabs(ph - 0.5f);   // -1..1
            lineA.push(shown == CH_CE1 ? 0.5f * (inL[i] + inR[i]) : inL[i]);
            lineB.push(inR[i]);
            const float a = toneA.run(lineA.read((mid + depthNow * tri) * sr), k);
            if (shown == CH_CE1) {
                L[i] = 0.8f * (inL[i] + wet * a);
                R[i] = 0.8f * (inR[i] - wet * a);
                continue;
            }
            const float b = toneB.run(lineB.read((mid - depthNow * tri) * sr), k);
            L[i] = 0.8f * (inL[i] + wet * a);
            R[i] = 0.8f * (inR[i] + wet * b);
        }
        toneA.a = flushDn(toneA.a);
        toneA.b = flushDn(toneA.b);
        toneB.a = flushDn(toneB.a);
        toneB.b = flushDn(toneB.b);
        if (!on && shown == CH_OFF && wet < 1e-7f) {
            wet = 0.0f;
            lineA.clear();
            lineB.clear();
            toneA = toneB = BbdTone();
        }
    }

private:
    DLine lineA, lineB;
    BbdTone toneA, toneB;
    float sr = 44100.0f, ph = 0.0f, wet = 0.0f, depthNow = -1.0f;
    float fade = 1.0f - 0.998112f, kJuno = 0.6565f, kCe1 = 0.5233f;
    int shown = CH_OFF;
};

class Delay
{
public:
    static constexpr float MAX_SEC = 1.0f;
    void prepare(float sampleRate)
    {
        sr = sampleRate;
        glide = 1.0f - std::exp(-1.0f / (0.05f * sr));
        toneK = 1.0f - std::exp(-2.0f * PI * 6000.0f / sr);
        line.alloc((int)(MAX_SEC * sr) + 8);
        clear();
    }
    void clear()
    {
        line.clear();
        tone = 0.0f;
        timeNow = fbNow = -1.0f;
        tailSamples = 0;
    }
    bool hasTail() const { return tailSamples > 0; }
    // level, time and feedback: the JP-08's 0..15 steps (hardware-measured times and feedback law).
    void process(const float *x, float *L, float *R, int n, int level, int time, int feedback, bool hasSend = true)
    {
        static constexpr float DELAY_TIME_SEC[16] = {
            0.020f, 0.024f, 0.032f, 0.036f, 0.048f, 0.060f, 0.076f, 0.098f,
            0.124f, 0.160f, 0.204f, 0.258f, 0.338f, 0.442f, 0.573f, 0.718f,
        };
        const float target = DELAY_TIME_SEC[std::clamp(time, 0, 15)] * sr;
        if (timeNow < 0.0f)
            timeNow = target;
        const float lv = hasSend ? (float)(level * level) / 225.0f : 0.0f;
        const float fb = 0.923f * (float)std::clamp(feedback, 0, 15) / 15.0f;
        if (fbNow < 0.0f)
            fbNow = fb;
        bool active = false;
        for (int i = 0; i < n; i++) {
            timeNow += (target - timeNow) * glide;   // a new TIME glides, so the pitch bends instead of a click
            fbNow += (fb - fbNow) * glide;
            const float echo = line.read(timeNow);
            tone += toneK * (echo - tone);
            const float in = (hasSend ? x[i] * lv : 0.0f) + tone * fbNow;
            line.push(in);
            L[i] += echo;
            R[i] += echo;
            if (std::fabs(echo) > 1e-6f || std::fabs(in) > 1e-6f)
                active = true;
        }
        tone = flushDn(tone);
        const int maxTail = (int)(MAX_SEC * sr) + 16;
        if (active)
            tailSamples = maxTail;
        else if (tailSamples > 0) {
            tailSamples = std::max(0, tailSamples - n);
            if (tailSamples == 0)
                clear();
        }
    }

private:
    DLine line;
    float sr = 44100.0f, tone = 0.0f, timeNow = -1.0f, fbNow = -1.0f;
    float glide = 1.0f - 0.9995466f, toneK = 0.5747f;
    int tailSamples = 0;
};
} // namespace am
