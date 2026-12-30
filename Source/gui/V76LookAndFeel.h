// V76 Vintage Channel Strip - look and feel (all graphics are drawn procedurally)
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace v76::gui
{
namespace colours
{
    const juce::Colour panelDark   { 0xff1b1c1e };
    const juce::Colour panelMid    { 0xff2a2b2e };
    const juce::Colour panelLight  { 0xff3a3b3f };
    const juce::Colour silk        { 0xffe9e2cf }; // cream silk-screen
    const juce::Colour silkDim     { 0xffa8a193 };
    const juce::Colour accent      { 0xffd8502a }; // vintage red-orange
    const juce::Colour amber       { 0xffffb347 };
    const juce::Colour vuFace      { 0xfff3e6c4 };
    const juce::Colour vuInk       { 0xff2a2017 };
    const juce::Colour vuRed       { 0xffc0392b };
    const juce::Colour ledRed      { 0xffff3b30 };
    const juce::Colour ledGreen    { 0xff6ee26e };
    const juce::Colour ledAmber    { 0xffffc23d };
    const juce::Colour chrome      { 0xffd9dde2 };
} // namespace colours

struct Fonts
{
    static juce::Font title (float h);    // Anton
    static juce::Font label (float h);    // Fira Sans SemiBold
    static juce::Font bold (float h);     // Fira Sans Bold
    static juce::Font medium (float h);   // Fira Sans Medium
};

class V76LookAndFeel final : public juce::LookAndFeel_V4
{
public:
    V76LookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    void drawTooltip (juce::Graphics&, const juce::String& text, int w, int h) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos, juce::Rectangle<int> parentArea) override;
    juce::Font getLabelFont (juce::Label&) override;

    static void drawBigKnob (juce::Graphics&, juce::Rectangle<float> r, float angle);
    static void drawSmallKnob (juce::Graphics&, juce::Rectangle<float> r, float angle);
    static void drawChickenHead (juce::Graphics&, juce::Rectangle<float> r, float angle);
    static void drawScrew (juce::Graphics&, juce::Point<float> c, float radius, float slotAngle);
};
} // namespace v76::gui
