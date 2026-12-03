// Key detection (Auto key mode), chord detection from the instrument input (INST key mode)
// and from held MIDI notes (MIDI key mode), plus an instrument tuner.
#pragma once
#include "Common.h"
#include <juce_dsp/juce_dsp.h>

namespace provoc::dsp
{
// Krumhansl-Schmuckler key finding over a decaying pitch-class histogram of the sung notes
class AutoKey
{
public:
    void reset() { for (auto& h : hist) h = 0; key = 0; minor = false; }
    void addNote (float midi, float seconds)
    {
        if (midi <= 0) return;
        const int pc = ((int) std::lround (midi) % 12 + 12) % 12;
        for (auto& h : hist) h *= std::exp (-seconds / 25.0f);
        hist[pc] += seconds;
        timer += seconds;
        if (timer > 0.5f) { timer = 0; evaluate(); }
    }
    int key = 0; bool minor = false;
private:
    void evaluate()
    {
        static const float maj[12] = { 6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f };
        static const float mnr[12] = { 6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f };
        float total = 0; for (float h : hist) total += h;
        if (total < 1.0f) return;
        float best = -1e9f;
        for (int k = 0; k < 12; ++k)
            for (int m = 0; m < 2; ++m)
            {
                const float* prof = m ? mnr : maj;
                float s = 0;
                for (int i = 0; i < 12; ++i) s += hist[(i + k) % 12] * prof[i];
                if (s > best) { best = s; key = k; minor = m == 1; }
            }
    }
    float hist[12] {};
    float timer = 0;
};

// chord detection from a mono instrument signal via an FFT chromagram
class ChordDetector
{
public:
    void prepare (float sampleRate)
    {
        sr = sampleRate;
        decim = std::max (1, (int) std::round (sr / 11025.0f));
        dsr = sr / (float) decim;
        fifo.assign (kN, 0.0f);
        fftData.assign (kN * 2, 0.0f);
        window.resize (kN);
        for (int i = 0; i < kN; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (kTwoPi * (float) i / (float) (kN - 1));
        aa.set (Biquad::LP, sr, dsr * 0.4f, 0.7f);
        pos = 0; dc = 0; hop = 0;
        root = -1; isMinor = false; hasSeventh = false; level = 0;
    }
    void push (float x)
    {
        const float y = aa.process (x);
        if (++dc < decim) return;
        dc = 0;
        fifo[(size_t) pos] = y; pos = (pos + 1) % kN;
        level = level * 0.9995f + std::abs (y) * 0.0005f;
        if (++hop >= kN / 4) { hop = 0; analyse(); }
    }
    int root = -1; bool isMinor = false, hasSeventh = false; float level = 0;
    float chroma[12] {};
    // pitch classes of the current chord
    void chordTones (bool* pcs) const
    {
        for (int i = 0; i < 12; ++i) pcs[i] = false;
        if (root < 0) return;
        pcs[root] = true; pcs[(root + (isMinor ? 3 : 4)) % 12] = true; pcs[(root + 7) % 12] = true;
        if (hasSeventh) pcs[(root + 10) % 12] = true;
    }
private:
    static constexpr int kOrder = 12, kN = 1 << kOrder;
    void analyse()
    {
        if (level < 0.002f) return;
        for (int i = 0; i < kN; ++i) fftData[(size_t) i] = fifo[(size_t) ((pos + i) % kN)] * window[(size_t) i];
        std::fill (fftData.begin() + kN, fftData.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform (fftData.data());
        float c[12] {};
        for (int b = 2; b < kN / 2; ++b)
        {
            const float f = (float) b * dsr / (float) kN;
            if (f < 70 || f > 2000) continue;
            const float m = hzToMidi (f);
            const int pc = ((int) std::lround (m) % 12 + 12) % 12;
            const float mag = fftData[(size_t) b];
            c[pc] += mag * mag;
        }
        float mx = 1e-9f; for (float v : c) mx = std::max (mx, v);
        for (int i = 0; i < 12; ++i) chroma[i] = chroma[i] * 0.5f + 0.5f * (c[i] / mx);
        float best = -1e9f; int br = -1; bool bm = false, b7 = false;
        for (int r = 0; r < 12; ++r)
            for (int q = 0; q < 4; ++q)
            {
                const bool mn = (q & 1) != 0, sev = (q & 2) != 0;
                int tones[4] = { r, (r + (mn ? 3 : 4)) % 12, (r + 7) % 12, (r + 10) % 12 };
                const int nt = sev ? 4 : 3;
                float s = 0;
                for (int i = 0; i < 12; ++i)
                {
                    bool in = false; for (int t = 0; t < nt; ++t) in |= tones[t] == i;
                    s += in ? chroma[i] : -0.35f * chroma[i];
                }
                s += chroma[r] * 0.35f;              // root emphasis
                if (sev) s -= 0.15f;                 // prefer triads
                if (s > best) { best = s; br = r; bm = mn; b7 = sev; }
            }
        root = br; isMinor = bm; hasSeventh = b7;
    }
    float sr = 48000, dsr = 11025;
    int decim = 4, pos = 0, dc = 0, hop = 0;
    std::vector<float> fifo, fftData, window;
    juce::dsp::FFT fft { kOrder };
    Biquad aa;
};

// tuner: YIN on the instrument input - uses a long window for low strings
class Tuner
{
public:
    void prepare (float sampleRate)
    {
        sr = sampleRate;
        decim = std::max (1, (int) std::round (sr / 8000.0f));
        dsr = sr / (float) decim;
        ring.assign (kN, 0.0f); wbuf.assign (kN, 0.0f); dbuf.assign (1100, 0.0f);
        aa.set (Biquad::LP, sr, 1500.0f, 0.7f);
        wp = 0; dc = 0; hop = 0; hz = 0;
    }
    void push (float x)
    {
        const float y = aa.process (x);
        if (++dc < decim) return;
        dc = 0;
        ring[(size_t) wp] = y; wp = (wp + 1) % kN;
        if (++hop >= 256) { hop = 0; analyse(); }
    }
    float hz = 0;
private:
    static constexpr int kN = 2048;
    void analyse()
    {
        const int W = 1024, maxTau = std::min (1000, (int) (dsr / 38.0f)), minTau = (int) (dsr / 1200.0f);
        auto& w = wbuf;
        double e = 0;
        for (int i = 0; i < kN; ++i) { w[(size_t) i] = ring[(size_t) ((wp + i) % kN)]; e += w[(size_t) i] * w[(size_t) i]; }
        if (std::sqrt (e / kN) < 0.003) { hz = 0; return; }
        auto& d = dbuf;
        float run = 0; d[0] = 1;
        for (int tau = 1; tau <= maxTau; ++tau)
        {
            float s = 0;
            for (int j = 0; j < W; ++j) { const float q = w[(size_t) j] - w[(size_t) (j + tau)]; s += q * q; }
            run += s; d[(size_t) tau] = run > 0 ? s * (float) tau / run : 1;
        }
        for (int tau = minTau; tau < maxTau; ++tau)
            if (d[(size_t) tau] < 0.12f)
            {
                while (tau + 1 < maxTau && d[(size_t) tau + 1] < d[(size_t) tau]) ++tau;
                float t = (float) tau;
                const float a = d[(size_t) tau - 1], b = d[(size_t) tau], c = d[(size_t) tau + 1];
                const float den = a + c - 2 * b; if (std::abs (den) > 1e-9f) t += 0.5f * (a - c) / den;
                hz = dsr / t; return;
            }
        hz = 0;
    }
    float sr = 48000, dsr = 8000;
    int decim = 6, wp = 0, dc = 0, hop = 0;
    std::vector<float> ring, wbuf, dbuf;
    Biquad aa;
};
} // namespace provoc::dsp
