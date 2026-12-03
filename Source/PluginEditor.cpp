#include "PluginEditor.h"

namespace provoc
{
using namespace ui;

// The whole device, drawn at a fixed design size and scaled to the window.
class ProVocPanel : public juce::Component, private juce::Timer, private juce::ChangeListener
{
public:
    explicit ProVocPanel (ProVocProcessor& p)
        : proc (p), vocal (p), inst (p), mixer (p), looperPage (p), setup (p), browser (p), tunerView (p),
          micGain (*p.param ("inGain"), nullptr, false, col::cherry), instGain (*p.param ("instGain"), nullptr, false, col::teal),
          volume (*p.param ("presetVol"), nullptr, false, col::cherry),
          boostT (*p.param ("micBoost"), "+20 dB", col::cherry), gateT (*p.param ("gateOn"), "GATE", col::cherry),
          afbT (*p.param ("afbOn"), "ANTI-FB", col::cherry), deessT (*p.param ("deessOn"), "DE-ESS", col::cherry),
          instType (*p.param ("instType"), "Inst In", { "E.Guitar", "A.Guitar", "Line" }),
          vuIn ("MIC"), vuInst ("INST"), vuL ("OUT L"), vuR ("OUT R")
    {
        micGain.setLabel ("Mic Gain"); instGain.setLabel ("Inst Gain"); volume.setLabel ("Volume");
        for (juce::Component* c : { (juce::Component*) &micGain, (juce::Component*) &instGain, (juce::Component*) &volume, (juce::Component*) &boostT, (juce::Component*) &gateT,
                                    (juce::Component*) &afbT, (juce::Component*) &deessT, (juce::Component*) &instType, (juce::Component*) &vuIn, (juce::Component*) &vuInst,
                                    (juce::Component*) &vuL, (juce::Component*) &vuR })
            addAndMakeVisible (c);

        const char* pageNames[] = { "VOCAL", "INST", "MIXER", "LOOPER", "SETUP" };
        juce::Component* pages[] = { &vocal, &inst, &mixer, &looperPage, &setup };
        for (int i = 0; i < 5; ++i)
        {
            auto* b = pageBtns.add (new juce::TextButton (pageNames[i]));
            b->setColour (juce::TextButton::buttonColourId, juce::Colour (0xffd8d8d4));
            b->onClick = [this, i] { showPage (i); };
            addAndMakeVisible (b);
            addChildComponent (pages[i]);
            pageComps.add (pages[i]);
        }
        auto key = [this] (KeyButton& b, juce::Colour c) { b.setColour (juce::TextButton::buttonColourId, c); addAndMakeVisible (b); };
        key (prevBtn, juce::Colour (0xffd8d8d4)); key (nextBtn, juce::Colour (0xffd8d8d4)); key (saveBtn, col::cherry); key (listBtn, juce::Colour (0xffd8d8d4));
        key (snapBtn, col::mustard); key (tapBtn, juce::Colour (0xffd8d8d4)); key (tunerBtn, col::teal); key (looperBtn, col::cherry); key (songBtn, juce::Colour (0xffd8d8d4));
        key (listPrev, juce::Colour (0xffd8d8d4)); key (listNext, juce::Colour (0xffd8d8d4));
        prevBtn.onShortPress = [this] { proc.presets->step (-1); };
        nextBtn.onShortPress = [this] { proc.presets->step (1); };
        saveBtn.onShortPress = [this] { askSave(); };
        saveBtn.onLongPress = [this] { proc.presets->save (proc.presets->current, proc.presets->nameOf (proc.presets->current)); };
        listBtn.onShortPress = [this] { browser.setVisible (true); browser.toFront (true); };
        snapBtn.onShortPress = [this] { proc.toggleSnap(); };
        tapBtn.onShortPress = [this] { proc.tapTempo(); };
        tunerBtn.onShortPress = [this] { toggleTuner(); };
        looperBtn.onShortPress = [this] { showPage (3); };
        songBtn.setClickingTogglesState (false);
        songBtn.onShortPress = [this] { auto& pm = *proc.presets; pm.songListMode = ! pm.songListMode; if (pm.songListMode && pm.activeList < 0 && ! pm.lists.empty()) pm.activeList = 0; if (! pm.songListMode) pm.activeList = -1; repaint(); };
        listPrev.onShortPress = [this] { cycleList (-1); };
        listNext.onShortPress = [this] { cycleList (1); };

        for (int i = 0; i < 3; ++i)
        {
            auto* f = fs.add (new FootSwitch());
            f->label = "FS " + juce::String (i + 1);
            f->onPress = [this, i] { footPress (i, false); };
            f->onLongPress = [this, i] { footPress (i, true); };
            addAndMakeVisible (f);
        }
        addChildComponent (tunerView);
        addChildComponent (browser);
        proc.presets->addChangeListener (this);
        showPage (0);
        startTimerHz (30);
    }
    ~ProVocPanel() override { proc.presets->removeChangeListener (this); }

    // ---------------------------------------------------------------------------------
    void paint (juce::Graphics& g) override
    {
        const auto W = (float) getWidth(), H = (float) getHeight();
        // chassis: cream enamel body
        g.setGradientFill (juce::ColourGradient (col::cream.darker (0.02f), 0, 0, col::creamDark, 0, H, false));
        g.fillAll();
        // subtle enamel speckle
        juce::Random rnd (11);
        for (int i = 0; i < 1400; ++i) { g.setColour (col::ink.withAlpha (0.025f)); g.fillRect (rnd.nextFloat() * W, rnd.nextFloat() * H, 1.0f, 1.0f); }

        // walnut cheeks
        Paint::wood (g, { 0, 0, 30, H }, 4); Paint::wood (g, { W - 30, 0, 30, H }, 9);
        // header bar (brushed aluminium)
        auto header = juce::Rectangle<float> (30, 0, W - 60, 72);
        Paint::brushed (g, header);
        g.setColour (juce::Colours::black.withAlpha (0.4f)); g.drawHorizontalLine (72, 30, W - 30);
        // logo nameplate
        auto plate = juce::Rectangle<float> (60, 12, 300, 48);
        g.setGradientFill (juce::ColourGradient (col::walnutDk, plate.getX(), plate.getY(), col::walnut, plate.getX(), plate.getBottom(), false));
        g.fillRoundedRectangle (plate, 6);
        g.setColour (juce::Colour (0xffc9a45a)); g.drawRoundedRectangle (plate.reduced (2), 5, 1.5f);
        g.setFont (scriptFont (34));
        g.setColour (juce::Colours::black.withAlpha (0.5f)); g.drawText ("ProVoc", plate.translated (2, 2).withTrimmedLeft (18), juce::Justification::centredLeft);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff6e3a8), 0, plate.getY(), juce::Colour (0xffb7872e), 0, plate.getBottom(), false));
        g.drawText ("ProVoc", plate.withTrimmedLeft (18), juce::Justification::centredLeft);
        g.setFont (labelFont (10)); g.setColour (juce::Colour (0xffe7cf92));
        g.drawText ("PV-66", plate.withTrimmedRight (14).withTrimmedTop (8), juce::Justification::topRight);
        g.drawText ("STEREO", plate.withTrimmedRight (14).withTrimmedBottom (8), juce::Justification::bottomRight);
        Paint::engraved (g, juce::String ("VOCAL LABORATORY  -  PITCH  -  HARMONY  -  MORPH  -  ECHO  -  REVERB"), { 380, 14, 600, 22 }, labelFont (13), juce::Justification::centredLeft, juce::Colour (0xff2e2e2e));
        Paint::engraved (g, "Solid-state electronic vocal processor  -  Hi-Fi 32-bit", { 380, 38, 600, 18 }, labelFont (11, false), juce::Justification::centredLeft, juce::Colour (0xff4a4a4a));
        // pilot lamp
        Paint::lamp (g, { W - 80, 26, 20, 20 }, col::cherry, true);
        Paint::engraved (g, "POWER", { W - 130, 50, 120, 14 }, labelFont (9), juce::Justification::centred, juce::Colour (0xff333333));
        for (auto pt : { juce::Point<float> (42, 10), { W - 42, 10 }, { 42, 62 }, { W - 42, 62 } }) Paint::screw (g, pt, 5);

        // side panels
        Paint::enamel (g, leftCol.toFloat(), col::creamDark, 10);
        Paint::enamel (g, rightCol.toFloat(), col::creamDark, 10);
        Paint::engraved (g, "INPUT", leftCol.toFloat().removeFromTop (26), labelFont (14));
        Paint::engraved (g, "OUTPUT", rightCol.toFloat().removeFromTop (26), labelFont (14));
        // main deck backdrop (dark walnut inset)
        g.setColour (col::walnutDk); g.fillRoundedRectangle (centre.toFloat().expanded (6), 12);
        Paint::wood (g, centre.toFloat().expanded (4), 21);

        // display glass
        Paint::glassPanel (g, display.toFloat(), 10);
        drawDisplay (g, display.toFloat());
        Paint::glassReflection (g, display.toFloat(), 10);

        // footswitch deck
        auto foot = juce::Rectangle<float> (30, (float) footTop, W - 60, H - footTop);
        Paint::brushed (g, foot, juce::Colour (0xff57534c));
        g.setColour (juce::Colours::black.withAlpha (0.6f)); g.drawHorizontalLine (footTop, 30, W - 30);
        Paint::engraved (g, footModeText(), { 60, (float) footTop + 8, 400, 18 }, labelFont (12), juce::Justification::centredLeft, juce::Colour (0xffe8e0cc));
        g.setFont (labelFont (10, false)); g.setColour (juce::Colour (0xffcfc6b0));
        g.drawText ("Hold FS1: Preset/Control mode    Hold FS3: Tap tempo    FS1+FS2: Looper    FS2+FS3: Tuner", juce::Rectangle<float> (60, (float) footTop + 26, 520, 16), juce::Justification::centredLeft);
        for (auto pt : { juce::Point<float> (44, (float) footTop + 12), { W - 44, (float) footTop + 12 }, { 44, H - 12 }, { W - 44, H - 12 } }) Paint::screw (g, pt, 5);
    }

    void resized() override
    {
        const int W = getWidth();
        leftCol = { 40, 84, 196, 556 };
        rightCol = { W - 236, 84, 196, 556 };
        centre = { 250, 84, W - 500, 556 };
        footTop = 652;
        display = centre.withHeight (128).reduced (8, 8);
        // left column
        auto l = leftCol.reduced (10).withTrimmedTop (22);
        vuIn.setBounds (l.removeFromTop (96));
        micGain.setBounds (l.removeFromTop (128).withSizeKeepingCentre (120, 128));
        auto tg = l.removeFromTop (72);
        const int tw = tg.getWidth() / 4;
        boostT.setBounds (tg.removeFromLeft (tw)); gateT.setBounds (tg.removeFromLeft (tw)); afbT.setBounds (tg.removeFromLeft (tw)); deessT.setBounds (tg);
        l.removeFromTop (6);
        vuInst.setBounds (l.removeFromTop (78));
        auto il = l.removeFromTop (120);
        instGain.setBounds (il.removeFromLeft (il.getWidth() / 2));
        instType.setBounds (il.withSizeKeepingCentre (il.getWidth(), 56));
        // right column
        auto r = rightCol.reduced (10).withTrimmedTop (22);
        auto vus = r.removeFromTop (96);
        vuL.setBounds (vus.removeFromLeft (vus.getWidth() / 2).reduced (1, 0)); vuR.setBounds (vus.reduced (1, 0));
        volume.setBounds (r.removeFromTop (128).withSizeKeepingCentre (120, 128));
        r.removeFromTop (6);
        auto rr = r.removeFromTop (48); snapBtn.setBounds (rr.removeFromLeft (rr.getWidth() / 2).reduced (3)); tapBtn.setBounds (rr.reduced (3));
        rr = r.removeFromTop (48); tunerBtn.setBounds (rr.removeFromLeft (rr.getWidth() / 2).reduced (3)); looperBtn.setBounds (rr.reduced (3));
        statusArea = r.reduced (2, 8);
        // display controls
        auto d = display.reduced (12, 8);
        auto drow = d.removeFromBottom (30);
        prevBtn.setBounds (display.getX() + 12, display.getY() + 34, 30, 30);
        nextBtn.setBounds (display.getX() + 330, display.getY() + 34, 30, 30);
        auto btns = drow.removeFromRight (230);
        saveBtn.setBounds (btns.removeFromRight (70).reduced (2, 0));
        listBtn.setBounds (btns.removeFromRight (90).reduced (2, 0));
        songBtn.setBounds (btns.removeFromRight (66).reduced (2, 0));
        listPrev.setBounds (drow.getX() + 0, drow.getY(), 28, 28);
        listNext.setBounds (drow.getX() + 230, drow.getY(), 28, 28);
        // page tabs
        auto tabs = centre.withTrimmedTop (128).removeFromTop (40).reduced (10, 4);
        const int pw = tabs.getWidth() / 5;
        for (auto* b : pageBtns) b->setBounds (tabs.removeFromLeft (pw).reduced (3, 0));
        auto pageArea = centre.withTrimmedTop (172).reduced (4, 4);
        for (auto* c : pageComps) c->setBounds (pageArea);
        tunerView.setBounds (display);
        // footswitches
        const int fy = footTop + 40;
        const int fx[] = { W / 2 - 330, W / 2 - 80, W / 2 + 170 };
        for (int i = 0; i < 3; ++i) fs[i]->setBounds (fx[i], fy, 160, getHeight() - fy - 4);
        browser.setBounds (getLocalBounds().withTrimmedTop (72));
    }

    void debugShow (int page, int sub)
    {
        if (page == 9) { browser.setVisible (true); return; }
        showPage (page);
        if (page == 0 && sub != 0) vocal.select (sub);
        if (page == 1 && sub != 0) inst.select (sub);
        timerCallback();
    }
private:
    // ---------------------------------------------------------------------------------
    void drawDisplay (juce::Graphics& g, juce::Rectangle<float> r)
    {
        auto& pm = *proc.presets;
        auto inner = r.reduced (14, 8);
        // preset number in big "nixie" digits
        auto top = inner.removeFromTop (60);
        auto num = top.removeFromLeft (360).withTrimmedLeft (36);
        Paint::glowText (g, PresetManager::slotLabel (pm.current), num.removeFromLeft (120), displayFont (40));
        Paint::glowText (g, pm.nameOf (pm.current), num.withTrimmedRight (36), displayFont (20));
        if (pm.isDirty())
        {
            g.setColour (juce::Colour (0xffff6a4a)); g.fillEllipse (num.getX() - 6, top.getY() + 6, 7, 7);
        }
        // right: key / tempo / snap
        auto info = top.reduced (6, 0);
        const int km = (int) proc.getParamReal ("keyMode");
        juce::String keyTxt;
        if (km == 0) keyTxt = noteNames()[(int) proc.getParamReal ("key")] + " " + scaleChoices()[(int) proc.getParamReal ("scale")];
        else if (km == 1) keyTxt = "AUTO: " + noteNames()[proc.autoKey.load()] + (proc.autoMinor.load() ? " Minor" : " Major");
        else if (km == 2) keyTxt = "INST: " + (proc.chordRoot.load() >= 0 ? noteNames()[proc.chordRoot.load()] + (proc.chordMinor.load() ? "m" : "") + (proc.chord7.load() ? "7" : "") : juce::String ("--"));
        else
        {
            keyTxt = "MIDI: ";
            for (int i = 0; i < juce::jmin (4, proc.midiNoteCount.load()); ++i) keyTxt << noteNames()[proc.heldNotes[(size_t) i].load() % 12] << " ";
            if (proc.midiNoteCount.load() == 0) keyTxt << "--";
        }
        auto row1 = info.removeFromTop (28);
        Paint::glowText (g, "KEY " + keyTxt, row1, displayFont (16), juce::Justification::centredRight);
        juce::String t2 = juce::String (juce::roundToInt (proc.currentBpm())) + " BPM";
        if (proc.getParamReal ("snap") > 0.5f) t2 = "SNAP  " + t2;
        const float hz = proc.detectedHz.load();
        if (hz > 0) t2 = noteNames()[((int) std::lround (69 + 12 * std::log2 (hz / 440.0f)) % 12 + 12) % 12] + "  " + t2;
        Paint::glowText (g, t2, info.removeFromTop (26), displayFont (15), juce::Justification::centredRight);

        // second row: song list / mode
        auto row = inner.removeFromBottom (30);
        juce::String sl = pm.songListMode && pm.activeList >= 0 && pm.activeList < (int) pm.lists.size() ? pm.lists[(size_t) pm.activeList].name : juce::String ("All Presets");
        Paint::glowText (g, sl, row.withTrimmedLeft (36).withWidth (190), displayFont (14), juce::Justification::centred);
        Paint::glowText (g, proc.getParamReal ("fsMode") > 0.5f ? "CONTROL MODE" : "PRESET MODE", row.withTrimmedLeft (280).withWidth (150), displayFont (13), juce::Justification::centredLeft, col::amberDim.brighter (0.4f));
    }

    juce::String footModeText() const
    {
        if (looperPage.isVisible()) return "FOOTSWITCHES  -  LOOPER";
        if (proc.getParamReal ("tuner") > 0.5f) return "FOOTSWITCHES  -  TUNER / TALK";
        return proc.getParamReal ("fsMode") > 0.5f ? "FOOTSWITCHES  -  CONTROL MODE" : "FOOTSWITCHES  -  PRESET MODE";
    }

    int fsModule (int i) const { return (int) proc.extra.getProperty ("fs" + juce::String (i), i == 0 ? M_HARMONY : i == 1 ? M_DELAY : M_RVB); }

    void footPress (int i, bool longPress)
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        // two-switch combos (pressed within 350 ms of each other)
        if (! longPress)
        {
            if (lastFs >= 0 && lastFs != i && now - lastFsTime < 350)
            {
                const int a = juce::jmin (lastFs, i), b = juce::jmax (lastFs, i);
                undoLast();
                lastFs = -1;
                if (a == 0 && b == 1) { showPage (looperPage.isVisible() ? 0 : 3); return; }
                if (a == 1 && b == 2) { toggleTuner(); return; }
            }
            lastFs = i; lastFsTime = now;
        }
        lastAction = [this, i, longPress] { doFoot (i, longPress); };
        doFoot (i, longPress);
    }
    void undoLast()
    {
        // revert the single-switch action that started a combo
        if (lastSingle == 0) proc.presets->step (1);
        else if (lastSingle == 1) proc.presets->step (-1);
        else if (lastSingle == 2) proc.toggleSnap();
        else if (lastSingle >= 10) proc.setModuleOn (lastSingle - 10, ! proc.isModuleOn (lastSingle - 10));
        else if (lastSingle == 5) proc.looperCommand (1);
        lastSingle = -1;
    }
    void doFoot (int i, bool longPress)
    {
        lastSingle = -1;
        if (proc.getParamReal ("tuner") > 0.5f)
        {
            if (i == 2) toggleTuner();
            else if (i == 1) proc.setParamReal ("tunerInstMode", proc.getParamReal ("tunerInstMode") > 0.5f ? 0.0f : 1.0f);
            return;
        }
        if (looperPage.isVisible())
        {
            if (i == 0) { proc.looperCommand (1); lastSingle = 5; }
            else if (i == 1) proc.looperCommand (longPress ? 3 : 2);
            else proc.looperCommand (4);
            return;
        }
        const bool control = proc.getParamReal ("fsMode") > 0.5f;
        if (i == 0 && longPress) { proc.setParamReal ("fsMode", control ? 0.0f : 1.0f); return; }
        if (i == 2 && longPress) { proc.tapTempo(); proc.tapTempo(); return; }
        if (! control)
        {
            if (i == 0) { proc.presets->step (-1); lastSingle = 0; }
            else if (i == 1) { proc.presets->step (1); lastSingle = 1; }
            else { proc.toggleSnap(); lastSingle = 2; }
        }
        else
        {
            const int m = fsModule (i);
            proc.setModuleOn (m, ! proc.isModuleOn (m));
            lastSingle = 10 + m;
        }
    }
    void toggleTuner() { proc.setParamReal ("tuner", proc.getParamReal ("tuner") > 0.5f ? 0.0f : 1.0f); }
    void cycleList (int d)
    {
        auto& pm = *proc.presets;
        if (pm.lists.empty()) return;
        pm.songListMode = true;
        pm.activeList = (pm.activeList + d + (int) pm.lists.size()) % (int) pm.lists.size();
        if (! pm.lists[(size_t) pm.activeList].presets.empty()) pm.load (pm.lists[(size_t) pm.activeList].presets.front());
        repaint();
    }
    void askSave()
    {
        auto& pm = *proc.presets;
        auto* w = new juce::AlertWindow ("Save preset", "Choose a slot and a name (tap SAVE long to quick-save to the current slot)", juce::MessageBoxIconType::NoIcon);
        juce::StringArray slots;
        for (int i = 0; i < PresetManager::kTotal; ++i) slots.add (PresetManager::slotLabel (i) + "  " + pm.nameOf (i));
        w->addComboBox ("slot", slots, "Slot");
        w->getComboBoxComponent ("slot")->setSelectedItemIndex (pm.current < PresetManager::kFactory ? PresetManager::kFactory : pm.current);
        w->addTextEditor ("name", pm.nameOf (pm.current), "Name");
        w->addButton ("SAVE", 1); w->addButton ("CANCEL", 0);
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w] (int res)
        {
            if (res == 1) proc.presets->save (w->getComboBoxComponent ("slot")->getSelectedItemIndex(), w->getTextEditorContents ("name"));
        }), true);
    }
    void showPage (int i)
    {
        for (int k = 0; k < pageComps.size(); ++k) { pageComps[k]->setVisible (k == i); pageBtns[k]->setToggleState (k == i, juce::dontSendNotification); }
        repaint();
    }
    void changeListenerCallback (juce::ChangeBroadcaster*) override { repaint(); }
    void timerCallback() override
    {
        vuIn.setLevel (proc.inLevel.load()); vuInst.setLevel (proc.instLevel.load());
        vuL.setLevel (proc.outLevelL.load()); vuR.setLevel (proc.outLevelR.load());
        const bool tuner = proc.getParamReal ("tuner") > 0.5f;
        tunerView.setVisible (tuner);
        tunerBtn.setToggleState (tuner, juce::dontSendNotification);
        snapBtn.setToggleState (proc.getParamReal ("snap") > 0.5f, juce::dontSendNotification);
        songBtn.setToggleState (proc.presets->songListMode, juce::dontSendNotification);
        looperBtn.setToggleState (looperPage.isVisible(), juce::dontSendNotification);
        // footswitch captions
        const bool control = proc.getParamReal ("fsMode") > 0.5f;
        for (int i = 0; i < 3; ++i)
        {
            auto* f = fs[i];
            juce::String cap; bool lamp = false;
            if (tuner) { cap = i == 0 ? "-" : i == 1 ? (proc.getParamReal ("tunerInstMode") > 0.5f ? "INST FX" : "INST MUTE") : "EXIT"; }
            else if (looperPage.isVisible())
            {
                const int st = proc.looper.state.load();
                cap = i == 0 ? (st == 0 ? "REC" : st == 1 ? "PLAY" : st == 2 ? "DUB" : st == 3 ? "PLAY" : "PLAY") : i == 1 ? "STOP" : "UNDO";
                lamp = i == 0 && (st == 1 || st == 3);
                f->lampColour = col::cherry;
            }
            else if (! control) { cap = i == 0 ? "< PRESET" : i == 1 ? "PRESET >" : "SNAP"; lamp = i == 2 && proc.getParamReal ("snap") > 0.5f; f->lampColour = col::mustard; }
            else { const int m = fsModule (i); cap = moduleLabel (m); lamp = proc.isModuleOn (m); f->lampColour = col::cherry; }
            if (f->caption != cap || f->lampOn != lamp) { f->caption = cap; f->lampOn = lamp; f->repaint(); }
        }
        // tap lamp blinks at tempo
        const double beat = 60000.0 / juce::jmax (40.0, proc.currentBpm());
        const bool blink = std::fmod (juce::Time::getMillisecondCounterHiRes(), beat) < beat * 0.2;
        tapBtn.setToggleState (blink, juce::dontSendNotification);
        if (++slowTick % 6 == 0) repaint (display.expanded (4));
    }

    ProVocProcessor& proc;
    VocalPage vocal; InstPage inst; MixerPage mixer; LooperPage looperPage; SetupPage setup;
    PresetBrowser browser; TunerOverlay tunerView;
    ParamKnob micGain, instGain, volume;
    ParamToggle boostT, gateT, afbT, deessT;
    ParamCombo instType;
    VUMeter vuIn, vuInst, vuL, vuR;
    KeyButton prevBtn { "<" }, nextBtn { ">" }, saveBtn { "SAVE" }, listBtn { "PRESETS" }, snapBtn { "SNAP" }, tapBtn { "TAP" }, tunerBtn { "TUNER" }, looperBtn { "LOOPER" },
              songBtn { "LIST" }, listPrev { "<" }, listNext { ">" };
    juce::OwnedArray<juce::TextButton> pageBtns;
    juce::Array<juce::Component*> pageComps;
    juce::OwnedArray<FootSwitch> fs;
    juce::Rectangle<int> leftCol, rightCol, centre, display, statusArea;
    int footTop = 652, slowTick = 0;
    int lastFs = -1, lastSingle = -1; double lastFsTime = 0;
    std::function<void()> lastAction;
};

// ======================================================================================
ProVocEditor::ProVocEditor (ProVocProcessor& p) : AudioProcessorEditor (p)
{
    setLookAndFeel (&look);
    juce::LookAndFeel::setDefaultLookAndFeel (&look);
    panel = std::make_unique<ProVocPanel> (p);
    addAndMakeVisible (*panel);
    setResizable (true, true);
    setResizeLimits (W / 2, H / 2, W * 2, H * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) W / (double) H);
    setSize (W, H);
}
ProVocEditor::~ProVocEditor()
{
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}
void ProVocEditor::debugShow (int page, int sub) { panel->debugShow (page, sub); }
void ProVocEditor::resized()
{
    panel->setBounds (0, 0, W, H);
    panel->setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) W, (float) getHeight() / (float) H));
}
} // namespace provoc
