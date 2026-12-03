// EQ, COMP, BOOST, DOUBLE and FX modules + shared helpers.
#pragma once
#include "Common.h"
#include "../Models.h"

namespace provoc::dsp
{
struct ProcessContext
{
    float sr = 48000;
    double bpm = 120;
    float sidechainEnv = 0;      // used by Vocal Wah on the instrument path ("voice control")
    bool  externalEnv = false;
};

// Rotating-head (delay-line) pitch shifter - cheap and good enough for detune / shimmer / icy
struct HeadShifter
{
    DelayLine d; float phase = 0; float window = 2048;
    void prepare (float sr, float windowMs = 40) { window = sr * windowMs * 0.001f; d.prepare ((int) window * 2 + 16); phase = 0; }
    void clear() { d.clear(); }
    float process (float x, float ratio)
    {
        d.push (x);
        phase += (1.0f - ratio) / window;
        phase -= std::floor (phase);
        const float p2 = phase + 0.5f - std::floor (phase + 0.5f);
        const float a = d.read (1.0f + phase * window), b = d.read (1.0f + p2 * window);
        const float wa = std::sin (kPi * phase), wb = std::sin (kPi * p2);
        return a * wa * wa + b * wb * wb;
    }
};

// ======================================================================================
// 8-band EQ used for Vocal Pre-EQ, Instrument EQ and Global EQ
struct EQ8
{
    struct Band { bool on = false; float freq = 1000, q = 0.7f, gain = 0; };
    std::array<Band, 8> bands;
    bool enabled = false; float volumeDb = 0;
    static Biquad::Type typeOf (int b)
    {
        static const Biquad::Type t[] = { Biquad::HP, Biquad::LowShelf, Biquad::Peak, Biquad::Peak, Biquad::Peak, Biquad::Peak, Biquad::HighShelf, Biquad::LP };
        return t[b];
    }
    static const char* nameOf (int b)
    {
        static const char* n[] = { "Low Cut", "Low Shelf", "Bell 1", "Bell 2", "Bell 3", "Bell 4", "High Shelf", "High Cut" };
        return n[b];
    }
    std::array<std::array<Biquad, 2>, 8> f;
    float sr = 48000;
    void prepare (float s) { sr = s; for (auto& b : f) for (auto& q : b) q.reset(); }
    void update()
    {
        for (int b = 0; b < 8; ++b)
            for (auto& q : f[(size_t) b]) q.set (typeOf (b), sr, bands[(size_t) b].freq, bands[(size_t) b].q, bands[(size_t) b].gain);
    }
    void process (float* L, float* R, int n)
    {
        if (! enabled) return;
        update();
        const float g = dbToGain (volumeDb);
        for (int b = 0; b < 8; ++b)
        {
            if (! bands[(size_t) b].on) continue;
            auto& fl = f[(size_t) b][0]; auto& fr = f[(size_t) b][1];
            for (int i = 0; i < n; ++i) { L[i] = fl.process (L[i]); if (R) R[i] = fr.process (R[i]); }
        }
        for (int i = 0; i < n; ++i) { L[i] *= g; if (R) R[i] *= g; }
    }
    float response (float freq) const
    {
        if (! enabled) return 1.0f;
        float m = dbToGain (volumeDb);
        for (int b = 0; b < 8; ++b)
            if (bands[(size_t) b].on)
            {
                Biquad q; q.set (typeOf (b), sr, bands[(size_t) b].freq, bands[(size_t) b].q, bands[(size_t) b].gain);
                m *= q.magnitude (freq, sr);
            }
        return m;
    }
};

// ======================================================================================
struct EqModule
{
    float sr = 48000;
    std::array<std::array<Biquad, 16>, 2> f;
    void prepare (float s) { sr = s; reset(); }
    void reset() { for (auto& c : f) for (auto& b : c) b.reset(); }
    void process (int model, const float* v, float* L, float* R, int n)
    {
        int nf = 0;
        Biquad proto[16];
        float outGain = 1;
        if (model == 0)
        {
            for (int b = 0; b < 4; ++b) proto[nf++].set (Biquad::Peak, sr, v[b * 3], v[b * 3 + 1], v[b * 3 + 2]);
            proto[nf++].set (Biquad::LowShelf, sr, v[12], 0.7f, v[13]);
            proto[nf++].set (Biquad::HighShelf, sr, v[14], 0.7f, v[15]);
        }
        else
        {
            static const float fq[] = { 31, 63, 125, 250, 500, 1000, 2000, 4000, 8000, 16000 };
            for (int b = 0; b < 10; ++b) proto[nf++].set (Biquad::Peak, sr, fq[b], 1.4f, v[b]);
            outGain = dbToGain (v[10]);
        }
        for (int c = 0; c < 2; ++c)
        {
            float* x = c == 0 ? L : R;
            for (int k = 0; k < nf; ++k)
            {
                auto& b = f[(size_t) c][(size_t) k];
                b.b0 = proto[k].b0; b.b1 = proto[k].b1; b.b2 = proto[k].b2; b.a1 = proto[k].a1; b.a2 = proto[k].a2;
                for (int i = 0; i < n; ++i) x[i] = b.process (x[i]);
            }
            for (int i = 0; i < n; ++i) x[i] *= outGain;
        }
    }
};

// ======================================================================================
struct CompModule
{
    float sr = 48000, envDb = -120, slowEnv = 0, grDb = 0;
    Biquad toneL, toneR;
    void prepare (float s) { sr = s; reset(); }
    void reset() { envDb = -120; slowEnv = 0; grDb = 0; toneL.reset(); toneR.reset(); }

    static float coef (float sr, float ms) { return std::exp (-1.0f / std::max (1.0f, ms * 0.001f * sr)); }

    void process (int model, const float* v, float* L, float* R, int n)
    {
        float thr = -20, ratio = 4, att = 10, rel = 150, makeup = 0, pre = 0, blend = 1, knee = 6;
        bool opto = false, fet = false, allButtons = false;
        switch (model)
        {
            case 0: thr = v[0]; ratio = v[1]; makeup = v[2]; att = v[3]; rel = v[4]; break;
            case 1: { const float s = v[0] / 100.0f; thr = -8 - s * 32; ratio = 2 + s * 10; att = 4; rel = 220; makeup = s * 14 + v[1]; knee = 10; break; }
            case 2: thr = v[0]; ratio = v[1]; makeup = v[2]; att = v[3]; rel = v[4]; blend = v[6] / 100.0f; knee = 2;
                    { const float t = (v[5] - 50) / 50.0f * 9.0f; toneL.set (Biquad::HighShelf, sr, 3500, 0.7f, t); toneR.set (Biquad::HighShelf, sr, 3500, 0.7f, t); } break;
            case 3: { fet = true; pre = v[0]; makeup = v[1]; att = 0.02f + (1.0f - v[2] / 100.0f) * 0.78f; rel = 50 + (1.0f - v[3] / 100.0f) * 1050;
                      static const float r[] = { 4, 8, 12, 20, 20 }; const int ri = (int) v[4]; ratio = r[ri]; allButtons = ri == 4; thr = -24; knee = allButtons ? 0 : 3; break; }
            case 4: opto = true; makeup = v[0]; thr = -4 - v[1] * 0.4f; ratio = 3.5f; att = 10; rel = 80; knee = 8; break;
            default: break;
        }
        const float aC = coef (sr, att), rC = coef (sr, rel), slowC = coef (sr, 1800);
        const float preG = dbToGain (pre), mk = dbToGain (makeup);
        for (int i = 0; i < n; ++i)
        {
            float l = L[i] * preG, r = R[i] * preG;
            const float in = std::max (std::abs (l), std::abs (r));
            const float inDb = gainToDb (in);
            envDb = inDb > envDb ? inDb + (envDb - inDb) * aC : inDb + (envDb - inDb) * rC;
            // gain computer with soft knee
            const float over = envDb - thr;
            float red = 0;
            if (knee > 0 && over > -knee * 0.5f && over < knee * 0.5f) { const float x = over + knee * 0.5f; red = (1.0f / ratio - 1.0f) * x * x / (2.0f * knee); }
            else if (over >= knee * 0.5f) red = (1.0f / ratio - 1.0f) * over;
            if (opto)
            {
                // two-stage program-dependent release
                slowEnv = -red > slowEnv ? -red : -red + (slowEnv - -red) * slowC;
                red = std::min (red, -0.6f * slowEnv);
            }
            grDb = red;
            const float g = dbToGain (red);
            float ol = l * g, orr = r * g;
            if (fet) { const float drive = allButtons ? 1.8f : 1.1f; ol = std::tanh (ol * drive) / drive; orr = std::tanh (orr * drive) / drive; }
            if (model == 2) { ol = toneL.process (ol); orr = toneR.process (orr); }
            ol *= mk; orr *= mk;
            L[i] = lerp (L[i], ol, blend);
            R[i] = lerp (R[i], orr, blend);
        }
    }
};

// ======================================================================================
struct BoostModule
{
    float sr = 48000;
    std::array<std::array<Biquad, 6>, 2> f;
    std::array<OnePole, 2> hc, dcb;
    void prepare (float s) { sr = s; reset(); }
    void reset() { for (auto& c : f) for (auto& b : c) b.reset(); for (auto& o : hc) o.reset(); for (auto& o : dcb) o.reset(); }

    void process (int model, const float* v, float* L, float* R, int n)
    {
        for (int c = 0; c < 2; ++c)
        {
            float* x = c == 0 ? L : R;
            auto& F = f[(size_t) c];
            dcb[(size_t) c].setLP (sr, 20);
            switch (model)
            {
                case 0: // Satisfaction
                {
                    const float drive = 1.0f + v[0] / 100.0f * 9.0f, mix = v[1] / 100.0f, out = dbToGain (v[2]);
                    hc[(size_t) c].setLP (sr, v[3]);
                    for (int i = 0; i < n; ++i)
                    {
                        const float d = x[i];
                        float y = std::tanh (d * drive + 0.15f * d * d * drive) / std::tanh (drive);
                        y = hc[(size_t) c].lp (y);
                        y = dcb[(size_t) c].hp (y);
                        x[i] = lerp (d, y, mix) * out;
                    }
                    break;
                }
                case 1: { const float g = dbToGain (v[0]); for (int i = 0; i < n; ++i) x[i] *= g; break; }
                case 2: // Beefy Boost
                {
                    const float drive = 1.0f + v[0] / 100.0f * 15.0f, vol = dbToGain (v[1]);
                    F[0].set (Biquad::LowShelf, sr, 120, 0.7f, v[2]); F[1].set (Biquad::HighShelf, sr, 3000, 0.7f, v[3]);
                    for (int i = 0; i < n; ++i)
                    {
                        float y = std::tanh (x[i] * drive) * (1.2f / std::sqrt (drive));
                        y = F[1].process (F[0].process (y));
                        x[i] = y * vol;
                    }
                    break;
                }
                case 3: // Grand Driver
                {
                    const float drive = 1.0f + v[0] / 100.0f * 40.0f, vol = dbToGain (v[1]);
                    F[0].set (Biquad::HP, sr, 90, 0.7f); F[1].set (Biquad::LowShelf, sr, 110, 0.7f, v[2]);
                    F[2].set (Biquad::Peak, sr, 750, 0.8f, v[3]); F[3].set (Biquad::HighShelf, sr, 3200, 0.7f, v[4]); F[4].set (Biquad::LP, sr, 7500, 0.7f);
                    for (int i = 0; i < n; ++i)
                    {
                        float y = F[0].process (x[i]) * drive;
                        y = y > 0 ? std::tanh (y) : std::tanh (y * 0.7f) / 0.7f * 0.85f;
                        y = F[4].process (F[3].process (F[2].process (F[1].process (y))));
                        x[i] = dcb[(size_t) c].hp (y) * vol * 0.6f;
                    }
                    break;
                }
                case 4: // Super Drive (TS-style mid hump)
                {
                    const float drive = 1.0f + v[0] / 100.0f * 60.0f, vol = dbToGain (v[2]);
                    F[0].set (Biquad::HP, sr, 720, 0.7f); F[1].set (Biquad::LP, sr, 700.0f + v[1] / 100.0f * 5000.0f, 0.7f);
                    for (int i = 0; i < n; ++i)
                    {
                        const float hp = F[0].process (x[i]);
                        const float clip = std::tanh (hp * drive);
                        float y = x[i] * 0.5f + clip * 0.6f;
                        x[i] = F[1].process (y) * vol;
                    }
                    break;
                }
                case 5: // Bend Fuzz
                {
                    const float drive = 5.0f + v[0] / 100.0f * 120.0f, vol = dbToGain (v[1]);
                    F[0].set (Biquad::LP, sr, 3200, 0.8f); F[1].set (Biquad::HP, sr, 120, 0.7f);
                    for (int i = 0; i < n; ++i)
                    {
                        float y = F[1].process (x[i]) * drive + 0.2f;
                        y = clampf (y, -0.6f, 1.0f) - 0.2f;
                        x[i] = dcb[(size_t) c].hp (F[0].process (y)) * vol * 0.8f;
                    }
                    break;
                }
                case 6: // Plustortion
                {
                    const float drive = 2.0f + v[0] / 100.0f * 250.0f, vol = dbToGain (v[1]);
                    F[0].set (Biquad::HP, sr, 200, 0.7f); F[1].set (Biquad::LP, sr, 5000, 0.7f);
                    for (int i = 0; i < n; ++i)
                    {
                        float y = clampf (F[0].process (x[i]) * drive, -0.7f, 0.7f);
                        x[i] = F[1].process (y) * vol;
                    }
                    break;
                }
                default: break;
            }
        }
    }
};

// ======================================================================================
struct DoubleModule
{
    float sr = 48000;
    DelayLine dl, dr;
    LFO l1, l2;
    Biquad lc[2], hcF[2], tone[2];
    HeadShifter hs[2];
    Noise nz;
    float flut = 0;
    void prepare (float s)
    {
        sr = s; dl.prepare ((int) (sr * 0.1f)); dr.prepare ((int) (sr * 0.1f));
        hs[0].prepare (sr, 30); hs[1].prepare (sr, 34); reset();
    }
    void reset() { dl.clear(); dr.clear(); hs[0].clear(); hs[1].clear(); for (auto& b : lc) b.reset(); for (auto& b : hcF) b.reset(); for (auto& b : tone) b.reset(); }

    void process (int model, const float* v, float* L, float* R, int n, const ProcessContext& ctx)
    {
        switch (model)
        {
            case 0: // Stereolizer (Haas)
            {
                const float d = 1.0f + v[0] / 100.0f * 0.022f * sr;
                const float pl = v[2] / 100.0f, pr = v[3] / 100.0f, out = dbToGain (v[4]);
                const float sgn = v[1] > 0.5f ? -1.0f : 1.0f;
                for (int i = 0; i < n; ++i)
                {
                    const float m = 0.5f * (L[i] + R[i]);
                    dl.push (m);
                    const float del = dl.read (d);
                    L[i] = (m * 0.85f + 0.15f * del) * pl * 1.2f * out;
                    R[i] = (del * sgn) * pr * 1.2f * out;
                }
                break;
            }
            case 1: // Modern Stereolizer: decorrelated band-limited side
            {
                const float width = v[0] / 100.0f, depth = v[1] / 100.0f, out = dbToGain (v[4]);
                lc[0].set (Biquad::HP, sr, v[2], 0.7f); hcF[0].set (Biquad::LP, sr, v[3], 0.7f);
                for (int i = 0; i < n; ++i)
                {
                    const float m = 0.5f * (L[i] + R[i]);
                    dl.push (m);
                    const float mod = l1.tick (0.31f, sr) * depth * 0.002f * sr;
                    float side = dl.read (0.012f * sr + mod) - dl.read (0.019f * sr - mod);
                    side = hcF[0].process (lc[0].process (side)) * width * 0.9f;
                    const float sOrig = 0.5f * (L[i] - R[i]);
                    L[i] = (m + sOrig + side) * out; R[i] = (m - sOrig - side) * out;
                }
                break;
            }
            case 2: // Aozora chorus
            {
                const float depth = v[0] / 100.0f * 0.006f * sr;
                const float rate = syncedHz ((int) v[3], ctx.bpm, v[1], &provoc::syncBeats);
                tone[0].set (Biquad::LP, sr, 2000.0f + v[2] / 100.0f * 14000.0f, 0.7f); tone[1].set (Biquad::LP, sr, 2000.0f + v[2] / 100.0f * 14000.0f, 0.7f);
                for (int i = 0; i < n; ++i)
                {
                    const float m = 0.5f * (L[i] + R[i]);
                    dl.push (m);
                    const float a = l1.tick (rate, sr), b = l1.tick (0, sr, 0, 0.25f);
                    const float wl = tone[0].process (dl.read (0.012f * sr + a * depth)), wr = tone[1].process (dl.read (0.014f * sr + b * depth));
                    L[i] = L[i] * 0.8f + wl * 0.6f; R[i] = R[i] * 0.8f + wr * 0.6f;
                }
                break;
            }
            case 3: // REEL tape double
            {
                const float depth = v[0] / 100.0f, fl = v[1] / 100.0f, width = v[2] / 100.0f;
                for (int i = 0; i < n; ++i)
                {
                    const float m = 0.5f * (L[i] + R[i]);
                    dl.push (m);
                    flut = flut * 0.999f + nz.next() * 0.001f;
                    const float wow = l1.tick (0.7f, sr) * 0.0012f * sr * depth + l2.tick (9.0f, sr) * 0.00025f * sr * fl + flut * 0.02f * sr * fl;
                    const float dbl = dl.read (0.028f * sr + wow);
                    L[i] = m * (1.0f - 0.3f * width) + dbl * 0.45f * (1.0f - width);
                    R[i] = m * (1.0f - width * 0.6f) + dbl * (0.45f + 0.55f * width);
                }
                break;
            }
            case 4: // 80s Detune
            {
                static const float cents[] = { 6, 11, 18, 30 };
                const float c = cents[(int) v[0]];
                const float up = std::pow (2.0f, c / 1200.0f), dn = 1.0f / up;
                for (int i = 0; i < n; ++i)
                {
                    const float m = 0.5f * (L[i] + R[i]);
                    const float a = hs[0].process (m, up), b = hs[1].process (m, dn);
                    L[i] = m * 0.75f + a * 0.55f; R[i] = m * 0.75f + b * 0.55f;
                }
                break;
            }
            default: break;
        }
    }
};

// ======================================================================================
struct FxModule
{
    float sr = 48000;
    DelayLine d[2];
    LFO lfo[4];
    std::array<std::array<float, 6>, 2> apz {};      // phaser states
    SVF svf[2];
    Biquad b[2][4];
    EnvFollower env;
    Smoother cutoff;
    Noise nz;
    float holdL = 0, holdR = 0, holdCount = 0, shake = 0;
    int stepIdx = 0; float stepPhase = 0;
    float fbState[2] {};
    void prepare (float s)
    {
        sr = s; d[0].prepare ((int) (sr * 0.06f)); d[1].prepare ((int) (sr * 0.06f));
        cutoff.setTime (sr, 15); cutoff.reset (1000); env.set (sr, 5, 120); reset();
    }
    void reset()
    {
        d[0].clear(); d[1].clear(); for (auto& a : apz) a.fill (0); svf[0].reset(); svf[1].reset();
        for (auto& c : b) for (auto& q : c) q.reset();
        fbState[0] = fbState[1] = 0;
    }

    static float pathCut (float v01) { return 150.0f * std::pow (60.0f, clampf (v01, 0, 1)); }

    void process (int model, const float* v, float* L, float* R, int n, const ProcessContext& ctx)
    {
        auto rateOf = [&] (float hz, float syncIdx) { return syncedHz ((int) syncIdx, ctx.bpm, hz, &provoc::syncBeats); };
        switch (model)
        {
            case 0: // Liquid - 4 chorus modes
            {
                static const float rt[] = { 0.45f, 0.9f, 1.7f, 0.17f }, dp[] = { 2.5f, 4.0f, 1.8f, 7.0f }, fb[] = { 0, 0.15f, 0.35f, 0 }, wet[] = { 0.5f, 0.55f, 0.5f, 0.65f };
                const int m = (int) v[0];
                chorus (L, R, n, rt[m], dp[m] * 0.001f * sr, 0.007f * sr, fb[m], wet[m], 0.5f);
                break;
            }
            case 1: // 3D chorus - three voices L/C/R
            {
                const float rate = rateOf (v[1], v[6]), mix = v[0] / 100.0f;
                const float dl = v[3] / 100.0f * 0.005f * sr, dc = v[4] / 100.0f * 0.005f * sr, dr = v[5] / 100.0f * 0.005f * sr;
                b[0][0].set (Biquad::LP, sr, 1500.0f + v[2] / 100.0f * 15000.0f, 0.7f); b[1][0].set (Biquad::LP, sr, 1500.0f + v[2] / 100.0f * 15000.0f, 0.7f);
                for (int i = 0; i < n; ++i)
                {
                    const float m = 0.5f * (L[i] + R[i]);
                    d[0].push (m);
                    const float p = lfo[0].tick (rate, sr);
                    const float q = lfo[0].tick (0, sr, 0, 1.0f / 3.0f), r = lfo[0].tick (0, sr, 0, 2.0f / 3.0f);
                    const float vl = d[0].read (0.011f * sr + p * dl), vc = d[0].read (0.015f * sr + q * dc), vr = d[0].read (0.013f * sr + r * dr);
                    const float wl = b[0][0].process (vl + 0.5f * vc), wr = b[1][0].process (vr + 0.5f * vc);
                    L[i] = L[i] * (1 - mix * 0.5f) + wl * mix * 0.7f; R[i] = R[i] * (1 - mix * 0.5f) + wr * mix * 0.7f;
                }
                break;
            }
            case 2: vibrato (L, R, n, rateOf (v[1], v[2]), v[0] / 100.0f * 0.003f * sr, 1.0f); break;
            case 3: vibrato (L, R, n, rateOf (v[1], v[3]), v[0] / 100.0f * 0.006f * sr, dbToGain (v[2])); break;
            case 4: // flanger
            {
                const float rate = rateOf (v[1], v[4]);
                const float base = v[2] * 0.001f * sr, depth = v[0] / 100.0f * 0.004f * sr, fbk = v[3] / 100.0f * 0.9f;
                for (int c = 0; c < 2; ++c)
                {
                    float* x = c == 0 ? L : R;
                    for (int i = 0; i < n; ++i)
                    {
                        const float mod = (lfo[c].tick (rate, sr, 1, c * 0.25f) * 0.5f + 0.5f) * depth;
                        const float del = d[c].read (1.0f + base + mod);
                        d[c].push (x[i] + del * fbk);
                        x[i] = 0.7f * (x[i] + del);
                    }
                }
                break;
            }
            case 5: phaser (L, R, n, rateOf (v[0], v[1]), 4, 200, 2400, 0.45f, false); break;
            case 6: // custom tremolo
            {
                const float rate = rateOf (v[1], v[6]), depth = v[0] / 100.0f, vol = dbToGain (v[2]), bias = v[5] / 100.0f;
                const int shape = (int) v[4];
                b[0][0].set (Biquad::LowShelf, sr, 400, 0.7f, (50 - v[3]) * 0.12f); b[1][0].set (Biquad::LowShelf, sr, 400, 0.7f, (50 - v[3]) * 0.12f);
                for (int i = 0; i < n; ++i)
                {
                    float m = lfo[0].tick (rate, sr, shape == 3 ? 4 : shape);
                    if (shape == 2) { m = m * 0.8f; }
                    m = clampf (m + bias, -1, 1);
                    const float g = 1.0f - depth * (0.5f - 0.5f * m);
                    L[i] = b[0][0].process (L[i]) * g * vol; R[i] = b[1][0].process (R[i]) * g * vol;
                }
                break;
            }
            case 7: rotary (v, L, R, n, ctx); break;
            case 8: // minivibe
            {
                phaser (L, R, n, rateOf (v[1], v[2]), 4, 300, 1800, 0.25f, true, v[0] / 100.0f);
                break;
            }
            case 9: // helicopter
            {
                const float rate = rateOf (v[1], v[2]), depth = v[0] / 100.0f;
                for (int i = 0; i < n; ++i)
                {
                    const float s = lfo[0].tick (rate, sr, 0);
                    const float g = 1.0f - depth * (s < -0.2f ? 1.0f : 0.0f);
                    const float sm = cutoff.next(); (void) sm;
                    holdL = holdL * 0.995f + g * 0.005f;
                    L[i] *= holdL; R[i] *= holdL;
                }
                break;
            }
            case 10: // Vocal wah (envelope controlled)
            {
                env.set (sr, 4, 140);
                const float sense = 0.5f + v[0] / 100.0f * 12.0f, range = v[1] / 100.0f, res = 0.3f + v[2] / 100.0f * 0.65f, lvl = dbToGain (v[3]);
                for (int i = 0; i < n; ++i)
                {
                    const float e = ctx.externalEnv ? ctx.sidechainEnv : env.process (0.5f * (L[i] + R[i]));
                    const float pos = clampf (e * sense, 0, 1);
                    const float fc = 350.0f * std::pow (1.0f + range * 8.0f, pos);
                    svf[0].set (sr, fc, res); svf[1].set (sr, fc, res);
                    svf[0].process (L[i]); svf[1].process (R[i]);
                    L[i] = (svf[0].bpOut * 1.6f + svf[0].lpOut * 0.2f) * lvl;
                    R[i] = (svf[1].bpOut * 1.6f + svf[1].lpOut * 0.2f) * lvl;
                }
                break;
            }
            case 11: case 12: // path filter 4/8
            {
                const int steps = model == 11 ? 4 : 8;
                const float rate = rateOf (v[steps], v[steps + 1]);
                stepFilter (L, R, n, rate, steps, [&] (int s) { return v[s] / 100.0f; }, 0.5f, 0.1f, 1.0f);
                break;
            }
            case 13: // pattern filter
            {
                static const float pat[8][16] = {
                    { 1, .2f, .6f, .2f, 1, .2f, .6f, .2f, 1, .2f, .6f, .2f, 1, .2f, .6f, .2f },
                    { 0, .3f, .6f, 1, 0, .3f, .6f, 1, 0, .3f, .6f, 1, 0, .3f, .6f, 1 },
                    { 1, .7f, .4f, .1f, 1, .7f, .4f, .1f, 1, .7f, .4f, .1f, 1, .7f, .4f, .1f },
                    { .2f, 1, .2f, .8f, .2f, 1, .2f, .5f, .2f, 1, .2f, .8f, .2f, 1, .4f, .9f },
                    { 1, 0, 0, 1, 0, 0, 1, 0, 1, 0, 0, 1, 0, 0, 1, 0 },
                    { .1f, .2f, .3f, .4f, .5f, .6f, .7f, .8f, .9f, 1, .9f, .8f, .7f, .6f, .5f, .3f },
                    { .9f, .1f, .5f, .1f, .9f, .1f, .5f, .8f, .9f, .1f, .5f, .1f, .9f, .3f, .7f, .2f },
                    { .5f, .5f, 1, .2f, .5f, .5f, 1, .2f, .3f, .3f, .8f, .1f, .3f, .3f, .8f, .1f } };
                static const int sc[] = { 4, 8, 16 };
                const int steps = sc[(int) v[0]]; const int p = (int) v[1];
                const float rate = rateOf (v[2], v[6]);
                stepFilter (L, R, n, rate, steps, [&] (int s) { return pat[p][s]; }, v[4] / 100.0f, v[3] / 100.0f, dbToGain (v[5]));
                break;
            }
            case 14: // LFO filter
            {
                const float rate = rateOf (v[2], v[9]);
                const int shape = (int) v[0], mode = (int) v[3];
                const float ph = v[1] / 360.0f, range = v[4] / 100.0f * 4.0f, centre = v[5], res = v[6] / 100.0f * 0.9f, dry = v[7] / 100.0f, lvl = dbToGain (v[8]);
                for (int i = 0; i < n; ++i)
                {
                    const float a = lfo[0].tick (rate, sr, shape), bb = lfo[0].tick (0, sr, shape, ph);
                    svf[0].set (sr, centre * std::pow (2.0f, a * range * 0.5f), res);
                    svf[1].set (sr, centre * std::pow (2.0f, bb * range * 0.5f), res);
                    svf[0].process (L[i]); svf[1].process (R[i]);
                    const float yl = mode == 0 ? svf[0].lpOut : mode == 1 ? svf[0].bpOut : svf[0].hpOut;
                    const float yr = mode == 0 ? svf[1].lpOut : mode == 1 ? svf[1].bpOut : svf[1].hpOut;
                    L[i] = (yl + L[i] * dry) * lvl; R[i] = (yr + R[i] * dry) * lvl;
                }
                break;
            }
            case 15: // telephone
            {
                b[0][0].set (Biquad::HP, sr, 450, 0.9f); b[0][1].set (Biquad::LP, sr, 3000, 0.9f); b[0][2].set (Biquad::Peak, sr, 1700, 1.5f, 6);
                const float noise = v[0] / 100.0f * 0.03f, sh = v[1] / 100.0f;
                for (int i = 0; i < n; ++i)
                {
                    float m = 0.5f * (L[i] + R[i]);
                    m = b[0][2].process (b[0][1].process (b[0][0].process (m)));
                    m = std::tanh (m * 2.5f) * 0.5f;
                    shake = shake * 0.9995f + nz.next() * 0.0005f * 40.0f;
                    const float wob = 1.0f - sh * clampf (std::abs (shake) * 3.0f, 0, 0.9f);
                    m = m * wob + nz.next() * noise * (0.5f + 0.5f * std::abs (lfo[1].tick (50, sr)));
                    L[i] = R[i] = m;
                }
                break;
            }
            case 16: // bit krusher
            {
                const float mix = v[0] / 100.0f, krush = v[1] / 100.0f;
                const float levels = std::pow (2.0f, v[2] - 1.0f);
                const float hold = 1.0f + krush * krush * 40.0f;
                b[0][0].set (Biquad::LP, sr, v[3], 0.7f); b[1][0].set (Biquad::LP, sr, v[3], 0.7f);
                b[0][1].set (Biquad::HP, sr, v[4], 0.7f); b[1][1].set (Biquad::HP, sr, v[4], 0.7f);
                for (int i = 0; i < n; ++i)
                {
                    holdCount += 1.0f;
                    if (holdCount >= hold) { holdCount -= hold; holdL = std::round (L[i] * levels) / levels; holdR = std::round (R[i] * levels) / levels; }
                    const float wl = b[0][1].process (b[0][0].process (holdL)), wr = b[1][1].process (b[1][0].process (holdR));
                    L[i] = lerp (L[i], wl, mix); R[i] = lerp (R[i], wr, mix);
                }
                break;
            }
            case 17: // Mic lab
            {
                struct MicCurve { float hp, lp, pf, pg, pq, shelfF, shelfG, drive; };
                static const MicCurve mc[] = {
                    { 40, 9000, 180, 3, 0.7f, 6000, -4, 1.2f },   // ribbon
                    { 30, 16000, 4500, 3, 0.8f, 10000, 3, 1.6f },  // tube 47
                    { 90, 12000, 4800, 5, 1.0f, 200, -3, 1.0f },   // dynamic 57
                    { 25, 18000, 8000, 2, 0.7f, 12000, 3, 1.0f },  // condenser 87
                    { 500, 2800, 1500, 9, 1.2f, 800, -6, 3.0f },   // carbon phone
                    { 300, 4000, 1800, 8, 1.0f, 1200, 4, 4.0f } }; // bullet
                const auto& m = mc[(int) v[0]];
                const float g = dbToGain (v[1]);
                for (int c = 0; c < 2; ++c)
                {
                    b[c][0].set (Biquad::HP, sr, m.hp, 0.7f); b[c][1].set (Biquad::LP, sr, m.lp, 0.7f);
                    b[c][2].set (Biquad::Peak, sr, m.pf, m.pq, m.pg); b[c][3].set (Biquad::HighShelf, sr, m.shelfF, 0.7f, m.shelfG);
                    float* x = c == 0 ? L : R;
                    for (int i = 0; i < n; ++i)
                    {
                        float y = b[c][3].process (b[c][2].process (b[c][1].process (b[c][0].process (x[i] * g))));
                        x[i] = std::tanh (y * m.drive) / m.drive;
                    }
                }
                break;
            }
            default: break;
        }
    }

private:
    void chorus (float* L, float* R, int n, float rate, float depth, float base, float fb, float wet, float stereoPhase)
    {
        for (int c = 0; c < 2; ++c)
        {
            float* x = c == 0 ? L : R;
            for (int i = 0; i < n; ++i)
            {
                const float mod = lfo[c].tick (rate, sr, 0, c * stereoPhase);
                const float del = d[c].read (base + depth * (0.5f + 0.5f * mod));
                d[c].push (x[i] + del * fb);
                x[i] = x[i] * (1.0f - wet * 0.4f) + del * wet;
            }
        }
    }
    void vibrato (float* L, float* R, int n, float rate, float depth, float gain)
    {
        for (int c = 0; c < 2; ++c)
        {
            float* x = c == 0 ? L : R;
            for (int i = 0; i < n; ++i)
            {
                d[c].push (x[i]);
                const float mod = lfo[c].tick (rate, sr);
                x[i] = d[c].read (2.0f + depth * (1.0f + mod)) * gain;
            }
        }
    }
    void phaser (float* L, float* R, int n, float rate, int stages, float fmin, float fmax, float fbk, bool vibe, float depth = 1.0f)
    {
        for (int c = 0; c < 2; ++c)
        {
            float* x = c == 0 ? L : R;
            auto& z = apz[(size_t) c];
            for (int i = 0; i < n; ++i)
            {
                float m = lfo[c].tick (rate, sr, vibe ? 0 : 1, c * 0.1f);
                if (vibe) m = m > 0 ? std::pow (m, 0.6f) : -std::pow (-m, 1.6f);
                const float f = fmin * std::pow (fmax / fmin, 0.5f + 0.5f * m * depth);
                const float t = std::tan (kPi * f / sr), a = (t - 1) / (t + 1);
                float y = x[i] + fbState[c] * fbk;
                for (int s = 0; s < stages; ++s)
                {
                    const float out = a * y + z[(size_t) s];
                    z[(size_t) s] = y - a * out;
                    y = out;
                }
                fbState[c] = y;
                x[i] = vibe ? (x[i] * 0.5f + y * 0.5f) * (1.0f - 0.15f * depth * (0.5f + 0.5f * m)) : 0.6f * (x[i] + y);
            }
        }
    }
    template <typename F>
    void stepFilter (float* L, float* R, int n, float rate, int steps, F stepValue, float res, float glide, float lvl)
    {
        cutoff.setTime (sr, 1.0f + glide * 120.0f);
        for (int i = 0; i < n; ++i)
        {
            stepPhase += rate / sr;
            if (stepPhase >= 1.0f) { stepPhase -= 1.0f; stepIdx = (stepIdx + 1) % steps; }
            stepIdx %= steps;
            cutoff.target = pathCut (stepValue (stepIdx));
            const float fc = cutoff.next();
            svf[0].set (sr, fc, res * 0.9f); svf[1].set (sr, fc, res * 0.9f);
            svf[0].process (L[i]); svf[1].process (R[i]);
            L[i] = svf[0].lpOut * lvl; R[i] = svf[1].lpOut * lvl;
        }
    }
    void rotary (const float* v, float* L, float* R, int n, const ProcessContext& ctx)
    {
        const float mix = v[0] / 100.0f;
        const float bs = syncedHz ((int) v[8], ctx.bpm, v[1], &provoc::syncBeats), hsR = syncedHz ((int) v[9], ctx.bpm, v[3], &provoc::syncBeats);
        const float bi = v[2] / 100.0f, hi = v[4] / 100.0f, bal = v[5] / 100.0f, pan = v[6] / 100.0f;
        b[0][0].set (Biquad::LP, sr, 800, 0.7f); b[1][0].set (Biquad::HP, sr, 800, 0.7f);
        b[0][1].set (Biquad::LP, sr, 3000.0f + v[7] / 100.0f * 12000.0f, 0.7f); b[1][1].set (Biquad::LP, sr, 3000.0f + v[7] / 100.0f * 12000.0f, 0.7f);
        for (int i = 0; i < n; ++i)
        {
            const float m = 0.5f * (L[i] + R[i]);
            const float lo = b[0][0].process (m), hi_ = b[1][0].process (m);
            d[0].push (lo); d[1].push (hi_);
            const float ba = lfo[0].tick (bs, sr), bb = lfo[0].tick (0, sr, 0, 0.25f);
            const float ha = lfo[1].tick (hsR, sr), hb = lfo[1].tick (0, sr, 0, 0.25f);
            const float loOut = d[0].read (0.004f * sr + ba * 0.0012f * sr * bi) * (1.0f - 0.35f * bi * (0.5f + 0.5f * bb));
            const float hiL = d[1].read (0.002f * sr + ha * 0.0006f * sr * hi) * (1.0f - 0.6f * hi * (0.5f + 0.5f * hb));
            const float hiR = d[1].read (0.002f * sr - ha * 0.0006f * sr * hi) * (1.0f - 0.6f * hi * (0.5f - 0.5f * hb));
            const float gl = 1.0f - std::max (0.0f, bal), gh = 1.0f + std::min (0.0f, bal);
            float wl = loOut * gl + hiL * gh, wr = loOut * gl + hiR * gh;
            wl = b[0][1].process (wl); wr = b[1][1].process (wr);
            const float pl = std::min (1.0f, 1.0f - pan), pr = std::min (1.0f, 1.0f + pan);
            L[i] = lerp (L[i], wl * pl, mix); R[i] = lerp (R[i], wr * pr, mix);
        }
    }
};
} // namespace provoc::dsp
