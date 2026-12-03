// Main pages: VOCAL, INST, MIXER, LOOPER, SETUP + preset browser and tuner overlays.
#pragma once
#include "Decks.h"
#include "../PresetManager.h"

namespace provoc::ui
{
// ----------------------------------------------------------------------------------
// Row of illuminated "organ tab" module switches. Click toggles, the arrow selects for editing.
class ModuleRow : public juce::Component, private juce::Timer
{
public:
    ModuleRow (ProVocProcessor& p, std::vector<int> mods, int inputId) : proc (p), list (std::move (mods)), inputSlot (inputId) { startTimerHz (12); }
    std::function<void (int)> onSelect;   // -1 = input section
    int selected = M_MORPH;

    void paint (juce::Graphics& g) override
    {
        const int n = (int) list.size() + 1;
        const float w = (float) getWidth() / (float) n;
        for (int i = 0; i < n; ++i)
        {
            auto r = juce::Rectangle<float> (i * w, 0, w, (float) getHeight()).reduced (3, 2);
            const bool isInput = i == 0;
            const int m = isInput ? -1 : list[(size_t) i - 1];
            const bool on = isInput ? true : proc.isModuleOn (m);
            const bool sel = m == selected;
            const bool blocked = m == M_HARMONY && proc.isModuleOn (M_MORPH) && proc.getModel (M_MORPH) != 0;
            const juce::Colour c = isInput ? col::creamDark : col::module (m);
            // lamp
            Paint::lamp (g, juce::Rectangle<float> (10, 10).withCentre ({ r.getCentreX(), r.getY() + 8 }), blocked ? col::amber : col::cherry, on && ! isInput);
            auto tabR = r.withTrimmedTop (18);
            const float depth = on ? 2.0f : 6.0f;
            g.setColour (juce::Colours::black.withAlpha (0.55f)); g.fillRoundedRectangle (tabR.translated (0, 2), 6);
            auto face = tabR.withTrimmedBottom (depth).translated (0, on ? 2.0f : 0.0f);
            g.setGradientFill (juce::ColourGradient (c.brighter (on ? 0.35f : 0.05f), face.getX(), face.getY(), c.darker (on ? 0.0f : 0.35f), face.getX(), face.getBottom(), false));
            g.fillRoundedRectangle (face, 6);
            g.setColour (c.darker (0.6f)); g.fillRoundedRectangle (face.withTop (face.getBottom() - 4).withHeight (depth + 4), 4);
            g.setGradientFill (juce::ColourGradient (c.brighter (on ? 0.35f : 0.05f), face.getX(), face.getY(), c.darker (on ? 0.0f : 0.35f), face.getX(), face.getBottom(), false));
            g.fillRoundedRectangle (face.withTrimmedBottom (3), 6);
            if (sel) { g.setColour (col::amber); g.drawRoundedRectangle (face.expanded (1.5f), 7, 2.5f); }
            const auto txt = c.getPerceivedBrightness() > 0.55f ? col::ink : juce::Colours::white;
            g.setColour (txt.withAlpha (on ? 1.0f : 0.6f));
            g.setFont (labelFont (12));
            juce::String label = isInput ? juce::String (inputSlot == 0 ? "MIC IN" : "INST IN") : juce::String (moduleLabel (m));
            g.drawFittedText (label, face.reduced (3).withTrimmedBottom (face.getHeight() * 0.35f).toNearestInt(), juce::Justification::centred, 2);
            if (! isInput)
            {
                g.setFont (labelFont (9.5f, false));
                juce::String sub = m == M_HARMONY ? harmonyPresets()[(size_t) juce::jlimit (0, 15, (int) proc.getParamReal ("harm_preset"))].name : models (m)[(size_t) proc.getModel (m)].name;
                g.drawFittedText (sub, face.reduced (3).withTrimmedTop (face.getHeight() * 0.55f).toNearestInt(), juce::Justification::centred, 2);
            }
            else
            {
                g.setFont (labelFont (9.5f, false));
                g.drawFittedText ("tap to edit", face.reduced (3).withTrimmedTop (face.getHeight() * 0.55f).toNearestInt(), juce::Justification::centred, 1);
            }
        }
    }
    void mouseDown (const juce::MouseEvent& e) override { downT = juce::Time::getMillisecondCounter(); downIdx = idxAt (e.x); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const int i = idxAt (e.x);
        if (i != downIdx || i < 0) return;
        const bool longPress = juce::Time::getMillisecondCounter() - downT > 450;
        if (i == 0) { selected = -1; if (onSelect) onSelect (-1); repaint(); return; }
        const int m = list[(size_t) i - 1];
        if (longPress || e.mods.isRightButtonDown() || e.getNumberOfClicks() > 1 || e.y > getHeight() * 0.65f) { selected = m; if (onSelect) onSelect (m); }
        else { proc.setModuleOn (m, ! proc.isModuleOn (m)); selected = m; if (onSelect) onSelect (m); }
        repaint();
    }
private:
    int idxAt (int x) const { const int n = (int) list.size() + 1; const int i = x * n / juce::jmax (1, getWidth()); return i >= 0 && i < n ? i : -1; }
    void timerCallback() override { repaint(); }
    ProVocProcessor& proc; std::vector<int> list; int inputSlot;
    juce::uint32 downT = 0; int downIdx = -1;
};

// ----------------------------------------------------------------------------------
class VocalPage : public juce::Component
{
public:
    explicit VocalPage (ProVocProcessor& p) : proc (p), row (p, { M_EQ, M_COMP, M_MORPH, M_HARMONY, M_BOOST, M_DOUBLE, M_FX, M_DELAY, M_RVB }, 0)
    {
        addAndMakeVisible (row);
        row.onSelect = [this] (int m) { select (m); };
        select (M_MORPH);
    }
    void select (int m)
    {
        deck.reset(); keyStrip.reset();
        if (m == -1) deck = std::make_unique<InputDeck> (proc, false);
        else if (m == M_HARMONY) deck = std::make_unique<HarmonyDeck> (proc);
        else deck = std::make_unique<ModuleDeck> (proc, m);
        if (m == M_MORPH) { keyStrip = std::make_unique<KeyControlStrip> (proc); addAndMakeVisible (*keyStrip); }
        addAndMakeVisible (*deck);
        row.selected = m;
        resized();
    }
    void paint (juce::Graphics& g) override { Paint::enamel (g, deckArea.toFloat().expanded (4), col::cream, 10); }
    void resized() override
    {
        auto r = getLocalBounds();
        row.setBounds (r.removeFromTop (78));
        r.removeFromTop (10);
        deckArea = r.reduced (6, 2);
        if (deck) deck->setBounds (deckArea.reduced (8, 4));
        if (keyStrip) keyStrip->setBounds (deckArea.reduced (8, 4).removeFromBottom (54).removeFromRight (420));
        repaint();
    }
private:
    ProVocProcessor& proc;
    ModuleRow row;
    std::unique_ptr<juce::Component> deck;
    std::unique_ptr<KeyControlStrip> keyStrip;
    juce::Rectangle<int> deckArea;
};

// ----------------------------------------------------------------------------------
class InstPage : public juce::Component
{
public:
    explicit InstPage (ProVocProcessor& p) : proc (p), row (p, { M_INST, M_IFX }, 1)
    {
        addAndMakeVisible (row);
        row.onSelect = [this] (int m) { select (m); };
        select (M_INST);
    }
    void select (int m)
    {
        deck.reset();
        if (m == -1) deck = std::make_unique<InputDeck> (proc, true);
        else deck = std::make_unique<ModuleDeck> (proc, m);
        addAndMakeVisible (*deck);
        row.selected = m;
        resized();
    }
    void paint (juce::Graphics& g) override
    {
        Paint::enamel (g, deckArea.toFloat().expanded (4), col::cream, 10);
        auto info = getLocalBounds().removeFromTop (78).removeFromRight (getWidth() - rowW).reduced (12, 6).toFloat();
        g.setFont (labelFont (11, false)); g.setColour (col::cream.withAlpha (0.9f));
        g.drawFittedText ("The instrument path runs in parallel to the vocal. Connect it via the plug-in's side-chain input "
                          "(or 'Left=Mic, Right=Inst' input routing). INST FX > Vocal Wah follows your VOICE. Vocal and instrument share the RVB BUS.",
                          info.toNearestInt(), juce::Justification::centredLeft, 4);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        auto top = r.removeFromTop (78);
        rowW = 420;
        row.setBounds (top.removeFromLeft (rowW));
        r.removeFromTop (10);
        deckArea = r.reduced (6, 2);
        if (deck) deck->setBounds (deckArea.reduced (8, 4));
        repaint();
    }
private:
    ProVocProcessor& proc;
    ModuleRow row;
    std::unique_ptr<juce::Component> deck;
    juce::Rectangle<int> deckArea;
    int rowW = 420;
};

// ----------------------------------------------------------------------------------
// MIXER: console faders for the main levels across presets
class MixerPage : public juce::Component, private juce::Timer
{
public:
    explicit MixerPage (ProVocProcessor& p) : proc (p) { build(); startTimerHz (5); }
    void paint (juce::Graphics& g) override
    {
        Paint::enamel (g, getLocalBounds().toFloat().reduced (6), col::cream, 10);
        Paint::engraved (g, "MIXER", getLocalBounds().toFloat().reduced (20, 12).removeFromTop (20), labelFont (16), juce::Justification::centredLeft);
        g.setFont (labelFont (11, false)); g.setColour (col::inkSoft);
        g.drawText ("Quick levels - BOOST / HARMONY / DELAY faders drive the main control of the active algorithm", getLocalBounds().reduced (20, 12).removeFromTop (20), juce::Justification::centredRight);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (20).withTrimmedTop (24);
        const int n = faders.size();
        const int w = r.getWidth() / juce::jmax (1, n);
        for (int i = 0; i < n; ++i)
        {
            auto cell = r.withX (r.getX() + i * w).withWidth (w);
            faders[i]->setBounds (cell.removeFromTop (cell.getHeight() - 44).reduced (6, 0));
            if (buttons[i]) buttons[i]->setBounds (cell.reduced (8, 6));
        }
    }
private:
    void build()
    {
        faders.clear(); buttons.clear();
        builtBoost = proc.getModel (M_BOOST); builtDelay = proc.getModel (M_DELAY);
        auto add = [this] (juce::RangedAudioParameter* prm, const ParamDef* d, const juce::String& lab, int module, juce::Colour c)
        {
            auto* k = new ParamKnob (*prm, d, true, c); k->setLabel (lab); faders.add (k); addAndMakeVisible (k);
            juce::TextButton* b = nullptr;
            if (module >= 0)
            {
                b = new juce::TextButton ("ON");
                b->setClickingTogglesState (true);
                b->setColour (juce::TextButton::buttonColourId, col::module (module));
                b->onClick = [this, module, b] { proc.setModuleOn (module, b->getToggleState()); };
                addAndMakeVisible (b);
            }
            buttons.add (b);
            moduleOf.add (module);
        };
        moduleOf.clear();
        add (proc.param ("mix_vocal"), nullptr, "Vocal", -1, col::cherry);
        {
            const auto& md = models (M_BOOST)[(size_t) builtBoost];
            add (proc.param (ids::slot (M_BOOST, 0)), &md.params[0], "Boost", M_BOOST, col::plum);
        }
        add (proc.param ("harm_mix"), nullptr, "Harmony", M_HARMONY, col::mustard);
        {
            const auto& md = models (M_DELAY)[(size_t) builtDelay];
            int mi = md.indexOf ("Mix"); if (mi < 0) mi = 0;
            add (proc.param (ids::slot (M_DELAY, mi)), &md.params[(size_t) mi], "Delay", M_DELAY, col::avocado);
        }
        add (proc.param ("mix_vrvb"), nullptr, "Vocal RVB", M_RVB, col::walnut);
        add (proc.param ("mix_inst"), nullptr, "Inst", -1, col::teal);
        add (proc.param ("mix_irvb"), nullptr, "Inst RVB", M_RVB, col::walnut);
        add (proc.param ("presetVol"), nullptr, "Preset Vol", -1, col::ink);
        resized();
    }
    void timerCallback() override
    {
        if (proc.getModel (M_BOOST) != builtBoost || proc.getModel (M_DELAY) != builtDelay) build();
        for (int i = 0; i < buttons.size(); ++i)
            if (buttons[i] && moduleOf[i] >= 0) buttons[i]->setToggleState (proc.isModuleOn (moduleOf[i]), juce::dontSendNotification);
    }
    ProVocProcessor& proc;
    juce::OwnedArray<ParamKnob> faders; juce::OwnedArray<juce::TextButton> buttons; juce::Array<int> moduleOf;
    int builtBoost = -1, builtDelay = -1;
};

// ----------------------------------------------------------------------------------
class LooperPage : public juce::Component, private juce::Timer
{
public:
    explicit LooperPage (ProVocProcessor& p) : proc (p)
    {
        auto setup = [this] (KeyButton& b, juce::Colour c) { b.setColour (juce::TextButton::buttonColourId, c); addAndMakeVisible (b); };
        setup (recPlay, col::cherry); setup (stop, col::cream); setup (clear, col::creamDark); setup (undo, col::mustard);
        recPlay.onShortPress = [this] { proc.looperCommand (1); };
        stop.onShortPress = [this] { proc.looperCommand (2); };
        clear.onLongPress = [this] { proc.looperCommand (3); };
        clear.onShortPress = [this] { hint = "Hold CLEAR to erase the loop"; };
        undo.onShortPress = [this] { proc.looperCommand (4); };
        startTimerHz (20);
    }
    void visibilityChanged() override { if (isVisible()) proc.ensureLooper(); }
    void paint (juce::Graphics& g) override
    {
        Paint::enamel (g, getLocalBounds().toFloat().reduced (6), col::cream, 10);
        Paint::engraved (g, "LOOPER  -  90 SEC STEREO", getLocalBounds().toFloat().reduced (20, 12).removeFromTop (20), labelFont (16), juce::Justification::centredLeft);
        Paint::glassPanel (g, screen.toFloat(), 8);
        static const char* names[] = { "EMPTY", "RECORDING", "PLAYING", "OVERDUBBING", "STOPPED" };
        const int st = proc.looper.state.load();
        auto s = screen.toFloat().reduced (18, 10);
        Paint::glowText (g, names[st], s.removeFromTop (44), displayFont (34), juce::Justification::centredLeft, st == 1 || st == 3 ? juce::Colour (0xffff6a4a) : col::amber);
        const float secs = st == 1 ? proc.looper.recordedSeconds() : proc.looper.seconds();
        Paint::glowText (g, juce::String (secs, 1) + " s   /   90.0 s", s.removeFromTop (30), displayFont (20), juce::Justification::centredLeft);
        auto bar = s.removeFromTop (26).reduced (0, 6);
        g.setColour (col::amberDim); g.drawRoundedRectangle (bar, 4, 1.5f);
        const float frac = st == 1 ? secs / 90.0f : proc.looper.position();
        g.setColour (col::amber); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, frac)).reduced (2), 3);
        g.setFont (displayFont (13)); g.setColour (col::amberDim);
        g.drawText (hint.isNotEmpty() ? hint : juce::String ("FS1 rec / play / overdub    FS2 stop    hold CLEAR to erase    UNDO removes last overdub"), s.removeFromTop (24), juce::Justification::centredLeft);
        Paint::glassReflection (g, screen.toFloat(), 8);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (24).withTrimmedTop (24);
        screen = r.removeFromTop (170);
        r.removeFromTop (20);
        const int w = r.getWidth() / 4;
        for (auto* b : { &recPlay, &stop, &clear, &undo }) b->setBounds (r.removeFromLeft (w).reduced (10, 8).withHeight (70));
    }
private:
    void timerCallback() override { repaint(); }
    ProVocProcessor& proc;
    KeyButton recPlay { "REC / PLAY" }, stop { "STOP" }, clear { "CLEAR (hold)" }, undo { "UNDO / REDO" };
    juce::Rectangle<int> screen; juce::String hint;
};

// ----------------------------------------------------------------------------------
class SetupPage : public juce::Component
{
public:
    explicit SetupPage (ProVocProcessor& p) : proc (p), geq (p, "geq", "GLOBAL EQ  (applies to the whole output)")
    {
        const char* names[] = { "KEY & TEMPO", "I/O & MIDI", "GLOBAL EQ", "EXP PEDAL", "FOOTSWITCH", "TUNER & INFO" };
        for (int i = 0; i < 6; ++i)
        {
            auto* b = tabs.add (new juce::TextButton (names[i]));
            b->setColour (juce::TextButton::buttonColourId, col::creamDark);
            b->onClick = [this, i] { show (i); };
            addAndMakeVisible (b);
        }
        addChildComponent (geq);
        show (0);
    }
    void paint (juce::Graphics& g) override
    {
        Paint::enamel (g, body.toFloat().expanded (6), col::cream, 10);
        if (tab == 1)
        {
            auto r = body.reduced (12).removeFromBottom (110).toFloat();
            g.setFont (labelFont (11, false)); g.setColour (col::inkSoft);
            g.drawFittedText ("MIDI (any channel): Program Change selects presets (CC14 bank: 0=F, 1=U001-100, 2=U101-200). CC15 preset vol, CC16 EXP, CC17 scale, CC18 key, "
                              "CC19 SNAP, CC20/21 preset -/+, CC22 footswitch mode, CC53-61 module on/off, CC63-67 looper, CC68/69 tempo, CC70 tap. "
                              "Notes drive MIDI Vocal, MIDI carriers and MIDI key mode. "
                              "Pitch latency is reported to your DAW for automatic compensation.", r.toNearestInt(), juce::Justification::topLeft, 6);
        }
        if (tab == 5)
        {
            auto r = body.reduced (16).withTrimmedTop (150).toFloat();
            g.setFont (labelFont (12, false)); g.setColour (col::inkSoft);
            g.drawFittedText ("ProVoc 1.0  -  vocal processor plug-in modelled on the feature set of a modern vocal multi-effects pedal.\n"
                              "Factory presets F001-F100, user presets U001-U200 and song lists are kept in Documents/ProVoc.\n"
                              "Tuner / Talk: press FS2+FS3 (or the TUNER key). Vocal goes dry for talk-over, the INST input is tuned.\n"
                              "Looper: FS1+FS2 (or the LOOPER page). SNAP: FS3 in Preset mode toggles a second set of module switches.",
                              r.toNearestInt(), juce::Justification::topLeft, 8);
        }
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 4);
        auto t = r.removeFromTop (36);
        const int w = t.getWidth() / tabs.size();
        for (auto* b : tabs) b->setBounds (t.removeFromLeft (w).reduced (3, 2));
        r.removeFromTop (8);
        body = r.reduced (6, 4);
        geq.setBounds (body.reduced (10));
        layout();
    }
private:
    void show (int i)
    {
        tab = i;
        for (int k = 0; k < tabs.size(); ++k) tabs[k]->setToggleState (k == i, juce::dontSendNotification);
        controls.clear();
        geq.setVisible (i == 2);
        auto add = [this] (juce::Component* c) { controls.add (c); addAndMakeVisible (c); return c; };
        auto knob = [&] (const char* id, const char* lab) { auto* k = new ParamKnob (*proc.param (id), nullptr, false, col::teal); k->setLabel (lab); return k; };
        if (i == 0)
        {
            add (new KeyControlStrip (proc));
            add (knob ("tempo", "Tempo"));
            add (new ParamToggle (*proc.param ("hostSync"), "SYNC TO HOST", col::teal));
            auto* tap = new KeyButton ("TAP", col::mustard); tap->onShortPress = [this] { proc.tapTempo(); }; add (tap);
            auto* gt = new juce::ToggleButton ("GLOBAL TEMPO"); gt->setToggleState ((bool) proc.extra.getProperty ("globalTempo", false), juce::dontSendNotification);
            gt->onClick = [this, gt] { proc.extra.setProperty ("globalTempo", gt->getToggleState(), nullptr); };
            gt->setColour (juce::ToggleButton::tickColourId, col::teal);
            add (gt);
        }
        else if (i == 1)
        {
            add (knob ("inGain", "Mic Gain"));
            add (new ParamToggle (*proc.param ("micBoost"), "MIC BOOST +20", col::cherry));
            add (knob ("instGain", "Inst Gain"));
            add (new ParamCombo (*proc.param ("instType"), "Inst In", { "E.Guitar", "A.Guitar", "Line" }));
            add (new ParamCombo (*proc.param ("inRouting"), "Input Routing", { "Main=Mic, Sidechain=Inst", "Left=Mic, Right=Inst" }));
            add (new ParamCombo (*proc.param ("outRouting"), "Output Routing", { "Stereo Mix", "Vocal L / Inst R", "Vocal Only", "Inst Only" }));
            add (new ParamToggle (*proc.param ("lowLatency"), "LOW LATENCY", col::teal));
        }
        else if (i == 3)
        {
            add (knob ("exp", "EXP Pedal"));
            for (int k = 0; k < 4; ++k) add (new ExpRow (proc, k));
        }
        else if (i == 4)
        {
            add (new ParamCombo (*proc.param ("fsMode"), "Footswitch Mode", { "Preset", "Control" }));
            for (int k = 0; k < 3; ++k) add (new FsRow (proc, k));
        }
        else if (i == 5)
        {
            add (knob ("tunerRef", "Ref Pitch"));
            add (new ParamCombo (*proc.param ("tunerInstMode"), "Tuner Inst Mode", { "Mute", "Effect" }));
            auto* reset = new KeyButton ("RESET FACTORY PRESETS (hold)", col::creamDark);
            reset->onLongPress = [this] { proc.presets->resetFactory(); };
            add (reset);
        }
        layout(); repaint();
    }
    void layout()
    {
        auto r = body.reduced (16);
        if (tab == 0)
        {
            if (controls.size() < 5) return;
            controls[0]->setBounds (r.removeFromTop (60).removeFromLeft (520));
            r.removeFromTop (20);
            auto row = r.removeFromTop (130);
            controls[1]->setBounds (row.removeFromLeft (110));
            controls[2]->setBounds (row.removeFromLeft (110).withSizeKeepingCentre (110, 70));
            controls[3]->setBounds (row.removeFromLeft (120).withSizeKeepingCentre (100, 50));
            controls[4]->setBounds (row.removeFromLeft (130).withSizeKeepingCentre (120, 70));
        }
        else if (tab == 1)
        {
            auto row = r.removeFromTop (130);
            const int ws[] = { 100, 110, 100, 130, 220, 200, 110 };
            for (int k = 0; k < controls.size(); ++k)
            {
                auto cell = row.removeFromLeft (ws[k]);
                if (dynamic_cast<ParamCombo*> (controls[k])) cell = cell.withSizeKeepingCentre (cell.getWidth() - 8, 56);
                if (dynamic_cast<ParamToggle*> (controls[k])) cell = cell.withSizeKeepingCentre (cell.getWidth(), 70);
                controls[k]->setBounds (cell);
            }
        }
        else if (tab == 3 || tab == 4)
        {
            if (controls.isEmpty()) return;
            auto left = r.removeFromLeft (150);
            controls[0]->setBounds (left.removeFromTop (tab == 3 ? 130 : 60));
            for (int k = 1; k < controls.size(); ++k) controls[k]->setBounds (r.removeFromTop (tab == 3 ? 62 : 70).reduced (0, 4));
        }
        else if (tab == 5)
        {
            auto row = r.removeFromTop (130);
            if (controls.size() >= 3)
            {
                controls[0]->setBounds (row.removeFromLeft (110));
                controls[1]->setBounds (row.removeFromLeft (170).withSizeKeepingCentre (160, 56));
                controls[2]->setBounds (row.removeFromLeft (300).withSizeKeepingCentre (280, 40));
            }
        }
    }

    // EXP target row: target parameter, min, max, curve
    struct ExpRow : juce::Component
    {
        ExpRow (ProVocProcessor& p, int k) : proc (p), idx (k)
        {
            target.addItem ("-- none --", 1);
            for (int i = 0; i < (int) proc.paramList.size(); ++i) target.addItem (proc.paramList[(size_t) i]->getName (60), i + 2);
            auto& t = proc.expTargets[(size_t) k];
            target.setSelectedId (t.param.load() + 2, juce::dontSendNotification);
            target.onChange = [this] { proc.expTargets[(size_t) idx].param = target.getSelectedId() - 2; };
            for (auto* s : { &lo, &hi })
            {
                s->setSliderStyle (juce::Slider::LinearHorizontal); s->setRange (0, 1, 0.01); s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 50, 20);
                s->setColour (juce::Slider::textBoxTextColourId, col::ink);
                s->setColour (juce::Slider::trackColourId, col::teal);
                s->setColour (juce::Slider::thumbColourId, col::teal);
            }
            lo.setValue (t.lo.load(), juce::dontSendNotification); hi.setValue (t.hi.load(), juce::dontSendNotification);
            lo.onValueChange = [this] { proc.expTargets[(size_t) idx].lo = (float) lo.getValue(); };
            hi.onValueChange = [this] { proc.expTargets[(size_t) idx].hi = (float) hi.getValue(); };
            curve.addItemList (ProVocProcessor::expCurveNames(), 1);
            curve.setSelectedItemIndex (t.curve.load(), juce::dontSendNotification);
            curve.onChange = [this] { proc.expTargets[(size_t) idx].curve = curve.getSelectedItemIndex(); };
            for (juce::Component* c : { (juce::Component*) &target, (juce::Component*) &lo, (juce::Component*) &hi, (juce::Component*) &curve }) addAndMakeVisible (c);
        }
        void paint (juce::Graphics& g) override
        {
            Paint::engraved (g, "TARGET " + juce::String (idx + 1), getLocalBounds().removeFromLeft (80).toFloat(), labelFont (12), juce::Justification::centredLeft);
            g.setFont (labelFont (10)); g.setColour (col::inkSoft);
            g.drawText ("MIN", 390, 0, 30, getHeight(), juce::Justification::centredLeft);
            g.drawText ("MAX", 590, 0, 30, getHeight(), juce::Justification::centredLeft);
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (0, 10);
            r.removeFromLeft (80);
            target.setBounds (r.removeFromLeft (300)); r.removeFromLeft (40);
            lo.setBounds (r.removeFromLeft (160)); r.removeFromLeft (40);
            hi.setBounds (r.removeFromLeft (160)); r.removeFromLeft (20);
            curve.setBounds (r.removeFromLeft (110));
        }
        ProVocProcessor& proc; int idx;
        juce::ComboBox target, curve; juce::Slider lo, hi;
    };

    // footswitch control-mode assignment row
    struct FsRow : juce::Component
    {
        FsRow (ProVocProcessor& p, int k) : proc (p), fs (k)
        {
            for (int m = 0; m < kNumModules; ++m)
            {
                auto* b = btns.add (new juce::TextButton (moduleLabel (m)));
                b->setColour (juce::TextButton::buttonColourId, col::module (m));
                b->onClick = [this, m] { proc.extra.setProperty ("fs" + juce::String (fs), m, nullptr); refresh(); };
                addAndMakeVisible (b);
            }
            refresh();
        }
        void refresh() { const int a = proc.extra.getProperty ("fs" + juce::String (fs), defaultFs (fs)); for (int m = 0; m < btns.size(); ++m) btns[m]->setToggleState (m == a, juce::dontSendNotification); }
        static int defaultFs (int k) { static const int d[] = { M_HARMONY, M_DELAY, M_RVB }; return d[k]; }
        void paint (juce::Graphics& g) override { Paint::engraved (g, "FS " + juce::String (fs + 1), getLocalBounds().removeFromLeft (60).toFloat(), labelFont (14), juce::Justification::centredLeft); }
        void resized() override
        {
            auto r = getLocalBounds().reduced (0, 8); r.removeFromLeft (60);
            const int w = r.getWidth() / btns.size();
            for (auto* b : btns) b->setBounds (r.removeFromLeft (w).reduced (2, 0));
        }
        ProVocProcessor& proc; int fs; juce::OwnedArray<juce::TextButton> btns;
    };

    ProVocProcessor& proc;
    EqEditor geq;
    juce::OwnedArray<juce::TextButton> tabs;
    juce::OwnedArray<juce::Component> controls;
    juce::Rectangle<int> body;
    int tab = 0;
};

// ----------------------------------------------------------------------------------
// Preset / song-list browser overlay
class PresetBrowser : public juce::Component, private juce::ListBoxModel, private juce::ChangeListener
{
public:
    explicit PresetBrowser (ProVocProcessor& p) : proc (p), pm (*p.presets)
    {
        presetList.setModel (this);
        presetList.setRowHeight (24);
        presetList.setColour (juce::ListBox::backgroundColourId, col::glass);
        addAndMakeVisible (presetList);
        listModel.owner = this;
        lists.setModel (&listModel);
        lists.setRowHeight (26);
        addAndMakeVisible (lists);
        auto mk = [this] (const char* t, std::function<void()> f, juce::Colour c = col::cream) { auto* b = buttons.add (new juce::TextButton (t)); b->onClick = std::move (f); b->setColour (juce::TextButton::buttonColourId, c); addAndMakeVisible (b); };
        mk ("LOAD", [this] { const int r = presetList.getSelectedRow(); if (r >= 0) pm.load (rowToPreset (r)); }, col::mustard);
        mk ("SAVE HERE", [this] { const int r = presetList.getSelectedRow(); if (r >= 0) askName (rowToPreset (r)); }, col::cherry);
        mk ("COPY", [this] { const int r = presetList.getSelectedRow(); if (r >= 0) pm.copy (rowToPreset (r)); });
        mk ("PASTE", [this] { const int r = presetList.getSelectedRow(); if (r >= 0) pm.paste (rowToPreset (r)); });
        mk ("DELETE", [this] { const int r = presetList.getSelectedRow(); if (r < 0) return; if (activeList() >= 0) pm.toggleInList (activeList(), rowToPreset (r)); else pm.remove (rowToPreset (r)); });
        mk ("MOVE UP", [this] { moveSel (-1); });
        mk ("MOVE DOWN", [this] { moveSel (1); });
        mk ("ADD TO LIST", [this] { addToList(); });
        mk ("NEW LIST", [this] { askListName (-1); });
        mk ("RENAME LIST", [this] { if (activeList() >= 0) askListName (activeList()); });
        mk ("DELETE LIST", [this] { if (activeList() >= 0) { pm.removeList (activeList()); pm.activeList = -1; } });
        mk ("CLOSE", [this] { setVisible (false); }, col::creamDark);
        pm.addChangeListener (this);
    }
    ~PresetBrowser() override { pm.removeChangeListener (this); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.55f));
        Paint::enamel (g, panel.toFloat(), col::cream, 12);
        Paint::engraved (g, "PRESETS & SONG LISTS", panel.toFloat().reduced (16, 10).removeFromTop (22), labelFont (16), juce::Justification::centredLeft);
        g.setFont (labelFont (11)); g.setColour (col::inkSoft);
        g.drawText ("SONG LISTS", lists.getBounds().translated (0, -18).withHeight (16), juce::Justification::centredLeft);
        g.drawText (activeList() >= 0 ? "PRESETS IN \"" + pm.lists[(size_t) activeList()].name + "\"" : juce::String ("ALL PRESETS (F001-F100 factory, U001-U200 user)"),
                    presetList.getBounds().translated (0, -18).withHeight (16), juce::Justification::centredLeft);
    }
    void resized() override
    {
        panel = getLocalBounds().reduced (30, 16);
        auto r = panel.reduced (16).withTrimmedTop (44);
        auto right = r.removeFromRight (150);
        auto left = r.removeFromLeft (200);
        lists.setBounds (left.reduced (4));
        presetList.setBounds (r.reduced (8, 4));
        for (auto* b : buttons) b->setBounds (right.removeFromTop (36).reduced (4, 3));
    }
    void visibilityChanged() override { if (isVisible()) refresh(); }
    void refresh() { presetList.updateContent(); lists.updateContent(); lists.selectRow (pm.activeList + 1, true, true); presetList.repaint(); repaint(); }
    std::function<void()> onClose;

private:
    int activeList() const { return pm.activeList; }
    int rowToPreset (int row) const
    {
        if (activeList() >= 0) { const auto& v = pm.lists[(size_t) activeList()].presets; return row < (int) v.size() ? v[(size_t) row] : 0; }
        return row;
    }
    int getNumRows() override { return activeList() >= 0 ? (int) pm.lists[(size_t) activeList()].presets.size() : PresetManager::kTotal; }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool sel) override
    {
        const int idx = rowToPreset (row);
        if (sel) { g.setColour (col::amberDim); g.fillRect (0, 0, w, h); }
        const bool cur = idx == pm.current;
        g.setFont (displayFont (14));
        g.setColour (cur ? juce::Colour (0xffffe0a0) : (pm.isEmptyUser (idx) ? col::amberDim : col::amber));
        g.drawText (PresetManager::slotLabel (idx), 8, 0, 60, h, juce::Justification::centredLeft);
        g.drawText (pm.nameOf (idx) + (cur ? "   <" : ""), 70, 0, w - 80, h, juce::Justification::centredLeft);
    }
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { pm.load (rowToPreset (row)); }
    void moveSel (int d)
    {
        const int r = presetList.getSelectedRow(); if (r < 0) return;
        if (activeList() >= 0)
        {
            auto& v = pm.lists[(size_t) activeList()].presets;
            const int t = r + d; if (t < 0 || t >= (int) v.size()) return;
            std::swap (v[(size_t) r], v[(size_t) t]); pm.moveList (activeList(), activeList());
            presetList.selectRow (t);
        }
        else
        {
            const int t = r + d; if (t < 0 || t >= PresetManager::kTotal) return;
            pm.move (r, t); presetList.selectRow (t);
        }
    }
    void addToList()
    {
        const int r = presetList.getSelectedRow(); if (r < 0 || pm.lists.empty()) return;
        juce::PopupMenu m;
        for (int i = 0; i < (int) pm.lists.size(); ++i) m.addItem (i + 1, pm.lists[(size_t) i].name);
        const int preset = rowToPreset (r);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (buttons[7]), [this, preset] (int res) { if (res > 0) pm.toggleInList (res - 1, preset); });
    }
    void askName (int slot)
    {
        auto* w = new juce::AlertWindow ("Save preset", "Save to " + PresetManager::slotLabel (slot), juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", pm.nameOf (slot).startsWith ("--") ? pm.nameOf (pm.current) : pm.nameOf (slot), "Name");
        w->addButton ("SAVE", 1); w->addButton ("CANCEL", 0);
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w, slot] (int res) { if (res == 1) pm.save (slot, w->getTextEditorContents ("name")); }), true);
    }
    void askListName (int idx)
    {
        auto* w = new juce::AlertWindow (idx < 0 ? "New song list" : "Rename song list", "", juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", idx < 0 ? "New List" : pm.lists[(size_t) idx].name, "Name");
        w->addButton ("OK", 1); w->addButton ("CANCEL", 0);
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w, idx] (int res)
        {
            if (res != 1) return;
            if (idx < 0) pm.addList (w->getTextEditorContents ("name")); else pm.renameList (idx, w->getTextEditorContents ("name"));
        }), true);
    }
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }

    struct ListModel : juce::ListBoxModel
    {
        PresetBrowser* owner = nullptr;
        int getNumRows() override { return (int) owner->pm.lists.size() + 1; }
        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool sel) override
        {
            if (sel) { g.setColour (col::amberDim); g.fillRect (0, 0, w, h); }
            g.setFont (displayFont (14)); g.setColour (col::amber);
            juce::String t = row == 0 ? juce::String ("All Presets") : owner->pm.lists[(size_t) row - 1].name + "  (" + juce::String ((int) owner->pm.lists[(size_t) row - 1].presets.size()) + ")";
            g.drawText (t, 8, 0, w - 10, h, juce::Justification::centredLeft);
        }
        void selectedRowsChanged (int row) override
        {
            if (row < 0) return;
            owner->pm.activeList = row - 1;
            owner->pm.songListMode = row > 0;
            owner->presetList.updateContent(); owner->presetList.repaint(); owner->repaint();
        }
    } listModel;

    ProVocProcessor& proc; PresetManager& pm;
    juce::ListBox presetList, lists;
    juce::OwnedArray<juce::TextButton> buttons;
    juce::Rectangle<int> panel;
};

// ----------------------------------------------------------------------------------
class TunerOverlay : public juce::Component, private juce::Timer
{
public:
    explicit TunerOverlay (ProVocProcessor& p) : proc (p) { startTimerHz (25); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        Paint::glassPanel (g, r, 8);
        const float hz = proc.tunerHz.load();
        const float ref = proc.getParamReal ("tunerRef");
        Paint::glowText (g, "TUNER  /  TALK", r.reduced (14, 6).removeFromTop (24), displayFont (16), juce::Justification::centredLeft);
        Paint::glowText (g, "A=" + juce::String ((int) ref) + "   INST: " + juce::String (proc.getParamReal ("tunerInstMode") > 0.5f ? "EFFECT" : "MUTE"), r.reduced (14, 6).removeFromTop (24), displayFont (14), juce::Justification::centredRight);
        if (hz > 20)
        {
            const float midi = 69.0f + 12.0f * std::log2 (hz / ref);
            const int n = (int) std::lround (midi);
            const float cents = (midi - (float) n) * 100.0f;
            shown += (cents - shown) * 0.3f;
            Paint::glowText (g, noteNames()[(n % 12 + 12) % 12] + juce::String (n / 12 - 1), r.withSizeKeepingCentre (200, 70).translated (0, -10), displayFont (58), juce::Justification::centred,
                             std::abs (cents) < 4 ? juce::Colour (0xff9dff8a) : col::amber);
            auto bar = r.reduced (40, 0).removeFromBottom (34).reduced (0, 8);
            g.setColour (col::amberDim);
            for (int i = -5; i <= 5; ++i) { const float x = bar.getCentreX() + bar.getWidth() * 0.5f * i / 5.0f; g.drawVerticalLine ((int) x, bar.getY(), bar.getBottom()); }
            const float x = bar.getCentreX() + bar.getWidth() * 0.5f * juce::jlimit (-50.0f, 50.0f, shown) / 50.0f;
            g.setColour (std::abs (cents) < 4 ? juce::Colour (0xff9dff8a) : col::amber); g.fillRoundedRectangle (x - 4, bar.getY() - 4, 8, bar.getHeight() + 8, 3);
            g.setFont (displayFont (12)); g.setColour (col::amber);
            g.drawText ((cents >= 0 ? "+" : "") + juce::String (cents, 1) + " ct", bar.translated (0, -22).withHeight (16), juce::Justification::centred);
        }
        else Paint::glowText (g, "play a string on INST IN", r.reduced (14).withTrimmedTop (40), displayFont (18), juce::Justification::centred, col::amberDim);
        Paint::glassReflection (g, r, 8);
    }
private:
    void timerCallback() override { repaint(); }
    ProVocProcessor& proc; float shown = 0;
};
} // namespace provoc::ui
