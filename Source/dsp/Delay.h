// DELAY module - 19 algorithms from the VOCLAS effect list.
#pragma once
#include "Effects.h"

namespace provoc::dsp
{
struct DelayModule
{
    float sr = 48000;
    DelayLine dl[2];
    LFO lfo[3];
    OnePole toneLP[2], toneHP[2], dcb[2];
    Biquad bq[2][3];
    SVF sweep[2];
    HeadShifter shifter[2];
    Allpass diff[2][3];
    EnvFollower duck;
    Noise nz;
    float duckGain = 1, flutter = 0, crushHold[2] {}, crushCount = 0;
    // glitch / slice state
    int64_t clock = 0;
    float glitchPos = -1, glitchLen = 0, glitchStart = 0; int glitchLeft = 0;
    // stutter state
    std::vector<float> stutBuf[2]; int stutLen = 1, stutIdx = 0, stutRec = 0; float stopRate = 1; bool stopWasOn = false;
    float beatPhase = 0, gatePhase = 0;

    void prepare (float s)
    {
        sr = s;
        for (auto& d : dl) d.prepare ((int) (sr * 2.6f));
        for (auto& sh : shifter) sh.prepare (sr, 60);
        const int ap[3] = { 142, 379, 607 };
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 3; ++k) diff[c][k].prepare ((int) (ap[k] * sr / 44100.0f) + c * 23, 0.6f);
        for (auto& b : stutBuf) b.assign ((size_t) (sr * 2.1f), 0.0f);
        duck.set (sr, 5, 300);
        reset();
    }
    void reset()
    {
        for (auto& d : dl) d.clear();
        for (auto& s : shifter) s.clear();
        for (int c = 0; c < 2; ++c) { toneLP[c].reset(); toneHP[c].reset(); dcb[c].reset(); sweep[c].reset(); for (auto& b : bq[c]) b.reset(); }
        glitchLeft = 0; stopRate = 1;
        for (auto& b : stutBuf) std::fill (b.begin(), b.end(), 0.0f);
    }

    // inGain: 1 when engaged, 0 while trailing after bypass
    void process (int model, const float* v, float* L, float* R, int n, const ProcessContext& ctx, float inGain, bool engaged)
    {
        if (model == 18) { stutter (v, L, R, n, ctx, engaged); return; }

        // ---- resolve common parameters (positions differ by model) ----
        float mix = v[0] / 100.0f, timeMs = 380, fb = 0.35f, level = 1, spread = 0.5f, mod = 0, tone = 0.55f, rPct = 1.0f;
        int sync = 0;
        auto common = [&] { timeMs = v[1]; fb = v[2] / 100.0f; level = dbToGain (v[3]); sync = (int) v[4]; };
        switch (model)
        {
            case 0: common(); spread = v[6] / 100.0f; tone = v[7] / 100.0f; rPct = v[8] / 100.0f; break;
            case 1: common(); mod = v[6] / 100.0f; tone = v[7] / 100.0f * 0.7f; break;
            case 2: case 3: common(); tone = v[6] / 100.0f; break;
            case 4: common(); spread = v[6] / 100.0f; tone = v[7] / 100.0f; break;
            case 5: common(); spread = v[6] / 100.0f; mod = v[7] / 100.0f; tone = v[8] / 100.0f * 0.75f; break;
            case 6: common(); mod = v[6] / 100.0f; tone = v[7] / 100.0f; break;
            case 7: timeMs = v[1]; fb = v[2] / 100.0f; level = dbToGain (v[3]); sync = (int) v[7]; tone = v[9] / 100.0f; break;
            case 8: case 9: common(); mod = v[6] / 100.0f; tone = v[7] / 100.0f * (model == 9 ? 0.6f : 1.0f); break;
            case 10: case 11: fb = v[1] / 100.0f; level = dbToGain (v[2]); mod = v[3] / 100.0f; tone = v[4] / 100.0f; sync = (int) v[17]; break;
            case 12: common(); tone = v[6] / 100.0f; break;
            case 13: timeMs = v[1]; fb = v[2] / 100.0f; level = dbToGain (v[3]); sync = (int) v[7]; break;
            case 14: common(); tone = 1.0f; break;
            case 15: common(); break;
            case 16: common(); mod = v[6] / 100.0f; tone = v[7] / 100.0f; break;
            case 17: common(); tone = v[6] / 100.0f; break;
            default: common(); break;
        }
        const float baseMs = syncedMs (sync, ctx.bpm, timeMs, &provoc::syncBeats);
        const float dS = clampf (baseMs * 0.001f * sr, 2.0f, sr * 2.5f);
        const float toneHz = 800.0f * std::pow (20.0f, tone);
        for (int c = 0; c < 2; ++c) { toneLP[c].setLP (sr, toneHz); toneHP[c].setLP (sr, model == 1 || model == 5 ? 120.0f : 40.0f); dcb[c].setLP (sr, 15); }

        const float dry = mix <= 0.5f ? 1.0f : 2.0f * (1.0f - mix);
        const float wet = (mix <= 0.5f ? 2.0f * mix : 1.0f) * level;

        // model specific setup
        float wowDepth = 0, scrape = 0, drive = 0, ageTone = 1;
        if (model == 2 || model == 3)
        {
            wowDepth = v[6 + 1] / 100.0f; const int age = (int) v[8]; scrape = v[9] / 100.0f; drive = v[10] / 100.0f;
            ageTone = age == 0 ? 0.45f : age == 1 ? 0.75f : 1.1f;
            for (int c = 0; c < 2; ++c) toneLP[c].setLP (sr, toneHz * ageTone);
        }
        float tremRate = 0, tremDepth = 0;
        if (model == 7) { tremRate = syncedHz ((int) v[8], ctx.bpm, v[5], &provoc::syncBeats); tremDepth = v[6] / 100.0f; }
        float swRate = 0, swDepth = 0;
        if (model == 13) { swRate = syncedHz ((int) v[8], ctx.bpm, v[5], &provoc::syncBeats); swDepth = v[6] / 100.0f; }
        float attn = 0, sens = 0; int phaseRev = 0;
        if (model == 14)
        {
            attn = v[6] / 100.0f; sens = v[7] / 100.0f; duck.set (sr, 3, v[8]); phaseRev = (int) v[9];
            for (int c = 0; c < 2; ++c) { bq[c][0].set (Biquad::HP, sr, v[10], 0.7f); bq[c][1].set (Biquad::LP, sr, v[11], 0.7f); }
        }
        float ringHz = 0, ringMix = 0;
        if (model == 17) { ringHz = v[7]; ringMix = v[8] / 100.0f; }
        float down = 0, bits = 16;
        if (model == 12) { down = v[7] / 100.0f; bits = 16.0f - v[8] / 100.0f * 13.0f; }

        // multitap patterns: (fraction of time, level)
        static const float taps[8][4][2] = {
            { { .25f, .5f }, { .5f, .7f }, { .75f, .5f }, { 1, 1 } }, { { .333f, .6f }, { .666f, .8f }, { 1, 1 }, { 0, 0 } },
            { { .375f, .7f }, { .75f, .6f }, { 1, 1 }, { 0, 0 } },     { { .125f, .4f }, { .25f, .5f }, { .5f, .7f }, { 1, 1 } },
            { { .5f, 1 }, { .625f, .5f }, { .875f, .6f }, { 1, .8f } }, { { .2f, .3f }, { .4f, .5f }, { .6f, .7f }, { 1, 1 } },
            { { .75f, .8f }, { 1, 1 }, { 0, 0 }, { 0, 0 } },           { { .166f, .5f }, { .5f, .7f }, { .833f, .6f }, { 1, 1 } } };

        // infidelay taps
        float tT[4] {}, tL[4] {}, tP[4] {};
        if (model == 10 || model == 11)
            for (int k = 0; k < 4; ++k) { tT[k] = syncedMs (sync, ctx.bpm, v[5 + k], &provoc::syncBeats) * (sync > 0 ? (k + 1) * 0.25f : 1.0f) * 0.001f * sr; tL[k] = v[9 + k] / 100.0f; tP[k] = v[13 + k] / 100.0f; }

        // icy
        float icyRatio = 1, icyBlend = 0, sliceLen = 0; bool reverse = false;
        if (model == 16)
        {
            static const float st[] = { -12, -7, -5, 0, 5, 7, 12 };
            icyRatio = std::pow (2.0f, st[(int) v[8]] / 12.0f);
            static const float sl[] = { 1.0f, 0.5f, 0.25f, 0.125f };
            sliceLen = (float) (sl[(int) v[9]] * 60.0 / ctx.bpm * sr);
            reverse = (int) v[10] == 1; icyBlend = v[11] / 100.0f;
        }
        float latch = 0, cut = 0;
        if (model == 15) { latch = v[6] / 100.0f; cut = v[7] / 100.0f; }

        for (int i = 0; i < n; ++i)
        {
            ++clock;
            const float inL = L[i] * inGain, inR = R[i] * inGain;
            const float inM = 0.5f * (inL + inR);
            float wl = 0, wr = 0;

            // modulation of delay time
            float modS = 0;
            if (mod > 0) modS += lfo[0].tick (0.35f + mod * 0.5f, sr) * mod * 0.004f * sr;
            if (model == 2 || model == 3)
            {
                flutter = flutter * 0.998f + nz.next() * 0.002f;
                modS += (lfo[1].tick (0.6f, sr) * 0.0025f + lfo[2].tick (7.5f, sr) * 0.0004f + flutter * 0.01f) * sr * wowDepth;
            }
            const float dL = dS + modS, dR = (model == 0 ? dS * rPct : dS * (1.0f + 0.04f * spread * (model == 5 ? 1.0f : 0.0f))) + modS;

            switch (model)
            {
                case 4: // ping-pong
                {
                    const float a = dl[0].read (dL), b = dl[1].read (dL);
                    dl[0].push (inM + toneLP[0].lp (b) * fb);
                    dl[1].push (toneLP[1].lp (a) * fb);
                    wl = lerp (0.5f * (a + b), a, 0.3f + 0.7f * spread); wr = lerp (0.5f * (a + b), b, 0.3f + 0.7f * spread);
                    break;
                }
                case 3: // multi-head tape
                {
                    float acc[2] = { 0, 0 };
                    static const float heads[3] = { 1.0f, 0.66f, 0.42f };
                    for (int c = 0; c < 2; ++c) for (int h = 0; h < 3; ++h) acc[c] += dl[c].read (dL * heads[h] + c * 7) * (h == 0 ? 0.7f : 0.45f);
                    for (int c = 0; c < 2; ++c)
                    {
                        float fbS = toneLP[c].lp (acc[c]) * fb * 0.8f;
                        fbS = std::tanh (fbS * (1 + drive * 3)) / (1 + drive * 0.5f);
                        if (scrape > 0) fbS += nz.next() * scrape * 0.004f;
                        dl[c].push ((c == 0 ? inL : inR) + dcb[c].hp (fbS));
                    }
                    wl = acc[0]; wr = acc[1];
                    break;
                }
                case 6: // multitap
                {
                    const int m = (int) v[8];
                    const float g = dbToGain (v[9]);
                    float a = 0, bsum = 0;
                    for (int k = 0; k < 4; ++k)
                    {
                        if (taps[m][k][0] <= 0) continue;
                        const float t = dS * taps[m][k][0] + modS;
                        const float pan = (k % 2 == 0) ? 0.3f : 0.7f;
                        const float s = dl[0].read (std::max (2.0f, t)) * taps[m][k][1];
                        a += s * (1 - pan) * 1.4f; bsum += s * pan * 1.4f;
                    }
                    const float last = dl[0].read (dS + modS);
                    dl[0].push (inM * g + toneLP[0].lp (last) * fb);
                    wl = a; wr = bsum;
                    break;
                }
                case 10: case 11: // infidelay
                {
                    float a = 0, bsum = 0;
                    for (int k = 0; k < 4; ++k)
                    {
                        const float s = dl[0].read (std::max (2.0f, tT[k] + modS)) * tL[k];
                        a += s * (0.5f - 0.5f * tP[k]) * 1.4f; bsum += s * (0.5f + 0.5f * tP[k]) * 1.4f;
                    }
                    const float last = dl[0].read (std::max (2.0f, tT[3]));
                    float fbS = toneLP[0].lp (last) * fb;
                    if (model == 11) fbS = 0.5f * (fbS + toneLP[1].lp (dl[0].read (std::max (2.0f, tT[1]))) * fb);
                    dl[0].push (inM + fbS);
                    wl = a; wr = bsum;
                    break;
                }
                case 8: case 9: // ambience (diffused)
                {
                    for (int c = 0; c < 2; ++c)
                    {
                        float s = dl[c].read (c == 0 ? dL : dL * (model == 9 ? 1.13f : 1.05f));
                        float fbS = toneLP[c].lp (s);
                        for (auto& a : diff[c]) fbS = a.process (fbS);
                        dl[c].push ((c == 0 ? inL : inR) + fbS * fb);
                        (c == 0 ? wl : wr) = s;
                    }
                    if (model == 9) { const float m = 0.5f * (wl + wr), sd = 0.5f * (wl - wr) * 1.6f; wl = m + sd; wr = m - sd; }
                    break;
                }
                case 15: // glitch
                {
                    for (int c = 0; c < 2; ++c)
                    {
                        float s;
                        if (glitchLeft > 0)
                        {
                            const float p = glitchStart + std::fmod (glitchPos, glitchLen);
                            s = dl[c].read (std::max (2.0f, p));
                        }
                        else s = dl[c].read (dL);
                        dl[c].push ((c == 0 ? inL : inR) + toneLP[c].lp (dl[c].read (dL)) * fb);
                        (c == 0 ? wl : wr) = s;
                    }
                    if (glitchLeft > 0) { glitchPos += 1.0f; glitchStart += 1.0f; if (glitchPos >= glitchLen) { glitchPos = 0; --glitchLeft; } }
                    else if ((clock % std::max (1, (int) (dS * 0.5f))) == 0 && (nz.next() * 0.5f + 0.5f) < latch * 0.6f)
                    {
                        glitchLen = std::max (64.0f, dS * (0.05f + cut * 0.45f)); glitchStart = dL; glitchPos = 0;
                        glitchLeft = 1 + (int) (latch * 6);
                    }
                    break;
                }
                default:
                {
                    for (int c = 0; c < 2; ++c)
                    {
                        float s = dl[c].read (c == 0 ? dL : dR);
                        float fbS = toneLP[c].lp (s);
                        if (model == 1 || model == 5) { fbS = std::tanh (toneHP[c].hp (fbS) * 1.2f) / 1.2f; }
                        if (model == 2) { fbS = std::tanh (fbS * (1 + drive * 3)) / (1 + drive * 0.5f); if (scrape > 0) fbS += nz.next() * scrape * 0.004f * (0.5f + 0.5f * lfo[2].tick (0, sr)); }
                        if (model == 12)
                        {
                            const float lv = std::pow (2.0f, bits);
                            fbS = std::round (fbS * lv) / lv;
                        }
                        if (model == 16)
                        {
                            const float sh = shifter[c].process (s, icyRatio);
                            fbS = lerp (fbS, toneLP[c].lp (sh), icyBlend);
                            if (reverse && sliceLen > 32)
                            {
                                const float ph = std::fmod ((float) clock, sliceLen);
                                const float rs = dl[c].read (dL + 2.0f * ph);
                                const float w = std::sin (kPi * ph / sliceLen);
                                s = lerp (s, rs * w, icyBlend);
                            }
                            else s = lerp (s, sh, icyBlend);
                        }
                        dl[c].push ((c == 0 ? inL : inR) + dcb[c].hp (fbS) * fb);
                        (c == 0 ? wl : wr) = s;
                    }
                    if (model == 0 || model == 5) { const float m = 0.5f * (wl + wr), sd = 0.5f * (wl - wr); wl = m + sd * (0.5f + spread); wr = m - sd * (0.5f + spread); }
                    break;
                }
            }

            // post processing of wet signal per model
            if (model == 7)
            {
                const float tr = 1.0f - tremDepth * (0.5f + 0.5f * lfo[2].tick (tremRate, sr));
                wl *= tr; wr *= tr;
            }
            if (model == 12)
            {
                crushCount += 1.0f;
                const float hold = 1.0f + down * 24.0f;
                if (crushCount >= hold) { crushCount -= hold; crushHold[0] = wl; crushHold[1] = wr; }
                wl = crushHold[0]; wr = crushHold[1];
            }
            if (model == 13)
            {
                const float s = lfo[1].tick (swRate, sr);
                const float fc = 300.0f * std::pow (20.0f, 0.5f + 0.5f * s * swDepth);
                sweep[0].set (sr, fc, 0.6f); sweep[1].set (sr, fc, 0.6f);
                sweep[0].process (wl); sweep[1].process (wr);
                wl = sweep[0].bpOut * 1.8f; wr = sweep[1].bpOut * 1.8f;
            }
            if (model == 14)
            {
                const float e = duck.process (inM);
                const float target = 1.0f - attn * clampf ((e - (1.0f - sens) * 0.2f) * 10.0f, 0.0f, 1.0f);
                duckGain = target < duckGain ? target : duckGain + (target - duckGain) * 0.0005f;
                wl = bq[0][1].process (bq[0][0].process (wl)) * duckGain; wr = bq[1][1].process (bq[1][0].process (wr)) * duckGain;
                if (phaseRev == 1 || phaseRev == 3) wl = -wl;
                if (phaseRev == 2 || phaseRev == 3) wr = -wr;
            }
            if (model == 17)
            {
                const float car = std::sin (kTwoPi * lfo[2].phase); lfo[2].tick (ringHz, sr);
                wl = lerp (wl, wl * car, ringMix); wr = lerp (wr, wr * car, ringMix);
            }

            L[i] = L[i] * (engaged ? dry : 1.0f) + wl * wet;
            R[i] = R[i] * (engaged ? dry : 1.0f) + wr * wet;
        }
    }

private:
    void stutter (const float* v, float* L, float* R, int n, const ProcessContext& ctx, bool engaged)
    {
        const bool stut = v[0] > 0.5f, gate = v[1] > 0.5f, stop = v[2] > 0.5f, triplet = v[5] > 0.5f;
        auto divBeats = [&] (int idx) { double b = provoc::syncBeats (idx <= 0 ? 10 : idx); return triplet ? b * 2.0 / 3.0 : b; };
        const float mix = v[8] / 100.0f;
        const double bps = ctx.bpm / 60.0;
        const float stutSamples = (float) std::min ((double) stutBuf[0].size() - 1, divBeats ((int) v[3]) / bps * sr);
        const float gateHz = (float) (bps / divBeats ((int) v[4]));
        const float duty = v[6] / 100.0f;
        const float stopSamples = v[7] * 0.001f * sr;
        if (! engaged) return;
        if (stop && ! stopWasOn) stopRate = 1.0f;
        stopWasOn = stop;
        for (int i = 0; i < n; ++i)
        {
            float l = L[i], r = R[i];
            // record continuously into a short buffer
            for (int c = 0; c < 2; ++c) dl[c].push (c == 0 ? l : r);
            if (stut)
            {
                stutLen = std::max (32, (int) stutSamples);
                if (stutIdx == 0) stutRec = 0;
                if (stutRec < stutLen)
                {
                    stutBuf[0][(size_t) stutRec] = l; stutBuf[1][(size_t) stutRec] = r; ++stutRec;
                }
                const float fadeN = 64;
                float w = 1.0f;
                if (stutIdx < fadeN) w = stutIdx / fadeN; else if (stutIdx > stutLen - fadeN) w = (stutLen - stutIdx) / fadeN;
                // first pass is live, repeats come from buffer for the next 3 slices
                beatPhase += 1.0f / (float) stutLen;
                if (beatPhase >= 4.0f) beatPhase = 0;
                if (beatPhase >= 1.0f) { l = stutBuf[0][(size_t) stutIdx] * w; r = stutBuf[1][(size_t) stutIdx] * w; }
                stutIdx = (stutIdx + 1) % stutLen;
            }
            if (gate)
            {
                gatePhase += gateHz / sr; gatePhase -= std::floor (gatePhase);
                const float g = gatePhase < duty ? 1.0f : 0.0f;
                l *= g; r *= g;
            }
            if (stop)
            {
                stopRate = std::max (0.0f, stopRate - 1.0f / std::max (1.0f, stopSamples));
                const float back = (1.0f - stopRate) * 0.5f * sr * 0.2f;
                l = dl[0].read (2.0f + back) * stopRate; r = dl[1].read (2.0f + back) * stopRate;
            }
            L[i] = lerp (L[i], l, mix); R[i] = lerp (R[i], r, mix);
        }
    }
};
} // namespace provoc::dsp
