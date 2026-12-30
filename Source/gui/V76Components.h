// V76 Vintage Channel Strip - hardware-style controls and meters
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "V76LookAndFeel.h"

namespace v76::gui
{
//==============================================================================
// Rotary control with silk-screened scale and title (big knob, small knob or
// chicken-head selector). Stepped parameters snap like a rotary switch.
class KnobControl final : public juce::Component
{
public:
    enum class Style { big, small, chicken };

    KnobControl (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& title,
                 Style style, juce::StringArray scaleLabels, const juce::String& tooltip);

    void paint (juce::Graphics&) override;
    void resized() override;
    void setTitleBelow (bool b) { titleBelow = b; repaint(); }
    void setScaleRadius (float factor) { scaleFactor = factor; repaint(); }
    void setKnobScale (float f) { knobScale = f; resized(); repaint(); }
    juce::Slider& getSlider() { return slider; }

private:
    juce::Rectangle<float> knobArea() const;
    juce::Slider slider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    juce::RangedAudioParameter* param = nullptr;
    juce::String title;
    juce::StringArray labels;
    Style style;
    bool titleBelow = false;
    float scaleFactor = 1.0f;
    float knobScale = 0.66f;
};

//==============================================================================
// Bat-handle toggle switch (2 or 3 positions). Positions are listed top->bottom.
class SwitchControl final : public juce::Component, public juce::SettableTooltipClient
{
public:
    // valuesTopToBottom: parameter values (denormalised) for each lever position
    SwitchControl (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& title,
                   juce::StringArray labelsTopToBottom, std::vector<float> valuesTopToBottom, const juce::String& tooltip);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    int currentIndex() const;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    juce::String title;
    juce::StringArray labels;
    std::vector<float> values;
    float value = 0.0f;
};

//==============================================================================
// Row of illuminated push buttons bound to a choice parameter (e.g. meter select).
class LampSelector final : public juce::Component, public juce::SettableTooltipClient
{
public:
    LampSelector (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, juce::StringArray labels, const juce::String& tooltip);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    std::unique_ptr<juce::ParameterAttachment> attachment;
    juce::StringArray labels;
    int index = 0;
};

//==============================================================================
// Single illuminated push button bound to a bool parameter.
class LampButton final : public juce::Component, public juce::SettableTooltipClient
{
public:
    LampButton (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& text, const juce::String& tooltip);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    std::unique_ptr<juce::ParameterAttachment> attachment;
    juce::String text;
    bool on = false;
};

//==============================================================================
// Moving-coil VU meter: linear-in-voltage scale, IEC 60268-17 style needle
// ballistics (~300 ms to 99 %, ~1 % overshoot), warm lamp-lit face.
class VUMeter final : public juce::Component
{
public:
    explicit VUMeter (const juce::String& caption);
    void setTargetDb (float vuDb) { target = vuDb; }     // VU reading in dB (0 = 0 VU)
    void setCaption (const juce::String& c) { if (c != caption) { caption = c; repaint(); } }
    void setPowered (bool p) { if (p != powered) { powered = p; repaint(); } }
    void advance (double dtSeconds);
    void paint (juce::Graphics&) override;
    void resized() override { face = juce::Image(); }

private:
    static float dbToFraction (float db);
    static constexpr float kHalfArc = 0.74f;
    void renderFace (juce::Graphics&, juce::Rectangle<float> r);
    juce::String caption;
    juce::Image face;
    float target = -40.0f;
    double pos = 0.0, vel = 0.0;
    bool powered = true;
};

//==============================================================================
// Horizontal stereo LED peak meter with peak hold (digital in / out)
class LedMeter final : public juce::Component
{
public:
    explicit LedMeter (const juce::String& caption);
    void setLevels (float l, float r);
    void paint (juce::Graphics&) override;

private:
    juce::String caption;
    float level[2] { -100.0f, -100.0f }, hold[2] { -100.0f, -100.0f };
    int holdCount[2] { 0, 0 };
};
} // namespace v76::gui
