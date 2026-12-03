// Editing decks: generic module deck (any model), harmony deck, input decks and EQ editor.
#pragma once
#include "Widgets.h"
#include "../PluginProcessor.h"

namespace provoc::ui
{
// ----------------------------------------------------------------------------------
class EqEditor : public juce::Component, private juce::Timer
{
public:
    EqEditor (ProVocProcessor& p, const char* pre, const juce::String& t) : proc (p), prefix (pre), title (t)
    {
        masterOn = std::make_unique<ParamToggle> (*proc.param (juce::String (prefix) + "_on"), "EQ ON", col::avocado);
        volume = std::make_unique<ParamKnob> (*proc.param (juce::String (prefix) + "_vol"), nullptr, false, col::avocado);
        volume->setLabel ("Volume");
        addAndMakeVisible (*masterOn); addAndMakeVisible (*volume);
        for (int b = 0; b < 8; ++b)
        {
            auto* btn = bandBtns.add (new juce::TextButton (shortName (b)));
            btn->setClickingTogglesState (false);
            btn->setColour (juce::TextButton::buttonColourId, col::creamDark);
            btn->onClick = [this, b] { selectBand (b); };
            addAndMakeVisible (btn);
        }
        resetBtn.setButtonText ("RESET BAND");
        resetBtn.onClick = [this]
        {
            for (auto* w : { "freq", "q", "gain" }) if (auto* pp = proc.param (ids::eq (prefix, band, w))) pp->setValueNotifyingHost (pp->getDefaultValue());
        };
        resetAll.setButtonText ("RESET ALL");
        resetAll.onClick = [this]
        {
            for (int b = 0; b < 8; ++b) for (auto* w : { "on", "freq", "q", "gain" }) if (auto* pp = proc.param (ids::eq (prefix, b, w))) pp->setValueNotifyingHost (pp->getDefaultValue());
            if (auto* pp = proc.param (juce::String (prefix) + "_vol")) pp->setValueNotifyingHost (pp->getDefaultValue());
        };
        addAndMakeVisible (resetBtn); addAndMakeVisible (resetAll);
        selectBand (2);
        startTimerHz (15);
    }
    static juce::String shortName (int b) { static const char* n[] = { "LO CUT", "LO SHF", "BELL 1", "BELL 2", "BELL 3", "BELL 4", "HI SHF", "HI CUT" }; return n[b]; }

    void selectBand (int b)
    {
        band = b;
        for (int i = 0; i < 8; ++i) bandBtns[i]->setToggleState (i == b, juce::dontSendNotification);
        bandOn = std::make_unique<ParamToggle> (*proc.param (ids::eq (prefix, b, "on")), "BAND ON", col::amber);
        freq = std::make_unique<ParamKnob> (*proc.param (ids::eq (prefix, b, "freq")), nullptr, false, col::avocado); freq->setLabel ("Freq");
        q = std::make_unique<ParamKnob> (*proc.param (ids::eq (prefix, b, "q")), nullptr, false, col::avocado); q->setLabel ("Q");
        gain = std::make_unique<ParamKnob> (*proc.param (ids::eq (prefix, b, "gain")), nullptr, false, col::avocado); gain->setLabel ("Gain");
        for (juce::Component* c : { (juce::Component*) bandOn.get(), (juce::Component*) freq.get(), (juce::Component*) q.get(), (juce::Component*) gain.get() }) addAndMakeVisible (c);
        resized();
    }
    void paint (juce::Graphics& g) override
    {
        Paint::engraved (g, title, getLocalBounds().removeFromTop (18).toFloat(), labelFont (13), juce::Justification::centredLeft);
        Paint::glassPanel (g, graph.toFloat(), 6);
        auto eq = proc.snapshotEq (prefix);
        eq.sr = proc.getSampleRateF();
        auto gr = graph.toFloat().reduced (6);
        // grid
        g.setColour (col::amberDim.withAlpha (0.35f));
        for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f }) { const float x = xOf (f, gr); g.drawVerticalLine ((int) x, gr.getY(), gr.getBottom()); }
        for (float d : { -12.0f, -6.0f, 0.0f, 6.0f, 12.0f }) g.drawHorizontalLine ((int) yOf (d, gr), gr.getX(), gr.getRight());
        g.setFont (displayFont (10)); g.setColour (col::amberDim);
        for (auto [f, s] : { std::pair<float, const char*> { 100, "100" }, { 1000, "1k" }, { 10000, "10k" } }) g.drawText (s, (int) xOf (f, gr) + 2, (int) gr.getBottom() - 12, 30, 12, juce::Justification::left);
        juce::Path p;
        for (int i = 0; i <= 200; ++i)
        {
            const float f = 20.0f * std::pow (1000.0f, i / 200.0f);
            const float m = eq.enabled ? eq.response (f) : 1.0f;
            const float y = yOf (juce::jlimit (-18.0f, 18.0f, 20.0f * std::log10 (std::max (1e-4f, m))), gr);
            if (i == 0) p.startNewSubPath (xOf (f, gr), y); else p.lineTo (xOf (f, gr), y);
        }
        g.setColour (col::amber.withAlpha (0.25f)); g.strokePath (p, juce::PathStrokeType (5));
        g.setColour (eq.enabled ? col::amber : col::amberDim); g.strokePath (p, juce::PathStrokeType (2));
        for (int b = 0; b < 8; ++b)
        {
            const auto& bd = eq.bands[(size_t) b];
            const float gy = (b == 0 || b == 7) ? 0.0f : bd.gain;
            const auto c = juce::Point<float> (xOf (bd.freq, gr), yOf (gy, gr));
            g.setColour (b == band ? col::amber : (bd.on ? col::amber.withAlpha (0.6f) : col::amberDim));
            g.drawEllipse (c.x - 6, c.y - 6, 12, 12, b == band ? 2.5f : 1.2f);
            g.setFont (displayFont (9)); g.drawText (juce::String (b + 1), (int) c.x - 6, (int) c.y - 6, 12, 12, juce::Justification::centred);
        }
        Paint::glassReflection (g, graph.toFloat(), 6);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        r.removeFromTop (20);
        auto right = r.removeFromRight (300);
        graph = r.reduced (4);
        auto top = right.removeFromTop (60);
        masterOn->setBounds (top.removeFromLeft (70));
        volume->setBounds (top.removeFromLeft (80));
        resetAll.setBounds (top.removeFromLeft (110).withSizeKeepingCentre (100, 28));
        auto bands = right.removeFromTop (64);
        for (int i = 0; i < 8; ++i) bandBtns[i]->setBounds (bands.getX() + (i % 4) * 75, bands.getY() + (i / 4) * 32, 72, 29);
        auto k = right.removeFromTop (110);
        if (bandOn) bandOn->setBounds (k.removeFromLeft (64));
        if (freq) freq->setBounds (k.removeFromLeft (78));
        if (q) q->setBounds (k.removeFromLeft (78));
        if (gain) gain->setBounds (k.removeFromLeft (78));
        resetBtn.setBounds (right.removeFromTop (34).withSizeKeepingCentre (120, 28));
    }
    void mouseDown (const juce::MouseEvent& e) override { dragBand = hitBand (e.position); if (dragBand >= 0) selectBand (dragBand); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragBand < 0) return;
        auto gr = graph.toFloat().reduced (6);
        const float f = 20.0f * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, (e.position.x - gr.getX()) / gr.getWidth()));
        const float db = juce::jlimit (-15.0f, 15.0f, 18.0f - 36.0f * (e.position.y - gr.getY()) / gr.getHeight());
        proc.setParamReal (ids::eq (prefix, dragBand, "freq"), f);
        if (dragBand != 0 && dragBand != 7) proc.setParamReal (ids::eq (prefix, dragBand, "gain"), db);
        proc.setParamReal (ids::eq (prefix, dragBand, "on"), 1.0f);
        if (proc.getParamReal (juce::String (prefix) + "_on") < 0.5f) proc.setParamReal (juce::String (prefix) + "_on", 1.0f);
    }
private:
    int hitBand (juce::Point<float> p)
    {
        auto eq = proc.snapshotEq (prefix); auto gr = graph.toFloat().reduced (6);
        for (int b = 0; b < 8; ++b)
        {
            const auto& bd = eq.bands[(size_t) b];
            if (juce::Point<float> (xOf (bd.freq, gr), yOf ((b == 0 || b == 7) ? 0.0f : bd.gain, gr)).getDistanceFrom (p) < 12) return b;
        }
        return -1;
    }
    static float xOf (float f, juce::Rectangle<float> r) { return r.getX() + r.getWidth() * std::log (f / 20.0f) / std::log (1000.0f); }
    static float yOf (float db, juce::Rectangle<float> r) { return r.getY() + r.getHeight() * (18.0f - db) / 36.0f; }
    void timerCallback() override { repaint (graph); }
    ProVocProcessor& proc; const char* prefix; juce::String title;
    std::unique_ptr<ParamToggle> masterOn, bandOn; std::unique_ptr<ParamKnob> volume, freq, q, gain;
    juce::OwnedArray<juce::TextButton> bandBtns;
    juce::TextButton resetBtn, resetAll;
    juce::Rectangle<int> graph;
    int band = 2, dragBand = -1;
};

// ----------------------------------------------------------------------------------
// Builds the knob deck for whatever model a module currently runs.
class ModuleDeck : public juce::Component, private juce::Timer
{
public:
    ModuleDeck (ProVocProcessor& p, int m) : proc (p), module (m)
    {
        modelBox.onChange = [this] { const int i = modelBox.getSelectedItemIndex(); if (i >= 0 && i != proc.getModel (module)) proc.setModel (module, i, true); };
        for (auto& md : models (module)) modelBox.addItem (md.name, modelBox.getNumItems() + 1);
        prev.setButtonText ("<"); next.setButtonText (">");
        prev.onClick = [this] { step (-1); }; next.onClick = [this] { step (1); };
        power.setButtonText ("POWER");
        power.setClickingTogglesState (true);
        power.setColour (juce::TextButton::buttonColourId, col::module (module));
        power.onClick = [this] { proc.setModuleOn (module, power.getToggleState()); };
        for (juce::Component* c : { (juce::Component*) &modelBox, (juce::Component*) &prev, (juce::Component*) &next, (juce::Component*) &power }) addAndMakeVisible (c);
        rebuild();
        startTimerHz (10);
    }
    std::function<void (juce::Graphics&, juce::Rectangle<int>)> extraHeader;
    std::function<void()> onModelChanged;

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        auto head = r.removeFromTop (44);
        g.setColour (col::module (module)); g.fillRoundedRectangle (head.removeFromLeft (8).reduced (0, 6), 3);
        Paint::engraved (g, juce::String (moduleLabel (module)), head.removeFromLeft (130).withTrimmedLeft (8), labelFont (18), juce::Justification::centredLeft);
        const auto& md = models (module)[(size_t) proc.getModel (module)];
        g.setFont (labelFont (12, false)); g.setColour (col::inkSoft);
        g.drawText (md.blurb, blurbArea, juce::Justification::centredLeft);
        if (module == M_MORPH || module == M_HARMONY)
        {
            g.setColour (col::inkSoft);
        }
        // separating rule
        g.setColour (col::ink.withAlpha (0.25f)); g.drawHorizontalLine (44, 6, (float) getWidth() - 6);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto head = r.removeFromTop (44).reduced (0, 6);
        head.removeFromLeft (140);
        prev.setBounds (head.removeFromLeft (30)); head.removeFromLeft (4);
        modelBox.setBounds (head.removeFromLeft (220)); head.removeFromLeft (4);
        next.setBounds (head.removeFromLeft (30)); head.removeFromLeft (10);
        power.setBounds (head.removeFromRight (90));
        blurbArea = head.reduced (6, 0);
        layoutControls (r.reduced (4, 6));
    }

private:
    void step (int d)
    {
        const int n = (int) models (module).size();
        proc.setModel (module, (proc.getModel (module) + d + n) % n, true);
    }
    void rebuild()
    {
        controls.clear();
        builtModel = proc.getModel (module);
        modelBox.setSelectedItemIndex (builtModel, juce::dontSendNotification);
        const auto& md = models (module)[(size_t) builtModel];
        for (int s = 0; s < (int) md.params.size(); ++s)
        {
            const auto& pd = md.params[(size_t) s];
            auto* prm = proc.param (ids::slot (module, s));
            juce::Component* c;
            if (pd.toggle) c = new ParamToggle (*prm, pd.name.toUpperCase(), col::module (module));
            else if (pd.choices.size() > 5) c = new ParamCombo (*prm, pd.name, pd.choices, &pd);
            else c = new ParamKnob (*prm, &pd, false, col::module (module) == col::cream ? col::tangerine : col::module (module));
            controls.add (c);
            addAndMakeVisible (c);
        }
        resized(); repaint();
        if (onModelChanged) onModelChanged();
    }
    void layoutControls (juce::Rectangle<int> r)
    {
        const int n = controls.size();
        if (n == 0) return;
        const int perRow = n <= 8 ? n : (n + 1) / 2;
        const int rows = n <= 8 ? 1 : 2;
        const int cw = juce::jmin (100, r.getWidth() / juce::jmax (1, perRow));
        const int ch = juce::jmin (140, r.getHeight() / rows);
        for (int i = 0; i < n; ++i)
        {
            const int row = i / perRow, colI = i % perRow;
            const int inRow = juce::jmin (perRow, n - row * perRow);
            const int x0 = r.getX() + (r.getWidth() - inRow * cw) / 2;
            auto cell = juce::Rectangle<int> (x0 + colI * cw, r.getY() + row * ch + (rows == 1 ? (r.getHeight() - ch) / 2 : 0), cw, ch);
            if (dynamic_cast<ParamCombo*> (controls[i])) cell = cell.withSizeKeepingCentre (cw, 56);
            if (dynamic_cast<ParamToggle*> (controls[i])) cell = cell.withSizeKeepingCentre (cw, 70);
            controls[i]->setBounds (cell.reduced (3));
        }
    }
    void timerCallback() override
    {
        if (proc.getModel (module) != builtModel) rebuild();
        const bool on = proc.isModuleOn (module);
        if (power.getToggleState() != on) power.setToggleState (on, juce::dontSendNotification);
    }
    ProVocProcessor& proc; int module;
    juce::ComboBox modelBox; juce::TextButton prev, next, power;
    juce::OwnedArray<juce::Component> controls;
    juce::Rectangle<int> blurbArea;
    int builtModel = -1;
};

// ----------------------------------------------------------------------------------
class KeyControlStrip : public juce::Component
{
public:
    explicit KeyControlStrip (ProVocProcessor& p)
        : mode (*p.param ("keyMode"), "Key Mode", keyModeChoices()), key (*p.param ("key"), "Key", noteNames()), scale (*p.param ("scale"), "Scale", scaleChoices())
    { addAndMakeVisible (mode); addAndMakeVisible (key); addAndMakeVisible (scale); }
    void resized() override { auto r = getLocalBounds(); const int w = r.getWidth() / 3; mode.setBounds (r.removeFromLeft (w).reduced (3)); key.setBounds (r.removeFromLeft (w).reduced (3)); scale.setBounds (r.reduced (3)); }
    ParamCombo mode, key, scale;
};

// ----------------------------------------------------------------------------------
class HarmonyDeck : public juce::Component, private juce::Timer
{
public:
    explicit HarmonyDeck (ProVocProcessor& p) : proc (p), keyStrip (p),
        presetBox (*p.param ("harm_preset"), "", [] { juce::StringArray s; for (auto& h : harmonyPresets()) s.add (h.name); return s; }())
    {
        power.setButtonText ("POWER"); power.setClickingTogglesState (true);
        power.setColour (juce::TextButton::buttonColourId, col::module (M_HARMONY));
        power.onClick = [this] { proc.setModuleOn (M_HARMONY, power.getToggleState()); };
        addAndMakeVisible (power); addAndMakeVisible (presetBox); addAndMakeVisible (keyStrip);
        for (int t = 0; t < 4; ++t)
        {
            auto* b = tabs.add (new juce::TextButton (t < 3 ? "VOICE " + juce::String (t + 1) : "MIX"));
            b->setColour (juce::TextButton::buttonColourId, col::creamDark);
            b->onClick = [this, t] { showTab (t); };
            addAndMakeVisible (b);
        }
        showTab (0);
        startTimerHz (10);
    }
    void paint (juce::Graphics& g) override
    {
        auto head = getLocalBounds().removeFromTop (44).toFloat();
        g.setColour (col::module (M_HARMONY)); g.fillRoundedRectangle (head.removeFromLeft (8).reduced (0, 6), 3);
        Paint::engraved (g, "HARMONY", head.removeFromLeft (130).withTrimmedLeft (8), labelFont (18), juce::Justification::centredLeft);
        g.setColour (col::ink.withAlpha (0.25f)); g.drawHorizontalLine (44, 6, (float) getWidth() - 6);
        if (blocked)
        {
            g.setColour (col::cherry); g.setFont (labelFont (12));
            g.drawText ("MORPH is running a non AT-Tune algorithm - HARMONY is disabled", getLocalBounds().removeFromBottom (18), juce::Justification::centred);
        }
    }
    void resized() override
    {
        auto r = getLocalBounds();
        auto head = r.removeFromTop (44).reduced (0, 6);
        head.removeFromLeft (140);
        presetBox.setBounds (head.removeFromLeft (220));
        power.setBounds (head.removeFromRight (90));
        head.removeFromRight (10);
        keyStrip.setBounds (getLocalBounds().removeFromTop (100).withTrimmedTop (44).removeFromRight (0));
        auto tabRow = r.removeFromTop (36).reduced (6, 3);
        for (int t = 0; t < 4; ++t) tabs[t]->setBounds (tabRow.removeFromLeft (100).reduced (2, 0));
        tabRow.removeFromLeft (10);
        keyStrip.setBounds (tabRow.withHeight (52).translated (0, -14));
        body = r.reduced (6);
        layoutBody();
    }
private:
    void showTab (int t)
    {
        tab = t;
        for (int i = 0; i < 4; ++i) tabs[i]->setToggleState (i == t, juce::dontSendNotification);
        controls.clear();
        auto add = [this] (juce::Component* c) { controls.add (c); addAndMakeVisible (c); };
        const auto acc = col::mustard;
        if (t < 3)
        {
            add (new ParamToggle (*proc.param (ids::hv (t, "on")), "VOICE ON", acc));
            add (new ParamCombo (*proc.param (ids::hv (t, "mode")), "Mode", harmonyModeChoices()));
            add (new ParamCombo (*proc.param (ids::hv (t, "interval")), "Interval", harmonyIntervalChoices()));
            add (new ParamKnob (*proc.param (ids::hv (t, "shift")), nullptr, false, acc));
            add (new ParamCombo (*proc.param (ids::hv (t, "note")), "Note (Fixed)", noteNames()));
            add (new ParamKnob (*proc.param (ids::hv (t, "formant")), nullptr, false, acc));
            add (new ParamKnob (*proc.param (ids::hv (t, "pan")), nullptr, false, acc));
            add (new ParamKnob (*proc.param (ids::hv (t, "low")), nullptr, false, acc));
            add (new ParamKnob (*proc.param (ids::hv (t, "high")), nullptr, false, acc));
            add (new ParamKnob (*proc.param (ids::hv (t, "level")), nullptr, false, acc));
            static const char* labs[] = { "", "", "", "Shift", "", "Formant", "Pan", "Low", "High", "Level" };
            for (int i = 0; i < controls.size(); ++i) if (auto* k = dynamic_cast<ParamKnob*> (controls[i])) k->setLabel (labs[i]);
        }
        else
        {
            add (new ParamKnob (*proc.param ("harm_mix"), nullptr, false, acc));
            for (int v = 0; v < 3; ++v) add (new ParamKnob (*proc.param (ids::hv (v, "level")), nullptr, false, acc));
            add (new ParamKnob (*proc.param ("harm_humanize"), nullptr, false, acc));
            static const char* labs[] = { "Mix", "Level 1", "Level 2", "Level 3", "Humanize" };
            for (int i = 0; i < controls.size(); ++i) if (auto* k = dynamic_cast<ParamKnob*> (controls[i])) k->setLabel (labs[i]);
        }
        layoutBody();
    }
    void layoutBody()
    {
        const int n = controls.size(); if (n == 0) return;
        const int cw = juce::jmin (100, body.getWidth() / n);
        int x = body.getX() + (body.getWidth() - cw * n) / 2;
        for (int i = 0; i < n; ++i)
        {
            auto cell = juce::Rectangle<int> (x + i * cw, body.getY() + 20, cw, 130);
            if (dynamic_cast<ParamCombo*> (controls[i])) cell = cell.withSizeKeepingCentre (cw, 56);
            if (dynamic_cast<ParamToggle*> (controls[i])) cell = cell.withSizeKeepingCentre (cw, 70);
            controls[i]->setBounds (cell.reduced (3));
        }
    }
    void timerCallback() override
    {
        const bool on = proc.isModuleOn (M_HARMONY);
        if (power.getToggleState() != on) power.setToggleState (on, juce::dontSendNotification);
        const bool b = proc.isModuleOn (M_MORPH) && proc.getModel (M_MORPH) != 0;
        if (b != blocked) { blocked = b; repaint(); }
    }
    ProVocProcessor& proc;
    KeyControlStrip keyStrip;
    ParamCombo presetBox;
    juce::TextButton power;
    juce::OwnedArray<juce::TextButton> tabs;
    juce::OwnedArray<juce::Component> controls;
    juce::Rectangle<int> body;
    int tab = 0; bool blocked = false;
};

// ----------------------------------------------------------------------------------
// Microphone / instrument input section (Gate, Anti-FB, De-Esser, Pre-EQ)
class InputDeck : public juce::Component, private juce::Timer
{
public:
    InputDeck (ProVocProcessor& p, bool inst) : proc (p), isInst (inst), eq (p, inst ? "ieq" : "vpeq", inst ? "INSTRUMENT EQ" : "VOCAL PRE-EQ")
    {
        auto acc = col::tangerine;
        auto add = [this] (juce::Component* c) { controls.add (c); addAndMakeVisible (c); };
        auto knob = [&] (const char* id, const char* lab) { auto* k = new ParamKnob (*proc.param (id), nullptr, false, acc); k->setLabel (lab); return k; };
        if (! inst)
        {
            add (new ParamToggle (*proc.param ("gateOn"), "GATE", acc)); add (knob ("gateThresh", "Threshold")); add (knob ("gateHold", "Hold")); add (knob ("gateRel", "Release"));
            add (new ParamToggle (*proc.param ("afbOn"), "ANTI-FB", acc)); add (knob ("afbSens", "Sensitivity"));
            add (new ParamToggle (*proc.param ("deessOn"), "DE-ESSER", acc)); add (knob ("deessAmt", "Amount"));
        }
        else
        {
            add (new ParamToggle (*proc.param ("iGateOn"), "GATE", acc)); add (knob ("iGateThresh", "Threshold")); add (knob ("iGateHold", "Hold")); add (knob ("iGateRel", "Release"));
            add (new ParamToggle (*proc.param ("iAfbOn"), "ANTI-FB", acc)); add (knob ("iAfbSens", "Sensitivity"));
            add (new ParamCombo (*proc.param ("instType"), "Inst In", juce::StringArray { "E.Guitar", "A.Guitar", "Line" }));
        }
        for (int t = 0; t < 2; ++t)
        {
            auto* b = tabs.add (new juce::TextButton (t == 0 ? (inst ? "GATE / ANTI-FB" : "GATE / ANTI-FB / DE-ESS") : (inst ? "INST EQ" : "VOCAL PRE-EQ")));
            b->setColour (juce::TextButton::buttonColourId, col::creamDark);
            b->onClick = [this, t] { show (t); };
            addAndMakeVisible (b);
        }
        addChildComponent (eq);
        show (0);
        startTimerHz (8);
    }
    void paint (juce::Graphics& g) override
    {
        auto head = getLocalBounds().removeFromTop (44).toFloat();
        g.setColour (col::tangerine); g.fillRoundedRectangle (head.removeFromLeft (8).reduced (0, 6), 3);
        Paint::engraved (g, isInst ? "INST INPUT" : "MIC INPUT", head.removeFromLeft (160).withTrimmedLeft (8), labelFont (18), juce::Justification::centredLeft);
        if (! isInst && tab == 0)
        {
            g.setFont (displayFont (12)); g.setColour (col::inkSoft);
            g.drawText ("Feedback notches active: " + juce::String (proc.afbNotches.load()), head.removeFromRight (260), juce::Justification::centredRight);
        }
        g.setColour (col::ink.withAlpha (0.25f)); g.drawHorizontalLine (44, 6, (float) getWidth() - 6);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        auto head = r.removeFromTop (44).reduced (0, 8);
        head.removeFromLeft (180);
        for (auto* t : tabs) t->setBounds (head.removeFromLeft (190).reduced (3, 0));
        auto body = r.reduced (8);
        eq.setBounds (body);
        const int n = controls.size();
        const int cw = juce::jmin (96, body.getWidth() / juce::jmax (1, n));
        int x = body.getX() + (body.getWidth() - cw * n) / 2;
        for (int i = 0; i < n; ++i)
        {
            auto cell = juce::Rectangle<int> (x + i * cw, body.getY() + 30, cw, 130);
            if (dynamic_cast<ParamToggle*> (controls[i])) cell = cell.withSizeKeepingCentre (cw, 70);
            if (dynamic_cast<ParamCombo*> (controls[i])) cell = cell.withSizeKeepingCentre (cw, 56);
            controls[i]->setBounds (cell.reduced (3));
        }
    }
private:
    void show (int t)
    {
        tab = t;
        for (int i = 0; i < tabs.size(); ++i) tabs[i]->setToggleState (i == t, juce::dontSendNotification);
        for (auto* c : controls) c->setVisible (t == 0);
        eq.setVisible (t == 1);
        repaint();
    }
    void timerCallback() override { if (! isInst && tab == 0) repaint (0, 0, getWidth(), 44); }
    ProVocProcessor& proc; bool isInst;
    EqEditor eq;
    juce::OwnedArray<juce::Component> controls;
    juce::OwnedArray<juce::TextButton> tabs;
    int tab = 0;
};
} // namespace provoc::ui
