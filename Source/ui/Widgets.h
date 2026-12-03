#pragma once
#include "Look.h"
#include "../Models.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace provoc::ui
{
// ----------------------------------------------------------------------------------
// A knob / fader bound to a parameter. If a ParamDef is given the parameter is a
// normalised "slot" and the knob works in the def's real units.
class ParamKnob : public juce::Component
{
public:
    ParamKnob (juce::RangedAudioParameter& p, const ParamDef* d = nullptr, bool fader = false, juce::Colour accent = col::tangerine)
        : param (p), hasDef (d != nullptr)
    {
        if (d) def = *d;
        slider.setSliderStyle (fader ? juce::Slider::LinearVertical : juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
        slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
        slider.setColour (juce::Slider::thumbColourId, accent);
        slider.setPopupDisplayEnabled (false, false, nullptr);
        if (hasDef)
        {
            if (def.isDiscrete()) slider.setRange (0, def.numSteps() - 1, 1);
            else
            {
                slider.setRange (def.min, def.max, 0);
                if (def.log) slider.setSkewFactorFromMidPoint (std::sqrt (def.min * def.max));
            }
            slider.setDoubleClickReturnValue (true, def.def);
        }
        else
        {
            auto r = p.getNormalisableRange();
            slider.setNormalisableRange ({ (double) r.start, (double) r.end, (double) r.interval, (double) r.skew });
            slider.setDoubleClickReturnValue (true, r.convertFrom0to1 (p.getDefaultValue()));
        }
        name = hasDef ? def.name : p.getName (40);
        attachment = std::make_unique<juce::ParameterAttachment> (p, [this] (float v) { fromParam (v); }, nullptr);
        slider.onDragStart = [this] { attachment->beginGesture(); };
        slider.onDragEnd = [this] { attachment->endGesture(); };
        slider.onValueChange = [this] { if (! updating) toParam(); };
        addAndMakeVisible (slider);
        attachment->sendInitialUpdate();
        setTooltip (name);
    }
    void setLabel (const juce::String& s) { name = s; repaint(); }
    void setTooltip (const juce::String& t) { slider.setTooltip (t); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        Paint::engraved (g, name.toUpperCase(), r.removeFromTop (16), labelFont (10.5f));
        auto vr = r.removeFromBottom (18).reduced (4, 1);
        g.setColour (col::glass); g.fillRoundedRectangle (vr, 3);
        g.setColour (juce::Colours::black); g.drawRoundedRectangle (vr, 3, 1);
        g.setColour (col::amber); g.setFont (displayFont (11.5f));
        g.drawFittedText (valueText(), vr.toNearestInt(), juce::Justification::centred, 1);
    }
    void resized() override { slider.setBounds (getLocalBounds().withTrimmedTop (16).withTrimmedBottom (19)); }

    juce::String valueText() const
    {
        if (hasDef) return def.text (param.getValue());
        if (dynamic_cast<juce::AudioParameterFloat*> (&param) == nullptr) return param.getCurrentValueAsText();
        const auto range = param.getNormalisableRange();
        const float v = range.convertFrom0to1 (param.getValue());
        const auto n = param.getName (64);
        juce::String unit;
        if (n.contains ("Freq")) return v >= 1000 ? juce::String (v / 1000.0f, 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
        if (n.contains ("Hold") || n.contains ("Release")) unit = " ms";
        else if (n.contains ("Tempo")) unit = " BPM";
        else if (n.contains ("Ref Pitch")) unit = " Hz";
        else if (n.contains ("Gain") || n.contains ("Threshold") || n.contains ("Vol") || n.endsWith ("Low") || n.endsWith ("High") || (n.startsWith ("Mixer Vocal") && ! n.contains ("RVB")) || n == "Mixer Inst") unit = " dB";
        else if (n.contains ("Shift")) unit = " st";
        else if (n.endsWith (" Q") || n == "Expression Pedal") unit = "";
        else unit = "%";
        const float span = range.end - range.start;
        const int dec = span > 60 ? 0 : (span > 5 ? 1 : 2);
        return (unit == " dB" && v > 0 ? "+" : "") + juce::String (v, dec) + unit;
    }
    juce::Slider slider;

private:
    void fromParam (float v)
    {
        const juce::ScopedValueSetter<bool> s (updating, true);
        if (hasDef)
        {
            const float real = def.toReal (v);
            slider.setValue (real, juce::dontSendNotification);
        }
        else slider.setValue (v, juce::dontSendNotification);
        repaint();
    }
    void toParam()
    {
        if (hasDef) attachment->setValueAsPartOfGesture (def.toNorm ((float) slider.getValue()));
        else attachment->setValueAsPartOfGesture ((float) slider.getValue());
        repaint();
    }
    juce::RangedAudioParameter& param;
    ParamDef def; bool hasDef;
    juce::String name;
    bool updating = false;
    std::unique_ptr<juce::ParameterAttachment> attachment;
};

// ----------------------------------------------------------------------------------
class ParamToggle : public juce::Component
{
public:
    ParamToggle (juce::RangedAudioParameter& p, const juce::String& label, juce::Colour lampColour = col::cherry)
    {
        button.setButtonText (label);
        button.setColour (juce::ToggleButton::tickColourId, lampColour);
        attachment = std::make_unique<juce::ParameterAttachment> (p, [this] (float v) { button.setToggleState (v > 0.5f, juce::dontSendNotification); }, nullptr);
        button.onClick = [this] { attachment->setValueAsCompleteGesture (button.getToggleState() ? 1.0f : 0.0f); };
        button.setClickingTogglesState (true);
        addAndMakeVisible (button);
        attachment->sendInitialUpdate();
    }
    void resized() override { button.setBounds (getLocalBounds()); }
    juce::ToggleButton button;
private:
    std::unique_ptr<juce::ParameterAttachment> attachment;
};

// ----------------------------------------------------------------------------------
class ParamCombo : public juce::Component
{
public:
    ParamCombo (juce::RangedAudioParameter& p, const juce::String& label, const juce::StringArray& items, const ParamDef* d = nullptr)
        : title (label), hasDef (d != nullptr)
    {
        if (d) def = *d;
        box.addItemList (items, 1);
        attachment = std::make_unique<juce::ParameterAttachment> (p, [this] (float v)
        {
            const int idx = hasDef ? (int) def.toReal (v) : (int) std::round (v);
            box.setSelectedItemIndex (idx, juce::dontSendNotification);
        }, nullptr);
        box.onChange = [this]
        {
            const int idx = box.getSelectedItemIndex();
            if (idx < 0) return;
            if (hasDef) attachment->setValueAsCompleteGesture (def.toNorm ((float) idx));
            else attachment->setValueAsCompleteGesture ((float) idx);
        };
        addAndMakeVisible (box);
        attachment->sendInitialUpdate();
    }
    void paint (juce::Graphics& g) override { if (title.isNotEmpty()) Paint::engraved (g, title.toUpperCase(), getLocalBounds().removeFromTop (16).toFloat(), labelFont (10.5f)); }
    void resized() override { auto r = getLocalBounds(); if (title.isNotEmpty()) r.removeFromTop (17); box.setBounds (r.withSizeKeepingCentre (r.getWidth(), juce::jmin (28, r.getHeight()))); }
    juce::ComboBox box;
private:
    juce::String title; ParamDef def; bool hasDef;
    std::unique_ptr<juce::ParameterAttachment> attachment;
};

// ----------------------------------------------------------------------------------
// Analog VU meter with a needle and a cream scale behind glass.
class VUMeter : public juce::Component
{
public:
    explicit VUMeter (juce::String t) : title (std::move (t)) {}
    void setLevel (float lin)
    {
        const float db = 20.0f * std::log10 (std::max (lin, 1.0e-5f));
        const float target = juce::jlimit (0.0f, 1.0f, (db + 40.0f) / 43.0f);
        level += (target - level) * (target > level ? 0.45f : 0.12f);
        peakHold = db > -3.0f ? 1.0f : peakHold * 0.93f;
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (2);
        g.setColour (juce::Colour (0xff141414)); g.fillRoundedRectangle (r, 6);
        auto face = r.reduced (5);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff7e8bd), face.getCentreX(), face.getBottom(), juce::Colour (0xffd9c38c), face.getCentreX(), face.getY(), false));
        g.fillRoundedRectangle (face, 4);
        // backlight
        g.setGradientFill (juce::ColourGradient (col::amber.withAlpha (0.35f), face.getCentreX(), face.getBottom(), col::amber.withAlpha (0.0f), face.getCentreX(), face.getY(), true));
        g.fillRoundedRectangle (face, 4);
        const auto pivot = juce::Point<float> (face.getCentreX(), face.getBottom() + face.getHeight() * 0.35f);
        const float rad = face.getHeight() * 1.05f;
        const float a0 = -0.82f, a1 = 0.82f;
        // scale
        g.setColour (col::ink);
        for (int i = 0; i <= 10; ++i)
        {
            const float t = a0 + (a1 - a0) * i / 10.0f;
            const auto p1 = pivot.getPointOnCircumference (rad * 0.78f, t), p2 = pivot.getPointOnCircumference (rad * (i % 5 == 0 ? 0.70f : 0.73f), t);
            g.setColour (i >= 9 ? col::cherry : col::ink);
            g.drawLine ({ p1, p2 }, i % 5 == 0 ? 1.6f : 1.0f);
        }
        juce::Path redArc; redArc.addCentredArc (pivot.x, pivot.y, rad * 0.79f, rad * 0.79f, 0, a0 + (a1 - a0) * 0.9f, a1, true);
        g.setColour (col::cherry); g.strokePath (redArc, juce::PathStrokeType (3));
        g.setFont (labelFont (9));
        g.setColour (col::ink);
        g.drawText ("-20", juce::Rectangle<float> (0, 0, 30, 12).withCentre (pivot.getPointOnCircumference (rad * 0.62f, a0 + 0.1f)), juce::Justification::centred);
        g.drawText ("0", juce::Rectangle<float> (0, 0, 30, 12).withCentre (pivot.getPointOnCircumference (rad * 0.62f, a0 + (a1 - a0) * 0.9f)), juce::Justification::centred);
        g.setColour (col::cherry); g.drawText ("+", juce::Rectangle<float> (0, 0, 20, 12).withCentre (pivot.getPointOnCircumference (rad * 0.62f, a1 - 0.03f)), juce::Justification::centred);
        Paint::engraved (g, title, face.withTrimmedTop (face.getHeight() * 0.55f).withTrimmedBottom (4), labelFont (11), juce::Justification::centred, col::ink);
        // needle
        g.saveState(); g.reduceClipRegion (face.toNearestInt());
        const float ang = a0 + (a1 - a0) * level;
        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.drawLine ({ pivot.translated (2, 2), pivot.getPointOnCircumference (rad * 0.86f, ang).translated (2, 2) }, 1.5f);
        g.setColour (juce::Colour (0xff1a1a1a));
        g.drawLine ({ pivot, pivot.getPointOnCircumference (rad * 0.86f, ang) }, 1.6f);
        g.restoreState();
        // glass glare
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.22f), face.getX(), face.getY(), juce::Colours::white.withAlpha (0.0f), face.getX(), face.getCentreY(), false));
        g.fillRoundedRectangle (face.withHeight (face.getHeight() * 0.45f), 4);
        // peak lamp
        Paint::lamp (g, { face.getRight() - 13, face.getY() + 5, 8, 8 }, col::cherry, peakHold > 0.3f);
    }
private:
    juce::String title;
    float level = 0, peakHold = 0;
};

// ----------------------------------------------------------------------------------
// push key that reports long presses
class KeyButton : public juce::TextButton
{
public:
    KeyButton (const juce::String& t, juce::Colour c = col::cream) : juce::TextButton (t) { setColour (juce::TextButton::buttonColourId, c); }
    std::function<void()> onLongPress;
    std::function<void()> onShortPress;
    void mouseDown (const juce::MouseEvent& e) override { pressT = juce::Time::getMillisecondCounter(); longFired = false; juce::TextButton::mouseDown (e); startCheck(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        juce::TextButton::mouseUp (e);
        timer.stopTimer();
        if (! longFired && isMouseOver() && onShortPress) onShortPress();
    }
private:
    struct T : juce::Timer { std::function<void()> f; void timerCallback() override { stopTimer(); if (f) f(); } } timer;
    void startCheck() { timer.f = [this] { longFired = true; if (onLongPress) onLongPress(); }; timer.startTimer (650); }
    juce::uint32 pressT = 0; bool longFired = false;
};

// ----------------------------------------------------------------------------------
// big chrome stomp switch
class FootSwitch : public juce::Component, private juce::Timer
{
public:
    std::function<void()> onPress, onLongPress;
    juce::String label = "FS"; juce::String caption;
    bool lampOn = false; juce::Colour lampColour = col::cherry;
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        auto lcd = r.removeFromTop (30).reduced (6, 2);
        Paint::glassPanel (g, lcd, 4);
        Paint::glowText (g, caption, lcd.reduced (6, 0), displayFont (14), juce::Justification::centred);
        Paint::glassReflection (g, lcd, 4);
        auto lr = r.removeFromTop (16);
        Paint::lamp (g, juce::Rectangle<float> (10, 10).withCentre (lr.getCentre()), lampColour, lampOn);
        const float d = juce::jmin (r.getWidth(), r.getHeight()) * 0.78f;
        auto c = juce::Rectangle<float> (d, d).withCentre (r.getCentre());
        g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillEllipse (c.translated (2, 5));
        // hex nut
        juce::Path hex; hex.addPolygon (c.getCentre(), 6, d * 0.52f, 0.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white, c.getX(), c.getY(), juce::Colour (0xff585a5e), c.getRight(), c.getBottom(), false));
        g.fillPath (hex);
        g.setColour (juce::Colours::black.withAlpha (0.4f)); g.strokePath (hex, juce::PathStrokeType (1));
        auto cap = c.reduced (d * (down ? 0.2f : 0.17f));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff4f4f4), cap.getX(), cap.getY(), juce::Colour (0xff6a6c70), cap.getRight(), cap.getBottom(), true));
        g.fillEllipse (cap);
        g.setColour (juce::Colours::black.withAlpha (0.35f)); g.drawEllipse (cap, 1.2f);
        g.setColour (juce::Colours::white.withAlpha (0.5f)); g.fillEllipse (cap.reduced (cap.getWidth() * 0.3f).translated (-cap.getWidth() * 0.12f, -cap.getHeight() * 0.12f));
        Paint::engraved (g, label, r.removeFromBottom (14), labelFont (10.5f), juce::Justification::centred, juce::Colours::white.withAlpha (0.85f));
    }
    void mouseDown (const juce::MouseEvent&) override { down = true; longFired = false; startTimer (700); repaint(); }
    void mouseUp (const juce::MouseEvent&) override { down = false; stopTimer(); if (! longFired && onPress) onPress(); repaint(); }
private:
    void timerCallback() override { stopTimer(); longFired = true; if (onLongPress) onLongPress(); }
    bool down = false, longFired = false;
};
} // namespace provoc::ui
