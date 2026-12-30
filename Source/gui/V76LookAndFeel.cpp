#include "V76LookAndFeel.h"
#include "BinaryData.h"

namespace v76::gui
{
namespace
{
    juce::Typeface::Ptr loadFace (const void* data, int size)
    {
        return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
    }
    juce::Typeface::Ptr faceTitle()  { static auto t = loadFace (BinaryData::AntonRegular_ttf, BinaryData::AntonRegular_ttfSize); return t; }
    juce::Typeface::Ptr faceLabel()  { static auto t = loadFace (BinaryData::FiraSansSemiBold_ttf, BinaryData::FiraSansSemiBold_ttfSize); return t; }
    juce::Typeface::Ptr faceBold()   { static auto t = loadFace (BinaryData::FiraSansBold_ttf, BinaryData::FiraSansBold_ttfSize); return t; }
    juce::Typeface::Ptr faceMedium() { static auto t = loadFace (BinaryData::FiraSansMedium_ttf, BinaryData::FiraSansMedium_ttfSize); return t; }
} // namespace

juce::Font Fonts::title (float h)  { return juce::Font (juce::FontOptions (faceTitle()).withHeight (h)); }
juce::Font Fonts::label (float h)  { return juce::Font (juce::FontOptions (faceLabel()).withHeight (h)); }
juce::Font Fonts::bold (float h)   { return juce::Font (juce::FontOptions (faceBold()).withHeight (h)); }
juce::Font Fonts::medium (float h) { return juce::Font (juce::FontOptions (faceMedium()).withHeight (h)); }

V76LookAndFeel::V76LookAndFeel()
{
    setColour (juce::ComboBox::backgroundColourId, colours::panelDark);
    setColour (juce::ComboBox::textColourId, colours::silk);
    setColour (juce::ComboBox::outlineColourId, juce::Colours::black);
    setColour (juce::ComboBox::arrowColourId, colours::silkDim);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff17181a));
    setColour (juce::PopupMenu::textColourId, colours::silk);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, colours::accent.withAlpha (0.85f));
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour (juce::PopupMenu::headerTextColourId, colours::amber);
    setColour (juce::TextButton::buttonColourId, colours::panelLight);
    setColour (juce::TextButton::buttonOnColourId, colours::accent);
    setColour (juce::TextButton::textColourOffId, colours::silk);
    setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    setColour (juce::Label::textColourId, colours::silk);
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xf0151515));
    setColour (juce::TooltipWindow::textColourId, colours::silk);
    setColour (juce::TooltipWindow::outlineColourId, colours::accent);
    setColour (juce::TextEditor::backgroundColourId, colours::panelDark);
    setColour (juce::TextEditor::textColourId, colours::silk);
    setColour (juce::TextEditor::outlineColourId, colours::panelLight);
    setColour (juce::TextEditor::focusedOutlineColourId, colours::accent);
    setColour (juce::AlertWindow::backgroundColourId, juce::Colour (0xff202124));
    setColour (juce::AlertWindow::textColourId, colours::silk);
    setColour (juce::AlertWindow::outlineColourId, colours::accent);
}

//==============================================================================
void V76LookAndFeel::drawScrew (juce::Graphics& g, juce::Point<float> c, float r, float slotAngle)
{
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillEllipse (c.x - r * 1.15f, c.y - r * 1.05f, r * 2.3f, r * 2.3f);
    juce::ColourGradient grad (juce::Colour (0xffe6e8ea), c.x - r * 0.6f, c.y - r * 0.7f, juce::Colour (0xff5b5e62), c.x + r * 0.7f, c.y + r * 0.8f, false);
    g.setGradientFill (grad);
    g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawEllipse (c.x - r, c.y - r, 2 * r, 2 * r, 0.6f);
    juce::Path slot;
    slot.addRoundedRectangle (-r * 0.85f, -r * 0.13f, r * 1.7f, r * 0.26f, r * 0.08f);
    slot.applyTransform (juce::AffineTransform::rotation (slotAngle).translated (c));
    g.setColour (juce::Colour (0xff2a2c2e));
    g.fillPath (slot);
}

void V76LookAndFeel::drawBigKnob (juce::Graphics& g, juce::Rectangle<float> r, float angle)
{
    const float R = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;
    const auto c = r.getCentre();

    // contact shadow
    for (int i = 0; i < 6; ++i)
    {
        const float s = R * (1.0f + 0.03f * (float) i);
        g.setColour (juce::Colours::black.withAlpha (0.10f));
        g.fillEllipse (c.x - s, c.y - s + R * 0.10f, 2 * s, 2 * s);
    }
    // skirt
    juce::ColourGradient skirt (juce::Colour (0xff3d3e41), c.x, c.y - R, juce::Colour (0xff060606), c.x, c.y + R, false);
    g.setGradientFill (skirt);
    g.fillEllipse (c.x - R, c.y - R, 2 * R, 2 * R);
    // knurling
    const int teeth = 60;
    for (int i = 0; i < teeth; ++i)
    {
        const float a = juce::MathConstants<float>::twoPi * (float) i / (float) teeth + angle;
        const float lit = 0.5f + 0.5f * std::cos (a + 2.3f);
        g.setColour ((i % 2 == 0 ? juce::Colours::white : juce::Colours::black).withAlpha (i % 2 == 0 ? 0.05f + 0.16f * lit : 0.35f));
        const juce::Point<float> p1 (c.x + std::sin (a) * R * 0.80f, c.y - std::cos (a) * R * 0.80f);
        const juce::Point<float> p2 (c.x + std::sin (a) * R * 0.97f, c.y - std::cos (a) * R * 0.97f);
        g.drawLine ({ p1, p2 }, R * 0.035f);
    }
    g.setColour (juce::Colours::black);
    g.drawEllipse (c.x - R, c.y - R, 2 * R, 2 * R, R * 0.02f);
    // skirt index mark
    {
        const juce::Point<float> p1 (c.x + std::sin (angle) * R * 0.80f, c.y - std::cos (angle) * R * 0.80f);
        const juce::Point<float> p2 (c.x + std::sin (angle) * R * 0.98f, c.y - std::cos (angle) * R * 0.98f);
        g.setColour (colours::silk);
        g.drawLine ({ p1, p2 }, R * 0.06f);
    }
    // cap
    const float cr = R * 0.70f;
    juce::ColourGradient cap (juce::Colour (0xff4a4b4f), c.x - cr * 0.4f, c.y - cr, juce::Colour (0xff0b0b0c), c.x + cr * 0.3f, c.y + cr, false);
    g.setGradientFill (cap);
    g.fillEllipse (c.x - cr, c.y - cr, 2 * cr, 2 * cr);
    juce::ColourGradient spec (juce::Colours::white.withAlpha (0.22f), c.x - cr * 0.35f, c.y - cr * 0.55f,
                               juce::Colours::white.withAlpha (0.0f), c.x - cr * 0.35f + cr * 0.9f, c.y - cr * 0.55f + cr * 0.9f, true);
    g.setGradientFill (spec);
    g.fillEllipse (c.x - cr, c.y - cr, 2 * cr, 2 * cr);
    g.setColour (juce::Colours::black.withAlpha (0.8f));
    g.drawEllipse (c.x - cr, c.y - cr, 2 * cr, 2 * cr, R * 0.025f);
    // pointer line on the cap
    const juce::Point<float> a1 (c.x + std::sin (angle) * cr * 0.18f, c.y - std::cos (angle) * cr * 0.18f);
    const juce::Point<float> a2 (c.x + std::sin (angle) * cr * 0.93f, c.y - std::cos (angle) * cr * 0.93f);
    g.setColour (colours::silk);
    g.drawLine ({ a1, a2 }, R * 0.07f);
}

void V76LookAndFeel::drawSmallKnob (juce::Graphics& g, juce::Rectangle<float> r, float angle)
{
    const float R = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;
    const auto c = r.getCentre();
    for (int i = 0; i < 4; ++i)
    {
        const float s = R * (1.0f + 0.04f * (float) i);
        g.setColour (juce::Colours::black.withAlpha (0.12f));
        g.fillEllipse (c.x - s, c.y - s + R * 0.10f, 2 * s, 2 * s);
    }
    juce::ColourGradient body (juce::Colour (0xff47484b), c.x - R * 0.5f, c.y - R, juce::Colour (0xff070707), c.x + R * 0.4f, c.y + R, false);
    g.setGradientFill (body);
    g.fillEllipse (c.x - R, c.y - R, 2 * R, 2 * R);
    const int teeth = 36;
    for (int i = 0; i < teeth; ++i)
    {
        const float a = juce::MathConstants<float>::twoPi * (float) i / (float) teeth + angle;
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.drawLine ({ { c.x + std::sin (a) * R * 0.84f, c.y - std::cos (a) * R * 0.84f }, { c.x + std::sin (a) * R * 0.98f, c.y - std::cos (a) * R * 0.98f } }, R * 0.05f);
    }
    const float cr = R * 0.74f;
    juce::ColourGradient cap (juce::Colour (0xff3f4043), c.x, c.y - cr, juce::Colour (0xff121213), c.x, c.y + cr, false);
    g.setGradientFill (cap);
    g.fillEllipse (c.x - cr, c.y - cr, 2 * cr, 2 * cr);
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.fillEllipse (c.x - cr * 0.7f, c.y - cr * 0.85f, cr * 1.0f, cr * 0.6f);
    g.setColour (colours::silk);
    g.drawLine ({ { c.x + std::sin (angle) * cr * 0.25f, c.y - std::cos (angle) * cr * 0.25f },
                  { c.x + std::sin (angle) * R * 0.97f, c.y - std::cos (angle) * R * 0.97f } }, R * 0.10f);
}

void V76LookAndFeel::drawChickenHead (juce::Graphics& g, juce::Rectangle<float> r, float angle)
{
    const float R = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;
    const auto c = r.getCentre();
    // round base
    for (int i = 0; i < 4; ++i)
    {
        const float s = R * (0.62f + 0.04f * (float) i);
        g.setColour (juce::Colours::black.withAlpha (0.12f));
        g.fillEllipse (c.x - s, c.y - s + R * 0.08f, 2 * s, 2 * s);
    }
    juce::ColourGradient base (juce::Colour (0xff333436), c.x, c.y - R * 0.6f, juce::Colour (0xff080808), c.x, c.y + R * 0.6f, false);
    g.setGradientFill (base);
    g.fillEllipse (c.x - R * 0.60f, c.y - R * 0.60f, R * 1.2f, R * 1.2f);

    // chicken-head pointer (drawn pointing up, then rotated)
    juce::Path p;
    p.startNewSubPath (-0.36f * R, 0.30f * R);
    p.quadraticTo (-0.50f * R, -0.05f * R, -0.20f * R, -0.55f * R);
    p.quadraticTo (-0.08f * R, -0.97f * R, 0.0f, -0.98f * R);
    p.quadraticTo (0.08f * R, -0.97f * R, 0.20f * R, -0.55f * R);
    p.quadraticTo (0.50f * R, -0.05f * R, 0.36f * R, 0.30f * R);
    p.quadraticTo (0.0f, 0.62f * R, -0.36f * R, 0.30f * R);
    p.closeSubPath();
    const auto tf = juce::AffineTransform::rotation (angle).translated (c);
    juce::Path shadow (p);
    shadow.applyTransform (juce::AffineTransform::rotation (angle).translated (c.x, c.y + R * 0.09f));
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillPath (shadow);
    p.applyTransform (tf);
    juce::ColourGradient body (juce::Colour (0xff4b4c50), c.x - R * 0.4f, c.y - R * 0.8f, juce::Colour (0xff050505), c.x + R * 0.4f, c.y + R * 0.6f, false);
    g.setGradientFill (body);
    g.fillPath (p);
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.strokePath (p, juce::PathStrokeType (R * 0.025f));
    // inlaid white line
    g.setColour (colours::silk);
    g.drawLine ({ { c.x + std::sin (angle) * R * 0.12f, c.y - std::cos (angle) * R * 0.12f },
                  { c.x + std::sin (angle) * R * 0.86f, c.y - std::cos (angle) * R * 0.86f } }, R * 0.07f);
    // centre boss
    juce::ColourGradient boss (juce::Colour (0xff505155), c.x, c.y - R * 0.2f, juce::Colour (0xff101010), c.x, c.y + R * 0.2f, false);
    g.setGradientFill (boss);
    g.fillEllipse (c.x - R * 0.17f, c.y - R * 0.17f, R * 0.34f, R * 0.34f);
}

void V76LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    const auto style = s.getProperties()["v76style"].toString();
    const float angle = start + pos * (end - start);
    const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
    if (style == "big") drawBigKnob (g, r, angle);
    else if (style == "chicken") drawChickenHead (g, r, angle);
    else drawSmallKnob (g, r, angle);

    if (s.isEnabled() == false)
    {
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillEllipse (r);
    }
}

//==============================================================================
void V76LookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (juce::Colour (0xff0e0f10));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (juce::Colours::white.withAlpha (box.isMouseOver (true) ? 0.25f : 0.12f));
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
    juce::Path arrow;
    const float ax = (float) w - 12.0f, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour (colours::silkDim);
    g.fillPath (arrow);
}

juce::Font V76LookAndFeel::getComboBoxFont (juce::ComboBox&) { return Fonts::medium (13.0f); }

void V76LookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (6, 1, box.getWidth() - 24, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
    label.setJustificationType (juce::Justification::centredLeft);
}

juce::Font V76LookAndFeel::getPopupMenuFont() { return Fonts::medium (14.0f); }

void V76LookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (findColour (juce::PopupMenu::backgroundColourId));
    g.setColour (colours::accent.withAlpha (0.6f));
    g.drawRect (0, 0, w, h, 1);
}

void V76LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    juce::ColourGradient grad (on ? colours::accent.brighter (0.15f) : juce::Colour (0xff3b3c40), r.getX(), r.getY(),
                               on ? colours::accent.darker (0.35f) : juce::Colour (0xff1d1e20), r.getX(), r.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (r, 3.0f);
    if (over || down)
    {
        g.setColour (juce::Colours::white.withAlpha (down ? 0.18f : 0.08f));
        g.fillRoundedRectangle (r, 3.0f);
    }
    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 3, r.getRight() - 3);
}

juce::Font V76LookAndFeel::getTextButtonFont (juce::TextButton&, int buttonHeight) { return Fonts::bold (juce::jmin (13.0f, (float) buttonHeight * 0.55f)); }

juce::Font V76LookAndFeel::getLabelFont (juce::Label&) { return Fonts::medium (13.0f); }

void V76LookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h)
{
    g.fillAll (findColour (juce::TooltipWindow::backgroundColourId));
    g.setColour (colours::accent.withAlpha (0.8f));
    g.drawRect (0, 0, w, h, 1);
    g.setColour (colours::silk);
    g.setFont (Fonts::medium (13.0f));
    g.drawFittedText (text, juce::Rectangle<int> (w, h).reduced (8, 4), juce::Justification::centredLeft, 4);
}

juce::Rectangle<int> V76LookAndFeel::getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos, juce::Rectangle<int> parentArea)
{
    const int w = juce::jmin (360, (int) juce::GlyphArrangement::getStringWidth (Fonts::medium (13.0f), tipText) + 20);
    const int lines = 1 + (int) juce::GlyphArrangement::getStringWidth (Fonts::medium (13.0f), tipText) / 340;
    const int h = 10 + lines * 17;
    return juce::Rectangle<int> (screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 12) : screenPos.x + 24,
                                 screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + 6) : screenPos.y + 6, w, h)
        .constrainedWithin (parentArea);
}
} // namespace v76::gui
