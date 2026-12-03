// Presets (F001-F100 factory, U001-U200 user) and song lists, as on the VOCLAS.
#pragma once
#include "PluginProcessor.h"
#include "FactoryPresets.h"

namespace provoc
{
class PresetManager : public juce::ChangeBroadcaster
{
public:
    static constexpr int kFactory = 100, kUser = 200, kTotal = 300;
    struct SongList { juce::String name; std::vector<int> presets; };

    explicit PresetManager (ProVocProcessor& p) : proc (p)
    {
        dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("ProVoc");
        dir.getChildFile ("Presets").createDirectory();
        const auto& specs = factoryPresetSpecs();
        for (int i = 0; i < kFactory; ++i) factoryNames.add (specs[i].upToFirstOccurrenceOf ("|", false, false));
        loadSongLists();
    }

    static juce::String slotLabel (int idx) { return idx < kFactory ? "F" + juce::String (idx + 1).paddedLeft ('0', 3) : "U" + juce::String (idx - kFactory + 1).paddedLeft ('0', 3); }
    juce::File fileFor (int idx) const { return dir.getChildFile ("Presets").getChildFile (slotLabel (idx) + ".provoc"); }

    juce::String nameOf (int idx) const
    {
        if (auto f = fileFor (idx); f.existsAsFile())
        {
            if (auto xml = juce::parseXML (f)) return xml->getStringAttribute ("presetName", "Untitled");
        }
        if (idx < kFactory) return factoryNames[idx];
        return "-- Empty --";
    }
    bool isEmptyUser (int idx) const { return idx >= kFactory && ! fileFor (idx).existsAsFile(); }

    int current = 0;
    bool dirty = false;

    void load (int idx)
    {
        idx = juce::jlimit (0, kTotal - 1, idx);
        current = idx;
        if (auto f = fileFor (idx); f.existsAsFile())
        {
            if (auto xml = juce::parseXML (f)) applyXml (*xml);
        }
        else if (idx < kFactory) applySpec (factoryPresetSpecs()[idx]);
        else applySpec ("Init|");
        proc.clearPendingHarmony();
        dirty = false;
        captureBaseline();
        sendChangeMessage();
    }
    void step (int delta)
    {
        if (songListMode && activeList >= 0 && activeList < (int) lists.size() && ! lists[(size_t) activeList].presets.empty())
        {
            auto& v = lists[(size_t) activeList].presets;
            int pos = 0; for (int i = 0; i < (int) v.size(); ++i) if (v[(size_t) i] == current) pos = i;
            pos = (pos + delta + (int) v.size()) % (int) v.size();
            load (v[(size_t) pos]);
            return;
        }
        load ((current + delta + kTotal) % kTotal);
    }
    void save (int idx, const juce::String& name)
    {
        auto xml = makeXml (name);
        xml->writeTo (fileFor (idx));
        current = idx; dirty = false;
        captureBaseline();
        sendChangeMessage();
    }
    void remove (int idx) { fileFor (idx).deleteFile(); if (idx == current) load (idx); sendChangeMessage(); }
    void copy (int idx) { clipboard = fileFor (idx).existsAsFile() ? juce::parseXML (fileFor (idx)) : nullptr; clipboardSpec = idx < kFactory ? factoryPresetSpecs()[idx] : juce::String(); clipIdx = idx; }
    void paste (int idx)
    {
        if (clipIdx < 0) return;
        if (clipboard) clipboard->writeTo (fileFor (idx));
        else if (clipboardSpec.isNotEmpty()) { const int keep = current; applySpec (clipboardSpec); save (idx, clipboardSpec.upToFirstOccurrenceOf ("|", false, false)); load (keep); }
        sendChangeMessage();
    }
    void move (int from, int to)
    {
        auto a = fileFor (from), b = fileFor (to), t = dir.getChildFile ("Presets/_swap.tmp");
        if (a.existsAsFile()) a.moveFileTo (t);
        if (b.existsAsFile()) b.moveFileTo (a);
        if (t.existsAsFile()) t.moveFileTo (b);
        sendChangeMessage();
    }
    void resetFactory() { for (int i = 0; i < kFactory; ++i) fileFor (i).deleteFile(); load (current); }

    void captureBaseline() { baseline.clear(); for (auto* p : proc.paramList) baseline.push_back (p->getValue()); }
    bool isDirty() const
    {
        if (baseline.size() != proc.paramList.size()) return false;
        static const juce::StringArray ignore { "inGain", "micBoost", "instGain", "instType", "exp", "tuner", "snap", "fsMode", "inRouting", "outRouting", "lowLatency", "hostSync", "tunerRef", "tunerInstMode" };
        for (size_t i = 0; i < baseline.size(); ++i)
        {
            auto* p = proc.paramList[i];
            if (std::abs (p->getValue() - baseline[i]) > 1.0e-4f && ! ignore.contains (p->getParameterID()) && ! p->getParameterID().startsWith ("geq")) return true;
        }
        return false;
    }
    std::vector<float> baseline;

    // ---- song lists ---------------------------------------------------------------------
    std::vector<SongList> lists;
    bool songListMode = false;
    int activeList = -1;
    void addList (const juce::String& name) { if (lists.size() < 100) { lists.push_back ({ name, {} }); saveSongLists(); sendChangeMessage(); } }
    void removeList (int i) { if (i >= 0 && i < (int) lists.size()) { lists.erase (lists.begin() + i); activeList = std::min (activeList, (int) lists.size() - 1); saveSongLists(); sendChangeMessage(); } }
    void renameList (int i, const juce::String& n) { if (i >= 0 && i < (int) lists.size()) { lists[(size_t) i].name = n; saveSongLists(); sendChangeMessage(); } }
    void toggleInList (int i, int preset)
    {
        if (i < 0 || i >= (int) lists.size()) return;
        auto& v = lists[(size_t) i].presets;
        auto it = std::find (v.begin(), v.end(), preset);
        if (it != v.end()) v.erase (it); else v.push_back (preset);
        saveSongLists(); sendChangeMessage();
    }
    void moveList (int from, int to)
    {
        if (from < 0 || to < 0 || from >= (int) lists.size() || to >= (int) lists.size()) return;
        auto l = lists[(size_t) from]; lists.erase (lists.begin() + from); lists.insert (lists.begin() + to, l); saveSongLists(); sendChangeMessage();
    }

    // ---- serialisation helpers --------------------------------------------------------------
    std::unique_ptr<juce::XmlElement> makeXml (const juce::String& name)
    {
        auto state = proc.apvts.copyState();
        auto xml = state.createXml();
        xml->setAttribute ("presetName", name);
        xml->addChildElement (proc.extra.createXml().release());
        return xml;
    }
    void applyXml (const juce::XmlElement& xml)
    {
        auto vt = juce::ValueTree::fromXml (xml);
        if (! vt.isValid()) return;
        auto ex = vt.getChildWithName ("EXTRA");
        if (ex.isValid()) { proc.extra.copyPropertiesAndChildrenFrom (ex, nullptr); vt.removeChild (ex, nullptr); }
        // keep global (non-preset) parameters untouched
        keepGlobals ([&] { proc.apvts.replaceState (vt); });
    }

    // apply a factory spec string
    void applySpec (const juce::String& spec)
    {
        keepGlobals ([&]
        {
            // reset everything to defaults
            for (auto* p : proc.paramList) p->setValueNotifyingHost (p->getDefaultValue());
            juce::StringArray parts;
            {
                juce::String cur; int depth = 0;
                for (auto c : spec)
                {
                    if (c == '{') ++depth; else if (c == '}') --depth;
                    if (c == '|' && depth == 0) { parts.add (cur); cur.clear(); } else cur += juce::String::charToString (c);
                }
                parts.add (cur);
            }
            for (int i = 1; i < parts.size(); ++i)
            {
                auto part = parts[i].trim();
                if (part.isEmpty()) continue;
                auto key = part.upToFirstOccurrenceOf ("=", false, false).trim();
                auto val = part.fromFirstOccurrenceOf ("=", false, false).trim();
                if (key == "key")
                {
                    auto t = juce::StringArray::fromTokens (val, ":", "");
                    proc.setParamReal ("keyMode", (float) keyModeChoices().indexOf (t[0]));
                    if (t.size() > 1) proc.setParamReal ("key", (float) noteNames().indexOf (t[1]));
                    if (t.size() > 2) proc.setParamReal ("scale", (float) scaleChoices().indexOf (t[2]));
                    continue;
                }
                if (key == "tempo") { proc.setParamReal ("tempo", val.getFloatValue()); continue; }
                if (key == "snap") { snapSpec = val; continue; }
                const int m = moduleIndex (key);
                if (m < 0) continue;
                auto modelName = val.upToFirstOccurrenceOf ("{", false, false).trim();
                auto args = val.fromFirstOccurrenceOf ("{", false, false).upToLastOccurrenceOf ("}", false, false);
                if (m == M_HARMONY)
                {
                    const auto& hp = harmonyPresets();
                    for (int h = 0; h < (int) hp.size(); ++h) if (modelName == hp[(size_t) h].name) proc.applyHarmonyPreset (h);
                    proc.setModuleOn (m, true);
                    for (auto& kv : juce::StringArray::fromTokens (args, ",", ""))
                    {
                        auto k = kv.upToFirstOccurrenceOf ("=", false, false).trim(); auto v = kv.fromFirstOccurrenceOf ("=", false, false).trim();
                        if (k == "Mix") proc.setParamReal ("harm_mix", v.getFloatValue());
                        if (k == "Humanize") proc.setParamReal ("harm_humanize", v.getFloatValue());
                    }
                    continue;
                }
                const auto& ms = models (m);
                int model = 0;
                for (int k = 0; k < (int) ms.size(); ++k) if (ms[(size_t) k].name == modelName) model = k;
                proc.setModel (m, model, true);
                proc.setModuleOn (m, true);
                const auto& md = ms[(size_t) model];
                for (auto& kv : juce::StringArray::fromTokens (args, ",", ""))
                {
                    auto k = kv.upToFirstOccurrenceOf ("=", false, false).trim(); auto v = kv.fromFirstOccurrenceOf ("=", false, false).trim();
                    const int pi = md.indexOf (k);
                    if (pi < 0) continue;
                    const auto& pd = md.params[(size_t) pi];
                    float real;
                    if (pd.toggle) real = (v == "ON" || v == "1") ? 1.0f : 0.0f;
                    else if (pd.choices.size() > 0) real = (float) juce::jmax (0, pd.choices.indexOf (v));
                    else real = v.getFloatValue();
                    proc.setSlotReal (m, pi, real);
                }
            }
            // snap mask
            juce::String mask;
            auto snapMods = juce::StringArray::fromTokens (snapSpec, ",", "");
            for (int m = 0; m < kNumModules; ++m) mask << (snapMods.contains (moduleKey (m)) ? "1" : "0");
            proc.extra.setProperty ("snapMask", mask, nullptr);
            proc.extra.setProperty ("mainMask", "", nullptr);
            snapSpec.clear();
        });
    }

    static int moduleIndex (const juce::String& k)
    {
        for (int m = 0; m < kNumModules; ++m) if (k == moduleKey (m)) return m;
        return -1;
    }

private:
    template <typename F> void keepGlobals (F&& fn)
    {
        static const char* globals[] = { "inGain", "micBoost", "instGain", "instType", "geq_on", "geq_vol", "inRouting", "outRouting", "lowLatency", "hostSync", "tuner", "tunerRef", "tunerInstMode", "exp", "fsMode", "snap" };
        std::vector<std::pair<juce::String, float>> saved;
        for (auto* g : globals) if (auto* p = proc.param (g)) saved.push_back ({ g, p->getValue() });
        for (int b = 0; b < 8; ++b) for (auto* w : { "on", "freq", "q", "gain" })
        {
            auto id = ids::eq ("geq", b, w);
            if (auto* p = proc.param (id)) saved.push_back ({ id, p->getValue() });
        }
        const bool globalTempo = (bool) proc.extra.getProperty ("globalTempo", false);
        float tempo = proc.param ("tempo")->getValue();
        auto expBackup = proc.extra.getChildWithName ("EXP").createCopy();
        fn();
        for (auto& s : saved) if (auto* p = proc.param (s.first)) p->setValueNotifyingHost (s.second);
        if (globalTempo) proc.param ("tempo")->setValueNotifyingHost (tempo);
        proc.param ("snap")->setValueNotifyingHost (0.0f);
        (void) expBackup;
    }

    void loadSongLists()
    {
        lists.clear();
        if (auto xml = juce::parseXML (dir.getChildFile ("songlists.xml")))
            for (auto* e : xml->getChildIterator())
            {
                SongList l; l.name = e->getStringAttribute ("name");
                for (auto& t : juce::StringArray::fromTokens (e->getStringAttribute ("presets"), ",", "")) if (t.isNotEmpty()) l.presets.push_back (t.getIntValue());
                lists.push_back (l);
            }
        if (lists.empty()) { lists.push_back ({ "Live Set", { 0, 2, 30, 33, 55 } }); lists.push_back ({ "Studio", { 0, 1, 3, 10 } }); }
    }
    void saveSongLists()
    {
        juce::XmlElement xml ("SONGLISTS");
        for (auto& l : lists)
        {
            auto* e = xml.createNewChildElement ("LIST");
            e->setAttribute ("name", l.name);
            juce::StringArray s; for (int p : l.presets) s.add (juce::String (p));
            e->setAttribute ("presets", s.joinIntoString (","));
        }
        xml.writeTo (dir.getChildFile ("songlists.xml"));
    }

    ProVocProcessor& proc;
    juce::File dir;
    juce::StringArray factoryNames;
    std::unique_ptr<juce::XmlElement> clipboard;
    juce::String clipboardSpec, snapSpec;
    int clipIdx = -1;
};
} // namespace provoc
