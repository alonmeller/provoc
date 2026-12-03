// Small, allocation-free DSP building blocks used throughout ProVoc.
#pragma once
#include <cmath>
#include <vector>
#include <array>
#include <algorithm>
#include <cstdint>

namespace provoc::dsp
{
constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g) { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }
inline float clampf (float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float lerp (float a, float b, float t) { return a + (b - a) * t; }
inline float midiToHz (float m) { return 440.0f * std::pow (2.0f, (m - 69.0f) / 12.0f); }
inline float hzToMidi (float f) { return 69.0f + 12.0f * std::log2 (std::max (f, 1.0f) / 440.0f); }
inline float softClip (float x) { return std::tanh (x); }

// fast deterministic white noise
struct Noise
{
    uint32_t s = 22222;
    float next() { s = s * 1664525u + 1013904223u; return (float) ((int32_t) s) * (1.0f / 2147483648.0f); }
};

// ----------------------------------------------------------------------------
struct Smoother
{
    float cur = 0, target = 0, coef = 0.999f;
    void setTime (float sr, float ms) { coef = std::exp (-1.0f / std::max (1.0f, ms * 0.001f * sr)); }
    void reset (float v) { cur = target = v; }
    float next() { cur = target + (cur - target) * coef; return cur; }
};

// ----------------------------------------------------------------------------
struct OnePole
{
    float a = 0, z = 0;
    void setLP (float sr, float hz) { a = std::exp (-kTwoPi * clampf (hz, 1.0f, sr * 0.49f) / sr); }
    float lp (float x) { z = x + (z - x) * a; return z; }
    float hp (float x) { return x - lp (x); }
    void reset() { z = 0; }
};

// ----------------------------------------------------------------------------
// RBJ biquad, transposed direct form II
struct Biquad
{
    enum Type { LP, HP, BP, Notch, Peak, LowShelf, HighShelf, AP };
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    void set (Type t, float sr, float f, float q, float gainDb = 0)
    {
        f = clampf (f, 10.0f, sr * 0.48f);
        q = std::max (q, 0.05f);
        const float A = std::pow (10.0f, gainDb / 40.0f);
        const float w = kTwoPi * f / sr, cw = std::cos (w), sw = std::sin (w);
        const float alpha = sw / (2.0f * q);
        float B0 = 1, B1 = 0, B2 = 0, A0 = 1, A1 = 0, A2 = 0;
        switch (t)
        {
            case LP:   B0 = (1 - cw) * 0.5f; B1 = 1 - cw; B2 = B0; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
            case HP:   B0 = (1 + cw) * 0.5f; B1 = -(1 + cw); B2 = B0; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
            case BP:   B0 = alpha; B1 = 0; B2 = -alpha; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
            case Notch:B0 = 1; B1 = -2 * cw; B2 = 1; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
            case AP:   B0 = 1 - alpha; B1 = -2 * cw; B2 = 1 + alpha; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
            case Peak: B0 = 1 + alpha * A; B1 = -2 * cw; B2 = 1 - alpha * A; A0 = 1 + alpha / A; A1 = -2 * cw; A2 = 1 - alpha / A; break;
            case LowShelf:
            {
                const float s = 2 * std::sqrt (A) * alpha;
                B0 = A * ((A + 1) - (A - 1) * cw + s); B1 = 2 * A * ((A - 1) - (A + 1) * cw); B2 = A * ((A + 1) - (A - 1) * cw - s);
                A0 = (A + 1) + (A - 1) * cw + s; A1 = -2 * ((A - 1) + (A + 1) * cw); A2 = (A + 1) + (A - 1) * cw - s; break;
            }
            case HighShelf:
            {
                const float s = 2 * std::sqrt (A) * alpha;
                B0 = A * ((A + 1) + (A - 1) * cw + s); B1 = -2 * A * ((A - 1) + (A + 1) * cw); B2 = A * ((A + 1) + (A - 1) * cw - s);
                A0 = (A + 1) - (A - 1) * cw + s; A1 = 2 * ((A - 1) - (A + 1) * cw); A2 = (A + 1) - (A - 1) * cw - s; break;
            }
        }
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }
    inline float process (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void reset() { z1 = z2 = 0; }
    // magnitude response (for drawing)
    float magnitude (float f, float sr) const
    {
        const double w = 2.0 * 3.14159265358979 * f / sr;
        const double cr = std::cos (w), ci = -std::sin (w), c2r = std::cos (2 * w), c2i = -std::sin (2 * w);
        const double nr = b0 + b1 * cr + b2 * c2r, ni = b1 * ci + b2 * c2i;
        const double dr = 1 + a1 * cr + a2 * c2r, di = a1 * ci + a2 * c2i;
        return (float) std::sqrt ((nr * nr + ni * ni) / std::max (1e-20, dr * dr + di * di));
    }
};

// state-variable filter (Chamberlin/TPT) for modulated filters
struct SVF
{
    float ic1 = 0, ic2 = 0, g = 0, k = 1, a1 = 0, a2 = 0, a3 = 0;
    float lpOut = 0, bpOut = 0, hpOut = 0;
    void set (float sr, float f, float res01)
    {
        f = clampf (f, 20.0f, sr * 0.45f);
        g = std::tan (kPi * f / sr);
        k = 2.0f - 1.96f * clampf (res01, 0.0f, 1.0f);
        a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    void process (float x)
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
        lpOut = v2; bpOut = v1; hpOut = x - k * v1 - v2;
    }
    void reset() { ic1 = ic2 = 0; }
};

// ----------------------------------------------------------------------------
struct DelayLine
{
    std::vector<float> buf;
    int mask = 0, w = 0;
    void prepare (int maxSamples)
    {
        int n = 1; while (n < maxSamples + 4) n <<= 1;
        buf.assign ((size_t) n, 0.0f); mask = n - 1; w = 0;
    }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
    inline void push (float x) { buf[(size_t) w] = x; w = (w + 1) & mask; }
    inline float tap (int d) const { return buf[(size_t) ((w - 1 - d) & mask)]; }
    // fractional (cubic Hermite) read, d in samples (>= 1)
    inline float read (float d) const
    {
        d = std::max (d, 1.0f);
        const float rp = (float) w - d;
        int i = (int) std::floor (rp);
        const float f = rp - (float) i;
        const float xm1 = buf[(size_t) ((i - 1) & mask)], x0 = buf[(size_t) (i & mask)];
        const float x1 = buf[(size_t) ((i + 1) & mask)], x2 = buf[(size_t) ((i + 2) & mask)];
        const float c1 = 0.5f * (x1 - xm1), c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }
    int size() const { return mask + 1; }
};

// ----------------------------------------------------------------------------
struct LFO
{
    float phase = 0;
    // shape: 0 sine, 1 tri, 2 square, 3 saw up, 4 saw down, 5 S&H
    float shOut = 0; Noise n;
    float tick (float hz, float sr, int shape = 0, float phaseOffset = 0)
    {
        float p = phase + phaseOffset; p -= std::floor (p);
        float v;
        switch (shape)
        {
            case 1: v = 1.0f - 4.0f * std::abs (p - 0.5f); break;
            case 2: v = p < 0.5f ? 1.0f : -1.0f; break;
            case 3: v = 2.0f * p - 1.0f; break;
            case 4: v = 1.0f - 2.0f * p; break;
            case 5: v = shOut; break;
            default: v = std::sin (kTwoPi * p); break;
        }
        phase += hz / sr;
        if (phase >= 1.0f) { phase -= std::floor (phase); shOut = n.next(); }
        return v;
    }
};

// ----------------------------------------------------------------------------
struct EnvFollower
{
    float env = 0, att = 0.99f, rel = 0.999f;
    void set (float sr, float attackMs, float releaseMs)
    {
        att = std::exp (-1.0f / std::max (1.0f, attackMs * 0.001f * sr));
        rel = std::exp (-1.0f / std::max (1.0f, releaseMs * 0.001f * sr));
    }
    float process (float x)
    {
        const float a = std::abs (x);
        env = a > env ? a + (env - a) * att : a + (env - a) * rel;
        return env;
    }
};

// Schroeder allpass for diffusion
struct Allpass
{
    DelayLine d; int len = 1; float g = 0.6f;
    void prepare (int l, float gain) { len = std::max (1, l); g = gain; d.prepare (len + 8); }
    float process (float x)
    {
        const float del = d.tap (len - 1);
        const float w = x + g * del;
        d.push (w);
        return del - g * w;
    }
};

// tempo helpers
inline float syncedHz (int syncIdx, double bpm, float freeHz, double (*beatsFn) (int))
{
    if (syncIdx <= 0 || bpm <= 0) return freeHz;
    const double beats = beatsFn (syncIdx);
    return (float) (bpm / 60.0 / beats);
}
inline float syncedMs (int syncIdx, double bpm, float freeMs, double (*beatsFn) (int))
{
    if (syncIdx <= 0 || bpm <= 0) return freeMs;
    return (float) (beatsFn (syncIdx) * 60000.0 / bpm);
}
} // namespace provoc::dsp
