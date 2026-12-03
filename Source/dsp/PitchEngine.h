// Pitch detection (YIN) + pitch-synchronous overlap-add (TD-PSOLA) voices.
// One PsolaAnalyzer analyses the vocal; any number of PsolaVoice objects can render
// re-pitched / formant-shifted copies of it (AT-Tune lead, 3 harmony voices, MIDI voices ...).
#pragma once
#include "Common.h"
#include <cstdint>

namespace provoc::dsp
{
// --------------------------------------------------------------------------------
class YinDetector
{
public:
    void prepare (float sampleRate)
    {
        sr = sampleRate;
        decim = std::max (1, (int) std::round (sr / 16000.0f));
        dsr = sr / (float) decim;
        winLen = 512;
        maxTau = std::min (winLen - 2, (int) (dsr / 70.0f));
        minTau = std::max (2, (int) (dsr / 1100.0f));
        ring.assign (2048, 0.0f);
        diff.assign ((size_t) winLen, 0.0f);
        aa1.set (Biquad::LP, sr, dsr * 0.42f, 0.707f);
        aa2.set (Biquad::LP, sr, dsr * 0.42f, 0.707f);
        wp = 0; decCount = 0; hopCount = 0;
        f0 = 0; voiced = false; conf = 0; rms = 0;
    }
    // feed one input sample; returns true when a new estimate is available
    bool push (float x)
    {
        const float y = aa2.process (aa1.process (x));
        if (++decCount < decim) return false;
        decCount = 0;
        ring[(size_t) wp] = y; wp = (wp + 1) & 2047;
        if (++hopCount < 64) return false;
        hopCount = 0;
        analyse();
        return true;
    }
    float f0 = 0, conf = 0, rms = 0;
    bool voiced = false;
    float threshold = 0.15f;

private:
    void analyse()
    {
        // copy window
        float w[1024];
        const int n = winLen;
        double e = 0;
        for (int i = 0; i < n; ++i) { w[i] = ring[(size_t) ((wp - n + i) & 2047)]; e += w[i] * w[i]; }
        rms = (float) std::sqrt (e / n);
        if (rms < 0.004f) { voiced = false; conf = 0; return; }
        const int W = n - maxTau;
        // difference function
        for (int tau = 1; tau <= maxTau; ++tau)
        {
            float s = 0;
            for (int j = 0; j < W; ++j) { const float d = w[j] - w[j + tau]; s += d * d; }
            diff[(size_t) tau] = s;
        }
        // cumulative mean normalised difference
        diff[0] = 1;
        float run = 0;
        for (int tau = 1; tau <= maxTau; ++tau)
        {
            run += diff[(size_t) tau];
            diff[(size_t) tau] = run > 0 ? diff[(size_t) tau] * (float) tau / run : 1.0f;
        }
        int best = -1;
        for (int tau = minTau; tau < maxTau; ++tau)
        {
            if (diff[(size_t) tau] < threshold)
            {
                while (tau + 1 < maxTau && diff[(size_t) tau + 1] < diff[(size_t) tau]) ++tau;
                best = tau; break;
            }
        }
        if (best < 0) { voiced = false; conf = 0; return; }
        // parabolic interpolation
        float t = (float) best;
        if (best > 1 && best < maxTau - 1)
        {
            const float a = diff[(size_t) best - 1], b = diff[(size_t) best], c = diff[(size_t) best + 1];
            const float den = a + c - 2 * b;
            if (std::abs (den) > 1e-9f) t += 0.5f * (a - c) / den;
        }
        f0 = dsr / t;
        conf = 1.0f - diff[(size_t) best];
        voiced = f0 > 65 && f0 < 1200;
    }

    float sr = 48000, dsr = 16000;
    int decim = 3, winLen = 512, maxTau = 220, minTau = 14;
    std::vector<float> ring, diff;
    int wp = 0, decCount = 0, hopCount = 0;
    Biquad aa1, aa2;
};

// --------------------------------------------------------------------------------
class PsolaAnalyzer
{
public:
    static constexpr int kBuf = 1 << 15;
    static constexpr int kMarks = 256;

    void prepare (float sampleRate, int latencySamples)
    {
        sr = sampleRate;
        L = latencySamples;
        in.assign (kBuf, 0.0f);
        lp.assign (kBuf, 0.0f);
        hzHist.assign (kBuf, 0.0f);
        yin.prepare (sr);
        n = 0; lastMark = 0; markCount = 0; markHead = 0;
        period = sr / 200.0f; unvoicedP = std::round (sr * 0.005f);
        voiced = false; hzSmoothed = 0;
        lpf.set (Biquad::LP, sr, 900.0f, 0.7f);
        maxP = sr / 70.0f;
        holdOff = 0;
    }

    void push (float x)
    {
        in[(size_t) (n & (kBuf - 1))] = x;
        lp[(size_t) (n & (kBuf - 1))] = lpf.process (x);
        if (yin.push (x))
        {
            if (yin.voiced)
            {
                voiced = true; holdOff = (int) (sr * 0.03f);
                const float p = sr / yin.f0;
                period = voiced && period > 0 ? p : p;
                hzSmoothed = hzSmoothed <= 0 ? yin.f0 : hzSmoothed * 0.5f + yin.f0 * 0.5f;
            }
        }
        if (! yin.voiced) { if (holdOff > 0) --holdOff; else voiced = false; }
        hzHist[(size_t) (n & (kBuf - 1))] = voiced ? hzSmoothed : 0.0f;
        ++n;
        placeMarks();
    }

    struct Mark { int64_t pos; float period; bool voiced; };

    // find nearest analysis mark to time t whose grain (half length reach) is fully available
    Mark nearest (double t, float reachFactor) const
    {
        Mark best { (int64_t) t, unvoicedP, false };
        double bestD = 1e18;
        for (int i = 0; i < markCount; ++i)
        {
            const Mark& m = marks[(size_t) ((markHead - 1 - i) & (kMarks - 1))];
            if ((double) m.pos + m.period * reachFactor + 2 >= (double) n) continue;
            const double d = std::abs ((double) m.pos - t);
            if (d < bestD) { bestD = d; best = m; }
            if ((double) m.pos < t - 4 * maxP) break;
        }
        if (bestD > 1e17)
        {
            // fall back: a synthetic unvoiced mark that is surely available
            best.pos = std::min ((int64_t) t, n - (int64_t) (unvoicedP * (reachFactor + 1) + 4));
            best.period = unvoicedP; best.voiced = false;
        }
        return best;
    }

    inline float sample (double pos) const
    {
        const double fl = std::floor (pos);
        const int64_t i = (int64_t) fl;
        const float f = (float) (pos - fl);
        const float a = in[(size_t) (i & (kBuf - 1))], b = in[(size_t) ((i + 1) & (kBuf - 1))];
        return a + (b - a) * f;
    }
    inline float delayed (int d) const { return in[(size_t) ((n - 1 - d) & (kBuf - 1))]; }

    int64_t now() const { return n; }
    float hzAt (int64_t t) const { return t < 0 ? 0.0f : hzHist[(size_t) (t & (kBuf - 1))]; }
    int latency() const { return L; }
    float currentHz() const { return voiced ? hzSmoothed : 0.0f; }
    bool isVoiced() const { return voiced; }
    float level() const { return yin.rms; }
    float sampleRate() const { return sr; }
    float unvoicedPeriod() const { return unvoicedP; }

private:
    void placeMarks()
    {
        const float P = voiced ? period : unvoicedP;
        // keep marks advancing; search the next one once its window is complete
        const double next = (double) lastMark + P;
        if (next + 0.4 * P + 2 >= (double) n) return;
        int64_t pos = (int64_t) next;
        if (voiced)
        {
            const int64_t lo = (int64_t) (lastMark + 0.7 * P), hi = (int64_t) (lastMark + 1.3 * P);
            float bestV = -1e9f;
            for (int64_t i = lo; i <= hi && i < n; ++i)
            {
                const float v = lp[(size_t) (i & (kBuf - 1))];
                if (v > bestV) { bestV = v; pos = i; }
            }
        }
        if (pos <= lastMark) pos = lastMark + 1;
        // if we fell far behind (silence etc) resync
        if ((double) (n - pos) > 6.0 * maxP) pos = n - (int64_t) (2 * P);
        lastMark = pos;
        marks[(size_t) markHead] = { pos, P, voiced };
        markHead = (markHead + 1) & (kMarks - 1);
        markCount = std::min (markCount + 1, kMarks);
    }

    float sr = 48000;
    int L = 1024;
    std::vector<float> in, lp, hzHist;
    YinDetector yin;
    Biquad lpf;
    int64_t n = 0, lastMark = 0;
    std::array<Mark, kMarks> marks {};
    int markHead = 0, markCount = 0;
    float period = 240, unvoicedP = 240, maxP = 700, hzSmoothed = 0;
    bool voiced = false;
    int holdOff = 0;
};

// --------------------------------------------------------------------------------
// Interface that decides the target pitch for each grain.
struct PitchMap
{
    virtual ~PitchMap() = default;
    // srcMidi: detected midi note of the grain (fractional); dtSec: time since last call
    // return target midi note (fractional). Return srcMidi for no change.
    virtual float target (float srcMidi, float dtSec) = 0;
};

class PsolaVoice
{
public:
    static constexpr int kAcc = 1 << 14;

    void prepare (PsolaAnalyzer* a)
    {
        an = a;
        acc.assign (kAcc, 0.0f);
        tS = 0; started = false;
        lastTarget = -1;
    }
    void reset() { std::fill (acc.begin(), acc.end(), 0.0f); started = false; }

    // formant factor: >1 = formants up (smaller head), <1 = down
    float formant = 1.0f;
    float gain = 1.0f;
    bool  shiftUnvoiced = false;     // MIDI/robot voices keep a pitched buzz even on noise
    float vibratoCents = 0;          // humanize
    PitchMap* map = nullptr;

    // render one output sample (call once per input sample, after analyzer.push)
    // t = synthesis time (input-sample index minus latency) of this output sample
    inline float tick (int64_t t)
    {
        if (t < 0) return 0.0f;
        if (! started || tS + 4.0 * halfLenOut < (double) t) { tS = (double) t; started = true; }
        int guard = 0;
        while (tS - halfLenOut <= (double) t + 1.0 && guard++ < 8)
            emitGrain();
        const size_t idx = (size_t) (t & (kAcc - 1));
        const float y = acc[idx];
        acc[idx] = 0.0f;
        return y * gain;
    }

    float lastRatio = 1.0f;
    float lastTarget = -1;

private:
    void emitGrain()
    {
        const float sr = an->sampleRate();
        const float f = clampf (formant, 0.6f, 1.7f);
        auto m = an->nearest (tS, f);
        const float P = m.period;
        float ratio = 1.0f;
        const float dt = lastHop / sr;
        if (m.voiced && map != nullptr)
        {
            const float srcHz = sr / P;
            const float srcMidi = hzToMidi (srcHz);
            float tgt = map->target (srcMidi, dt);
            tgt += vibratoCents * 0.01f;
            ratio = std::pow (2.0f, (tgt - srcMidi) / 12.0f);
            lastTarget = tgt;
        }
        else if (! m.voiced && map != nullptr && shiftUnvoiced)
        {
            float tgt = map->target (60.0f, dt);
            const float tHz = midiToHz (tgt);
            // pretend a period that gives the requested pitch
            ratio = (sr / P) > 0 ? (tHz * P / sr) : 1.0f;
            lastTarget = tgt;
        }
        ratio = clampf (ratio, 0.25f, 4.0f);
        lastRatio = ratio;

        const float hop = P / ratio;
        const float energyComp = 1.0f / std::sqrt (ratio);
        const int half = (int) std::round (P);       // grain half length (output samples)
        // when lowering formants we read a longer span; when raising, a shorter one
        const int64_t centre = (int64_t) std::llround (tS);
        const float norm = 1.0f / (float) half;
        for (int k = -half; k <= half; ++k)
        {
            const float wv = 0.5f + 0.5f * std::cos (kPi * (float) k * norm);
            const double src = (double) m.pos + (double) k * f;
            acc[(size_t) ((centre + k) & (kAcc - 1))] += wv * energyComp * an->sample (src);
        }
        halfLenOut = (float) half;
        lastHop = hop;
        tS += hop;
    }

    PsolaAnalyzer* an = nullptr;
    std::vector<float> acc;
    double tS = 0;
    bool started = false;
    float halfLenOut = 200, lastHop = 200;
};

// --------------------------------------------------------------------------------
// Scale snapping helper shared by AT-Tune, harmony and synth quantizers
struct ScaleSet
{
    bool pc[12] = { true, true, true, true, true, true, true, true, true, true, true, true };
    void set (int key, const std::vector<int>& intervals)
    {
        for (auto& b : pc) b = false;
        for (int i : intervals) pc[(key + i) % 12] = true;
    }
    void setPcs (const bool* p) { for (int i = 0; i < 12; ++i) pc[i] = p[i]; }
    float snap (float midi) const
    {
        const int base = (int) std::floor (midi);
        float best = midi; float bd = 1e9f;
        for (int d = -6; d <= 7; ++d)
        {
            const int c = base + d;
            if (! pc[((c % 12) + 12) % 12]) continue;
            const float dist = std::abs ((float) c - midi);
            if (dist < bd) { bd = dist; best = (float) c; }
        }
        return best;
    }
    // move `steps` scale degrees from a (scale) note
    int stepFrom (int note, int steps) const
    {
        int c = note; int s = steps;
        int guard = 0;
        while (s != 0 && guard++ < 200)
        {
            c += s > 0 ? 1 : -1;
            if (pc[((c % 12) + 12) % 12]) s += s > 0 ? -1 : 1;
        }
        return c;
    }
};
} // namespace provoc::dsp
