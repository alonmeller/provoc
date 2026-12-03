#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "PresetManager.h"

namespace provoc
{
using APF = juce::AudioParameterFloat;
using APB = juce::AudioParameterBool;
using APC = juce::AudioParameterChoice;
using API = juce::AudioParameterInt;
using Range = juce::NormalisableRange<float>;

static Range logRange (float lo, float hi) { Range r (lo, hi); r.setSkewForCentre (std::sqrt (lo * hi)); return r; }

static ProVocProcessor* layoutOwner = nullptr;

static void addEq8 (juce::AudioProcessorValueTreeState::ParameterLayout& L, const char* prefix, const char* label, bool on)
{
    static const float freqs[8] = { 80, 150, 300, 800, 2500, 6000, 9000, 16000 };
    static const bool bandOn[8] = { true, false, false, false, false, false, false, false };
    L.add (std::make_unique<APB> (juce::ParameterID { juce::String (prefix) + "_on", 1 }, juce::String (label) + " On", on));
    L.add (std::make_unique<APF> (juce::ParameterID { juce::String (prefix) + "_vol", 1 }, juce::String (label) + " Volume", Range (-12, 12), 0.0f));
    for (int b = 0; b < 8; ++b)
    {
        const juce::String n = juce::String (label) + " " + dsp::EQ8::nameOf (b);
        L.add (std::make_unique<APB> (juce::ParameterID { ids::eq (prefix, b, "on"), 1 }, n + " On", bandOn[b] && juce::String (prefix) != "geq"));
        L.add (std::make_unique<APF> (juce::ParameterID { ids::eq (prefix, b, "freq"), 1 }, n + " Freq", logRange (20, 20000), freqs[b]));
        L.add (std::make_unique<APF> (juce::ParameterID { ids::eq (prefix, b, "q"), 1 }, n + " Q", logRange (0.2f, 10), 0.7f));
        L.add (std::make_unique<APF> (juce::ParameterID { ids::eq (prefix, b, "gain"), 1 }, n + " Gain", Range (-15, 15), 0.0f));
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout ProVocProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout L;
    auto* owner = layoutOwner;

    // ---- input section ----
    L.add (std::make_unique<APF> (juce::ParameterID { "inGain", 1 }, "Mic Gain", Range (-24, 36), 0.0f));
    L.add (std::make_unique<APB> (juce::ParameterID { "micBoost", 1 }, "Mic Boost +20dB", false));
    L.add (std::make_unique<APB> (juce::ParameterID { "gateOn", 1 }, "Mic Gate", false));
    L.add (std::make_unique<APF> (juce::ParameterID { "gateThresh", 1 }, "Mic Gate Threshold", Range (-90, -20), -60.0f));
    L.add (std::make_unique<APF> (juce::ParameterID { "gateHold", 1 }, "Mic Gate Hold", Range (0, 1000), 100.0f));
    L.add (std::make_unique<APF> (juce::ParameterID { "gateRel", 1 }, "Mic Gate Release", logRange (10, 2000), 200.0f));
    L.add (std::make_unique<APB> (juce::ParameterID { "afbOn", 1 }, "Mic Anti-FB", false));
    L.add (std::make_unique<APF> (juce::ParameterID { "afbSens", 1 }, "Mic Anti-FB Sensitivity", Range (0, 100), 50.0f));
    L.add (std::make_unique<APB> (juce::ParameterID { "deessOn", 1 }, "De-Esser", false));
    L.add (std::make_unique<APF> (juce::ParameterID { "deessAmt", 1 }, "De-Esser Amount", Range (0, 100), 40.0f));
    addEq8 (L, "vpeq", "Vocal Pre-EQ", false);

    L.add (std::make_unique<APF> (juce::ParameterID { "instGain", 1 }, "Inst Gain", Range (-24, 24), 0.0f));
    L.add (std::make_unique<APC> (juce::ParameterID { "instType", 1 }, "Inst Input Type", juce::StringArray { "E.Guitar", "A.Guitar", "Line" }, 0));
    L.add (std::make_unique<APB> (juce::ParameterID { "iGateOn", 1 }, "Inst Gate", false));
    L.add (std::make_unique<APF> (juce::ParameterID { "iGateThresh", 1 }, "Inst Gate Threshold", Range (-90, -20), -65.0f));
    L.add (std::make_unique<APF> (juce::ParameterID { "iGateHold", 1 }, "Inst Gate Hold", Range (0, 1000), 50.0f));
    L.add (std::make_unique<APF> (juce::ParameterID { "iGateRel", 1 }, "Inst Gate Release", logRange (10, 2000), 150.0f));
    L.add (std::make_unique<APB> (juce::ParameterID { "iAfbOn", 1 }, "Inst Anti-FB", false));
    L.add (std::make_unique<APF> (juce::ParameterID { "iAfbSens", 1 }, "Inst Anti-FB Sensitivity", Range (0, 100), 50.0f));
    addEq8 (L, "ieq", "Inst EQ", false);
    addEq8 (L, "geq", "Global EQ", false);

    // ---- effect modules ----
    for (int m = 0; m < kNumModules; ++m)
    {
        if (m == M_HARMONY) continue;
        const auto& ms = models (m);
        const juce::String lab = moduleLabel (m);
        const bool defOn = false;
        L.add (std::make_unique<APB> (juce::ParameterID { ids::mod (m, "on"), 1 }, lab + " On", defOn));
        L.add (std::make_unique<API> (juce::ParameterID { ids::mod (m, "model"), 1 }, lab + " Model", 0, (int) ms.size() - 1, 0,
                                      juce::AudioParameterIntAttributes().withStringFromValueFunction ([m] (int v, int) { return models (m)[(size_t) juce::jlimit (0, (int) models (m).size() - 1, v)].name; })));
        for (int s = 0; s < kNumSlots; ++s)
        {
            const auto& m0 = ms[0];
            const float def = s < (int) m0.params.size() ? m0.params[(size_t) s].toNorm (m0.params[(size_t) s].def) : 0.5f;
            auto attr = juce::AudioParameterFloatAttributes().withStringFromValueFunction ([owner, m, s] (float v, int)
            {
                if (owner == nullptr) return juce::String (v, 2);
                const int model = owner->getModel (m);
                const auto& md = models (m)[(size_t) model];
                if (s >= (int) md.params.size()) return juce::String ("-");
                return md.params[(size_t) s].text (v);
            });
            L.add (std::make_unique<APF> (juce::ParameterID { ids::slot (m, s), 1 }, lab + " P" + juce::String (s + 1), Range (0, 1), def, attr));
        }
    }

    // ---- harmony ----
    L.add (std::make_unique<APB> (juce::ParameterID { "harm_on", 1 }, "HARMONY On", false));
    juce::StringArray hpNames; for (auto& h : harmonyPresets()) hpNames.add (h.name);
    L.add (std::make_unique<APC> (juce::ParameterID { "harm_preset", 1 }, "Harmony Preset", hpNames, 0));
    L.add (std::make_unique<APF> (juce::ParameterID { "harm_mix", 1 }, "Harmony Mix", Range (0, 100), 50.0f));
    L.add (std::make_unique<APF> (juce::ParameterID { "harm_humanize", 1 }, "Harmony Humanize", Range (0, 100), 30.0f));
    for (int v = 0; v < 3; ++v)
    {
        const juce::String n = "Harmony " + juce::String (v + 1) + " ";
        L.add (std::make_unique<APB> (juce::ParameterID { ids::hv (v, "on"), 1 }, n + "On", v == 0));
        L.add (std::make_unique<APC> (juce::ParameterID { ids::hv (v, "mode"), 1 }, n + "Mode", harmonyModeChoices(), 0));
        L.add (std::make_unique<APC> (juce::ParameterID { ids::hv (v, "interval"), 1 }, n + "Interval", harmonyIntervalChoices(), v == 0 ? 9 : v == 1 ? 11 : 5));
        L.add (std::make_unique<APF> (juce::ParameterID { ids::hv (v, "shift"), 1 }, n + "Shift", Range (-24, 24, 1), 0.0f));
        L.add (std::make_unique<APC> (juce::ParameterID { ids::hv (v, "note"), 1 }, n + "Note", noteNames(), 0));
        L.add (std::make_unique<APF> (juce::ParameterID { ids::hv (v, "formant"), 1 }, n + "Formant", Range (-100, 100), 0.0f));
        L.add (std::make_unique<APF> (juce::ParameterID { ids::hv (v, "pan"), 1 }, n + "Pan", Range (-100, 100), v == 0 ? -35.0f : v == 1 ? 35.0f : 0.0f));
        L.add (std::make_unique<APF> (juce::ParameterID { ids::hv (v, "low"), 1 }, n + "Low", Range (-12, 12), 0.0f));
        L.add (std::make_unique<APF> (juce::ParameterID { ids::hv (v, "high"), 1 }, n + "High", Range (-12, 12), 0.0f));
        L.add (std::make_unique<APF> (juce::ParameterID { ids::hv (v, "level"), 1 }, n + "Level", Range (0, 100), 80.0f));
    }

    // ---- mixer ----
    L.add (std::make_unique<APF> (juce::ParameterID { "mix_vocal", 1 }, "Mixer Vocal", Range (-40, 10), 0.0f));
    L.add (std::make_unique<APF> (juce::ParameterID { "mix_inst", 1 }, "Mixer Inst", Range (-40, 10), 0.0f));
    L.add (std::make_unique<APF> (juce::ParameterID { "mix_vrvb", 1 }, "Mixer Vocal RVB", Range (0, 100), 100.0f));
    L.add (std::make_unique<APF> (juce::ParameterID { "mix_irvb", 1 }, "Mixer Inst RVB", Range (0, 100), 60.0f));
    L.add (std::make_unique<APF> (juce::ParameterID { "presetVol", 1 }, "Preset Volume", Range (-20, 6), 0.0f));

    // ---- key / tempo / control ----
    L.add (std::make_unique<APC> (juce::ParameterID { "keyMode", 1 }, "Key Mode", keyModeChoices(), 0));
    L.add (std::make_unique<APC> (juce::ParameterID { "key", 1 }, "Key", noteNames(), 0));
    L.add (std::make_unique<APC> (juce::ParameterID { "scale", 1 }, "Scale", scaleChoices(), 0));
    L.add (std::make_unique<APF> (juce::ParameterID { "tempo", 1 }, "Tempo", Range (40, 300, 1), 120.0f));
    L.add (std::make_unique<APB> (juce::ParameterID { "hostSync", 1 }, "Sync To Host Tempo", true));
    L.add (std::make_unique<APB> (juce::ParameterID { "snap", 1 }, "SNAP", false));
    L.add (std::make_unique<APC> (juce::ParameterID { "fsMode", 1 }, "Footswitch Mode", juce::StringArray { "Preset", "Control" }, 0));
    L.add (std::make_unique<APF> (juce::ParameterID { "exp", 1 }, "Expression Pedal", Range (0, 1), 0.0f));
    L.add (std::make_unique<APB> (juce::ParameterID { "tuner", 1 }, "Tuner / Talk", false));
    L.add (std::make_unique<APF> (juce::ParameterID { "tunerRef", 1 }, "Tuner Ref Pitch", Range (430, 450, 1), 440.0f));
    L.add (std::make_unique<APC> (juce::ParameterID { "tunerInstMode", 1 }, "Tuner Inst Mode", juce::StringArray { "Mute", "Effect" }, 0));
    L.add (std::make_unique<APC> (juce::ParameterID { "inRouting", 1 }, "Input Routing", juce::StringArray { "Main=Mic, Sidechain=Inst", "Left=Mic, Right=Inst" }, 0));
    L.add (std::make_unique<APC> (juce::ParameterID { "outRouting", 1 }, "Output Routing", juce::StringArray { "Stereo Mix", "Vocal L / Inst R", "Vocal Only", "Inst Only" }, 0));
    L.add (std::make_unique<APB> (juce::ParameterID { "lowLatency", 1 }, "Low Latency Pitch", false));
    return L;
}

// ======================================================================================
static ProVocProcessor* setOwner (ProVocProcessor* p) { layoutOwner = p; return p; }

ProVocProcessor::ProVocProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                        .withInput ("Instrument", juce::AudioChannelSet::stereo(), false)),
      apvts (*setOwner (this), nullptr, "PROVOC", createLayout())
{
    layoutOwner = this;
    for (auto* p : getParameters()) if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p)) paramList.push_back (r);
    for (int m = 0; m < kNumModules; ++m) if (m != M_HARMONY) for (int s = 0; s < kNumSlots; ++s) slotPtr[m][s] = apvts.getParameter (ids::slot (m, s));
    apvts.addParameterListener ("snap", this);
    apvts.addParameterListener ("lowLatency", this);
    apvts.addParameterListener ("harm_preset", this);
    for (int m = 0; m < kNumModules; ++m) if (m != M_HARMONY) apvts.addParameterListener (ids::mod (m, "model"), this);
    extra.setProperty ("snapMask", "00000000000", nullptr);
    presets = std::make_unique<PresetManager> (*this);
    if (wrapperType == wrapperType_Standalone)
        param ("inRouting")->setValueNotifyingHost (1.0f);
    presets->load (0);
    if (wrapperType == wrapperType_Standalone)
        param ("inRouting")->setValueNotifyingHost (1.0f);
}

ProVocProcessor::~ProVocProcessor()
{
    cancelPendingUpdate();
    if (layoutOwner == this) layoutOwner = nullptr;
}

bool ProVocProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    const auto in = layouts.getMainInputChannelSet();
    if (in != juce::AudioChannelSet::stereo() && in != juce::AudioChannelSet::mono() && ! in.isDisabled()) return false;
    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo()) return false;
    }
    return true;
}

// ---- parameter helpers ------------------------------------------------------------------
float ProVocProcessor::paramValue (const juce::String& id) const
{
    if (auto* v = apvts.getRawParameterValue (id)) return v->load();
    return 0.0f;
}
void ProVocProcessor::setParamReal (const juce::String& id, float v)
{
    if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v));
}
float ProVocProcessor::getParamReal (const juce::String& id) const { return paramValue (id); }

int ProVocProcessor::getModel (int module) const
{
    if (module == M_HARMONY) return 0;
    return juce::jlimit (0, (int) models (module).size() - 1, (int) paramValue (ids::mod (module, "model")));
}
bool ProVocProcessor::isModuleOn (int module) const
{
    return paramValue (module == M_HARMONY ? juce::String ("harm_on") : ids::mod (module, "on")) > 0.5f;
}
void ProVocProcessor::setModuleOn (int module, bool on)
{
    if (auto* p = apvts.getParameter (module == M_HARMONY ? juce::String ("harm_on") : ids::mod (module, "on"))) p->setValueNotifyingHost (on ? 1.0f : 0.0f);
}
void ProVocProcessor::setModel (int module, int model, bool loadDefaults)
{
    if (module == M_HARMONY) return;
    const auto& md = models (module)[(size_t) juce::jlimit (0, (int) models (module).size() - 1, model)];
    setParamReal (ids::mod (module, "model"), (float) model);
    if (loadDefaults)
        for (int s = 0; s < kNumSlots; ++s)
            if (auto* p = apvts.getParameter (ids::slot (module, s)))
                p->setValueNotifyingHost (s < (int) md.params.size() ? md.params[(size_t) s].toNorm (md.params[(size_t) s].def) : 0.5f);
}
float ProVocProcessor::slotNorm (int module, int s) const { return paramValue (ids::slot (module, s)); }
void ProVocProcessor::setSlotReal (int module, int s, float real)
{
    const auto& md = models (module)[(size_t) getModel (module)];
    if (s >= (int) md.params.size()) return;
    if (auto* p = apvts.getParameter (ids::slot (module, s))) p->setValueNotifyingHost (md.params[(size_t) s].toNorm (real));
}
void ProVocProcessor::applyHarmonyPreset (int idx)
{
    const auto& hp = harmonyPresets()[(size_t) juce::jlimit (0, (int) harmonyPresets().size() - 1, idx)];
    if (auto* p = apvts.getParameter ("harm_preset")) if ((int) paramValue ("harm_preset") != idx) p->setValueNotifyingHost (p->convertTo0to1 ((float) idx));
    for (int v = 0; v < 3; ++v)
    {
        setParamReal (ids::hv (v, "on"), v < hp.voices ? 1.0f : 0.0f);
        setParamReal (ids::hv (v, "mode"), (float) hp.mode[v]);
        setParamReal (ids::hv (v, "interval"), (float) hp.interval[v]);
        setParamReal (ids::hv (v, "shift"), (float) hp.shift[v]);
        setParamReal (ids::hv (v, "pan"), hp.pan[v] * 100.0f);
        setParamReal (ids::hv (v, "level"), hp.level[v] * 100.0f);
        setParamReal (ids::hv (v, "formant"), 0.0f);
    }
}

void ProVocProcessor::toggleSnap()
{
    if (auto* p = apvts.getParameter ("snap")) p->setValueNotifyingHost (p->getValue() > 0.5f ? 0.0f : 1.0f);
}

void ProVocProcessor::tapTempo()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (now - lastTap > 2000) taps.clear();
    taps.push_back (now); lastTap = now;
    if (taps.size() > 5) taps.erase (taps.begin());
    if (taps.size() >= 2)
    {
        const double avg = (taps.back() - taps.front()) / (double) (taps.size() - 1);
        setParamReal ("tempo", (float) juce::jlimit (40.0, 300.0, 60000.0 / avg));
    }
}

void ProVocProcessor::ensureLooper() { looper.allocate ((float) currentSR); }
void ProVocProcessor::looperCommand (int c) { ensureLooper(); looper.command (c); }

dsp::EQ8 ProVocProcessor::snapshotEq (const char* prefix) const
{
    dsp::EQ8 e; e.sr = (float) currentSR;
    e.enabled = paramValue (juce::String (prefix) + "_on") > 0.5f;
    e.volumeDb = paramValue (juce::String (prefix) + "_vol");
    for (int b = 0; b < 8; ++b)
    {
        auto& bd = e.bands[(size_t) b];
        bd.on = paramValue (ids::eq (prefix, b, "on")) > 0.5f; bd.freq = paramValue (ids::eq (prefix, b, "freq"));
        bd.q = paramValue (ids::eq (prefix, b, "q")); bd.gain = paramValue (ids::eq (prefix, b, "gain"));
    }
    return e;
}
void ProVocProcessor::readEq (dsp::EQ8& e, const char* prefix)
{
    auto s = snapshotEq (prefix);
    e.enabled = s.enabled; e.volumeDb = s.volumeDb; e.bands = s.bands;
}

// ---- listeners ----------------------------------------------------------------------------
void ProVocProcessor::parameterChanged (const juce::String& id, float v)
{
    if (id == "snap") { pendingSnap = v > 0.5f ? 1 : 2; triggerAsyncUpdate(); }
    else if (id == "lowLatency") { needReprepare = true; triggerAsyncUpdate(); }
    else if (id == "harm_preset") { pendingHarm = (int) std::lround (v); triggerAsyncUpdate(); }
}

void ProVocProcessor::handleAsyncUpdate()
{
    if (int s = pendingSnap.exchange (0); s != 0)
    {
        const bool on = s == 1;
        if (on != snapState)
        {
            auto maskOf = [this] { juce::String m; for (int k = 0; k < kNumModules; ++k) m << (isModuleOn (k) ? "1" : "0"); return m; };
            auto apply = [this] (const juce::String& m) { for (int k = 0; k < kNumModules && k < m.length(); ++k) setModuleOn (k, m[k] == '1'); };
            if (on) { extra.setProperty ("mainMask", maskOf(), nullptr); apply (extra.getProperty ("snapMask").toString()); }
            else { extra.setProperty ("snapMask", maskOf(), nullptr); auto mm = extra.getProperty ("mainMask").toString(); if (mm.isNotEmpty()) apply (mm); }
            snapState = on;
        }
    }
    if (const int h = pendingHarm.exchange (-1); h >= 0) applyHarmonyPreset (h);
    if (const int pg = pendingProgram.exchange (-1); pg >= 0) presets->load (pg);
    if (const int st = pendingPresetStep.exchange (0); st != 0) presets->step (st);
    if (needReprepare.exchange (false))
    {
        suspendProcessing (true);
        prepareDsp();
        suspendProcessing (false);
    }
    if (wantLooper.exchange (false)) ensureLooper();
}

// ---- programs (host preset menu) ---------------------------------------------------------------
int ProVocProcessor::getNumPrograms() { return PresetManager::kTotal; }
int ProVocProcessor::getCurrentProgram() { return presets ? presets->current : 0; }
void ProVocProcessor::setCurrentProgram (int i) { if (presets && i != presets->current) presets->load (i); }
const juce::String ProVocProcessor::getProgramName (int i) { return presets ? PresetManager::slotLabel (i) + " " + presets->nameOf (i) : juce::String(); }

// ---- state ------------------------------------------------------------------------------------
void ProVocProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    auto xml = state.createXml();
    auto ex = extra.createCopy();
    ex.setProperty ("currentPreset", presets->current, nullptr);
    for (int k = 0; k < 4; ++k)
    {
        ex.setProperty ("exp" + juce::String (k) + "_param", expTargets[(size_t) k].param.load(), nullptr);
        ex.setProperty ("exp" + juce::String (k) + "_lo", expTargets[(size_t) k].lo.load(), nullptr);
        ex.setProperty ("exp" + juce::String (k) + "_hi", expTargets[(size_t) k].hi.load(), nullptr);
        ex.setProperty ("exp" + juce::String (k) + "_curve", expTargets[(size_t) k].curve.load(), nullptr);
    }
    xml->addChildElement (ex.createXml().release());
    copyXmlToBinary (*xml, dest);
}
void ProVocProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (! xml) return;
    auto vt = juce::ValueTree::fromXml (*xml);
    auto ex = vt.getChildWithName ("EXTRA");
    if (ex.isValid())
    {
        extra.copyPropertiesAndChildrenFrom (ex, nullptr);
        vt.removeChild (ex, nullptr);
        presets->current = (int) extra.getProperty ("currentPreset", 0);
        for (int k = 0; k < 4; ++k)
        {
            expTargets[(size_t) k].param = (int) extra.getProperty ("exp" + juce::String (k) + "_param", -1);
            expTargets[(size_t) k].lo = (float) extra.getProperty ("exp" + juce::String (k) + "_lo", 0.0f);
            expTargets[(size_t) k].hi = (float) extra.getProperty ("exp" + juce::String (k) + "_hi", 1.0f);
            expTargets[(size_t) k].curve = (int) extra.getProperty ("exp" + juce::String (k) + "_curve", 0);
        }
    }
    apvts.replaceState (vt);
    pendingHarm = -1;
    snapState = paramValue ("snap") > 0.5f;
}

// ======================================================================================
void ProVocProcessor::prepareToPlay (double sr, int bs)
{
    currentSR = sr; blockSize = bs;
    prepareDsp();
}

void ProVocProcessor::prepareDsp()
{
    const float sr = (float) currentSR;
    const bool low = paramValue ("lowLatency") > 0.5f;
    lastLowLatency = low;
    const int L = (int) std::round ((low ? 0.0115f : 0.0215f) * sr);
    setLatencySamples (L);
    gate.prepare (sr); iGate.prepare (sr); afb.prepare (sr); iAfb.prepare (sr); deess.prepare (sr);
    preEq.prepare (sr); instEq.prepare (sr); globalEq.prepare (sr);
    eqM.prepare (sr); compM.prepare (sr); boostM.prepare (sr); doubleM.prepare (sr);
    fxM.prepare (sr); ifxM.prepare (sr); delayM.prepare (sr); rvbM.prepare (sr); instM.prepare (sr);
    analyzer.prepare (sr, L);
    morphM.prepare (sr, &analyzer); harmM.prepare (sr, &analyzer);
    autoKeyDet.reset(); chordDet.prepare (sr); tuner.prepare (sr);
    for (auto& d : instAlign) d.prepare (L + 8);
    vocalEnv.set (sr, 5, 200);
    const int maxB = std::max (blockSize, 4096);
    vbuf.setSize (2, maxB); ibuf.setSize (2, maxB); sendL.setSize (2, maxB); tmp.setSize (2, maxB);
    dryMono.assign ((size_t) maxB, 0.0f); instMono.assign ((size_t) maxB, 0.0f);
    if (looper.ready) looper.allocate (sr);
}

// ---- MIDI -----------------------------------------------------------------------------------
void ProVocProcessor::handleMidi (const juce::MidiBuffer& midi)
{
    const bool latchOn = getModel (M_MORPH) == 1 && isModuleOn (M_MORPH) && slotNorm (M_MORPH, 2) > 0.5f;
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn())
        {
            const int n = m.getNoteNumber();
            if (latchOn)
            {
                bool any = false; for (bool h : held) any |= h;
                bool anyPhysical = false; (void) anyPhysical;
                if (latched) { for (auto& h : held) h = false; noteOrder.clear(); latched = false; }
                (void) any;
            }
            held[n] = true;
            noteOrder.erase (std::remove (noteOrder.begin(), noteOrder.end(), n), noteOrder.end());
            noteOrder.push_back (n);
        }
        else if (m.isNoteOff())
        {
            const int n = m.getNoteNumber();
            if (latchOn) { latched = true; continue; }
            held[n] = false;
            noteOrder.erase (std::remove (noteOrder.begin(), noteOrder.end(), n), noteOrder.end());
        }
        else if (m.isAllNotesOff()) { for (auto& h : held) h = false; noteOrder.clear(); }
        else if (m.isProgramChange())
        {
            const int bank = juce::jlimit (0, 2, bankMsb.load());
            pendingProgram = bank * 100 + juce::jlimit (0, 99, m.getProgramChangeNumber());
            triggerAsyncUpdate();
        }
        else if (m.isController())
        {
            const int cc = m.getControllerNumber(), v = m.getControllerValue();
            auto setNorm = [this] (const char* id, float n) { if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (n); };
            switch (cc)
            {
                case 14: bankMsb = v; break;
                case 15: setParamReal ("presetVol", -20.0f + 26.0f * juce::jmin (100, v) / 100.0f); break;
                case 16: setNorm ("exp", v / 127.0f); break;
                case 17: setParamReal ("scale", (float) juce::jmin (5, v / 21)); break;
                case 18: setParamReal ("key", (float) juce::jmin (11, v)); break;
                case 19: setNorm ("snap", v >= 64 ? 1.0f : 0.0f); break;
                case 20: if (v > 0) { pendingPresetStep = -1; triggerAsyncUpdate(); } break;
                case 21: if (v > 0) { pendingPresetStep = 1; triggerAsyncUpdate(); } break;
                case 22: setNorm ("fsMode", v >= 64 ? 1.0f : 0.0f); break;
                case 53: case 54: case 55: case 56: case 57: case 58: case 59: case 60: case 61: case 62:
                {
                    static const int map[] = { M_EQ, M_COMP, M_MORPH, M_HARMONY, M_BOOST, M_DOUBLE, M_FX, M_DELAY, M_RVB, M_RVB };
                    setModuleOn (map[cc - 53], v >= 64); break;
                }
                case 63: wantLooper = true; triggerAsyncUpdate(); break;
                case 64: if (v > 0) looper.command (1); break;
                case 65: if (v > 0) looper.command (4); break;
                case 66: if (v > 0) looper.command (2); break;
                case 67: if (v > 0) looper.command (3); break;
                case 68: tempoMsb = v; break;
                case 69: setParamReal ("tempo", (float) juce::jlimit (40, 300, tempoMsb * 128 + v)); break;
                case 70: if (v > 0) tapTempo(); break;
                default: break;
            }
        }
    }
    int k = 0;
    if (getModel (M_MORPH) == 1 || paramValue ("keyMode") > 2.5f || true)
        for (int n : noteOrder) { if (k < 8) keyCtx.midiNotes[(size_t) k++] = n; }
    keyCtx.numMidiNotes = k;
    midiNoteCount = k;
    for (int i = 0; i < 8; ++i) heldNotes[(size_t) i] = i < k ? keyCtx.midiNotes[(size_t) i] : -1;
}

// ======================================================================================
void ProVocProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n <= 0) return;
    if (n > vbuf.getNumSamples()) { vbuf.setSize (2, n, false, false, true); ibuf.setSize (2, n, false, false, true); sendL.setSize (2, n, false, false, true); tmp.setSize (2, n, false, false, true); dryMono.resize ((size_t) n); instMono.resize ((size_t) n); }
    const float sr = (float) currentSR;
    handleMidi (midi);

    // ---- tempo ----
    double bpm = paramValue ("tempo");
    if (paramValue ("hostSync") > 0.5f)
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
                if (auto b = pos->getBpm()) if (*b > 20) bpm = *b;
    bpmNow = bpm;
    dsp::ProcessContext ctx; ctx.sr = sr; ctx.bpm = bpm;

    // ---- EXP pedal overrides ----
    const float expV = paramValue ("exp");
    struct Override { int idx; float norm; };
    Override ovr[4]; int nOvr = 0;
    for (auto& t : expTargets)
    {
        const int pi = t.param.load();
        if (pi < 0 || pi >= (int) paramList.size()) continue;
        float x = expV;
        if (t.curve == 1) x = std::sqrt (x); else if (t.curve == 2) x = x * x;
        ovr[nOvr++] = { pi, juce::jlimit (0.0f, 1.0f, t.lo + (t.hi - t.lo) * x) };
    }
    auto normOfP = [&] (juce::RangedAudioParameter* p) -> float
    {
        for (int k = 0; k < nOvr; ++k) if (paramList[(size_t) ovr[k].idx] == p) return ovr[k].norm;
        return p != nullptr ? p->getValue() : 0.0f;
    };
    auto normOf = [&] (const juce::String& id) -> float
    {
        auto* p = apvts.getParameter (id);
        for (int k = 0; k < nOvr; ++k) if (paramList[(size_t) ovr[k].idx] == p) return ovr[k].norm;
        return p != nullptr ? p->getValue() : 0.0f;
    };
    auto realOf = [&] (const juce::String& id) -> float
    {
        auto* p = apvts.getParameter (id);
        if (p == nullptr) return 0.0f;
        for (int k = 0; k < nOvr; ++k) if (paramList[(size_t) ovr[k].idx] == p) return p->convertFrom0to1 (ovr[k].norm);
        return paramValue (id);
    };

    // module real values
    float vals[kNumModules][kNumSlots];
    int modelIdx[kNumModules];
    bool on[kNumModules];
    for (int m = 0; m < kNumModules; ++m)
    {
        on[m] = isModuleOn (m);
        modelIdx[m] = getModel (m);
        if (m == M_HARMONY) continue;
        const auto& md = models (m)[(size_t) modelIdx[m]];
        for (int s = 0; s < kNumSlots; ++s)
            vals[m][s] = s < (int) md.params.size() ? md.params[(size_t) s].toReal (normOfP (slotPtr[m][s])) : 0.0f;
    }

    // ---- split inputs ----
    auto mainIn = getBusBuffer (buffer, true, 0);
    const int inCh = mainIn.getNumChannels();
    const bool split = paramValue ("inRouting") > 0.5f;
    float* vL = vbuf.getWritePointer (0); float* vR = vbuf.getWritePointer (1);
    float* iL = ibuf.getWritePointer (0); float* iR = ibuf.getWritePointer (1);
    for (int i = 0; i < n; ++i)
    {
        float mic, ins = 0;
        if (split && inCh >= 2) { mic = mainIn.getSample (0, i); ins = mainIn.getSample (1, i); }
        else if (inCh >= 2) mic = 0.5f * (mainIn.getSample (0, i) + mainIn.getSample (1, i));
        else mic = inCh >= 1 ? mainIn.getSample (0, i) : 0.0f;
        vL[i] = vR[i] = mic;
        iL[i] = iR[i] = ins;
    }
    if (! split && getBusCount (true) > 1)
    {
        auto sc = getBusBuffer (buffer, true, 1);
        if (sc.getNumChannels() > 0)
            for (int i = 0; i < n; ++i)
            {
                const float s = sc.getNumChannels() > 1 ? 0.5f * (sc.getSample (0, i) + sc.getSample (1, i)) : sc.getSample (0, i);
                iL[i] = iR[i] = s;
            }
    }

    // ---- input stage: mic ----
    const float micG = dsp::dbToGain (realOf ("inGain") + (paramValue ("micBoost") > 0.5f ? 20.0f : 0.0f));
    float pk = 0;
    for (int i = 0; i < n; ++i) { vL[i] *= micG; vR[i] = vL[i]; pk = std::max (pk, std::abs (vL[i])); }
    inLevel = std::max (pk, inLevel.load() * 0.85f);
    if (paramValue ("gateOn") > 0.5f) gate.process (vL, vR, n, paramValue ("gateThresh"), paramValue ("gateHold"), paramValue ("gateRel"));
    if (paramValue ("afbOn") > 0.5f) { afb.sensitivity = paramValue ("afbSens") / 100.0f; afb.process (vL, vR, n); afbNotches = afb.activeCount(); }
    if (paramValue ("deessOn") > 0.5f) deess.process (vL, vR, n, paramValue ("deessAmt") / 100.0f);
    readEq (preEq, "vpeq"); preEq.process (vL, vR, n);

    // ---- input stage: instrument ----
    const int instType = (int) paramValue ("instType");
    const float instG = dsp::dbToGain (realOf ("instGain") + (instType == 2 ? -6.0f : 0.0f));
    pk = 0;
    for (int i = 0; i < n; ++i) { iL[i] *= instG; iR[i] = iL[i]; pk = std::max (pk, std::abs (iL[i])); }
    instLevel = std::max (pk, instLevel.load() * 0.85f);
    if (paramValue ("iGateOn") > 0.5f) iGate.process (iL, iR, n, paramValue ("iGateThresh"), paramValue ("iGateHold"), paramValue ("iGateRel"));
    if (paramValue ("iAfbOn") > 0.5f) { iAfb.sensitivity = paramValue ("iAfbSens") / 100.0f; iAfb.process (iL, iR, n); }
    for (int i = 0; i < n; ++i) { chordDet.push (iL[i]); tuner.push (iL[i]); }
    tunerHz = tuner.hz;
    readEq (instEq, "ieq"); instEq.process (iL, iR, n);

    // ---- key context ----
    const int keyMode = (int) paramValue ("keyMode");
    int key = (int) paramValue ("key"), scale = (int) paramValue ("scale");
    keyCtx.chordValid = false;
    if (keyMode == 1) { key = autoKeyDet.key; scale = autoKeyDet.minor ? 1 : 0; }
    keyCtx.keyRoot = key;
    keyCtx.scale.set (key, scaleIntervals (scale));
    if (keyMode == 2 && chordDet.root >= 0)
    {
        bool pcs[12]; chordDet.chordTones (pcs);
        for (int i = 0; i < 12; ++i) keyCtx.chord[i] = pcs[i];
        keyCtx.chordValid = true;
        keyCtx.keyRoot = chordDet.root;
        keyCtx.scale.set (chordDet.root, chordDet.isMinor ? std::vector<int> { 0, 2, 3, 5, 7, 8, 10 } : (chordDet.hasSeventh ? std::vector<int> { 0, 2, 4, 5, 7, 9, 10 } : std::vector<int> { 0, 2, 4, 5, 7, 9, 11 }));
    }
    if (keyMode == 3 && keyCtx.numMidiNotes > 0)
    {
        for (auto& c : keyCtx.chord) c = false;
        int lowest = 127;
        for (int k = 0; k < keyCtx.numMidiNotes; ++k) { keyCtx.chord[keyCtx.midiNotes[(size_t) k] % 12] = true; lowest = std::min (lowest, keyCtx.midiNotes[(size_t) k]); }
        keyCtx.chordValid = true;
        keyCtx.keyRoot = lowest % 12;
        bool pcs[12]; for (int i = 0; i < 12; ++i) pcs[i] = keyCtx.chord[i];
        // fill passing tones from major/minor scale of the root
        const bool minorish = keyCtx.chord[(lowest + 3) % 12] && ! keyCtx.chord[(lowest + 4) % 12];
        for (int iv : (minorish ? std::vector<int> { 0, 2, 3, 5, 7, 8, 10 } : std::vector<int> { 0, 2, 4, 5, 7, 9, 11 })) pcs[(lowest + iv) % 12] = true;
        keyCtx.scale.setPcs (pcs);
    }
    autoKey = autoKeyDet.key; autoMinor = autoKeyDet.minor ? 1 : 0;
    chordRoot = chordDet.root; chordMinor = chordDet.isMinor ? 1 : 0; chord7 = chordDet.hasSeventh ? 1 : 0;

    const bool tunerOn = paramValue ("tuner") > 0.5f;

    // ---- vocal chain ----
    if (! tunerOn)
    {
        if (on[M_EQ]) eqM.process (modelIdx[M_EQ], vals[M_EQ], vL, vR, n);
        if (on[M_COMP]) compM.process (modelIdx[M_COMP], vals[M_COMP], vL, vR, n);
    }
    // analysis + latency alignment
    for (int i = 0; i < n; ++i)
    {
        analyzer.push (vL[i]);
        dryMono[(size_t) i] = analyzer.delayed (analyzer.latency());
    }
    detectedHz = analyzer.currentHz();
    if (analyzer.isVoiced()) autoKeyDet.addNote (dsp::hzToMidi (analyzer.currentHz()), (float) n / sr);

    const bool morphOn = on[M_MORPH] && ! tunerOn;
    const bool harmOn = on[M_HARMONY] && ! tunerOn && (! morphOn || modelIdx[M_MORPH] == 0);
    if (morphOn)
        morphM.process (modelIdx[M_MORPH], vals[M_MORPH], dryMono.data(), iL, vL, vR, n, keyCtx, false);
    else
        for (int i = 0; i < n; ++i) vL[i] = vR[i] = dryMono[(size_t) i];
    // keep vocoder / talkbox carriers and morph voices aligned even when off
    correctedMidi = morphOn && modelIdx[M_MORPH] == 0 ? morphM.correctedMidi() : -1.0f;

    if (harmOn)
    {
        dsp::HarmonyVoiceParams hp[3];
        for (int v = 0; v < 3; ++v)
        {
            hp[v].on = paramValue (ids::hv (v, "on")) > 0.5f;
            hp[v].mode = (int) paramValue (ids::hv (v, "mode"));
            hp[v].interval = (int) paramValue (ids::hv (v, "interval"));
            hp[v].shift = paramValue (ids::hv (v, "shift"));
            hp[v].note = (int) paramValue (ids::hv (v, "note"));
            hp[v].formant = realOf (ids::hv (v, "formant"));
            hp[v].pan = realOf (ids::hv (v, "pan"));
            hp[v].low = realOf (ids::hv (v, "low"));
            hp[v].high = realOf (ids::hv (v, "high"));
            hp[v].level = realOf (ids::hv (v, "level")) / 100.0f;
        }
        harmM.process (hp, realOf ("harm_mix") / 100.0f, realOf ("harm_humanize") / 100.0f, vL, vR, n, keyCtx);
    }

    // vocal envelope for "voice controlled" guitar wah
    float venv = 0;
    for (int i = 0; i < n; ++i) venv = vocalEnv.process (dryMono[(size_t) i]);

    if (! tunerOn)
    {
        if (on[M_BOOST]) boostM.process (modelIdx[M_BOOST], vals[M_BOOST], vL, vR, n);
        if (on[M_DOUBLE]) doubleM.process (modelIdx[M_DOUBLE], vals[M_DOUBLE], vL, vR, n, ctx);
        if (on[M_FX]) fxM.process (modelIdx[M_FX], vals[M_FX], vL, vR, n, ctx);
    }

    // ---- instrument chain ----
    const bool instMute = tunerOn && (int) paramValue ("tunerInstMode") == 0;
    if (on[M_INST]) instM.process (modelIdx[M_INST], vals[M_INST], iL, iR, n);
    if (on[M_IFX]) { dsp::ProcessContext ic = ctx; ic.externalEnv = true; ic.sidechainEnv = venv; ifxM.process (modelIdx[M_IFX], vals[M_IFX], iL, iR, n, ic); }
    for (int i = 0; i < n; ++i)
    {
        instAlign[0].push (iL[i]); instAlign[1].push (iR[i]);
        iL[i] = instAlign[0].tap (analyzer.latency()); iR[i] = instAlign[1].tap (analyzer.latency());
    }

    // ---- delay (vocal) with trails ----
    {
        const auto& md = models (M_DELAY)[(size_t) modelIdx[M_DELAY]];
        const int ti = md.indexOf ("Trail");
        const bool trail = ti >= 0 && vals[M_DELAY][ti] > 0.5f;
        const bool dOn = on[M_DELAY] && ! tunerOn;
        if (dOn || (trail && wasDelayOn))
        {
            const float target = dOn ? 1.0f : 0.0f;
            // pass a constant gain per block (smoothness comes from the delay line itself)
            delayIn = target;
            delayM.process (modelIdx[M_DELAY], vals[M_DELAY], vL, vR, n, ctx, delayIn, dOn);
        }
        else if (wasDelayOn && ! dOn) delayM.reset();
        if (dOn) wasDelayOn = true; else if (! trail) wasDelayOn = false;
    }

    // ---- mixer levels + reverb bus ----
    const float vocG = dsp::dbToGain (realOf ("mix_vocal")), insG = instMute ? 0.0f : dsp::dbToGain (realOf ("mix_inst"));
    const float vSend = realOf ("mix_vrvb") / 100.0f, iSend = realOf ("mix_irvb") / 100.0f;
    float* sL = sendL.getWritePointer (0); float* sR = sendL.getWritePointer (1);
    float* rL = tmp.getWritePointer (0); float* rR = tmp.getWritePointer (1);
    for (int i = 0; i < n; ++i)
    {
        vL[i] *= vocG; vR[i] *= vocG; iL[i] *= insG; iR[i] *= insG;
        sL[i] = vL[i] * vSend + iL[i] * iSend; sR[i] = vR[i] * vSend + iR[i] * iSend;
        rL[i] = rR[i] = 0.0f;
    }
    {
        const auto& md = models (M_RVB)[(size_t) modelIdx[M_RVB]];
        const int ti = md.indexOf ("Trail");
        const bool trail = ti >= 0 && vals[M_RVB][ti] > 0.5f;
        const bool rOn = on[M_RVB] && ! tunerOn;
        if (rOn || (trail && wasRvbOn)) rvbM.process (modelIdx[M_RVB], vals[M_RVB], sL, sR, rL, rR, n, rOn ? 1.0f : 0.0f);
        else if (wasRvbOn) rvbM.reset();
        if (rOn) wasRvbOn = true; else if (! trail) wasRvbOn = false;
    }

    // ---- output routing ----
    const int route = (int) paramValue ("outRouting");
    float* oL = tmp.getWritePointer (0); float* oR = tmp.getWritePointer (1);
    for (int i = 0; i < n; ++i)
    {
        // split reverb return proportionally between vocal & inst for split routings
        const float wl = rL[i], wr = rR[i];
        switch (route)
        {
            case 1: { const float v = 0.5f * (vL[i] + vR[i]) + 0.5f * (wl + wr) * 0.7f, s = 0.5f * (iL[i] + iR[i]) + 0.5f * (wl + wr) * 0.3f; oL[i] = v; oR[i] = s; break; }
            case 2: oL[i] = vL[i] + wl; oR[i] = vR[i] + wr; break;
            case 3: oL[i] = iL[i] + wl * 0.4f; oR[i] = iR[i] + wr * 0.4f; break;
            default: oL[i] = vL[i] + iL[i] + wl; oR[i] = vR[i] + iR[i] + wr; break;
        }
    }

    // ---- looper (after the effect chain) ----
    looper.process (oL, oR, n);

    // ---- global EQ + preset volume ----
    readEq (globalEq, "geq"); globalEq.process (oL, oR, n);
    const float pv = dsp::dbToGain (realOf ("presetVol"));
    float pkL = 0, pkR = 0;
    const int outCh = buffer.getNumChannels();
    buffer.clear();
    for (int i = 0; i < n; ++i)
    {
        float l = oL[i] * pv, r = oR[i] * pv;
        if (! std::isfinite (l)) l = 0; if (! std::isfinite (r)) r = 0;
        l = juce::jlimit (-4.0f, 4.0f, l); r = juce::jlimit (-4.0f, 4.0f, r);
        pkL = std::max (pkL, std::abs (l)); pkR = std::max (pkR, std::abs (r));
        if (outCh >= 2) { buffer.setSample (0, i, l); buffer.setSample (1, i, r); }
        else if (outCh == 1) buffer.setSample (0, i, 0.5f * (l + r));
    }
    outLevelL = std::max (pkL, outLevelL.load() * 0.85f);
    outLevelR = std::max (pkR, outLevelR.load() * 0.85f);
}

juce::AudioProcessorEditor* ProVocProcessor::createEditor() { return new ProVocEditor (*this); }
} // namespace provoc

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new provoc::ProVocProcessor(); }
