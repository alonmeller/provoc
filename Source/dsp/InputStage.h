// Input section (gate, anti-feedback, de-esser), INST amp module and the looper.
#pragma once
#include "Effects.h"
#include <atomic>
#include <juce_dsp/juce_dsp.h>

namespace provoc::dsp
{
// ---------------------------------------------------------------------------------
struct NoiseGate
{
    float sr = 48000, env = 0, gain = 1; int holdCount = 0;
    void prepare (float s) { sr = s; env = 0; gain = 1; holdCount = 0; }
    void process (float* L, float* R, int n, float threshDb, float holdMs, float releaseMs)
    {
        const float thr = dbToGain (threshDb);
        const float relC = std::exp (-1.0f / std::max (1.0f, releaseMs * 0.001f * sr));
        const float attC = std::exp (-1.0f / (0.0008f * sr));
        const int hold = (int) (holdMs * 0.001f * sr);
        for (int i = 0; i < n; ++i)
        {
            const float a = std::max (std::abs (L[i]), R ? std::abs (R[i]) : 0.0f);
            env = std::max (a, env * 0.9995f);
            float target;
            if (env > thr) { target = 1; holdCount = hold; }
            else if (holdCount > 0) { --holdCount; target = 1; }
            else target = 0.0f;
            gain = target > gain ? target + (gain - target) * attC : target + (gain - target) * relC;
            L[i] *= gain; if (R) R[i] *= gain;
        }
    }
};

// ---------------------------------------------------------------------------------
// Anti-feedback: FFT watches for narrow, sustained, dominant peaks and drops
// adaptive notch filters on them (up to 6).
struct AntiFeedback
{
    static constexpr int kOrder = 11, kN = 1 << kOrder, kNotches = 6;
    float sr = 48000;
    std::vector<float> fifo, fft;
    int pos = 0, hop = 0;
    juce::dsp::FFT f { kOrder };
    std::vector<float> win, persist;
    struct Notch { float freq = 0; float depth = 0; float age = 0; Biquad b[2]; };
    std::array<Notch, kNotches> notches;
    float sensitivity = 0.5f;

    void prepare (float s)
    {
        sr = s; fifo.assign (kN, 0.0f); fft.assign (kN * 2, 0.0f); win.resize (kN); persist.assign (kN / 2, 0.0f);
        for (int i = 0; i < kN; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (kTwoPi * i / (kN - 1));
        for (auto& nt : notches) nt = Notch();
        pos = hop = 0;
    }
    void process (float* L, float* R, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            fifo[(size_t) pos] = L[i]; pos = (pos + 1) % kN;
            if (++hop >= kN / 4) { hop = 0; analyse(); }
        }
        for (auto& nt : notches)
        {
            if (nt.depth <= 0.01f) continue;
            for (int c = 0; c < 2; ++c) nt.b[c].set (Biquad::Peak, sr, nt.freq, 12.0f, -nt.depth);
            for (int i = 0; i < n; ++i) { L[i] = nt.b[0].process (L[i]); if (R) R[i] = nt.b[1].process (R[i]); }
        }
    }
    int activeCount() const { int c = 0; for (auto& nt : notches) c += nt.depth > 0.5f; return c; }
private:
    void analyse()
    {
        for (int i = 0; i < kN; ++i) fft[(size_t) i] = fifo[(size_t) ((pos + i) % kN)] * win[(size_t) i];
        std::fill (fft.begin() + kN, fft.end(), 0.0f);
        f.performFrequencyOnlyForwardTransform (fft.data());
        double sum = 0; for (int b = 4; b < kN / 2; ++b) sum += fft[(size_t) b];
        const float mean = (float) (sum / (kN / 2 - 4)) + 1e-9f;
        int peak = -1; float pv = 0;
        for (int b = 8; b < kN / 2 - 2; ++b)
        {
            const float v = fft[(size_t) b];
            const bool isPeak = v > fft[(size_t) b - 1] && v > fft[(size_t) b + 1] && v > fft[(size_t) b - 2] * 4 && v > fft[(size_t) b + 2] * 4;
            persist[(size_t) b] = isPeak && v > mean * (60.0f - sensitivity * 45.0f) ? persist[(size_t) b] + 1 : 0;
            if (persist[(size_t) b] > 6 && v > pv) { pv = v; peak = b; }
        }
        for (auto& nt : notches) { nt.age += 1; if (nt.age > 400) nt.depth *= 0.97f; }
        if (peak > 0 && pv > 0.05f)
        {
            const float freq = (float) peak * sr / kN;
            Notch* target = nullptr;
            for (auto& nt : notches) if (std::abs (nt.freq - freq) < freq * 0.03f) target = &nt;
            if (! target) { target = &notches[0]; for (auto& nt : notches) if (nt.depth < target->depth) target = &nt; target->freq = freq; target->depth = 0; }
            target->depth = std::min (18.0f, target->depth + 3.0f); target->age = 0;
            persist[(size_t) peak] = 0;
        }
    }
};

// ---------------------------------------------------------------------------------
struct DeEsser
{
    float sr = 48000;
    Biquad det, split[2];
    EnvFollower env;
    float red = 1;
    void prepare (float s) { sr = s; det.set (Biquad::BP, sr, 6500, 1.0f); env.set (sr, 1, 60); for (auto& b : split) b.reset(); }
    void process (float* L, float* R, int n, float amount01)
    {
        const float thr = 0.25f * std::pow (0.04f, amount01);
        for (int i = 0; i < n; ++i)
        {
            const float m = R ? 0.5f * (L[i] + R[i]) : L[i];
            const float e = env.process (det.process (m));
            const float target = e > thr ? std::pow (thr / e, 0.8f) : 1.0f;
            red = target < red ? target : red + (target - red) * 0.002f;
            const float gdb = gainToDb (red);
            for (int c = 0; c < 2; ++c)
            {
                if (c == 1 && ! R) break;
                float* x = c == 0 ? L : R;
                if ((i & 31) == 0) split[c].set (Biquad::HighShelf, sr, 4500, 0.7f, gdb);
                x[i] = split[c].process (x[i]);
            }
        }
    }
};

// ---------------------------------------------------------------------------------
struct InstAmpModule
{
    float sr = 48000;
    Biquad pre[2][3], stack[2][5], cab[2][5];
    CompModule comp;
    OnePole dcb[2];
    void prepare (float s) { sr = s; comp.prepare (s); reset(); }
    void reset() { for (int c = 0; c < 2; ++c) { for (auto& b : pre[c]) b.reset(); for (auto& b : stack[c]) b.reset(); for (auto& b : cab[c]) b.reset(); dcb[c].reset(); } comp.reset(); }

    void process (int model, const float* v, float* L, float* R, int n)
    {
        if (model == 0) // acoustic refiner
        {
            for (int c = 0; c < 2; ++c)
            {
                stack[c][0].set (Biquad::Peak, sr, 210, 1.1f, (v[0] - 50) * 0.16f);
                stack[c][1].set (Biquad::HighShelf, sr, 5000, 0.7f, (v[1] - 50) * 0.18f);
                stack[c][2].set (Biquad::LowShelf, sr, 100, 0.7f, (v[2] - 50) * 0.18f);
                stack[c][3].set (Biquad::Notch, sr, 1200, 1.2f);  // tame piezo quack
                stack[c][4].set (Biquad::Peak, sr, 2800, 1.0f, 2.0f);
                float* x = c == 0 ? L : R;
                for (int i = 0; i < n; ++i)
                {
                    float y = x[i];
                    for (auto& b : stack[c]) y = b.process (y);
                    x[i] = 0.75f * y + 0.25f * x[i];
                }
            }
            float cv[2] = { v[3], v[4] };
            comp.process (1, cv, L, R, n);
            return;
        }
        if (model == 6) // keys / line
        {
            for (int c = 0; c < 2; ++c)
            {
                stack[c][0].set (Biquad::LowShelf, sr, 120, 0.7f, v[0]); stack[c][1].set (Biquad::Peak, sr, 900, 0.7f, v[1]); stack[c][2].set (Biquad::HighShelf, sr, 4000, 0.7f, v[2]);
                const float g = dbToGain (v[3]);
                float* x = c == 0 ? L : R;
                for (int i = 0; i < n; ++i) x[i] = stack[c][2].process (stack[c][1].process (stack[c][0].process (x[i]))) * g;
            }
            return;
        }
        struct AmpV { float maxGain, hp, midF, cabLP, cabRes, cabResG, stages; float asym; };
        static const AmpV av[] = {
            { 0, 0, 0, 0, 0, 0, 0, 0 },
            { 6, 80, 600, 5500, 120, 3, 1, 0.05f },     // clean
            { 30, 120, 750, 4800, 110, 4, 2, 0.15f },   // crunch
            { 80, 150, 800, 4600, 100, 4, 2, 0.2f },    // overdrive
            { 250, 200, 700, 4200, 90, 5, 3, 0.1f },    // hi-gain
            { 10, 40, 500, 3500, 70, 4, 1, 0.1f } };    // bass
        const AmpV& a = av[model];
        const float drive = 1.0f + v[0] / 100.0f * a.maxGain;
        const float vol = dbToGain (v[5]) * (model == 1 ? 0.7f : 0.3f);
        const bool useCab = v[6] > 0.5f;
        for (int c = 0; c < 2; ++c)
        {
            pre[c][0].set (Biquad::HP, sr, a.hp, 0.7f);
            pre[c][1].set (Biquad::HighShelf, sr, 1800, 0.7f, model >= 3 ? 4.0f : 2.0f);
            pre[c][2].set (Biquad::HP, sr, a.hp * 1.5f, 0.7f);
            stack[c][0].set (Biquad::LowShelf, sr, model == 5 ? 80 : 120, 0.7f, v[1]);
            stack[c][1].set (Biquad::Peak, sr, a.midF, 0.8f, v[2] - (model == 4 ? 3.0f : 0.0f));
            stack[c][2].set (Biquad::HighShelf, sr, 2500, 0.7f, v[3]);
            stack[c][3].set (Biquad::HighShelf, sr, 4500, 0.7f, v[4]);
            cab[c][0].set (Biquad::HP, sr, model == 5 ? 40 : 75, 0.8f);
            cab[c][1].set (Biquad::Peak, sr, a.cabRes, 1.2f, a.cabResG);
            cab[c][2].set (Biquad::Peak, sr, 2200, 1.4f, 3.0f);
            cab[c][3].set (Biquad::LP, sr, a.cabLP, 0.9f);
            cab[c][4].set (Biquad::LP, sr, a.cabLP * 1.2f, 0.7f);
            dcb[c].setLP (sr, 12);
            float* x = c == 0 ? L : R;
            for (int i = 0; i < n; ++i)
            {
                float y = pre[c][1].process (pre[c][0].process (x[i])) * drive;
                y = std::tanh (y + a.asym) - std::tanh (a.asym);
                if (a.stages >= 2) { y = pre[c][2].process (y) * (1.0f + drive * 0.1f); y = std::tanh (y * 1.5f); }
                if (a.stages >= 3) y = std::tanh (y * 2.5f) * 0.8f;
                y = dcb[c].hp (y);
                for (int k = 0; k < 4; ++k) y = stack[c][k].process (y);
                if (useCab) for (auto& b : cab[c]) y = b.process (y);
                x[i] = y * vol;
            }
        }
    }
};

// ---------------------------------------------------------------------------------
// 90-second stereo looper with one undoable overdub layer (as on the VOCLAS).
struct Looper
{
    enum State { Empty = 0, Recording, Playing, Overdubbing, Stopped };
    std::vector<float> base[2], layer[2];
    std::atomic<bool> ready { false };
    std::atomic<int> state { Empty };
    int length = 0, maxLen = 0, pos = 0;
    bool layerMuted = false, layerHasData = false;
    float sr = 48000;

    // allocate on the message thread
    void allocate (float s)
    {
        if (ready && (int) (s * 90) == maxLen) return;
        ready = false;
        sr = s; maxLen = (int) (sr * 90.0f);
        for (int c = 0; c < 2; ++c) { base[c].assign ((size_t) maxLen, 0.0f); layer[c].assign ((size_t) maxLen, 0.0f); }
        length = 0; pos = 0; state = Empty;
        ready = true;
    }
    // commands (thread-safe via atomic flags consumed in process)
    std::atomic<int> pending { 0 };   // 1 recPlay, 2 stop, 3 clear, 4 undoRedo
    void command (int c) { pending = c; }

    float seconds() const { return sr > 0 ? (float) length / sr : 0; }
    float position() const { return length > 0 ? (float) pos / (float) length : 0; }
    float recordedSeconds() const { return (float) pos / sr; }

    void process (float* L, float* R, int n)
    {
        if (! ready) return;
        handle();
        const int st = state.load();
        if (st == Empty || st == Stopped) return;
        for (int i = 0; i < n; ++i)
        {
            if (st == Recording)
            {
                base[0][(size_t) pos] = L[i]; base[1][(size_t) pos] = R[i];
                ++pos;
                if (pos >= maxLen) { length = maxLen; pos = 0; state = Playing; return; }
                continue;
            }
            const float pl = base[0][(size_t) pos] + (layerMuted ? 0.0f : layer[0][(size_t) pos]);
            const float pr = base[1][(size_t) pos] + (layerMuted ? 0.0f : layer[1][(size_t) pos]);
            if (st == Overdubbing) { layer[0][(size_t) pos] += L[i]; layer[1][(size_t) pos] += R[i]; layerHasData = true; }
            L[i] += pl; R[i] += pr;
            if (++pos >= length)
            {
                pos = 0;
                if (st == Overdubbing) { commitLayer(); }
            }
        }
    }
private:
    void commitLayer()
    {
        if (layerHasData && ! layerMuted)
            for (int c = 0; c < 2; ++c) for (int i = 0; i < length; ++i) { base[c][(size_t) i] += layer[c][(size_t) i]; }
        for (int c = 0; c < 2; ++c) std::fill (layer[c].begin(), layer[c].begin() + std::max (1, length), 0.0f);
        layerHasData = false; layerMuted = false;
    }
    void handle()
    {
        const int c = pending.exchange (0);
        if (c == 0) return;
        const int st = state.load();
        switch (c)
        {
            case 1: // REC/PLAY
                if (st == Empty) { pos = 0; length = 0; state = Recording; }
                else if (st == Recording) { length = std::max (1, pos); pos = 0; state = Playing; }
                else if (st == Playing) { commitLayer(); state = Overdubbing; }
                else if (st == Overdubbing) state = Playing;
                else if (st == Stopped) { pos = 0; state = Playing; }
                break;
            case 2: // STOP
                if (st == Recording) { length = std::max (1, pos); }
                if (st != Empty) { state = Stopped; pos = 0; }
                break;
            case 3: // CLEAR
                if (layerHasData) for (int k = 0; k < 2; ++k) std::fill (layer[k].begin(), layer[k].begin() + std::max (1, length), 0.0f);
                state = Empty; length = 0; pos = 0; layerHasData = false; layerMuted = false;
                break;
            case 4: // UNDO/REDO
                if (layerHasData) layerMuted = ! layerMuted;
                break;
            default: break;
        }
    }
};
} // namespace provoc::dsp
