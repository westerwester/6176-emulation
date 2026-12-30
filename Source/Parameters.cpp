#include "Parameters.h"

namespace v76
{
using APF = juce::AudioParameterFloat;
using APC = juce::AudioParameterChoice;
using APB = juce::AudioParameterBool;
using juce::ParameterID;

static constexpr int kVersion = 1;

juce::String attackToText (float v)
{
    if (Fet1176::isAttackOff (v)) return "OFF";
    const double us = Fet1176::attackSeconds (v) * 1.0e6;
    return juce::String (juce::roundToInt (us)) + " us";
}

juce::String releaseToText (float v)
{
    const double ms = Fet1176::releaseSeconds (v) * 1.0e3;
    return ms >= 1000.0 ? juce::String (ms / 1000.0, 2) + " s" : juce::String (juce::roundToInt (ms)) + " ms";
}

static juce::String dbText (float v, int) { return juce::String (v, 1) + " dB"; }

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto dbAttr = juce::AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (dbText);

    // ---------------------------------------------------------------- 610 preamp
    auto pre = std::make_unique<juce::AudioProcessorParameterGroup> ("pre", "Tube Preamp", "|");
    pre->addChild (std::make_unique<APB> (ParameterID { ids::preOn, kVersion }, "Preamp In", true));
    pre->addChild (std::make_unique<APC> (ParameterID { ids::preInput, kVersion }, "Input Select", juce::StringArray { "Mic", "Line", "Hi-Z" }, 1));
    pre->addChild (std::make_unique<APC> (ParameterID { ids::preImp, kVersion }, "Impedance", juce::StringArray { "Low (500R / 47k)", "High (2k / 2.2M)" }, 1));
    pre->addChild (std::make_unique<APB> (ParameterID { ids::prePad, kVersion }, "Pad -15 dB", false));
    pre->addChild (std::make_unique<APB> (ParameterID { ids::prePhase, kVersion }, "Polarity", false));
    pre->addChild (std::make_unique<APC> (ParameterID { ids::preLowCut, kVersion }, "Low Cut", juce::StringArray { "Off", "50 Hz", "80 Hz", "120 Hz" }, 0));
    pre->addChild (std::make_unique<APC> (ParameterID { ids::preGain, kVersion }, "Gain", juce::StringArray { "-10 dB", "-5 dB", "0 dB", "+5 dB", "+10 dB" }, 2));
    pre->addChild (std::make_unique<APF> (ParameterID { ids::preLevel, kVersion }, "Level", juce::NormalisableRange<float> (0.0f, 10.0f, 0.01f), 5.0f,
                                          juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) {
                                              return juce::String (v, 2) + "  (" + juce::String (Preamp610::levelDb (v), 1) + " dB)"; })));
    const juce::StringArray eqSteps { "-9", "-6", "-4.5", "-3", "-1.5", "0", "+1.5", "+3", "+4.5", "+6", "+9" };
    pre->addChild (std::make_unique<APC> (ParameterID { ids::eqLoFreq, kVersion }, "EQ Low Freq", juce::StringArray { "70 Hz", "100 Hz", "200 Hz" }, 1));
    pre->addChild (std::make_unique<APC> (ParameterID { ids::eqLoGain, kVersion }, "EQ Low Gain", eqSteps, 5));
    pre->addChild (std::make_unique<APC> (ParameterID { ids::eqHiFreq, kVersion }, "EQ High Freq", juce::StringArray { "4.5 kHz", "7 kHz", "10 kHz" }, 1));
    pre->addChild (std::make_unique<APC> (ParameterID { ids::eqHiGain, kVersion }, "EQ High Gain", eqSteps, 5));
    layout.add (std::move (pre));

    // ---------------------------------------------------------------- 1176 limiter
    auto comp = std::make_unique<juce::AudioProcessorParameterGroup> ("comp", "FET Limiter", "|");
    comp->addChild (std::make_unique<APF> (ParameterID { ids::compInput, kVersion }, "Comp Input", juce::NormalisableRange<float> (-48.0f, 0.0f, 0.1f), -24.0f, dbAttr));
    comp->addChild (std::make_unique<APF> (ParameterID { ids::compOutput, kVersion }, "Comp Output", juce::NormalisableRange<float> (-48.0f, 0.0f, 0.1f), -12.0f, dbAttr));
    comp->addChild (std::make_unique<APF> (ParameterID { ids::compAttack, kVersion }, "Attack", juce::NormalisableRange<float> (0.0f, 7.0f, 0.01f), 3.0f,
                                           juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return attackToText (v); })));
    comp->addChild (std::make_unique<APF> (ParameterID { ids::compRelease, kVersion }, "Release", juce::NormalisableRange<float> (1.0f, 7.0f, 0.01f), 4.0f,
                                           juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return releaseToText (v); })));
    comp->addChild (std::make_unique<APC> (ParameterID { ids::compRatio, kVersion }, "Ratio", juce::StringArray { "BP", "1:1", "4:1", "8:1", "12:1", "20:1", "All" }, 2));
    comp->addChild (std::make_unique<APC> (ParameterID { ids::compLoad, kVersion }, "Input Load", juce::StringArray { "15k", "600R" }, 0));
    comp->addChild (std::make_unique<APC> (ParameterID { ids::meterMode, kVersion }, "Meter", juce::StringArray { "GR", "PRE", "COMP" }, 0,
                                           juce::AudioParameterChoiceAttributes().withAutomatable (false)));
    layout.add (std::move (comp));

    // ---------------------------------------------------------------- global
    auto glob = std::make_unique<juce::AudioProcessorParameterGroup> ("global", "Global", "|");
    glob->addChild (std::make_unique<APC> (ParameterID { ids::routing, kVersion }, "Routing", juce::StringArray { "Pre > Comp", "Comp > Pre" }, 0));
    glob->addChild (std::make_unique<APF> (ParameterID { ids::mix, kVersion }, "Mix", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
                                           juce::AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction ([] (float v, int) { return juce::String (v, 0) + " %"; })));
    glob->addChild (std::make_unique<APF> (ParameterID { ids::inTrim, kVersion }, "Input Trim", juce::NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, dbAttr));
    glob->addChild (std::make_unique<APF> (ParameterID { ids::outTrim, kVersion }, "Output Trim", juce::NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, dbAttr));
    glob->addChild (std::make_unique<APB> (ParameterID { ids::autoGain, kVersion }, "Auto Gain", false));
    glob->addChild (std::make_unique<APB> (ParameterID { ids::link, kVersion }, "Stereo Link", true));
    glob->addChild (std::make_unique<APC> (ParameterID { ids::oversamp, kVersion }, "Oversampling", juce::StringArray { "1x", "2x", "4x", "8x", "16x" }, 2));
    glob->addChild (std::make_unique<APB> (ParameterID { ids::noise, kVersion }, "Analog Noise", false));
    glob->addChild (std::make_unique<APF> (ParameterID { ids::vuCal, kVersion }, "VU Calibration", juce::NormalisableRange<float> (-24.0f, -8.0f, 0.5f), -18.0f,
                                           juce::AudioParameterFloatAttributes().withAutomatable (false).withStringFromValueFunction ([] (float v, int) {
                                               return "0 VU = " + juce::String (v, 1) + " dBFS"; })));
    layout.add (std::move (glob));
    return layout;
}

//==============================================================================
std::atomic<float>* ParameterCache::get (juce::AudioProcessorValueTreeState& s, const char* id)
{
    auto* p = s.getRawParameterValue (id);
    jassert (p != nullptr);
    return p;
}

ParameterCache::ParameterCache (juce::AudioProcessorValueTreeState& s)
    : preOn (get (s, ids::preOn)), preInput (get (s, ids::preInput)), preImp (get (s, ids::preImp)), prePad (get (s, ids::prePad)),
      prePhase (get (s, ids::prePhase)), preLowCut (get (s, ids::preLowCut)), preGain (get (s, ids::preGain)), preLevel (get (s, ids::preLevel)),
      eqLoFreq (get (s, ids::eqLoFreq)), eqLoGain (get (s, ids::eqLoGain)), eqHiFreq (get (s, ids::eqHiFreq)), eqHiGain (get (s, ids::eqHiGain)),
      compInput (get (s, ids::compInput)), compOutput (get (s, ids::compOutput)), compAttack (get (s, ids::compAttack)),
      compRelease (get (s, ids::compRelease)), compRatio (get (s, ids::compRatio)), compLoad (get (s, ids::compLoad)), meter (get (s, ids::meterMode)),
      routing (get (s, ids::routing)), mix (get (s, ids::mix)), inTrim (get (s, ids::inTrim)), outTrim (get (s, ids::outTrim)),
      autoGain (get (s, ids::autoGain)), link (get (s, ids::link)), oversamp (get (s, ids::oversamp)), noise (get (s, ids::noise)), vuCal (get (s, ids::vuCal))
{
}

StripSettings ParameterCache::read() const noexcept
{
    auto i = [] (const std::atomic<float>* p) { return (int) std::lround (p->load (std::memory_order_relaxed)); };
    auto f = [] (const std::atomic<float>* p) { return (double) p->load (std::memory_order_relaxed); };
    auto b = [] (const std::atomic<float>* p) { return p->load (std::memory_order_relaxed) >= 0.5f; };

    StripSettings s;
    s.preOn = b (preOn);
    s.polarity = b (prePhase);
    s.pre.inputMode = i (preInput);
    s.pre.impedance = i (preImp);
    s.pre.pad = b (prePad);
    s.pre.lowCut = i (preLowCut);
    s.pre.gainStep = i (preGain);
    s.pre.level = f (preLevel);
    s.pre.loFreq = i (eqLoFreq);
    s.pre.loGainStep = i (eqLoGain);
    s.pre.hiFreq = i (eqHiFreq);
    s.pre.hiGainStep = i (eqHiGain);
    s.pre.load600 = i (compLoad) == 1;
    s.comp.inputDb = f (compInput);
    s.comp.outputDb = f (compOutput);
    s.comp.attack = f (compAttack);
    s.comp.release = f (compRelease);
    s.comp.ratio = i (compRatio);
    s.routing = i (routing);
    s.mix = f (mix) * 0.01;
    s.inTrimDb = f (inTrim);
    s.outTrimDb = f (outTrim);
    s.autoGain = b (autoGain);
    s.link = b (link);
    s.osStages = i (oversamp);
    s.noise = b (noise);
    return s;
}
} // namespace v76
