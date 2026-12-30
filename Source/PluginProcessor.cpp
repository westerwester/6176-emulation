#include "PluginProcessor.h"
#include "PluginEditor.h"

V76AudioProcessor::V76AudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "V76_STATE", v76::createParameterLayout()),
      presets (apvts),
      params (apvts)
{
}

bool V76AudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void V76AudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const int numCh = juce::jmax (1, getTotalNumOutputChannels());
    engine.prepare (sampleRate, samplesPerBlock, juce::jmin (2, numCh));
    engine.setSettings (params.read());
    engine.reset();
    lastLatency = engine.getLatencySamples();
    setLatencySamples (lastLatency);
    meters.latency.store (lastLatency);
    meterBlockCoeff = 1.0 / juce::jmax (1.0, 0.030 * sampleRate); // ~30 ms meter integration
    preAvgSmoothed = compAvgSmoothed = 0.0;
}

void V76AudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) { processImpl (buffer, false); }
void V76AudioProcessor::processBlock (juce::AudioBuffer<double>& buffer, juce::MidiBuffer&) { processImpl (buffer, false); }
void V76AudioProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) { processImpl (buffer, true); }
void V76AudioProcessor::processBlockBypassed (juce::AudioBuffer<double>& buffer, juce::MidiBuffer&) { processImpl (buffer, true); }

template <typename Sample>
void V76AudioProcessor::processImpl (juce::AudioBuffer<Sample>& buffer, bool hostBypassed)
{
    juce::ScopedNoDenormals noDenormals;
    const int numIn = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    for (int c = numIn; c < numOut; ++c) buffer.clear (c, 0, buffer.getNumSamples());

    const int n = buffer.getNumSamples();
    if (n <= 0) return;

    auto settings = params.read();
    if (hostBypassed)
    {
        settings.mix = 0.0;       // dry path only (delayed by the same latency), 20 ms ramp
        settings.outTrimDb = 0.0;
    }
    engine.setSettings (settings);
    const int lat = engine.getLatencySamples();
    if (lat != lastLatency)
    {
        lastLatency = lat;
        setLatencySamples (lat); // oversampling factor changed (host is notified asynchronously)
        meters.latency.store (lat);
    }

    const int chs = juce::jmin (2, numOut, buffer.getNumChannels());
    engine.process (buffer.getArrayOfWritePointers(), chs, n);
    publishMeters (engine.getMeters(), n, settings.comp.ratio == 6);
}

void V76AudioProcessor::publishMeters (const v76::StripMeters& m, int numSamples, bool allButtons)
{
    auto toDb = [] (double g) { return (float) juce::Decibels::gainToDecibels (g, -100.0); };
    for (int c = 0; c < 2; ++c)
    {
        const int src = juce::jmin (c, juce::jmax (0, m.numChannels - 1));
        // peak hold: GUI resets by exchanging with -100
        const float inDb = toDb (m.inPeak[src]);
        const float outDb = toDb (m.outPeak[src]);
        if (inDb > meters.inPeak[c].load()) meters.inPeak[c].store (inDb);
        if (outDb > meters.outPeak[c].load()) meters.outPeak[c].store (outDb);
    }
    meters.grDb.store ((float) m.grDb);
    if ((float) m.grPeakDb > meters.grPeakDb.load()) meters.grPeakDb.store ((float) m.grPeakDb);

    // rectified average -> sine RMS equivalent (x 1.1107) -> dBu on the virtual analog line
    const double k = juce::jlimit (0.0, 1.0, meterBlockCoeff * (double) numSamples);
    preAvgSmoothed += k * (m.preAvgV - preAvgSmoothed);
    compAvgSmoothed += k * (m.compAvgV - compAvgSmoothed);
    auto toDbu = [] (double avgV) { return (float) (20.0 * std::log10 (juce::jmax (1.0e-9, avgV * 1.1107207345 / 0.7745966692))); };
    meters.preDbu.store (toDbu (preAvgSmoothed));
    meters.compDbu.store (toDbu (compAvgSmoothed));
    meters.allButtons.store (allButtons);
    meters.oversampling.store (engine.getOversamplingFactor());
}

//==============================================================================
int V76AudioProcessor::getNumPrograms() { return presets.getNumFactoryPresets(); }

void V76AudioProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, presets.getNumFactoryPresets())) return;
    currentProgram = index;
    presets.loadFactoryPreset (index);
}

const juce::String V76AudioProcessor::getProgramName (int index) { return presets.getFactoryPresetName (index); }

void V76AudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    presets.writeToState (state);
    state.setProperty ("pluginVersion", JucePlugin_VersionString, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void V76AudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr) return;
    auto tree = juce::ValueTree::fromXml (*xml);
    if (! tree.hasType (apvts.state.getType())) return;
    presets.readFromState (tree);
    tree.removeChild (tree.getChildWithName ("V76_PRESET_MANAGER"), nullptr);
    apvts.replaceState (tree);
    undoManager.clearUndoHistory();
}

juce::AudioProcessorEditor* V76AudioProcessor::createEditor() { return new V76AudioProcessorEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new V76AudioProcessor(); }
