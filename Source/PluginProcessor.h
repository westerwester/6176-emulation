// V76 Vintage Channel Strip - audio processor
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"
#include "Presets.h"

class V76AudioProcessor final : public juce::AudioProcessor
{
public:
    V76AudioProcessor();
    ~V76AudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    // host bypass: latency-compensated dry signal (ramped), so bypassing never shifts audio in time
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    bool supportsDoublePrecisionProcessing() const override { return true; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    struct Meters
    {
        std::atomic<float> inPeak[2] { {}, {} };   // dBFS, held/decayed on the GUI side
        std::atomic<float> outPeak[2] { {}, {} };
        std::atomic<float> grDb { 0.0f };
        std::atomic<float> grPeakDb { 0.0f };
        std::atomic<float> preDbu { -100.0f };     // rectified-average level, sine-RMS calibrated
        std::atomic<float> compDbu { -100.0f };
        std::atomic<bool> allButtons { false };
        std::atomic<int> oversampling { 4 };
        std::atomic<int> latency { 0 };
    };

    juce::UndoManager undoManager { 30000, 30 };
    juce::AudioProcessorValueTreeState apvts;
    v76::PresetManager presets;
    Meters meters;

private:
    template <typename Sample>
    void processImpl (juce::AudioBuffer<Sample>& buffer, bool hostBypassed);
    void publishMeters (const v76::StripMeters& m, int numSamples, bool allButtons);

    v76::ParameterCache params;
    v76::ChannelStripEngine engine;
    int currentProgram = 0;
    int lastLatency = -1;
    double preAvgSmoothed = 0.0, compAvgSmoothed = 0.0;
    double meterBlockCoeff = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (V76AudioProcessor)
};
