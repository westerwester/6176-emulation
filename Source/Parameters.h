// V76 Vintage Channel Strip - parameter definitions shared by processor, GUI and presets
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/V76ChannelStrip.h"

namespace v76::ids
{
// 610-style tube preamp
inline constexpr const char* preOn     = "pre_on";
inline constexpr const char* preInput  = "pre_input";
inline constexpr const char* preImp    = "pre_imp";
inline constexpr const char* prePad    = "pre_pad";
inline constexpr const char* prePhase  = "pre_phase";
inline constexpr const char* preLowCut = "pre_lowcut";
inline constexpr const char* preGain   = "pre_gain";
inline constexpr const char* preLevel  = "pre_level";
inline constexpr const char* eqLoFreq  = "eq_lo_freq";
inline constexpr const char* eqLoGain  = "eq_lo_gain";
inline constexpr const char* eqHiFreq  = "eq_hi_freq";
inline constexpr const char* eqHiGain  = "eq_hi_gain";
// 1176-style FET limiter
inline constexpr const char* compInput   = "comp_input";
inline constexpr const char* compOutput  = "comp_output";
inline constexpr const char* compAttack  = "comp_attack";
inline constexpr const char* compRelease = "comp_release";
inline constexpr const char* compRatio   = "comp_ratio";
inline constexpr const char* compLoad    = "comp_load";
inline constexpr const char* meterMode   = "meter_mode";
// global
inline constexpr const char* routing   = "routing";
inline constexpr const char* mix       = "mix";
inline constexpr const char* inTrim    = "in_trim";
inline constexpr const char* outTrim   = "out_trim";
inline constexpr const char* autoGain  = "auto_gain";
inline constexpr const char* link      = "link";
inline constexpr const char* oversamp  = "oversampling";
inline constexpr const char* noise     = "noise";
inline constexpr const char* vuCal     = "vu_cal";
} // namespace v76::ids

namespace v76
{
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

// Cached raw parameter pointers for the audio thread (no string look-ups per block).
struct ParameterCache
{
    explicit ParameterCache (juce::AudioProcessorValueTreeState& apvts);
    StripSettings read() const noexcept;
    double vuCalDbfs() const noexcept { return (double) vuCal->load(); }
    int meterMode() const noexcept { return (int) meter->load(); }

private:
    std::atomic<float>* get (juce::AudioProcessorValueTreeState& s, const char* id);
    std::atomic<float> *preOn, *preInput, *preImp, *prePad, *prePhase, *preLowCut, *preGain, *preLevel,
                       *eqLoFreq, *eqLoGain, *eqHiFreq, *eqHiGain,
                       *compInput, *compOutput, *compAttack, *compRelease, *compRatio, *compLoad, *meter,
                       *routing, *mix, *inTrim, *outTrim, *autoGain, *link, *oversamp, *noise, *vuCal;
};

// Display helpers shared with the editor
juce::String attackToText (float v);
juce::String releaseToText (float v);
} // namespace v76
