// V76 Vintage Channel Strip - editor (hardware-style faceplate, resizable)
#pragma once

#include "PluginProcessor.h"
#include "gui/V76Components.h"

class V76AudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit V76AudioProcessorEditor (V76AudioProcessor&);
    ~V76AudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int baseWidth = 1180;
    static constexpr int baseHeight = 600;

private:
    //==============================================================================
    class Panel final : public juce::Component
    {
    public:
        explicit Panel (V76AudioProcessorEditor& e) : owner (e) {}
        void paint (juce::Graphics&) override;
    private:
        V76AudioProcessorEditor& owner;
        juce::Image brushed;
    };

    class SaveOverlay final : public juce::Component
    {
    public:
        explicit SaveOverlay (V76AudioProcessorEditor& e);
        void show (const juce::String& initialName);
        void paint (juce::Graphics&) override;
        void resized() override;
    private:
        V76AudioProcessorEditor& owner;
        juce::TextEditor name;
        juce::TextButton save { "SAVE" }, cancel { "CANCEL" };
        void commit();
    };

    void timerCallback() override;
    void rebuildPresetMenu();
    void stepPreset (int delta);
    void updateAbButtons();

    V76AudioProcessor& proc;
    v76::gui::V76LookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 700 };
    Panel panel { *this };

    // ---- top bar
    juce::TextButton prevPreset { "<" }, nextPreset { ">" }, savePreset { "SAVE" };
    juce::ComboBox presetBox;
    juce::TextButton slotA { "A" }, slotB { "B" }, copyAB { "A>B" }, undo { "UNDO" }, redo { "REDO" };
    juce::ComboBox osBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> osAttachment;

    // ---- tube preamp
    v76::gui::SwitchControl preOn, inputSel, impedance, pad, polarity;
    v76::gui::KnobControl lowCut, gain, level, loGain, loFreq, hiGain, hiFreq;
    // ---- FET limiter
    v76::gui::KnobControl compIn, compOut, attack, release, ratio;
    // ---- meters
    v76::gui::VUMeter vuPre { "PREAMP" }, vuComp { "LIMITER  GR" };
    v76::gui::LampSelector meterSel;
    v76::gui::LedMeter ledIn { "IN" }, ledOut { "OUT" };
    // ---- rear / service strip
    v76::gui::SwitchControl routing, load;
    v76::gui::LampButton link, autoGain, noise;
    v76::gui::KnobControl mix, inTrim, outTrim, vuCal;

    SaveOverlay saveOverlay { *this };
    juce::String infoText;
    std::vector<juce::File> userPresetFiles;
    double lastTick = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (V76AudioProcessorEditor)
};
