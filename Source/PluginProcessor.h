#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "Models.h"
#include "dsp/Vocal.h"
#include "dsp/Delay.h"
#include "dsp/Reverb.h"
#include "dsp/InputStage.h"
#include "dsp/Analysis.h"

namespace provoc
{
class PresetManager;

namespace ids
{
inline juce::String mod (int m, const char* what) { return juce::String (moduleKey (m)) + "_" + what; }
inline juce::String slot (int m, int s) { return juce::String (moduleKey (m)) + "_p" + juce::String (s); }
inline juce::String eq (const char* prefix, int band, const char* what) { return juce::String (prefix) + "_b" + juce::String (band) + "_" + what; }
inline juce::String hv (int voice, const char* what) { return "harm_v" + juce::String (voice + 1) + "_" + what; }
}

struct ExpTarget { std::atomic<int> param { -1 }; std::atomic<float> lo { 0.0f }, hi { 1.0f }; std::atomic<int> curve { 0 }; };

class ProVocProcessor : public juce::AudioProcessor,
                        private juce::AsyncUpdater,
                        private juce::AudioProcessorValueTreeState::Listener
{
public:
    ProVocProcessor();
    ~ProVocProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "ProVoc"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- public API for the editor ----
    juce::AudioProcessorValueTreeState apvts;
    juce::ValueTree extra { "EXTRA" };            // snap masks, footswitch assignments, EXP targets
    std::unique_ptr<PresetManager> presets;

    int  getModel (int module) const;
    bool isModuleOn (int module) const;
    void setModuleOn (int module, bool on);
    void setModel (int module, int model, bool loadDefaults = true);
    float slotNorm (int module, int s) const;
    void setSlotReal (int module, int s, float real);
    void applyHarmonyPreset (int idx);
    void toggleSnap();
    void clearPendingHarmony() { pendingHarm = -1; }
    void tapTempo();
    double currentBpm() const { return bpmNow.load(); }
    void looperCommand (int c);
    void ensureLooper();
    dsp::Looper looper;
    juce::RangedAudioParameter* param (const juce::String& id) const { return apvts.getParameter (id); }
    void setParamReal (const juce::String& id, float v);
    float getParamReal (const juce::String& id) const;

    // metering / status for the UI
    std::atomic<float> inLevel { 0 }, instLevel { 0 }, outLevelL { 0 }, outLevelR { 0 };
    std::atomic<float> detectedHz { 0 }, correctedMidi { -1 }, tunerHz { 0 };
    std::atomic<int> autoKey { 0 }, autoMinor { 0 }, chordRoot { -1 }, chordMinor { 0 }, chord7 { 0 }, afbNotches { 0 };
    std::atomic<int> midiNoteCount { 0 };
    std::array<std::atomic<int>, 8> heldNotes {};
    std::array<ExpTarget, 4> expTargets;
    std::vector<juce::RangedAudioParameter*> paramList;
    bool isStandalone() const { return wrapperType == wrapperType_Standalone; }
    float getSampleRateF() const { return (float) currentSR; }
    dsp::EQ8 snapshotEq (const char* prefix) const;

    static juce::StringArray expCurveNames() { return { "Linear", "Log", "Exp" }; }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void handleAsyncUpdate() override;
    void parameterChanged (const juce::String& id, float v) override;
    void handleMidi (const juce::MidiBuffer& midi);
    void readEq (dsp::EQ8& eq, const char* prefix);
    void prepareDsp();
    float paramValue (const juce::String& id) const;

    double currentSR = 48000; int blockSize = 512;
    std::atomic<double> bpmNow { 120.0 };
    std::atomic<bool> needReprepare { false };
    bool lastLowLatency = false;

    // DSP
    dsp::NoiseGate gate, iGate;
    dsp::AntiFeedback afb, iAfb;
    dsp::DeEsser deess;
    dsp::EQ8 preEq, instEq, globalEq;
    dsp::EqModule eqM; dsp::CompModule compM; dsp::BoostModule boostM; dsp::DoubleModule doubleM;
    dsp::FxModule fxM, ifxM; dsp::DelayModule delayM; dsp::ReverbModule rvbM; dsp::InstAmpModule instM;
    dsp::PsolaAnalyzer analyzer;
    dsp::MorphModule morphM; dsp::HarmonyModule harmM;
    dsp::AutoKey autoKeyDet; dsp::ChordDetector chordDet; dsp::Tuner tuner;
    dsp::KeyContext keyCtx;
    dsp::DelayLine instAlign[2];
    dsp::EnvFollower vocalEnv;
    juce::AudioBuffer<float> vbuf, ibuf, sendL, tmp;
    std::vector<float> dryMono, instMono;
    float delayIn = 0, rvbIn = 0;    // trail fades
    bool wasDelayOn = false, wasRvbOn = false;

    // MIDI state
    bool held[128] {};
    std::vector<int> noteOrder;
    bool latched = false;
    std::atomic<int> pendingProgram { -1 };
    std::atomic<int> pendingPresetStep { 0 };
    std::atomic<int> pendingSnap { 0 };
    int tempoMsb = 0;
    std::atomic<int> bankMsb { 0 };
    std::atomic<bool> wantLooper { false };
    std::atomic<int> pendingHarm { -1 };
    double lastTap = 0; std::vector<double> taps;

    juce::RangedAudioParameter* slotPtr[kNumModules][kNumSlots] {};
    // snap bookkeeping
    bool snapState = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ProVocProcessor)
};
} // namespace provoc
