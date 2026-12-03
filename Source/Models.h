// ProVoc - model registry.
// Every effect module (as in the Hotone VOCLAS manual / effect list, firmware 1.0.3)
// has a list of algorithms ("models"). Each model exposes up to kNumSlots parameters.
// Slot values are stored normalised (0..1) in the APVTS; this file maps them to real units.
#pragma once
#include <juce_core/juce_core.h>
#include <vector>
#include <cmath>

namespace provoc
{
constexpr int kNumSlots = 20;

enum class Unit { None, Percent, dB, Hz, ms, Semi, Cents, Ratio, Bpm };

struct ParamDef
{
    juce::String name;
    float min = 0, max = 100, def = 50;
    Unit unit = Unit::Percent;
    bool log = false;
    juce::StringArray choices;   // non-empty => discrete
    bool toggle = false;

    bool isDiscrete() const { return toggle || choices.size() > 0; }
    int numSteps() const { return toggle ? 2 : choices.size(); }

    float toReal (float n) const
    {
        n = juce::jlimit (0.0f, 1.0f, n);
        if (toggle) return n >= 0.5f ? 1.0f : 0.0f;
        if (choices.size() > 0) return (float) juce::jlimit (0, choices.size() - 1, (int) std::floor (n * choices.size()));
        if (log) return min * std::pow (max / min, n);
        return min + (max - min) * n;
    }
    float toNorm (float v) const
    {
        if (toggle) return v >= 0.5f ? 1.0f : 0.0f;
        if (choices.size() > 0) return ((float) juce::jlimit (0, choices.size() - 1, (int) v) + 0.5f) / (float) choices.size();
        if (log) return (float) (std::log (v / min) / std::log (max / min));
        return (v - min) / (max - min);
    }
    juce::String text (float n) const
    {
        const float v = toReal (n);
        if (toggle) return v > 0.5f ? "ON" : "OFF";
        if (choices.size() > 0) return choices[(int) v];
        switch (unit)
        {
            case Unit::Percent: return juce::String (juce::roundToInt (v)) + "%";
            case Unit::dB:      return (v > 0 ? "+" : "") + juce::String (v, 1) + " dB";
            case Unit::Hz:      return v >= 1000 ? juce::String (v / 1000.0f, 2) + " kHz" : juce::String (v, v < 10 ? 2 : 0) + " Hz";
            case Unit::ms:      return v >= 1000 ? juce::String (v / 1000.0f, 2) + " s" : juce::String (v, v < 10 ? 1 : 0) + " ms";
            case Unit::Semi:    return (v > 0 ? "+" : "") + juce::String (juce::roundToInt (v)) + " st";
            case Unit::Cents:   return juce::String (juce::roundToInt (v)) + " ct";
            case Unit::Ratio:   return juce::String (v, 1) + ":1";
            case Unit::Bpm:     return juce::String (juce::roundToInt (v)) + " BPM";
            default:            return juce::String (juce::roundToInt (v));
        }
    }
};

struct ModelDef
{
    juce::String name;
    juce::String blurb;
    std::vector<ParamDef> params;
    int indexOf (const juce::String& n) const
    {
        for (int i = 0; i < (int) params.size(); ++i) if (params[(size_t) i].name == n) return i;
        return -1;
    }
};

// ---- parameter builders -------------------------------------------------------
inline ParamDef pct (juce::String n, float d = 50) { ParamDef p; p.name = n; p.min = 0; p.max = 100; p.def = d; p.unit = Unit::Percent; return p; }
inline ParamDef bip (juce::String n, float d = 0)  { ParamDef p; p.name = n; p.min = -100; p.max = 100; p.def = d; p.unit = Unit::Percent; return p; }
inline ParamDef db  (juce::String n, float lo, float hi, float d) { ParamDef p; p.name = n; p.min = lo; p.max = hi; p.def = d; p.unit = Unit::dB; return p; }
inline ParamDef hz  (juce::String n, float lo, float hi, float d) { ParamDef p; p.name = n; p.min = lo; p.max = hi; p.def = d; p.unit = Unit::Hz; p.log = true; return p; }
inline ParamDef ms  (juce::String n, float lo, float hi, float d, bool lg = true) { ParamDef p; p.name = n; p.min = lo; p.max = hi; p.def = d; p.unit = Unit::ms; p.log = lg; return p; }
inline ParamDef semi(juce::String n, float lo, float hi, float d) { ParamDef p; p.name = n; p.min = lo; p.max = hi; p.def = d; p.unit = Unit::Semi; return p; }
inline ParamDef num (juce::String n, float lo, float hi, float d) { ParamDef p; p.name = n; p.min = lo; p.max = hi; p.def = d; p.unit = Unit::None; return p; }
inline ParamDef rat (juce::String n, float lo, float hi, float d) { ParamDef p; p.name = n; p.min = lo; p.max = hi; p.def = d; p.unit = Unit::Ratio; p.log = true; return p; }
inline ParamDef sw  (juce::String n, bool d = false) { ParamDef p; p.name = n; p.toggle = true; p.min = 0; p.max = 1; p.def = d ? 1.0f : 0.0f; return p; }
inline ParamDef ch  (juce::String n, juce::StringArray c, int d = 0) { ParamDef p; p.name = n; p.choices = c; p.min = 0; p.max = (float) c.size() - 1; p.def = (float) d; return p; }
inline ParamDef rateHz (juce::String n = "Rate", float d = 1.0f) { return hz (n, 0.05f, 12.0f, d); }

inline juce::StringArray syncChoices() { return { "OFF", "1/1", "1/2", "1/2.", "1/4", "1/4.", "1/4T", "1/8", "1/8.", "1/8T", "1/16", "1/16T", "1/32" }; }
// beats per sync division (index into syncChoices, 0 = off)
inline double syncBeats (int idx)
{
    static const double b[] = { 0, 4.0, 2.0, 3.0, 1.0, 1.5, 2.0 / 3.0, 0.5, 0.75, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
    return b[juce::jlimit (0, 12, idx)];
}
inline ParamDef syncP (juce::String n = "Sync") { return ch (n, syncChoices(), 0); }
inline juce::StringArray noteNames() { return { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; }

// ---- modules --------------------------------------------------------------------
enum ModuleId { M_EQ = 0, M_COMP, M_MORPH, M_HARMONY, M_BOOST, M_DOUBLE, M_FX, M_DELAY, M_RVB, M_INST, M_IFX, kNumModules };
constexpr int kNumVocalModules = 9;

inline const char* moduleKey (int m)
{
    static const char* k[] = { "eq", "comp", "morph", "harm", "boost", "double", "fx", "delay", "rvb", "inst", "ifx" };
    return k[m];
}
inline const char* moduleLabel (int m)
{
    static const char* k[] = { "EQ", "COMP", "MORPH", "HARMONY", "BOOST", "DOUBLE", "FX", "DELAY", "RVB BUS", "INST", "INST FX" };
    return k[m];
}

// ----------------------------------------------------------------------------------
inline std::vector<ModelDef> makeEQ()
{
    std::vector<ModelDef> v;
    { ModelDef m { "Para EQ", "4-band parametric with low/high shelves", {} };
      const float f[] = { 200, 800, 2500, 7000 };
      for (int b = 0; b < 4; ++b)
      {
          m.params.push_back (hz ("Band " + juce::String (b + 1), 30, 18000, f[b]));
          m.params.push_back (num ("Q " + juce::String (b + 1), 0.3f, 10.0f, 1.0f));
          m.params.push_back (db ("Gain " + juce::String (b + 1), -12, 12, 0));
      }
      m.params.push_back (hz ("Lo Fc", 30, 600, 100));  m.params.push_back (db ("Lo Gain", -12, 12, 0));
      m.params.push_back (hz ("Hi Fc", 1500, 16000, 8000)); m.params.push_back (db ("Hi Gain", -12, 12, 0));
      v.push_back (m); }
    { ModelDef m { "Graphic EQ", "10-band graphic equaliser", {} };
      const char* n[] = { "31Hz", "63Hz", "125Hz", "250Hz", "500Hz", "1kHz", "2kHz", "4kHz", "8kHz", "16kHz" };
      for (auto* s : n) m.params.push_back (db (s, -12, 12, 0));
      m.params.push_back (db ("Volume", -12, 12, 0));
      v.push_back (m); }
    return v;
}

inline std::vector<ModelDef> makeComp()
{
    return {
        { "Basic Compressor", "Clean all-round vocal compressor",
          { db ("Threshold", -60, 0, -20), rat ("Ratio", 1, 20, 4), db ("Output", -12, 24, 3), ms ("Attack", 0.1f, 100, 8), ms ("Release", 10, 1500, 150) } },
        { "Comprosso", "One-knob sustainer",
          { pct ("Sustain", 50), db ("Output", -12, 12, 0) } },
        { "Squeezer", "Coloured compressor with tone and blend",
          { db ("Threshold", -60, 0, -24), rat ("Ratio", 1, 20, 6), db ("Output", -12, 24, 4), ms ("Attack", 0.1f, 100, 5), ms ("Release", 10, 1500, 120), pct ("Tone", 50), pct ("Blend", 100) } },
        { "76 Comp", "FET-style fast compressor (1176 inspired)",
          { db ("PreGain", 0, 40, 18), db ("PostGain", -24, 12, -6), pct ("Attack", 60), pct ("Release", 50), ch ("Ratio", { "4:1", "8:1", "12:1", "20:1", "ALL" }, 0) } },
        { "2A Comp", "Opto-style leveling amp (LA-2A inspired)",
          { db ("PostGain", -12, 24, 4), pct ("Threshold", 45) } },
    };
}

inline juce::StringArray carrierChoices() { return { "INST", "Internal", "MIDI" }; }

inline std::vector<ModelDef> makeMorph()
{
    return {
        { "AT-Tune", "Pitch correction - Scale / Shift / Fix Note",
          { ch ("Mode", { "Scale", "Shift", "Fix Note" }, 0), ParamDef { "Freedom", 0, 100, 10, Unit::Cents }, pct ("Speed", 25), bip ("Formant", 0),
            semi ("Shift", -12, 12, 0), ch ("Note", noteNames(), 0), num ("Octave", 1, 6, 3), pct ("Mix", 100) } },
        { "MIDI Vocal", "Voice plays the notes you send via MIDI",
          { pct ("Mix", 100), sw ("Monophony", false), sw ("Latch", false), pct ("Speed", 20), pct ("Width", 50), bip ("Formant", 0), db ("Low", -12, 12, 0), db ("High", -12, 12, 0) } },
        { "Vocoder", "Classic channel vocoder (carrier: INST input)",
          { pct ("Mix", 100), db ("Level", -24, 12, 0), pct ("Color", 50), ch ("Mode", { "Classic", "Vintage", "Bright", "Choir" }, 0), ch ("Carrier", carrierChoices(), 0) } },
        { "Talkbox", "Mouth-filtered instrument (LPC talkbox)",
          { pct ("Mix", 100), db ("Level", -24, 12, 0), pct ("Tone", 50), pct ("Clarity", 60), ch ("Carrier", carrierChoices(), 0) } },
        { "Vocal Synth", "Voice-to-synth with filter and envelope follow",
          { ch ("Osc", { "Saw", "Square", "Pulse", "Triangle", "Sine", "SuperSaw" }, 0), num ("Octave", -2, 2, 0), sw ("Quantize", true), ParamDef { "Freedom", 0, 100, 0, Unit::Cents },
            pct ("Speed", 30), hz ("FC", 100, 12000, 2000), pct ("Q", 30), pct ("FC Follow", 50), ms ("FC Release", 10, 1000, 150), pct ("Amp Follow", 100), ms ("Amp Release", 10, 1000, 80), pct ("Mix", 100) } },
        { "Sample Synth", "Voice-to-instrument",
          { ch ("Type", { "Strings", "Brass", "Flute", "Organ", "Choir", "E.Piano", "Bass", "Bell" }, 0), num ("Octave", -2, 2, 0), sw ("Quantize", true), sw ("Retrig", true),
            ParamDef { "Freedom", 0, 100, 0, Unit::Cents }, pct ("Speed", 30), pct ("Mix", 100) } },
        { "Khoomei", "Throat-singing overtones and growl",
          { sw ("Growl", true), sw ("Follow", true), pct ("Overtone Level", 60), num ("Overtone Pitch", 4, 16, 8), pct ("Mix", 100) } },
        { "Robot", "Monotone robot voice",
          { ch ("Note", noteNames(), 0), num ("Octave", 1, 5, 3), sw ("Follow Key", false), pct ("Metal", 40), pct ("Mix", 100) } },
        { "Monster", "Deep monster voice",
          { semi ("Pitch", -24, 0, -9), bip ("Formant", -50), pct ("Growl", 40), pct ("Mix", 100) } },
    };
}

inline std::vector<ModelDef> makeBoost()
{
    return {
        { "Satisfaction", "Tape-style saturation", { pct ("Saturation", 40), pct ("Mix", 100), db ("Output", -12, 12, 0), hz ("High Cut", 2000, 20000, 12000) } },
        { "Forest Boost", "Clean level boost", { db ("Gain", 0, 30, 6) } },
        { "Beefy Boost", "Fat boost with tone", { pct ("Gain", 40), db ("Volume", -12, 12, 0), db ("Bass", -12, 12, 3), db ("Treble", -12, 12, 0) } },
        { "Grand Driver", "Amp-like overdrive", { pct ("Gain", 50), db ("Volume", -12, 12, 0), db ("Bass", -12, 12, 0), db ("Middle", -12, 12, 2), db ("Treble", -12, 12, 0) } },
        { "Super Drive", "Classic overdrive", { pct ("Gain", 50), pct ("Tone", 50), db ("Volume", -12, 12, 0) } },
        { "Bend Fuzz", "Vintage fuzz", { pct ("Fuzz", 60), db ("Volume", -12, 12, -4) } },
        { "Plustortion", "Hard distortion", { pct ("Gain", 55), db ("Volume", -12, 12, -4) } },
    };
}

inline std::vector<ModelDef> makeDouble()
{
    return {
        { "Stereolizer", "Haas-style stereo widener", { pct ("Width", 60), sw ("Phase Reverse", false), pct ("Level L", 80), pct ("Level R", 80), db ("Output", -12, 12, 0) } },
        { "Modern Stereolizer", "Band-limited modern widener", { pct ("Width", 60), pct ("Depth", 50), hz ("Low Cut", 20, 1000, 150), hz ("High Cut", 2000, 20000, 12000), db ("Output", -12, 12, 0) } },
        { "Aozora Chorus", "Lush doubling chorus", { pct ("Depth", 50), rateHz ("Rate", 0.6f), pct ("Tone", 60), syncP() } },
        { "REEL", "Tape double-track", { pct ("Depth", 50), pct ("Flutter", 30), pct ("Width", 70) } },
        { "80s Detune", "Pitch-detune doubler", { ch ("Detune", { "Light", "Medium", "Heavy", "Extreme" }, 1) } },
    };
}

inline std::vector<ModelDef> makeFX()
{
    return {
        { "Liquid", "Four-mode chorus", { ch ("Mode", { "I", "II", "III", "IV" }, 0) } },
        { "3D Chorus", "Three-voice spatial chorus", { pct ("Mix", 50), rateHz ("Rate", 0.8f), pct ("Filter", 60), pct ("Depth L", 50), pct ("Depth C", 30), pct ("Depth R", 50), syncP() } },
        { "Pulser", "Pitch vibrato", { pct ("Depth", 40), rateHz ("Rate", 5.0f), syncP() } },
        { "Grand Vibrato", "Deep vintage vibrato", { pct ("Depth", 50), rateHz ("Rate", 4.0f), db ("Output", -12, 12, 0), syncP() } },
        { "Flanger", "Jet flanger", { pct ("Depth", 60), rateHz ("Rate", 0.3f), ms ("Pre Delay", 0.1f, 10, 1.5f), bip ("Feedback", 50), syncP() } },
        { "90 Phaser", "Script-style 4-stage phaser", { rateHz ("Rate", 0.6f), syncP() } },
        { "Custom Trem", "Tremolo with shapes", { pct ("Depth", 60), rateHz ("Rate", 4.0f), db ("Volume", -12, 12, 0), pct ("Color", 50),
                                                    ch ("Shape", { "Sine", "Triangle", "Square", "Sawtooth" }, 0), bip ("Bias", 0), syncP() } },
        { "Rotary", "Leslie-style rotating speaker", { pct ("Mix", 100), rateHz ("Bass Speed", 0.8f), pct ("B. Intensity", 60), rateHz ("Horn Speed", 6.0f), pct ("H. Intensity", 70),
                                                         bip ("Balance", 0), bip ("Pan", 0), pct ("Tone", 50), syncP ("Bass Sync"), syncP ("Horn Sync") } },
        { "Minivibe", "Uni-vibe style throb", { pct ("Depth", 60), rateHz ("Rate", 2.0f), syncP() } },
        { "Helicopter", "Choppy hard tremolo", { pct ("Depth", 90), rateHz ("Rate", 8.0f), syncP() } },
        { "Vocal Wah", "Envelope wah driven by the voice", { pct ("Sense", 60), pct ("Range", 60), pct ("Q", 60), db ("Level", -12, 12, 0) } },
        { "Path Filter 4", "4-step filter sequencer", { pct ("Step 1", 20), pct ("Step 2", 60), pct ("Step 3", 40), pct ("Step 4", 90), rateHz ("Rate", 4.0f), syncP() } },
        { "Path Filter 8", "8-step filter sequencer", { pct ("Step 1", 10), pct ("Step 2", 70), pct ("Step 3", 30), pct ("Step 4", 90), pct ("Step 5", 50), pct ("Step 6", 20), pct ("Step 7", 80), pct ("Step 8", 40), rateHz ("Rate", 4.0f), syncP() } },
        { "Pattern Filter", "Pattern-driven filter", { ch ("Step", { "4", "8", "16" }, 1), ch ("Pattern", { "1", "2", "3", "4", "5", "6", "7", "8" }, 0), rateHz ("Rate", 4.0f), pct ("Shape", 40), pct ("Reso", 50), db ("Level", -12, 12, 0), syncP() } },
        { "LFO Filter", "LFO-swept multimode filter", { ch ("Wave Shape", { "Sine", "Triangle", "Square", "Saw Up", "Saw Down", "S&H" }, 0), num ("Phase", 0, 180, 90), rateHz ("Rate", 1.0f),
                                                        ch ("Mode", { "Low-Pass", "Band-Pass", "High-Pass" }, 0), pct ("Range", 60), hz ("Freq", 100, 8000, 800), pct ("Q", 40), pct ("Dry Level", 0), db ("Level", -12, 12, 0), syncP() } },
        { "Telephone", "Old telephone line", { pct ("Noise", 20), pct ("Shake", 20) } },
        { "Bit Krusher", "Bit and sample-rate crusher", { pct ("Mix", 100), pct ("Krush", 40), num ("Bit", 2, 16, 8), hz ("Hi Cut", 1000, 20000, 12000), hz ("Lo Cut", 20, 1000, 40) } },
        { "Mic Lab", "Vintage microphone simulator", { ch ("Mic Type", { "Ribbon 44", "Tube 47", "Dynamic 57", "Condenser 87", "Carbon Phone", "Bullet" }, 0), db ("Gain", -12, 12, 0) } },
    };
}

inline std::vector<ParamDef> delayCommon (bool withSpread = false, bool withMod = false, bool withTone = true)
{
    std::vector<ParamDef> p { pct ("Mix", 35), ms ("Time", 1, 2000, 380), pct ("Feedback", 35), db ("Level", -12, 12, 0), syncP(), sw ("Trail", true) };
    if (withSpread) p.push_back (pct ("Spread", 50));
    if (withMod)    p.push_back (pct ("Mod", 20));
    if (withTone)   p.push_back (pct ("Tone", 55));
    return p;
}
inline std::vector<ParamDef> plus (std::vector<ParamDef> a, std::vector<ParamDef> b) { a.insert (a.end(), b.begin(), b.end()); return a; }

inline std::vector<ModelDef> makeDelay()
{
    return {
        { "Pure Delay", "Clean digital delay", plus (delayCommon (true, false, true), { ParamDef { "Time R%", 25, 200, 100, Unit::Percent } }) },
        { "Analog Delay", "Warm bucket-brigade echo", delayCommon (false, true, true) },
        { "Tape Delay S", "Single-head tape echo", plus (delayCommon(), { pct ("Wow & Flutter", 30), ch ("Age", { "Past", "Present", "Future" }, 1), pct ("Scrape", 20), pct ("Drive", 30) }) },
        { "Tape Delay M", "Multi-head tape echo", plus (delayCommon(), { pct ("Wow & Flutter", 30), ch ("Age", { "Past", "Present", "Future" }, 1), pct ("Scrape", 20), pct ("Drive", 30) }) },
        { "Ping-Pong", "Left-right bouncing delay", delayCommon (true, false, true) },
        { "BBD Delay S", "Stereo BBD delay", delayCommon (true, true, true) },
        { "Multitap Echo", "Rhythmic multi-tap patterns", plus (delayCommon (false, true, true), { ch ("Mode", { "1", "2", "3", "4", "5", "6", "7", "8" }, 0), db ("Gain", -12, 12, 0) }) },
        { "Tremolo Delay", "Delay with tremolo repeats", { pct ("Mix", 35), ms ("Time", 1, 2000, 380), pct ("Feedback", 35), db ("Level", -12, 12, 0), sw ("Trail", true),
                                                           rateHz ("Trem Rate", 5.0f), pct ("Trem Depth", 60), syncP ("Time Sync"), syncP ("Rate Sync"), pct ("Tone", 55) } },
        { "Ambience 1", "Diffuse ambient echo", delayCommon (false, true, true) },
        { "Ambience 2", "Dark wide ambience", delayCommon (false, true, true) },
        { "Infidelay 1", "4-tap programmable delay", { pct ("Mix", 35), pct ("Feedback", 30), db ("Output", -12, 12, 0), pct ("Mod", 10), pct ("Tone", 55),
                                                       ms ("Time 1", 1, 2000, 125), ms ("Time 2", 1, 2000, 250), ms ("Time 3", 1, 2000, 375), ms ("Time 4", 1, 2000, 500),
                                                       pct ("Level 1", 80), pct ("Level 2", 65), pct ("Level 3", 50), pct ("Level 4", 40),
                                                       bip ("Pan 1", -60), bip ("Pan 2", 60), bip ("Pan 3", -30), bip ("Pan 4", 30), syncP ("Time Sync"), sw ("Trail", true) } },
        { "Infidelay 2", "4-tap programmable delay (cross-feed)", { pct ("Mix", 35), pct ("Feedback", 30), db ("Output", -12, 12, 0), pct ("Mod", 20), pct ("Tone", 45),
                                                       ms ("Time 1", 1, 2000, 190), ms ("Time 2", 1, 2000, 330), ms ("Time 3", 1, 2000, 470), ms ("Time 4", 1, 2000, 610),
                                                       pct ("Level 1", 80), pct ("Level 2", 65), pct ("Level 3", 50), pct ("Level 4", 40),
                                                       bip ("Pan 1", -80), bip ("Pan 2", 80), bip ("Pan 3", -40), bip ("Pan 4", 40), syncP ("Time Sync"), sw ("Trail", true) } },
        { "Lo-Fi Delay", "Crushed digital delay", plus (delayCommon(), { pct ("Downsampling", 40), pct ("Bit Reduction", 40) }) },
        { "Sweep Delay", "Filter-swept delay", { pct ("Mix", 35), ms ("Time", 1, 2000, 380), pct ("Feedback", 40), db ("Level", -12, 12, 0), sw ("Trail", true),
                                                 rateHz ("Sweep Rate", 0.5f), pct ("Sweep Depth", 60), syncP ("Time Sync"), syncP ("Rate Sync") } },
        { "2290 Ducker", "Studio delay that ducks under the voice", plus (delayCommon (false, false, false), { pct ("Attenuate", 60), pct ("Sens", 50), ms ("Release", 20, 2000, 300),
                                                 ch ("Phase Reverse", { "OFF", "L", "R", "L+R" }, 0), hz ("Low Cut", 20, 1000, 80), hz ("High Cut", 1000, 20000, 9000) }) },
        { "Glitch Delay", "Captures and stutters fragments", plus (delayCommon (false, false, false), { pct ("Latch", 50), pct ("Cut", 50) }) },
        { "Icy Delay", "Sliced, pitch-shifted crystalline repeats", plus (delayCommon (false, true, true), { ch ("Pitch", { "-12", "-7", "-5", "0", "+5", "+7", "+12" }, 6),
                                                 ch ("Slice", { "1/4", "1/8", "1/16", "1/32" }, 1), ch ("Direction", { "Forward", "Reverse" }, 0), pct ("Blend", 50), pct ("Smooth", 50) }) },
        { "Ring Delay", "Ring-modulated repeats", plus (delayCommon(), { hz ("Ring Freq", 20, 2000, 300), pct ("Ring Mix", 50) }) },
        { "Stutter", "Rhythmic stutter / gate / tape stop", { sw ("Stut", true), sw ("Gate", false), sw ("Stop", false), syncP ("StutRate"), syncP ("GateRate"), sw ("Triplet", false),
                                                          pct ("GateDuty", 50), ms ("StopTime", 50, 2000, 500), pct ("Mix", 100) } },
    };
}

inline std::vector<ParamDef> reverbCommon()
{
    return { pct ("Level", 35), ms ("Decay", 100, 12000, 1800), ms ("Pre Delay", 0, 300, 20, false), hz ("Low Pass", 1000, 20000, 9000), hz ("Hi Pass", 20, 1000, 120),
             pct ("Mod Depth", 20), rateHz ("Mod Rate", 0.6f), sw ("Trail", true), pct ("Low Damp", 20), pct ("Hi Damp", 40) };
}

inline std::vector<ModelDef> makeReverb()
{
    return {
        { "Room", "Small live room", reverbCommon() },
        { "Studio", "Tight vocal booth / studio", reverbCommon() },
        { "Hall", "Concert hall", reverbCommon() },
        { "Plate", "Bright vocal plate", reverbCommon() },
        { "Spring", "Drippy spring tank", reverbCommon() },
        { "Church", "Large stone church", reverbCommon() },
        { "Shimmer", "Octave-up shimmering tail", plus (reverbCommon(), { pct ("Shimmer", 50), ch ("Pitch", { "+12", "+7", "+5", "-12" }, 0) }) },
        { "Velvet Verb", "Smooth velvet-noise reverb", plus (reverbCommon(), { pct ("Early Ref", 50), pct ("Late Ref", 70) }) },
        { "Swell", "Slow-attack ambient bloom", plus (reverbCommon(), { ms ("Swell", 10, 2000, 400) }) },
    };
}

inline std::vector<ModelDef> makeInst()
{
    auto amp = [] (float g) { return std::vector<ParamDef> { pct ("Gain", g), db ("Bass", -12, 12, 0), db ("Middle", -12, 12, 0), db ("Treble", -12, 12, 0),
                                                              db ("Presence", -12, 12, 0), db ("Volume", -24, 12, 0), sw ("Cab", true) }; };
    return {
        { "Acoustic Refiner", "Piezo-to-mic acoustic enhancer", { pct ("Body", 50), pct ("Top", 50), pct ("Bottom", 50), pct ("Comp", 40), db ("Level", -12, 12, 0) } },
        { "Clean Amp", "Sparkling American clean", amp (25) },
        { "Crunch Amp", "British crunch", amp (55) },
        { "Overdrive Amp", "Hot overdrive channel", amp (70) },
        { "Hi-Gain Amp", "Modern high gain", amp (85) },
        { "Bass Amp", "Tube bass amp", amp (35) },
        { "Keys / Line", "Clean line DI with tone", { db ("Bass", -12, 12, 0), db ("Middle", -12, 12, 0), db ("Treble", -12, 12, 0), db ("Volume", -24, 12, 0) } },
    };
}

inline const std::vector<ModelDef>& models (int module)
{
    static const std::vector<ModelDef> all[kNumModules] = { makeEQ(), makeComp(), makeMorph(), {}, makeBoost(), makeDouble(), makeFX(), makeDelay(), makeReverb(), makeInst(), makeFX() };
    return all[module];
}

// ---- harmony ---------------------------------------------------------------------
inline juce::StringArray harmonyModeChoices() { return { "Scale", "Shift", "Fixed" }; }
// diatonic intervals (scale steps) - label table
inline juce::StringArray harmonyIntervalChoices()
{
    return { "-Oct", "-7th", "-6th", "-5th", "-4th", "-3rd", "-2nd", "Unison", "+2nd", "+3rd", "+4th", "+5th", "+6th", "+7th", "+Oct", "+9th", "+10th" };
}
inline int harmonyIntervalSteps (int idx) { static const int s[] = { -7, -6, -5, -4, -3, -2, -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 }; return s[juce::jlimit (0, 16, idx)]; }

struct HarmonyPreset { const char* name; int voices; int mode[3]; int interval[3]; int shift[3]; float pan[3]; float level[3]; };
inline const std::vector<HarmonyPreset>& harmonyPresets()
{
    // interval index: 7 = unison, 9 = +3rd, 11 = +5th, 14 = +Oct, 5 = -3rd, 3 = -5th, 0 = -Oct
    static const std::vector<HarmonyPreset> p {
        { "3rd Above",          1, { 0, 0, 0 }, { 9, 0, 0 },  { 0, 0, 0 }, { 0.3f, 0, 0 },   { 0.8f, 0, 0 } },
        { "3rd Below",          1, { 0, 0, 0 }, { 5, 0, 0 },  { 0, 0, 0 }, { -0.3f, 0, 0 },  { 0.8f, 0, 0 } },
        { "5th Above",          1, { 0, 0, 0 }, { 11, 0, 0 }, { 0, 0, 0 }, { 0.3f, 0, 0 },   { 0.75f, 0, 0 } },
        { "3rd + 5th Above",    2, { 0, 0, 0 }, { 9, 11, 0 }, { 0, 0, 0 }, { -0.4f, 0.4f, 0 }, { 0.8f, 0.7f, 0 } },
        { "3rd Above + Below",  2, { 0, 0, 0 }, { 9, 5, 0 },  { 0, 0, 0 }, { -0.4f, 0.4f, 0 }, { 0.8f, 0.8f, 0 } },
        { "Triad Stack",        3, { 0, 0, 0 }, { 9, 11, 14 }, { 0, 0, 0 }, { -0.5f, 0.5f, 0 }, { 0.75f, 0.7f, 0.55f } },
        { "Low Triad",          3, { 0, 0, 0 }, { 5, 3, 0 },  { 0, 0, 0 }, { -0.5f, 0.5f, 0 }, { 0.75f, 0.7f, 0.5f } },
        { "Octaves",            2, { 1, 1, 0 }, { 7, 7, 0 },  { 12, -12, 0 }, { -0.3f, 0.3f, 0 }, { 0.7f, 0.7f, 0 } },
        { "Octave Up",          1, { 1, 0, 0 }, { 7, 0, 0 },  { 12, 0, 0 }, { 0, 0, 0 },     { 0.7f, 0, 0 } },
        { "Octave Down",        1, { 1, 0, 0 }, { 7, 0, 0 },  { -12, 0, 0 }, { 0, 0, 0 },    { 0.7f, 0, 0 } },
        { "Unison Choir",       3, { 1, 1, 1 }, { 7, 7, 7 },  { 0, 0, 0 }, { -0.7f, 0.7f, 0 }, { 0.6f, 0.6f, 0.5f } },
        { "Gospel Wide",        3, { 0, 0, 0 }, { 5, 9, 11 }, { 0, 0, 0 }, { -0.7f, 0.7f, 0.1f }, { 0.7f, 0.75f, 0.6f } },
        { "4th + Oct",          2, { 0, 0, 0 }, { 10, 14, 0 }, { 0, 0, 0 }, { -0.4f, 0.4f, 0 }, { 0.75f, 0.6f, 0 } },
        { "Power 5ths",         2, { 1, 1, 0 }, { 7, 7, 0 },  { 7, -5, 0 }, { -0.4f, 0.4f, 0 }, { 0.75f, 0.7f, 0 } },
        { "6th Above",          1, { 0, 0, 0 }, { 12, 0, 0 }, { 0, 0, 0 }, { 0.3f, 0, 0 },   { 0.75f, 0, 0 } },
        { "Full Choir",         3, { 0, 0, 0 }, { 0, 9, 14 }, { 0, 0, 0 }, { -0.8f, 0.8f, 0 }, { 0.65f, 0.75f, 0.55f } },
    };
    return p;
}

// ---- scales ----------------------------------------------------------------------
inline juce::StringArray scaleChoices() { return { "Major", "Minor", "Melodic Minor", "Pentatonic", "Blues", "Chromatic" }; }
inline juce::StringArray keyModeChoices() { return { "Scale", "Auto", "INST", "MIDI" }; }
inline std::vector<int> scaleIntervals (int scale)
{
    switch (scale)
    {
        case 0: return { 0, 2, 4, 5, 7, 9, 11 };
        case 1: return { 0, 2, 3, 5, 7, 8, 10 };
        case 2: return { 0, 2, 3, 5, 7, 9, 11 };
        case 3: return { 0, 2, 4, 7, 9 };
        case 4: return { 0, 3, 5, 6, 7, 10 };
        default: return { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 };
    }
}
} // namespace provoc
