// MORPH (AT-Tune, MIDI Vocal, Vocoder, Talkbox, Vocal Synth, Sample Synth, Khoomei, Robot, Monster)
// and HARMONY (3 voices) modules. Both run on the PSOLA analyzer.
#pragma once
#include "PitchEngine.h"
#include "Effects.h"

namespace provoc::dsp
{
// Musical context shared by MORPH / HARMONY (key mode: Scale / Auto / INST / MIDI)
struct KeyContext
{
    ScaleSet scale;          // notes allowed for correction
    bool chordValid = false;
    bool chord[12] {};       // chord tones (INST / MIDI modes)
    int keyRoot = 0;
    std::array<int, 8> midiNotes {}; int numMidiNotes = 0;   // held / latched notes (MIDI Vocal + carriers)
};

// ---------------------------------------------------------------------------------
struct CorrectionMap : PitchMap
{
    int mode = 0;                  // 0 scale, 1 shift, 2 fix note
    float freedomCents = 10, speed01 = 0.25f, shift = 0; int fixNote = 60;
    const KeyContext* key = nullptr;
    float lastSnap = -100, corr = 0;
    float target (float src, float dt) override
    {
        if (mode == 1) return src + shift;
        if (mode == 2) return (float) fixNote;
        float snapped = key->scale.snap (src);
        if (lastSnap > -50 && std::abs (src - lastSnap) < 0.62f && key->scale.pc[((int) lastSnap % 12 + 12) % 12]) snapped = lastSnap;   // hysteresis
        lastSnap = snapped;
        const float f = freedomCents / 100.0f;
        const float dev = src - snapped;
        const float desired = snapped + clampf (dev, -f, f);
        const float want = desired - src;
        const float tau = speed01 * speed01 * 0.35f;       // 0 .. 350 ms
        const float k = tau <= 0.0005f ? 1.0f : 1.0f - std::exp (-dt / tau);
        corr += (want - corr) * k;
        return src + corr;
    }
};

struct NoteMap : PitchMap
{
    float note = 60, cur = -1, glide01 = 0.2f;
    float target (float, float dt) override
    {
        if (cur < 0) cur = note;
        const float tau = glide01 * glide01 * 0.4f;
        const float k = tau <= 0.0005f ? 1.0f : 1.0f - std::exp (-dt / tau);
        cur += (note - cur) * k;
        return cur;
    }
};

struct HarmonyMap : PitchMap
{
    int mode = 0, steps = 2, fixed = 0; float shift = 0;
    const KeyContext* key = nullptr;
    float lastBase = -100, drift = 0, driftTarget = 0, humanize = 0, driftTimer = 0;
    Noise nz;
    float target (float src, float dt) override
    {
        driftTimer -= dt;
        if (driftTimer <= 0) { driftTimer = 0.15f + 0.3f * (0.5f + 0.5f * nz.next()); driftTarget = nz.next() * humanize * 0.18f; }
        drift += (driftTarget - drift) * std::min (1.0f, dt * 3.0f);
        if (mode == 1) return src + shift + drift;
        if (mode == 2)
        {
            float t = (float) fixed;
            while (t < src - 6) t += 12;
            while (t > src + 6) t -= 12;
            return t + drift;
        }
        float base = key->scale.snap (src);
        if (lastBase > -50 && std::abs (src - lastBase) < 0.65f) base = lastBase;
        lastBase = base;
        int b = (int) base;
        int t;
        if (key->chordValid)
        {
            // move by chord tones: a "3rd" = next chord tone, "5th" = second chord tone ...
            int k = (int) std::lround (steps * 3.0 / 7.0);
            if (steps != 0 && k == 0) k = steps > 0 ? 1 : -1;
            t = b; int guard = 0;
            while (k != 0 && guard++ < 100) { t += k > 0 ? 1 : -1; if (key->chord[((t % 12) + 12) % 12]) k += k > 0 ? -1 : 1; }
        }
        else t = key->scale.stepFrom (b, steps);
        return (float) t + (src - base) + drift;
    }
};

// ---------------------------------------------------------------------------------
struct PolyBlepOsc
{
    float phase = 0;
    static float blep (float t, float dt)
    {
        if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
        if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
        return 0.0f;
    }
    // shape: 0 saw, 1 square, 2 pulse, 3 tri, 4 sine
    float tri = 0;
    float tick (float hz, float sr, int shape)
    {
        const float dt = clampf (hz / sr, 0.0f, 0.45f);
        float y;
        switch (shape)
        {
            case 0: y = 2.0f * phase - 1.0f - blep (phase, dt); break;
            case 1: case 3:
            {
                y = phase < 0.5f ? 1.0f : -1.0f;
                y += blep (phase, dt);
                float t2 = phase + 0.5f; t2 -= std::floor (t2);
                y -= blep (t2, dt);
                if (shape == 3) { tri = dt * y * 4.0f + (1.0f - dt * 0.5f) * tri; y = tri; }
                break;
            }
            case 2:
            {
                y = phase < 0.25f ? 1.0f : -1.0f;
                y += blep (phase, dt);
                float t2 = phase + 0.75f; t2 -= std::floor (t2);
                y -= blep (t2, dt);
                break;
            }
            default: y = std::sin (kTwoPi * phase); break;
        }
        phase += dt; if (phase >= 1.0f) phase -= 1.0f;
        return y;
    }
};

// ---------------------------------------------------------------------------------
class Vocoder
{
public:
    static constexpr int kMaxBands = 20;
    void prepare (float s) { sr = s; configure (0, 0.5f); for (auto& e : envs) e = 0; }
    void configure (int mode, float color)
    {
        static const int nb[] = { 16, 10, 20, 14 };
        static const float qv[] = { 6, 4, 8, 6 };
        bands = nb[mode];
        const float lo = mode == 1 ? 150.0f : 100.0f, hi = mode == 1 ? 5000.0f : 8500.0f;
        for (int b = 0; b < bands; ++b)
        {
            const float f = lo * std::pow (hi / lo, (float) b / (float) (bands - 1));
            for (int k = 0; k < 2; ++k) { mod[b][k].set (Biquad::BP, sr, f, qv[mode]); car[b][k].set (Biquad::BP, sr, f, qv[mode]); }
            const float tilt = (color - 0.5f) * 2.0f * 12.0f * ((float) b / (float) (bands - 1) - 0.5f);
            gain[b] = dbToGain (tilt) * (mode == 2 ? 1.0f + (float) b / (float) bands : 1.0f);
        }
        att = std::exp (-1.0f / (0.002f * sr)); rel = std::exp (-1.0f / (0.025f * sr));
        hpN.set (Biquad::HP, sr, 5500, 0.7f);
    }
    float process (float m, float c)
    {
        float out = 0;
        for (int b = 0; b < bands; ++b)
        {
            const float mv = mod[b][1].process (mod[b][0].process (m));
            const float a = std::abs (mv);
            envs[b] = a > envs[b] ? a + (envs[b] - a) * att : a + (envs[b] - a) * rel;
            const float cv = car[b][1].process (car[b][0].process (c));
            out += cv * envs[b] * gain[b];
        }
        // sibilance passthrough so consonants stay intelligible
        out += hpN.process (m) * 0.35f;
        return out * 9.0f;
    }
private:
    float sr = 48000, att = 0.9f, rel = 0.99f;
    int bands = 16;
    Biquad mod[kMaxBands][2], car[kMaxBands][2], hpN;
    float envs[kMaxBands] {}, gain[kMaxBands] {};
};

// ---------------------------------------------------------------------------------
class Talkbox
{
public:
    static constexpr int kFrame = 1024, kHop = 256, kMaxOrder = 40;
    void prepare (float s)
    {
        sr = s; buf.assign (kFrame, 0.0f); pos = 0; hop = 0;
        for (auto& a : coef) a = 0; for (auto& h : hist) h = 0;
        win.resize (kFrame); for (int i = 0; i < kFrame; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (kTwoPi * i / (kFrame - 1));
        modEnv = outEnv = 0; agc = 1;
    }
    int order = 24;
    float process (float m, float c)
    {
        const float pe = m - 0.92f * prevM; prevM = m;
        buf[(size_t) pos] = pe; pos = (pos + 1) % kFrame;
        if (++hop >= kHop) { hop = 0; analyse(); }
        // all-pole synthesis
        float y = c;
        for (int k = 0; k < order; ++k) y -= coef[k] * hist[k];
        for (int k = order - 1; k > 0; --k) hist[k] = hist[k - 1];
        hist[0] = y = clampf (y, -50.0f, 50.0f);
        // de-emphasis
        y = y + 0.85f * prevY; prevY = y;
        modEnv = std::max (std::abs (m), modEnv * 0.9993f);
        outEnv = std::max (std::abs (y), outEnv * 0.9993f);
        if (modEnv > 0.002f && outEnv > 1e-4f) agc += (clampf (modEnv / outEnv, 0.0f, 8.0f) - agc) * 0.001f;
        return std::tanh (y * agc * 1.2f) * 0.8f;
    }
private:
    void analyse()
    {
        double r[kMaxOrder + 1] {};
        float w[kFrame];
        for (int i = 0; i < kFrame; ++i) w[i] = buf[(size_t) ((pos + i) % kFrame)] * win[(size_t) i];
        for (int k = 0; k <= order; ++k) { double s = 0; for (int i = k; i < kFrame; ++i) s += (double) w[i] * w[i - k]; r[k] = s; }
        if (r[0] < 1e-7) return;
        r[0] *= 1.0001;
        double a[kMaxOrder + 1] {}, tmp[kMaxOrder + 1] {};
        double e = r[0];
        a[0] = 1;
        for (int i = 1; i <= order; ++i)
        {
            double acc = r[i];
            for (int j = 1; j < i; ++j) acc += a[j] * r[i - j];
            const double k = -acc / e;
            for (int j = 0; j <= i; ++j) tmp[j] = a[j];
            for (int j = 1; j < i; ++j) a[j] = tmp[j] + k * tmp[i - j];
            a[i] = k;
            e *= (1 - k * k);
            if (e <= 0) return;
        }
        for (int k = 0; k < order; ++k) coef[k] = (float) a[k + 1];
    }
    float sr = 48000;
    std::vector<float> buf, win;
    int pos = 0, hop = 0;
    float coef[kMaxOrder] {}, hist[kMaxOrder] {};
    float prevM = 0, prevY = 0, modEnv = 0, outEnv = 0, agc = 1;
};

// ---------------------------------------------------------------------------------
// Simple synthesised "sample" instruments for Sample Synth (voice-to-instrument)
struct InstrumentVoice
{
    float sr = 48000;
    PolyBlepOsc o[3];
    float fmPhase = 0, carPhase = 0, env = 0, fenv = 0, decay = 0;
    Biquad f1, f2, f3, f4;
    Noise nz;
    LFO vib;
    int type = 0;
    void prepare (float s) { sr = s; }
    void trigger() { decay = 1.0f; fenv = 1.0f; }
    float tick (float hz, int t)
    {
        type = t;
        decay *= std::exp (-1.0f / (sr * (t == 7 ? 1.8f : 0.9f)));
        fenv *= std::exp (-1.0f / (sr * 0.25f));
        switch (t)
        {
            case 0: { // strings
                f1.set (Biquad::LP, sr, 2600, 0.6f);
                const float v = 1.0f + vib.tick (5.2f, sr) * 0.0025f;
                return f1.process ((o[0].tick (hz * v, sr, 0) + o[1].tick (hz * 1.006f, sr, 0) + o[2].tick (hz * 0.994f, sr, 0)) * 0.3f); }
            case 1: { // brass
                f1.set (Biquad::LP, sr, 700.0f + fenv * 3800.0f + hz * 2.0f, 1.2f);
                return f1.process (o[0].tick (hz, sr, 0) * 0.6f + o[1].tick (hz * 1.003f, sr, 0) * 0.3f); }
            case 2: { // flute
                f1.set (Biquad::BP, sr, hz * 2.0f, 2.0f);
                const float v = 1.0f + vib.tick (4.8f, sr) * 0.004f;
                return o[0].tick (hz * v, sr, 4) * 0.7f + o[1].tick (hz * 2 * v, sr, 4) * 0.12f + f1.process (nz.next()) * 0.25f; }
            case 3: { // organ
                return (o[0].tick (hz, sr, 4) + 0.7f * std::sin (kTwoPi * o[0].phase * 2.0f) + 0.5f * std::sin (kTwoPi * o[0].phase * 3.0f)
                        + 0.35f * std::sin (kTwoPi * o[0].phase * 4.0f) + 0.25f * std::sin (kTwoPi * o[0].phase * 8.0f)) * 0.3f; }
            case 4: { // choir "ah"
                f1.set (Biquad::BP, sr, 750, 5); f2.set (Biquad::BP, sr, 1150, 6); f3.set (Biquad::BP, sr, 2800, 8);
                const float v = 1.0f + vib.tick (5.5f, sr) * 0.005f;
                const float s = o[0].tick (hz * v, sr, 0) + o[1].tick (hz * 1.008f * v, sr, 0);
                return (f1.process (s) * 1.2f + f2.process (s) * 0.8f + f3.process (s) * 0.4f) * 0.9f; }
            case 5: { // e.piano (FM)
                fmPhase += hz / sr; fmPhase -= std::floor (fmPhase);
                carPhase += hz / sr; carPhase -= std::floor (carPhase);
                const float m = std::sin (kTwoPi * fmPhase) * (0.3f + 2.2f * decay * decay);
                return std::sin (kTwoPi * carPhase + m) * (0.25f + 0.75f * decay) * 0.6f; }
            case 6: { // bass
                f1.set (Biquad::LP, sr, 500.0f + fenv * 900.0f, 0.9f);
                return f1.process (o[0].tick (hz, sr, 0) * 0.6f + o[1].tick (hz * 0.5f, sr, 1) * 0.5f); }
            default: { // bell (FM 3.5)
                fmPhase += hz * 3.5f / sr; fmPhase -= std::floor (fmPhase);
                carPhase += hz / sr; carPhase -= std::floor (carPhase);
                const float m = std::sin (kTwoPi * fmPhase) * 3.0f * decay;
                return std::sin (kTwoPi * carPhase + m) * decay * 0.7f; }
        }
    }
};

// ---------------------------------------------------------------------------------
class MorphModule
{
public:
    void prepare (float s, PsolaAnalyzer* a)
    {
        sr = s; an = a;
        lead.prepare (an); for (auto& v : midiV) v.prepare (an); growl.prepare (an);
        voc.prepare (sr); tb.prepare (sr);
        instDelay.prepare (16384);
        pitchHist.assign (16384, 0.0f); ph = 0;
        for (auto& iv : instr) iv.prepare (sr);
        env.set (sr, 3, 80); synthEnv.set (sr, 2, 80);
        reset();
    }
    void reset()
    {
        lead.reset(); for (auto& v : midiV) v.reset(); growl.reset();
        instDelay.clear(); svf.reset(); lastQuant = -1; curHz = 0; comb.clear();
    }

    // dry: latency-aligned vocal (mono). inst: instrument (sidechain) live. returns via outL/outR.
    void process (int model, const float* v, const float* dry, const float* inst, float* outL, float* outR, int n,
                  const KeyContext& key, bool newNote)
    {
        const int L = an->latency();
        const int64_t base = an->now() - n - L;   // synthesis time of sample 0
        (void) newNote;
        switch (model)
        {
            case 0: // AT-Tune
            {
                cmap.key = &key; cmap.mode = (int) v[0]; cmap.freedomCents = v[1]; cmap.speed01 = v[2] / 100.0f;
                cmap.shift = v[4]; cmap.fixNote = (int) v[5] + 12 * ((int) v[6] + 1);
                lead.map = &cmap; lead.formant = std::pow (2.0f, v[3] / 100.0f * 0.5f); lead.gain = 1; lead.shiftUnvoiced = false;
                const float mix = v[7] / 100.0f;
                for (int i = 0; i < n; ++i) { const float y = lerp (dry[i], lead.tick (base + i), mix); outL[i] = outR[i] = y; }
                break;
            }
            case 1: // MIDI vocal
            {
                const float mix = v[0] / 100.0f; const bool mono = v[1] > 0.5f; const float glide = v[3] / 100.0f, width = v[4] / 100.0f;
                const float fm = std::pow (2.0f, v[5] / 100.0f * 0.5f);
                lowS.set (Biquad::LowShelf, sr, 250, 0.7f, v[6]); highS.set (Biquad::HighShelf, sr, 4000, 0.7f, v[7]);
                lowS2.set (Biquad::LowShelf, sr, 250, 0.7f, v[6]); highS2.set (Biquad::HighShelf, sr, 4000, 0.7f, v[7]);
                const int nv = mono ? std::min (1, key.numMidiNotes) : std::min (4, key.numMidiNotes);
                for (int k = 0; k < 4; ++k)
                {
                    const bool on = k < nv;
                    const int note = on ? key.midiNotes[(size_t) (mono ? key.numMidiNotes - 1 : k)] : 60;
                    nmap[k].note = (float) note; nmap[k].glide01 = glide;
                    midiV[k].map = &nmap[k]; midiV[k].formant = fm; midiV[k].shiftUnvoiced = true;
                    float tg = on ? 1.0f : 0.0f;
                    vgain[k] += (tg - vgain[k]) * 0.05f;
                }
                for (int i = 0; i < n; ++i)
                {
                    float l = 0, r = 0;
                    for (int k = 0; k < 4; ++k)
                    {
                        const float y = midiV[k].tick (base + i) * vgain[k];
                        const float pan = nv <= 1 ? 0.0f : width * (-1.0f + 2.0f * (float) k / (float) std::max (1, nv - 1));
                        l += y * (0.5f - 0.5f * pan) * 1.4f; r += y * (0.5f + 0.5f * pan) * 1.4f;
                    }
                    l = highS.process (lowS.process (l)); r = highS2.process (lowS2.process (r));
                    outL[i] = lerp (dry[i], l, mix); outR[i] = lerp (dry[i], r, mix);
                }
                break;
            }
            case 2: case 3: // Vocoder / Talkbox
            {
                const bool isVoc = model == 2;
                const float mix = v[0] / 100.0f, lvl = dbToGain (v[1]);
                const int carrierSrc = (int) v[4];
                if (isVoc && (cfgMode != (int) v[3] || std::abs (cfgColor - v[2]) > 0.5f)) { cfgMode = (int) v[3]; cfgColor = v[2]; voc.configure (cfgMode, v[2] / 100.0f); }
                if (! isVoc) { tb.order = 12 + (int) (v[3] / 100.0f * 26.0f); toneS.set (Biquad::HighShelf, sr, 2500, 0.7f, (v[2] - 50) * 0.2f); }
                for (int i = 0; i < n; ++i)
                {
                    instDelay.push (inst[i]);
                    float c = 0;
                    if (carrierSrc == 0) c = instDelay.tap (L) * 3.0f;
                    else c = internalCarrier (carrierSrc == 2, key, isVoc && cfgMode == 3, base + i);
                    float y = isVoc ? voc.process (dry[i], c) : toneS.process (tb.process (dry[i], c));
                    y *= lvl;
                    outL[i] = outR[i] = lerp (dry[i], y, mix);
                }
                break;
            }
            case 4: // vocal synth
            {
                const int osc = (int) v[0]; const float oct = std::round (v[1]); const bool quant = v[2] > 0.5f; const float freedom = v[3];
                const float speed = v[4] / 100.0f, fc = v[5], q = v[6] / 100.0f, fcFollow = v[7] / 100.0f, fcRel = v[8], ampFollow = v[9] / 100.0f, ampRel = v[10];
                const float mix = v[11] / 100.0f;
                fcEnv.set (sr, 2, fcRel); synthEnv.set (sr, 2, ampRel);
                const float glideK = 1.0f - std::exp (-1.0f / std::max (1.0f, speed * speed * 0.3f * sr));
                for (int i = 0; i < n; ++i)
                {
                    const float e = synthEnv.process (dry[i]);
                    const float fe = fcEnv.process (dry[i]);
                    float hz = an->hzAt (base + i);
                    if (hz > 0)
                    {
                        float m = hzToMidi (hz);
                        if (quant) { const float s = key.scale.snap (m); const float d = clampf (m - s, -freedom / 100.0f, freedom / 100.0f); m = s + d; }
                        m += oct * 12.0f;
                        const float target = midiToHz (m);
                        curHz = curHz <= 0 ? target : curHz + (target - curHz) * glideK;
                    }
                    float s = 0;
                    if (curHz > 0)
                    {
                        if (osc == 5) s = (saws[0].tick (curHz, sr, 0) + saws[1].tick (curHz * 1.007f, sr, 0) + saws[2].tick (curHz * 0.993f, sr, 0)) * 0.45f;
                        else s = saws[0].tick (curHz, sr, osc);
                    }
                    const float cut = fc * (1.0f + fcFollow * clampf (fe * 12.0f, 0, 1) * 6.0f);
                    svf.set (sr, cut, q * 0.92f); svf.process (s);
                    const float amp = lerp (1.0f, clampf (e * 6.0f, 0, 1.5f), ampFollow) * (e > 0.003f ? 1.0f : clampf (e / 0.003f, 0, 1));
                    const float y = svf.lpOut * amp * 0.35f;
                    outL[i] = outR[i] = lerp (dry[i], y, mix);
                }
                break;
            }
            case 5: // sample synth
            {
                const int type = (int) v[0]; const float oct = std::round (v[1]); const bool quant = v[2] > 0.5f, retrig = v[3] > 0.5f; const float freedom = v[4];
                const float speed = v[5] / 100.0f, mix = v[6] / 100.0f;
                const float glideK = 1.0f - std::exp (-1.0f / std::max (1.0f, speed * speed * 0.3f * sr));
                const bool decaying = type == 5 || type == 7;
                for (int i = 0; i < n; ++i)
                {
                    const float e = env.process (dry[i]);
                    float hz = an->hzAt (base + i);
                    if (hz > 0)
                    {
                        float m = hzToMidi (hz);
                        if (quant) { const float s = key.scale.snap (m); m = s + clampf (m - s, -freedom / 100.0f, freedom / 100.0f); }
                        const int qn = (int) std::lround (m);
                        if (qn != lastQuant) { if (retrig || lastQuant < 0) instr[0].trigger(); lastQuant = qn; }
                        m += oct * 12.0f;
                        const float target = midiToHz (m);
                        curHz = curHz <= 0 ? target : curHz + (target - curHz) * glideK;
                    }
                    else if (e < 0.002f) lastQuant = -1;
                    const float gate = clampf (e * 8.0f, 0.0f, 1.2f);
                    const float s = curHz > 0 ? instr[0].tick (curHz, type) : 0.0f;
                    const float y = 0.45f * s * (decaying ? std::max (gate, 0.0f) * 0.9f + 0.1f * instr[0].decay : gate);
                    outL[i] = outR[i] = lerp (dry[i], y, mix);
                }
                break;
            }
            case 6: // khoomei
            {
                const bool growlOn = v[0] > 0.5f, follow = v[1] > 0.5f; const float ovl = v[2] / 100.0f; const float harmN = std::round (v[3]); const float mix = v[4] / 100.0f;
                gmap.shift = -12; gmap.mode = 1; gmap.key = &key; gmap.humanize = 0;
                growl.map = &gmap; growl.formant = 0.85f;
                for (int i = 0; i < n; ++i)
                {
                    const float hz = an->hzAt (base + i);
                    if (hz > 0) curHz = curHz <= 0 ? hz : curHz + (hz - curHz) * 0.01f;
                    const float base = follow ? (curHz > 0 ? curHz : 110.0f) : 110.0f;
                    svf.set (sr, clampf (base * harmN, 200, 6000), 0.985f);
                    float x = dry[i];
                    float g = growl.tick (base + i);
                    if (growlOn) { const float rough = 0.6f + 0.4f * lfoG.tick (base * 0.5f, sr); x = x * 0.7f + g * 0.9f * rough; }
                    svf.process (x);
                    const float y = x * (1.0f - ovl * 0.5f) + svf.bpOut * ovl * 3.0f;
                    outL[i] = outR[i] = lerp (dry[i], y, mix);
                }
                break;
            }
            case 7: // robot
            {
                int note = (int) v[0] + 12 * ((int) v[1] + 1);
                if (v[2] > 0.5f) note = key.keyRoot + 12 * ((int) v[1] + 1);
                cmap.key = &key; cmap.mode = 2; cmap.fixNote = note;
                lead.map = &cmap; lead.formant = 1.0f; lead.shiftUnvoiced = true;
                const float metal = v[3] / 100.0f, mix = v[4] / 100.0f;
                const float per = sr / midiToHz ((float) note);
                if (comb.size() < 8) comb.prepare ((int) sr / 20);
                for (int i = 0; i < n; ++i)
                {
                    float y = lead.tick (base + i);
                    const float c = comb.read (per);
                    comb.push (y + c * 0.75f * metal);
                    y = y * (1.0f - metal * 0.5f) + c * metal;
                    outL[i] = outR[i] = lerp (dry[i], y, mix);
                }
                break;
            }
            case 8: // monster
            {
                cmap.key = &key; cmap.mode = 1; cmap.shift = v[0];
                lead.map = &cmap; lead.formant = std::pow (2.0f, v[1] / 100.0f * 0.6f); lead.shiftUnvoiced = false;
                const float gr = v[2] / 100.0f, mix = v[3] / 100.0f;
                for (int i = 0; i < n; ++i)
                {
                    float y = lead.tick (base + i);
                    const float am = 1.0f - gr * 0.5f * (0.5f + 0.5f * lfoG.tick (38.0f + 20.0f * nz.next(), sr));
                    y = std::tanh (y * (1.0f + gr * 4.0f)) / (1.0f + gr) * am * 1.3f;
                    outL[i] = outR[i] = lerp (dry[i], y, mix);
                }
                break;
            }
            default:
                for (int i = 0; i < n; ++i) outL[i] = outR[i] = dry[i];
        }
    }

    float correctedMidi() const { return lead.lastTarget; }

private:
    float internalCarrier (bool midi, const KeyContext& key, bool choir, int64_t t)
    {
        float s = 0;
        if (midi)
        {
            for (int k = 0; k < std::min (4, key.numMidiNotes); ++k) s += saws[k].tick (midiToHz ((float) key.midiNotes[(size_t) k]), sr, 0) * 0.5f;
            return s;
        }
        const float hz = an->hzAt (t);
        if (hz > 0)
        {
            const float m = key.scale.snap (hzToMidi (hz));
            const float t = midiToHz (m);
            curHz = curHz <= 0 ? t : curHz + (t - curHz) * 0.02f;
        }
        if (curHz <= 0) return 0;
        s = saws[0].tick (curHz, sr, 0) * 0.6f + saws[1].tick (curHz * 0.5f, sr, 1) * 0.3f;
        if (choir) s += saws[2].tick (curHz * 1.01f, sr, 0) * 0.4f + saws[3].tick (curHz * 0.99f, sr, 0) * 0.4f;
        return s;
    }

    float sr = 48000;
    PsolaAnalyzer* an = nullptr;
    PsolaVoice lead, growl, midiV[4];
    CorrectionMap cmap; HarmonyMap gmap; NoteMap nmap[4];
    float vgain[4] {};
    Vocoder voc; Talkbox tb;
    int cfgMode = -1; float cfgColor = -1;
    DelayLine instDelay, comb;
    std::vector<float> pitchHist; int ph = 0;
    PolyBlepOsc saws[4];
    InstrumentVoice instr[1];
    EnvFollower env, synthEnv, fcEnv;
    SVF svf;
    Biquad lowS, highS, lowS2, highS2, toneS;
    LFO lfoG; Noise nz;
    float curHz = 0; int lastQuant = -1;
};

// ---------------------------------------------------------------------------------
struct HarmonyVoiceParams { bool on = true; int mode = 0, interval = 9, note = 0; float shift = 0, formant = 0, pan = 0, low = 0, high = 0, level = 0.8f; };

class HarmonyModule
{
public:
    void prepare (float s, PsolaAnalyzer* a)
    {
        sr = s; an = a;
        for (auto& v : voices) v.prepare (an);
        for (auto& g : vgain) g = 0;
    }
    void reset() { for (auto& v : voices) v.reset(); }

    // in/out stereo vocal (aligned); adds harmonies
    void process (const HarmonyVoiceParams* p, float mix01, float humanize01, float* L, float* R, int n, const KeyContext& key)
    {
        float pl[3], pr[3];
        for (int k = 0; k < 3; ++k)
        {
            maps[k].key = &key; maps[k].mode = p[k].mode; maps[k].steps = provoc::harmonyIntervalSteps (p[k].interval);
            maps[k].shift = p[k].shift; maps[k].fixed = p[k].note; maps[k].humanize = humanize01;
            voices[k].map = &maps[k];
            voices[k].formant = std::pow (2.0f, p[k].formant / 100.0f * 0.5f);
            voices[k].vibratoCents = 0;
            lows[k][0].set (Biquad::LowShelf, sr, 250, 0.7f, p[k].low); highs[k][0].set (Biquad::HighShelf, sr, 4000, 0.7f, p[k].high);
            const float pan = clampf (p[k].pan / 100.0f, -1, 1);
            pl[k] = std::cos ((pan + 1) * kPi * 0.25f) * 1.414f; pr[k] = std::sin ((pan + 1) * kPi * 0.25f) * 1.414f;
        }
        const int64_t base = an->now() - n - an->latency();
        const float dryG = mix01 <= 0.5f ? 1.0f : 2.0f * (1.0f - mix01);
        const float wetG = mix01 <= 0.5f ? 2.0f * mix01 : 1.0f;
        for (int i = 0; i < n; ++i)
        {
            float hl = 0, hr = 0;
            for (int k = 0; k < 3; ++k)
            {
                const float tg = p[k].on ? p[k].level : 0.0f;
                vgain[k] += (tg - vgain[k]) * 0.002f;
                const float y = voices[k].tick (base + i);
                if (vgain[k] < 1e-4f) continue;
                const float z = highs[k][0].process (lows[k][0].process (y)) * vgain[k];
                hl += z * pl[k]; hr += z * pr[k];
            }
            L[i] = L[i] * dryG + hl * wetG * 0.8f;
            R[i] = R[i] * dryG + hr * wetG * 0.8f;
        }
    }
private:
    float sr = 48000;
    PsolaAnalyzer* an = nullptr;
    PsolaVoice voices[3];
    HarmonyMap maps[3];
    Biquad lows[3][1], highs[3][1];
    float vgain[3] {};
};
} // namespace provoc::dsp
