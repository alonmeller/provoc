#pragma once
#include "PluginProcessor.h"
#include "ui/Pages.h"

namespace provoc
{
class ProVocPanel;

class ProVocEditor : public juce::AudioProcessorEditor
{
public:
    explicit ProVocEditor (ProVocProcessor&);
    ~ProVocEditor() override;
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
    static constexpr int W = 1280, H = 830;
    void debugShow (int page, int sub);
private:
    ui::Look look;
    std::unique_ptr<ProVocPanel> panel;
    juce::TooltipWindow tips { this, 600 };
};
} // namespace provoc
