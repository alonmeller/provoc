// Offline test harness: renders test signals through factory presets, checks for
// NaN / runaway levels, measures CPU and (optionally) snapshots the editor to PNG.
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../Source/PresetManager.h"

using namespace provoc;

static juce::AudioBuffer<float> makeVoice (double sr, double seconds)
{
    // glottal-pulse-ish saw through 3 formants, gliding 196 -> 262 Hz with vibrato, plus an instrument chord on ch 1
    const int n = (int) (sr * seconds);
    juce::AudioBuffer<float> b (2, n);
    dsp::Biquad f1, f2, f3; f1.set (dsp::Biquad::BP, (float) sr, 700, 6); f2.set (dsp::Biquad::BP, (float) sr, 1200, 8); f3.set (dsp::Biquad::BP, (float) sr, 2600, 10);
    double ph = 0, gp[3] = { 0, 0, 0 };
    const double chord[3] = { 130.81, 164.81, 196.0 };
    juce::Random rnd (1);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr;
        const double f0 = 196.0 * std::pow (2.0, (0.42 * std::fmod (t, 2.0)) / 12.0 * 5.0) * (1.0 + 0.006 * std::sin (2 * juce::MathConstants<double>::pi * 5.5 * t));
        ph += f0 / sr; if (ph >= 1) ph -= 1;
        const float src = (float) (2 * ph - 1);
        const float env = (float) (std::fmod (t, 2.0) < 1.7 ? 1.0 : 0.0);
        float v = (f1.process (src) * 1.0f + f2.process (src) * 0.6f + f3.process (src) * 0.3f) * 0.6f * env;
        v += (rnd.nextFloat() - 0.5f) * 0.002f;
        float g = 0;
        for (int k = 0; k < 3; ++k) { gp[k] += chord[k] / sr; g += (float) std::sin (2 * juce::MathConstants<double>::pi * gp[k]) * 0.15f * (float) std::exp (-std::fmod (t, 1.0) * 2); }
        b.setSample (0, i, v);
        b.setSample (1, i, g);
    }
    return b;
}

static void writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double sr)
{
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), sr, 2, 24, {}, 0));
    if (w) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File outDir = juce::File::getCurrentWorkingDirectory().getChildFile ("render_out");
    outDir.createDirectory();
    const double sr = 48000; const int bs = 256;
    juce::StringArray args; for (int i = 1; i < argc; ++i) args.add (argv[i]);

    ProVocProcessor proc;
    proc.setPlayConfigDetails (2, 2, sr, bs);
    proc.prepareToPlay (sr, bs);
    proc.setParamReal ("inRouting", 1.0f);   // L=mic R=inst

    if (args.contains ("--fonttest"))
    {
        juce::Image im (juce::Image::ARGB, 200, 50, true);
        juce::Graphics g (im);
        std::printf ("default\n"); fflush (stdout);
        g.setFont (14.0f); g.drawText ("Hello", 0, 0, 200, 50, juce::Justification::centred);
        std::printf ("label\n"); fflush (stdout);
        g.setFont (ui::labelFont (12)); g.drawText ("Hello", 0, 0, 200, 50, juce::Justification::centred);
        std::printf ("display\n"); fflush (stdout);
        g.setFont (ui::displayFont (12)); g.drawText ("Hello", 0, 0, 200, 50, juce::Justification::centred);
        std::printf ("script\n"); fflush (stdout);
        g.setFont (ui::scriptFont (12)); g.drawText ("Hello", 0, 0, 200, 50, juce::Justification::centred);
        std::printf ("ok\n");
        return 0;
    }
    if (args.contains ("--snapshot"))
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        ed->setSize (ProVocEditor::W, ProVocEditor::H);
        auto shot = [&] (const juce::String& name)
        {
            juce::Thread::sleep (50);
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            juce::PNGImageFormat png; juce::FileOutputStream os (outDir.getChildFile (name + ".png"));
            os.setPosition (0); os.truncate(); png.writeImageToStream (img, os);
        };
        const int preset = args.size() > 1 ? args[1].getIntValue() : 0;
        const int page = args.size() > 2 ? args[2].getIntValue() : 0;
        const int sub = args.size() > 3 ? args[3].getIntValue() : 0;
        proc.presets->load (preset);
        if (auto* e = dynamic_cast<ProVocEditor*> (ed.get())) e->debugShow (page, sub);
        shot ("ui_" + juce::String (preset) + "_" + juce::String (page) + "_" + juce::String (sub));
        return 0;
    }

    auto input = makeVoice (sr, 6.0);
    if (args.contains ("--psola"))
    {
        dsp::PsolaAnalyzer an; an.prepare ((float) sr, 1032);
        dsp::PsolaVoice v; v.prepare (&an);
        dsp::KeyContext kc; kc.scale.set (0, scaleIntervals (0));
        dsp::CorrectionMap cm; cm.key = &kc; cm.mode = 1; cm.shift = args[1].getFloatValue();
        v.map = &cm;
        juce::AudioBuffer<float> out (2, input.getNumSamples());
        int voicedCount = 0;
        for (int i = 0; i < input.getNumSamples(); ++i)
        {
            an.push (input.getSample (0, i));
            out.setSample (0, i, v.tick (an.now() - 1 - an.latency()));
            out.setSample (1, i, an.delayed (an.latency()));
            if (an.isVoiced()) ++voicedCount;
            if (i % 24000 == 0) std::printf ("t=%.2f hz=%.1f voiced=%d ratio=%.3f target=%.2f\n", i / sr, an.currentHz(), (int) an.isVoiced(), v.lastRatio, v.lastTarget);
        }
        std::printf ("voiced fraction %.2f\n", voicedCount / (double) input.getNumSamples());
        writeWav (outDir.getChildFile ("psola.wav"), out, sr);
        return 0;
    }
    if (args.contains ("--modules"))
    {
        juce::MidiBuffer mb;
        for (int m = 0; m < kNumModules; ++m)
        {
            if (m == M_HARMONY) continue;
            for (int model = 0; model < (int) models (m).size(); ++model)
            {
                proc.presets->load (99);
                proc.setParamReal ("inRouting", 1.0f);
                proc.setModel (m, model, true);
                proc.setModuleOn (m, true);
                proc.prepareToPlay (sr, bs);
                float peak = 0; bool nan = false; double sum = 0;
                for (int pos = 0; pos + bs <= input.getNumSamples(); pos += bs)
                {
                    juce::AudioBuffer<float> blk (2, bs);
                    for (int c = 0; c < 2; ++c) blk.copyFrom (c, 0, input, c, pos, bs);
                    mb.clear();
                    if (pos == 0) { mb.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0); mb.addEvent (juce::MidiMessage::noteOn (1, 67, (juce::uint8) 100), 0); }
                    proc.processBlock (blk, mb);
                    for (int c = 0; c < 2; ++c) for (int i = 0; i < bs; ++i) { const float v = blk.getSample (c, i); if (! std::isfinite (v)) nan = true; peak = std::max (peak, std::abs (v)); sum += v * v; }
                }
                const double rms = std::sqrt (sum / (2.0 * input.getNumSamples()));
                const bool bad = nan || peak > 3.0f || rms < 1e-4;
                std::printf ("%-8s %-20s peak %6.3f rms %6.4f %s\n", moduleLabel (m), models (m)[(size_t) model].name.toRawUTF8(), peak, rms, bad ? "<<<<" : "");
            }
        }
        return 0;
    }
    if (std::getenv ("PROVOC_NOINST")) input.clear (1, 0, input.getNumSamples());
    writeWav (outDir.getChildFile ("00_input.wav"), input, sr);
    juce::Array<int> presets;
    if (args.isEmpty()) for (int i = 0; i < 100; ++i) presets.add (i);
    else for (auto& a : args) presets.add (a.getIntValue());

    juce::MidiBuffer midi;
    int failures = 0;
    for (int p : presets)
    {
        proc.presets->load (p);
        proc.setParamReal ("inRouting", 1.0f);
        if (auto* ov = std::getenv ("PROVOC_SET"))
            for (auto& kv : juce::StringArray::fromTokens (ov, ",", ""))
                proc.setParamReal (kv.upToFirstOccurrenceOf ("=", false, false), kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
        proc.prepareToPlay (sr, bs);
        juce::AudioBuffer<float> out (2, input.getNumSamples());
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        float peak = 0; bool nan = false;
        for (int pos = 0; pos < input.getNumSamples(); pos += bs)
        {
            const int n = juce::jmin (bs, input.getNumSamples() - pos);
            juce::AudioBuffer<float> blk (2, n);
            for (int c = 0; c < 2; ++c) blk.copyFrom (c, 0, input, c, pos, n);
            midi.clear();
            if (pos == 0) { midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0); midi.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 100), 0); midi.addEvent (juce::MidiMessage::noteOn (1, 67, (juce::uint8) 100), 0); }
            proc.processBlock (blk, midi);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                {
                    const float v = blk.getSample (c, i);
                    if (! std::isfinite (v)) nan = true;
                    peak = std::max (peak, std::abs (v));
                }
            for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, blk, c, 0, n);
        }
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        const double rt = ms / 1000.0 / (input.getNumSamples() / sr);
        const bool bad = nan || peak > 3.9f || peak < 1e-4f;
        if (bad) ++failures;
        std::printf ("%s %-22s peak %6.3f  cpu %5.1f%% realtime %s\n", PresetManager::slotLabel (p).toRawUTF8(), proc.presets->nameOf (p).toRawUTF8(), peak, rt * 100.0, bad ? (nan ? "NAN!" : "LEVEL?") : "");
        writeWav (outDir.getChildFile (PresetManager::slotLabel (p) + "_" + proc.presets->nameOf (p).replaceCharacters (" /&", "___") + ".wav"), out, sr);
    }
    std::printf ("failures: %d\n", failures);
    return failures == 0 ? 0 : 1;
}
