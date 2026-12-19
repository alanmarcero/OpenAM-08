/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), AM-08 changes Alan Marcero */
// FAKE5's building blocks, from PROPHET 67's and REEVES' engine. The band-limited steps and ramps alias at -80 dB.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>

namespace am
{
constexpr float PI = 3.14159265358979f;

inline float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
inline float minf(float a, float b) { return a < b ? a : b; }
inline float maxf(float a, float b) { return a > b ? a : b; }
inline float fastFloorF(float x)
{
    if (std::fabs(x) < 8388608.0f) {
        int i = static_cast<int>(x);
        return static_cast<float>(static_cast<float>(i) > x ? i - 1 : i);
    }
    return x;
}
/* 2^x, fast (a polynomial: 2e-7 off), for what runs per sample */
inline float fexp2(float x)
{
    if (!(x >= -126.0f))
        return 0.0f;
    if (x > 127.0f)
        x = 127.0f;
    int fi = static_cast<int>(x);
    if (static_cast<float>(fi) > x)
        --fi;
    float f = x - static_cast<float>(fi);
    float p = 1.534580891e-04f;
    p = p * f + 1.339993158e-03f;
    p = p * f + 9.618488972e-03f;
    p = p * f + 5.550328776e-02f;
    p = p * f + 2.402264689e-01f;
    p = p * f + 6.931472057e-01f;
    p = p * f + 1.0f;
    const uint32_t bits = static_cast<uint32_t>(fi + 127) << 23;
    float scale = 0.0f;
    std::memcpy(&scale, &bits, sizeof(scale));
    return p * scale;
}
inline float flushDn(float x) { return std::fabs(x) < 1e-15f ? 0.0f : x; }
inline uint32_t rndU(uint32_t &s)
{
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}
inline float rndF(uint32_t &s) { return (float)(int32_t)rndU(s) * (1.0f / 2147483648.0f); }   /* -1..1 */
/* a gentle tanh (Pade, flat at +-3) */
inline float softT(float x)
{
    if (x > 3.0f)
        return 1.0f;
    if (x < -3.0f)
        return -1.0f;
    float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}
/* sin(2 pi ph), ph 0..1 (a parabola refined: 0.1 % off, no table) */
inline float sinTurn(float ph)
{
    float x = (ph >= 0.0f && ph < 1.0f) ? ph : (ph - fastFloorF(ph));
    x = x < 0.5f ? x : x - 1.0f;                   /* -0.5..0.5 */
    float y = 8.0f * x - 16.0f * x * std::fabs(x);
    return 0.225f * (y * std::fabs(y) - y) + y;
}

/* A linear ramp of fixed length: it reaches each new target in exactly len samples, at any block size */
struct Glide {
    float y = -1.0f, to = 0.0f, step = 0.0f;         /* y -1: the next target snaps */
    int len = 1, left = 0;
    void prepare(double sr, float sec)
    {
        len = (int)std::lround(maxf(sec * (float)sr, 1.0f));
        y = -1.0f;
        left = 0;
    }
    float next(float target)
    {
        if (y < 0.0f) {
            y = to = target;
        } else if (std::fabs(target - to) > 0.0f) {  /* a new target: ramp from the current value */
            to = target;
            step = (to - y) / (float)len;
            left = len;
        }
        if (left > 0)
            y = --left > 0 ? y + step : to;
        return y;
    }
};

/* ----------------------------------------------------------- the BLEP tables --- */
constexpr int BL_H = 8, BL_OS = 1024, BL_N = 2 * BL_H * BL_OS + 2;
constexpr uint32_t ORING = 32u;
const float *blepTables();                           /* the step's (0..BL_N) and the ramp's residual (BL_N..) */

/* A band-limited output line: corrections land in a ring around where they happen, the output is BL_H samples late */
struct BlRing {
    float ring[ORING];
    uint32_t rp;
    void clear() { std::memset(this, 0, sizeof *this); }
    /* a step of height J (ramp 0) or a change of slope J per sample (ramp 1), d samples before this one */
    inline void add(const float *tab, float J, float d, int ramp)
    {
        if (J == 0.0f)
            return;
        const float *tb = tab + (ramp ? BL_N : 0);
        float di = d * (float)BL_OS;
        int i0 = (int)di;
        if (i0 >= BL_OS)
            i0 = BL_OS - 1;
        if (i0 < 0)
            i0 = 0;
        float fr = di - (float)i0;
        for (int j = -BL_H; j < BL_H; j++) {
            const float *q = tb + (j + BL_H) * BL_OS + i0;
            float b = q[0] + fr * (q[1] - q[0]);
            if (!ramp && j >= 0)
                b -= 1.0f;
            ring[(rp + (uint32_t)j) & (ORING - 1u)] += J * b;
        }
    }
    /* this sample's naive value in, the corrected one (BL_H late) out */
    inline float out(float naive)
    {
        ring[rp & (ORING - 1u)] += naive;
        uint32_t r = (rp - (uint32_t)BL_H) & (ORING - 1u);
        float o = ring[r];
        ring[r] = 0.0f;
        rp++;
        return o;
    }
};

/* ----------------------------------------------------------- the waveforms --- */
// The JP-08's oscillator shapes, -1..1 over a phase of 0..1. dc centres the pulse.
enum Shape : uint8_t { SH_SINE, SH_TRI, SH_SAW, SH_PULSE };
struct Wave {
    Shape shape = SH_SAW;
    float pw = 0.5f, dc = 0.0f;
    void set(Shape s, float width)
    {
        shape = s;
        pw = clampf(width, 0.003f, 0.997f);
        dc = 2.0f * pw - 1.0f;
    }
    inline float at(float ph) const              /* the value at a phase */
    {
        switch (shape) {
        case SH_SINE: return sinTurn(ph);
        case SH_TRI: return 1.0f - 4.0f * std::fabs(ph - 0.5f);
        case SH_PULSE: return (ph < pw ? 1.0f : -1.0f) - dc;
        case SH_SAW:
        default: return 2.0f * ph - 1.0f;
        }
    }
};

// tick() corrects each corner it passed: BLEP for steps, BLAMP for the triangle's bends.
struct Osc {
    float ph = 0.0f, lastPw = -1.0f;             // lastPw: -1 after a non-pulse tick
    BlRing r;
    void clear()
    {
        ph = 0.0f;
        lastPw = -1.0f;
        r.clear();
    }
    // ago: the samples since the phase reached b.
    inline void corners(const float *tab, const Wave &w, float a, float b, float inc, float ago)
    {
        if (inc <= 1e-12f)
            return;
        if (w.shape == SH_PULSE && a < w.pw && b >= w.pw)
            r.add(tab, -2.0f, clampf((b - w.pw) / inc + ago, 0.0f, 0.999f), 0);
        if (w.shape == SH_TRI && a < 0.5f && b >= 0.5f)
            r.add(tab, -8.0f * inc, clampf((b - 0.5f) / inc + ago, 0.0f, 0.999f), 1);
    }
    /* reset >= 0: hard sync, that many samples ago. wrapped (and wd, how long ago): the phase came round */
    inline float tick(const float *tab, const Wave &w, float inc, float reset, int &wrapped, float &wd)
    {
        float old = ph, p = old + inc;
        wrapped = 0;
        // PWM moves the edge past the phase (not on a wave switch).
        if (w.shape == SH_PULSE && lastPw >= 0.0f && (old < lastPw) != (old < w.pw))
            r.add(tab, old < w.pw ? 2.0f : -2.0f, 0.999f, 0);
        lastPw = w.shape == SH_PULSE ? w.pw : -1.0f;
        if (reset >= 0.0f) {                      /* synced: from where it got to straight back to the start */
            float pr = old + inc * (1.0f - reset);
            if (pr >= 1.0f) {
                pr -= 1.0f;
                const float wAgo = inc > 1e-12f ? clampf(pr / inc + reset, 0.0f, 0.999f) : reset;
                corners(tab, w, old, 1.0f, inc, wAgo);
                r.add(tab, w.at(0.0f) - w.at(0.999999f), wAgo, 0);
                if (w.shape == SH_TRI)
                    r.add(tab, 8.0f * inc, wAgo, 1);
                corners(tab, w, -1.0f, pr, inc, reset);
            } else {
                corners(tab, w, old, pr, inc, reset);
            }
            const float rAgo = clampf(reset, 0.0f, 0.999f);
            r.add(tab, w.at(0.0f) - w.at(pr), rAgo, 0);
            if (w.shape == SH_TRI && pr >= 0.5f)
                r.add(tab, 8.0f * inc, rAgo, 1);
            p = inc * reset;
            corners(tab, w, -1.0f, p, inc, 0.0f);
            wrapped = 1;
            wd = reset;
        } else if (p >= 1.0f) {
            p -= 1.0f;
            wrapped = 1;
            wd = inc > 1e-12f ? clampf(p / inc, 0.0f, 0.999f) : 0.0f;
            corners(tab, w, old, 1.0f, inc, wd);
            r.add(tab, w.at(0.0f) - w.at(0.999999f), wd, 0);
            if (w.shape == SH_TRI)
                r.add(tab, 8.0f * inc, wd, 1);
            corners(tab, w, -1.0f, p, inc, 0.0f);
        } else {
            corners(tab, w, old, p, inc, 0.0f);
        }
        ph = p;
        return r.out(w.at(p));
    }
};

/* ----------------------------------------------------------- the half-band --- */
/* a polyphase IIR half-band (two paths of four first-order allpasses; de Soras' elliptic design: -91 dB from 24.7 kHz
 * at 88.2, flat to 19.4 kHz) */
static const float HB_A0[4] = {0.0472898531f, 0.3385179585f, 0.6552730688f, 0.8745126132f};
static const float HB_A1[4] = {0.1727806110f, 0.5069776792f, 0.7764899192f, 0.9589457184f};
inline float hbAp4(float x, float *t, const float *a)
{
    float y0 = a[0] * (x - t[1]) + t[0], y1 = a[1] * (y0 - t[2]) + t[1], y2 = a[2] * (y1 - t[3]) + t[2],
          y3 = a[3] * (y2 - t[4]) + t[3];
    t[0] = x;
    t[1] = y0;
    t[2] = y1;
    t[3] = y2;
    t[4] = y3;
    return y3;
}
// A 2x decimator: two samples in, one out.
struct HalfBand {
    float d0[5] = {}, d1[5] = {}, dp = 0.0f;
    inline float down(float a, float b)
    {
        float y = 0.5f * (hbAp4(a, d0, HB_A0) + hbAp4(dp, d1, HB_A1));
        dp = b;
        return y;
    }
    void flush()
    {
        for (int i = 0; i < 5; i++) {
            d0[i] = flushDn(d0[i]);
            d1[i] = flushDn(d1[i]);
        }
        dp = flushDn(dp);
    }
};
} // namespace am
