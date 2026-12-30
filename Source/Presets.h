// V76 Vintage Channel Strip - factory presets, user presets, A/B comparison
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace v76
{
struct FactoryPreset
{
    juce::String name;
    juce::String category;
    std::vector<std::pair<juce::String, float>> values; // parameter id -> plain (denormalised) value
};

const std::vector<FactoryPreset>& getFactoryPresets();

class PresetManager
{
public:
    explicit PresetManager (juce::AudioProcessorValueTreeState& state);

    // factory
    int getNumFactoryPresets() const;
    juce::String getFactoryPresetName (int index) const;
    void loadFactoryPreset (int index);

    // user presets (XML files)
    static juce::File getUserPresetFolder();
    juce::Array<juce::File> getUserPresetFiles() const;
    bool saveUserPreset (const juce::String& name);
    bool loadUserPreset (const juce::File& file);

    // initialise every parameter to its default
    void resetToDefaults();

    juce::String getCurrentPresetName() const { return currentName; }
    void setCurrentPresetName (const juce::String& n) { currentName = n; }

    // A/B comparison
    int getActiveSlot() const { return activeSlot; }
    void switchToSlot (int slot);
    void copyActiveToOther();

    // persistence of the manager's own state inside the plugin state tree
    void writeToState (juce::ValueTree& tree) const;
    void readFromState (const juce::ValueTree& tree);

private:
    void applyValues (const std::vector<std::pair<juce::String, float>>& values);
    juce::ValueTree captureParameters() const;
    void restoreParameters (const juce::ValueTree& params);

    juce::AudioProcessorValueTreeState& apvts;
    juce::String currentName { "Default" };
    std::array<juce::ValueTree, 2> slots;
    std::array<juce::String, 2> slotNames { juce::String ("Default"), juce::String ("Default") };
    int activeSlot = 0;
};
} // namespace v76
