// RVB BUS - modulated 8-line feedback delay network with per-model voicing.
#pragma once
#include "Effects.h"

namespace provoc::dsp
{
struct ReverbModule
{
    static constexpr int N = 8;
    float sr = 48000;
    DelayLine lines[N];
    DelayLine pre[2];
    Allpass inDiff[2][4];
    Allpass spring[2][8];
    OnePole damp[N], lowDamp[N];
    Biquad outHP[2], outLP[2];
    LFO mod[N];
    HeadShifter shim;
    EnvFollower swellEnv;
    float swellGain = 0;
    float baseLen[N] {};
    DelayLine er[2];
    float shimFb = 0;

    void prepare (float s)
    {
        sr = s;
        static const float lens[N] = { 1031, 1327, 1523, 1801, 2003, 2273, 2591, 2833 };
        for (int i = 0; i < N; ++i) { baseLen[i] = lens[i] * sr / 44100.0f; lines[i].prepare ((int) (baseLen[i] * 3.2f) + 64); }
        for (auto& p : pre) p.prepare ((int) (sr * 0.32f));
        for (auto& e : er) e.prepare ((int) (sr * 0.12f));
        static const int ap[4] = { 113, 162, 241, 349 };
        for (int c = 0; c < 2; ++c)
        {
            for (int k = 0; k < 4; ++k) inDiff[c][k].prepare ((int) (ap[k] * sr / 44100.0f) + c * 7, 0.7f);
            for (int k = 0; k < 8; ++k) spring[c][k].prepare (2 + k + c, 0.75f);
        }
        shim.prepare (sr, 70);
        swellEnv.set (sr, 2, 250);
        reset();
    }
    void reset()
    {
        for (auto& l : lines) l.clear();
        for (auto& p : pre) p.clear();
        for (auto& e : er) e.clear();
        shim.clear(); shimFb = 0; swellGain = 0;
        for (auto& d : damp) d.reset();
        for (auto& d : lowDamp) d.reset();
    }

    // L/R input are the *send* signals, output is wet only (added by caller)
    void process (int model, const float* v, const float* inL, const float* inR, float* outL, float* outR, int n, float inGain)
    {
        struct Voice { float size, diffuse, damping, erAmt, width; };
        static const Voice vo[] = {
            { 0.45f, 0.6f, 0.35f, 0.5f, 0.8f },  // Room
            { 0.30f, 0.7f, 0.45f, 0.6f, 0.7f },  // Studio
            { 1.25f, 0.75f, 0.25f, 0.2f, 1.0f }, // Hall
            { 0.75f, 0.85f, 0.10f, 0.0f, 1.0f }, // Plate
            { 0.55f, 0.5f, 0.30f, 0.0f, 0.8f },  // Spring
            { 1.8f, 0.8f, 0.30f, 0.25f, 1.0f },  // Church
            { 1.4f, 0.8f, 0.20f, 0.1f, 1.0f },   // Shimmer
            { 1.0f, 0.9f, 0.25f, 0.6f, 1.0f },   // Velvet
            { 1.3f, 0.8f, 0.30f, 0.1f, 1.0f } }; // Swell
        const Voice& V = vo[juce::jlimit (0, 8, model)];
        const float level = v[0] / 100.0f * 1.4f;
        const float decayS = v[1] * 0.001f;
        const float preS = clampf (v[2] * 0.001f * sr, 1.0f, sr * 0.3f);
        const float modDepth = v[5] / 100.0f, modRate = v[6];
        const float lowD = v[8] / 100.0f, hiD = v[9] / 100.0f;
        outHP[0].set (Biquad::HP, sr, v[4], 0.7f); outHP[1].set (Biquad::HP, sr, v[4], 0.7f);
        outLP[0].set (Biquad::LP, sr, v[3], 0.7f); outLP[1].set (Biquad::LP, sr, v[3], 0.7f);

        float lens[N], g[N];
        for (int k = 0; k < N; ++k)
        {
            lens[k] = baseLen[k] * V.size;
            g[k] = std::pow (10.0f, -3.0f * (lens[k] / sr) / std::max (0.05f, decayS));
            damp[k].setLP (sr, 18000.0f * std::pow (0.06f, hiD * 0.8f + V.damping * 0.3f));
            lowDamp[k].setLP (sr, 60.0f + lowD * 500.0f);
        }
        for (int c = 0; c < 2; ++c) for (auto& a : inDiff[c]) a.g = 0.45f + 0.3f * V.diffuse;

        float shimAmt = 0, shimRatio = 2.0f, early = V.erAmt, late = 1.0f, swellMs = 0;
        if (model == 6) { shimAmt = v[10] / 100.0f; static const float r[] = { 2.0f, 1.4983f, 1.3348f, 0.5f }; shimRatio = r[(int) v[11]]; }
        if (model == 7) { early = v[10] / 100.0f; late = v[11] / 100.0f * 1.3f; }
        if (model == 8) { swellMs = v[10]; swellEnv.set (sr, 1, 200); }
        const float swellCoef = swellMs > 0 ? 1.0f / (swellMs * 0.001f * sr) : 1.0f;

        static const float erT[6] = { 0.0071f, 0.0119f, 0.0187f, 0.0253f, 0.0331f, 0.0457f };
        static const float erG[6] = { 0.8f, -0.6f, 0.55f, -0.45f, 0.35f, -0.3f };

        for (int i = 0; i < n; ++i)
        {
            float a = inL[i] * inGain, b = inR[i] * inGain;
            pre[0].push (a); pre[1].push (b);
            a = pre[0].read (preS); b = pre[1].read (preS);
            if (model == 4) for (int k = 0; k < 8; ++k) { a = spring[0][k].process (a); b = spring[1][k].process (b); }
            er[0].push (a); er[1].push (b);
            float erL = 0, erR = 0;
            if (early > 0)
                for (int k = 0; k < 6; ++k) { erL += er[0].read (erT[k] * sr * (0.6f + V.size * 0.4f)) * erG[k]; erR += er[1].read (erT[k] * sr * (0.65f + V.size * 0.4f)) * erG[(k + 1) % 6]; }
            for (auto& ap : inDiff[0]) a = ap.process (a);
            for (auto& ap : inDiff[1]) b = ap.process (b);

            // FDN read
            float o[N];
            for (int k = 0; k < N; ++k)
            {
                const float m = mod[k].tick (modRate * (0.7f + 0.1f * (float) k), sr) * modDepth * 0.0025f * sr;
                o[k] = lines[k].read (lens[k] + m + 2.0f);
            }
            // Householder mixing
            float sum = 0; for (float x : o) sum += x;
            sum *= 2.0f / N;
            float outA = 0, outB = 0;
            for (int k = 0; k < N; ++k)
            {
                float x = (o[k] - sum) * g[k];
                x = damp[k].lp (x);
                x = x - lowDamp[k].lp (x) * lowD * 0.7f;
                float inj = (k & 1) ? b : a;
                if (shimAmt > 0 && k < 2) inj += shimFb * shimAmt * 0.6f;
                lines[k].push (x + inj * 0.35f);
                if (k & 1) outB += o[k]; else outA += o[k];
            }
            if (shimAmt > 0) shimFb = shim.process (0.5f * (outA + outB) * 0.25f, shimRatio);
            float wl = (outA * late * 0.3f + erL * early * 0.5f), wr = (outB * late * 0.3f + erR * early * 0.5f);
            const float mid = 0.5f * (wl + wr), side = 0.5f * (wl - wr) * V.width;
            wl = mid + side; wr = mid - side;
            if (swellMs > 0)
            {
                const float e = swellEnv.process (inL[i] + inR[i]);
                const float target = e > 0.02f ? 1.0f : 0.0f;
                swellGain += (target - swellGain) * (target > swellGain ? swellCoef : swellCoef * 0.3f);
                wl *= swellGain; wr *= swellGain;
            }
            outL[i] += outLP[0].process (outHP[0].process (wl)) * level;
            outR[i] += outLP[1].process (outHP[1].process (wr)) * level;
        }
    }
};
} // namespace provoc::dsp
