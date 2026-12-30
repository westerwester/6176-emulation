#include "Presets.h"
#include "Parameters.h"

namespace v76
{
namespace
{
    // Level that keeps the preamp at ~unity gain for a given input mode / gain step
    float unityLevel (int inputMode, int gainStep, bool pad = false, int impedance = 1)
    {
        PreampSettings s;
        s.inputMode = inputMode; s.gainStep = gainStep; s.pad = pad; s.impedance = impedance; s.level = 10.0;
        const double atMax = Preamp610::nominalGainDb (s); // level pot at 0 dB
        const double need = -atMax;                       // pot attenuation for 0 dB overall
        return (float) juce::jlimit (0.0, 10.0, 10.0 * std::pow (10.0, need / 40.0));
    }

    using V = std::vector<std::pair<juce::String, float>>;

    V comp (int ratio, float attack, float release, float input, float output)
    {
        return { { ids::compRatio, (float) ratio }, { ids::compAttack, attack }, { ids::compRelease, release },
                 { ids::compInput, input }, { ids::compOutput, output } };
    }
    V pre (int input, int gain, float level, int loF, int loG, int hiF, int hiG, int lowCut = 0)
    {
        return { { ids::preInput, (float) input }, { ids::preGain, (float) gain }, { ids::preLevel, level },
                 { ids::eqLoFreq, (float) loF }, { ids::eqLoGain, (float) loG }, { ids::eqHiFreq, (float) hiF },
                 { ids::eqHiGain, (float) hiG }, { ids::preLowCut, (float) lowCut } };
    }
    V join (V a, const V& b) { a.insert (a.end(), b.begin(), b.end()); return a; }

    // EQ step indices: 0=-9 1=-6 2=-4.5 3=-3 4=-1.5 5=0 6=+1.5 7=+3 8=+4.5 9=+6 10=+9
    // Ratio: 0 BP, 1 1:1, 2 4:1, 3 8:1, 4 12:1, 5 20:1, 6 All
    // Gain step: 0=-10 1=-5 2=0 3=+5 4=+10      Input: 0 Mic 1 Line 2 Hi-Z
    std::vector<FactoryPreset> buildFactory()
    {
        std::vector<FactoryPreset> p;
        p.push_back ({ "Default", "Init", {} });
        p.push_back ({ "Vocal Warmth", "Vocals",
                       join (pre (1, 3, unityLevel (1, 3), 1, 6, 1, 7), comp (2, 3.0f, 5.0f, -27.0f, -12.0f)) });
        p.push_back ({ "Vocal Presence", "Vocals",
                       join (pre (1, 2, unityLevel (1, 2), 2, 4, 2, 8, 1), comp (2, 4.0f, 6.0f, -26.0f, -13.0f)) });
        p.push_back ({ "Aggressive Rap Vocal", "Vocals",
                       join (pre (1, 3, unityLevel (1, 3) * 1.12f, 1, 4, 1, 8, 2), comp (3, 6.0f, 6.0f, -19.0f, -12.0f)) });
        p.push_back ({ "Hyperpop Vocal", "Vocals",
                       join (join (pre (1, 4, unityLevel (1, 4) * 1.19f, 2, 3, 2, 10, 3), comp (5, 7.0f, 7.0f, -15.0f, -13.0f)),
                             V { { ids::compLoad, 1.0f } }) });
        p.push_back ({ "Smooth Vocal Compression", "Vocals",
                       join (pre (1, 2, unityLevel (1, 2), 1, 5, 2, 6), comp (2, 2.0f, 3.0f, -28.0f, -12.0f)) });
        p.push_back ({ "All Buttons In Vocal", "Vocals",
                       join (join (pre (1, 3, unityLevel (1, 3), 1, 5, 1, 7, 1), comp (6, 3.0f, 6.0f, -26.0f, -14.0f)),
                             V { { ids::mix, 65.0f } }) });
        p.push_back ({ "Vintage Radio Vocal", "Vocals",
                       join (join (pre (1, 4, unityLevel (1, 4) * 0.9f, 2, 0, 0, 0, 3), comp (5, 6.0f, 7.0f, -16.0f, -6.0f)),
                             V { { ids::preImp, 0.0f }, { ids::compLoad, 1.0f } }) });
        p.push_back ({ "Tube Saturation", "Color",
                       join (join (pre (0, 2, unityLevel (0, 2, true), 1, 6, 1, 5), comp (1, 3.0f, 4.0f, -20.0f, -20.0f)),
                             V { { ids::prePad, 1.0f } }) });
        p.push_back ({ "Analog Color", "Color",
                       join (pre (1, 3, unityLevel (1, 3), 1, 5, 1, 5), comp (1, 3.0f, 4.0f, -20.0f, -20.0f)) });
        p.push_back ({ "Clean Preamp", "Color",
                       join (pre (1, 0, unityLevel (1, 0), 1, 5, 1, 5), comp (0, 3.0f, 4.0f, -24.0f, -12.0f)) });
        p.push_back ({ "Bass Tightener", "Bass",
                       join (pre (1, 2, unityLevel (1, 2), 1, 6, 0, 4), comp (3, 5.0f, 6.0f, -23.0f, -11.0f)) });
        p.push_back ({ "Bass Warmth", "Bass",
                       join (pre (1, 4, unityLevel (1, 4), 0, 8, 0, 3), comp (2, 3.0f, 4.0f, -28.0f, -12.0f)) });
        p.push_back ({ "Punchy Drums", "Drums",
                       join (pre (1, 3, unityLevel (1, 3), 1, 7, 2, 7), comp (2, 1.0f, 7.0f, -21.0f, -13.0f)) });
        p.push_back ({ "Drum Bus Glue", "Drums",
                       join (join (pre (1, 2, unityLevel (1, 2), 1, 5, 2, 6), comp (2, 2.0f, 6.0f, -27.0f, -12.0f)),
                             V { { ids::mix, 60.0f } }) });
        p.push_back ({ "Guitar Warmth", "Guitars",
                       join (pre (1, 3, unityLevel (1, 3), 2, 6, 0, 4), comp (2, 3.0f, 4.0f, -28.0f, -12.0f)) });
        p.push_back ({ "Acoustic Guitar", "Guitars",
                       join (pre (1, 2, unityLevel (1, 2), 2, 3, 2, 7, 2), comp (2, 4.0f, 5.0f, -27.0f, -12.0f)) });
        p.push_back ({ "Piano", "Keys",
                       join (pre (1, 2, unityLevel (1, 2), 1, 6, 2, 6), comp (2, 2.0f, 3.0f, -30.0f, -14.0f)) });
        p.push_back ({ "Heavy Compression", "Dynamics",
                       join (pre (1, 2, unityLevel (1, 2), 1, 5, 1, 6), comp (5, 5.0f, 5.0f, -14.0f, -10.0f)) });
        return p;
    }
} // namespace

const std::vector<FactoryPreset>& getFactoryPresets()
{
    static const std::vector<FactoryPreset> presets = buildFactory();
    return presets;
}

//==============================================================================
PresetManager::PresetManager (juce::AudioProcessorValueTreeState& state) : apvts (state) {}

int PresetManager::getNumFactoryPresets() const { return (int) getFactoryPresets().size(); }

juce::String PresetManager::getFactoryPresetName (int index) const
{
    const auto& f = getFactoryPresets();
    return juce::isPositiveAndBelow (index, (int) f.size()) ? f[(size_t) index].name : juce::String();
}

void PresetManager::resetToDefaults()
{
    for (auto* p : apvts.processor.getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            if (rp->getParameterID() == ids::vuCal || rp->getParameterID() == ids::oversamp || rp->getParameterID() == ids::meterMode)
                continue; // workspace settings are not part of a sound preset
            rp->beginChangeGesture();
            rp->setValueNotifyingHost (rp->getDefaultValue());
            rp->endChangeGesture();
        }
}

void PresetManager::applyValues (const std::vector<std::pair<juce::String, float>>& values)
{
    for (const auto& kv : values)
        if (auto* rp = apvts.getParameter (kv.first))
        {
            rp->beginChangeGesture();
            rp->setValueNotifyingHost (rp->convertTo0to1 (kv.second));
            rp->endChangeGesture();
        }
}

void PresetManager::loadFactoryPreset (int index)
{
    const auto& f = getFactoryPresets();
    if (! juce::isPositiveAndBelow (index, (int) f.size())) return;
    if (apvts.undoManager != nullptr) apvts.undoManager->beginNewTransaction ("Load preset");
    resetToDefaults();
    applyValues (f[(size_t) index].values);
    currentName = f[(size_t) index].name;
}

juce::File PresetManager::getUserPresetFolder()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("V76 Audio").getChildFile ("V76 Channel Strip").getChildFile ("Presets");
    if (! dir.exists()) dir.createDirectory();
    return dir;
}

juce::Array<juce::File> PresetManager::getUserPresetFiles() const
{
    auto files = getUserPresetFolder().findChildFiles (juce::File::findFiles, false, "*.v76preset");
    files.sort();
    return files;
}

juce::ValueTree PresetManager::captureParameters() const
{
    juce::ValueTree t ("PARAMS");
    for (auto* p : apvts.processor.getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            t.setProperty (rp->getParameterID(), rp->convertFrom0to1 (rp->getValue()), nullptr);
    return t;
}

void PresetManager::restoreParameters (const juce::ValueTree& params)
{
    std::vector<std::pair<juce::String, float>> values;
    for (int i = 0; i < params.getNumProperties(); ++i)
    {
        const auto name = params.getPropertyName (i);
        if (name.toString() == ids::vuCal || name.toString() == ids::oversamp || name.toString() == ids::meterMode) continue;
        values.push_back ({ name.toString(), (float) (double) params.getProperty (name) });
    }
    applyValues (values);
}

bool PresetManager::saveUserPreset (const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName (name.trim());
    if (clean.isEmpty()) return false;
    juce::ValueTree root ("V76Preset");
    root.setProperty ("name", name.trim(), nullptr);
    root.setProperty ("version", 1, nullptr);
    root.appendChild (captureParameters(), nullptr);
    auto xml = root.createXml();
    const auto file = getUserPresetFolder().getChildFile (clean + ".v76preset");
    if (xml == nullptr || ! xml->writeTo (file)) return false;
    currentName = name.trim();
    return true;
}

bool PresetManager::loadUserPreset (const juce::File& file)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr) return false;
    auto root = juce::ValueTree::fromXml (*xml);
    if (! root.hasType ("V76Preset")) return false;
    auto params = root.getChildWithName ("PARAMS");
    if (! params.isValid()) return false;
    if (apvts.undoManager != nullptr) apvts.undoManager->beginNewTransaction ("Load preset");
    resetToDefaults();
    restoreParameters (params);
    currentName = root.getProperty ("name", file.getFileNameWithoutExtension()).toString();
    return true;
}

void PresetManager::switchToSlot (int slot)
{
    slot = juce::jlimit (0, 1, slot);
    if (slot == activeSlot) return;
    slots[(size_t) activeSlot] = captureParameters();
    slotNames[(size_t) activeSlot] = currentName;
    if (! slots[(size_t) slot].isValid())
    {
        slots[(size_t) slot] = slots[(size_t) activeSlot].createCopy();
        slotNames[(size_t) slot] = currentName;
    }
    if (apvts.undoManager != nullptr) apvts.undoManager->beginNewTransaction ("A/B");
    restoreParameters (slots[(size_t) slot]);
    currentName = slotNames[(size_t) slot];
    activeSlot = slot;
}

void PresetManager::copyActiveToOther()
{
    const int other = 1 - activeSlot;
    slots[(size_t) other] = captureParameters();
    slotNames[(size_t) other] = currentName;
}

void PresetManager::writeToState (juce::ValueTree& tree) const
{
    juce::ValueTree pm ("V76_PRESET_MANAGER");
    pm.setProperty ("current", currentName, nullptr);
    pm.setProperty ("activeSlot", activeSlot, nullptr);
    for (int i = 0; i < 2; ++i)
    {
        juce::ValueTree s ("SLOT");
        s.setProperty ("index", i, nullptr);
        s.setProperty ("name", slotNames[(size_t) i], nullptr);
        if (slots[(size_t) i].isValid()) s.appendChild (slots[(size_t) i].createCopy(), nullptr);
        pm.appendChild (s, nullptr);
    }
    tree.removeChild (tree.getChildWithName ("V76_PRESET_MANAGER"), nullptr);
    tree.appendChild (pm, nullptr);
}

void PresetManager::readFromState (const juce::ValueTree& tree)
{
    auto pm = tree.getChildWithName ("V76_PRESET_MANAGER");
    if (! pm.isValid()) return;
    currentName = pm.getProperty ("current", "Default").toString();
    activeSlot = juce::jlimit (0, 1, (int) pm.getProperty ("activeSlot", 0));
    for (int i = 0; i < pm.getNumChildren(); ++i)
    {
        auto s = pm.getChild (i);
        const int idx = juce::jlimit (0, 1, (int) s.getProperty ("index", 0));
        slotNames[(size_t) idx] = s.getProperty ("name", "Default").toString();
        auto params = s.getChildWithName ("PARAMS");
        slots[(size_t) idx] = params.isValid() ? params.createCopy() : juce::ValueTree();
    }
}
} // namespace v76
