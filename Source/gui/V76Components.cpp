#include "V76Components.h"

namespace v76::gui
{
//==============================================================================
KnobControl::KnobControl (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& t,
                          Style s, juce::StringArray scaleLabels, const juce::String& tooltip)
    : title (t), labels (std::move (scaleLabels)), style (s)
{
    param = state.getParameter (paramId);
    jassert (param != nullptr);
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.getProperties().set ("v76style", style == Style::big ? "big" : (style == Style::chicken ? "chicken" : "small"));
    slider.setMouseDragSensitivity (style == Style::chicken ? 120 : 220);
    slider.setTooltip (tooltip);
    slider.setScrollWheelEnabled (true);
    slider.onValueChange = [this] { repaint(); };
    slider.onDragStart = [this] { repaint(); };
    slider.onDragEnd = [this] { repaint(); };
    addAndMakeVisible (slider);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, slider);
    if (param != nullptr)
        slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));

    // a 3-position rotary switch uses a narrower throw, like the hardware
    if (labels.size() == 3 && style == Style::chicken)
        slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.75f, juce::MathConstants<float>::pi * 2.25f, true);
    if (labels.size() == 4 && style == Style::chicken)
        slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.6f, juce::MathConstants<float>::pi * 2.4f, true);
}

juce::Rectangle<float> KnobControl::knobArea() const
{
    auto r = getLocalBounds().toFloat();
    const float titleH = 16.0f;
    if (titleBelow) r.removeFromBottom (titleH); else r.removeFromTop (titleH);
    const float d = juce::jmin (r.getWidth(), r.getHeight()) * (labels.isEmpty() ? 0.92f : knobScale);
    return juce::Rectangle<float> (d, d).withCentre (r.getCentre());
}

void KnobControl::resized()
{
    slider.setBounds (knobArea().toNearestInt());
}

void KnobControl::paint (juce::Graphics& g)
{
    const auto k = knobArea();
    const float R = k.getWidth() * 0.5f;
    const auto c = k.getCentre();
    const auto rp = slider.getRotaryParameters();
    const float a0 = rp.startAngleRadians, a1 = rp.endAngleRadians;

    // scale ticks + labels
    const int n = labels.size();
    if (n > 0)
    {
        const float fontH = juce::jlimit (8.5f, 12.5f, R * 0.30f);
        g.setFont (Fonts::label (fontH));
        for (int i = 0; i < n; ++i)
        {
            const float t = n == 1 ? 0.5f : (float) i / (float) (n - 1);
            const float a = a0 + t * (a1 - a0);
            const float sx = std::sin (a), sy = -std::cos (a);
            g.setColour (colours::silk.withAlpha (0.85f));
            g.drawLine (c.x + sx * R * 1.06f, c.y + sy * R * 1.06f, c.x + sx * R * 1.17f, c.y + sy * R * 1.17f, 1.4f);
            const float lr = R * 1.38f * scaleFactor;
            const juce::Rectangle<float> lb (c.x + sx * lr - 22.0f, c.y + sy * lr - fontH * 0.6f, 44.0f, fontH * 1.2f);
            g.setColour (colours::silk);
            g.drawText (labels[i], lb, juce::Justification::centred, false);
        }
    }
    else
    {
        // continuous knob without labels: fine dotted scale
        for (int i = 0; i <= 10; ++i)
        {
            const float a = a0 + (float) i / 10.0f * (a1 - a0);
            g.setColour (colours::silk.withAlpha (i % 5 == 0 ? 0.9f : 0.5f));
            const float r1 = R * 1.07f, r2 = R * (i % 5 == 0 ? 1.20f : 1.14f);
            g.drawLine (c.x + std::sin (a) * r1, c.y - std::cos (a) * r1, c.x + std::sin (a) * r2, c.y - std::cos (a) * r2, i % 5 == 0 ? 1.6f : 1.0f);
        }
    }

    // title or live value read-out
    auto tb = getLocalBounds().toFloat();
    const auto titleArea = titleBelow ? tb.removeFromBottom (16.0f) : tb.removeFromTop (16.0f);
    const bool live = slider.isMouseOverOrDragging (true) && param != nullptr;
    if (live)
    {
        const auto txt = param->getCurrentValueAsText();
        g.setFont (Fonts::bold (12.0f));
        const float w = juce::jmin (titleArea.getWidth(), juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), txt) + 14.0f);
        const auto pill = juce::Rectangle<float> (w, 15.0f).withCentre (titleArea.getCentre());
        g.setColour (juce::Colour (0xe6101112));
        g.fillRoundedRectangle (pill, 3.0f);
        g.setColour (colours::amber);
        g.drawText (txt, pill, juce::Justification::centred, false);
    }
    else
    {
        g.setFont (Fonts::bold (12.5f));
        g.setColour (colours::silk);
        g.drawText (title, titleArea, juce::Justification::centred, false);
    }
}

//==============================================================================
SwitchControl::SwitchControl (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& t,
                              juce::StringArray l, std::vector<float> v, const juce::String& tooltip)
    : title (t), labels (std::move (l)), values (std::move (v))
{
    setTooltip (tooltip);
    if (auto* p = state.getParameter (paramId))
    {
        attachment = std::make_unique<juce::ParameterAttachment> (*p, [this] (float nv) { value = nv; repaint(); }, state.undoManager);
        attachment->sendInitialUpdate();
    }
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

int SwitchControl::currentIndex() const
{
    int best = 0;
    for (int i = 1; i < (int) values.size(); ++i)
        if (std::abs (values[(size_t) i] - value) < std::abs (values[(size_t) best] - value)) best = i;
    return best;
}

void SwitchControl::mouseDown (const juce::MouseEvent& e)
{
    if (attachment == nullptr || values.empty()) return;
    const int n = (int) values.size();
    int idx = currentIndex();
    if (n == 2) idx = 1 - idx;
    else idx = juce::jlimit (0, n - 1, idx + (e.position.y < (float) getHeight() * 0.55f ? -1 : 1));
    attachment->setValueAsCompleteGesture (values[(size_t) idx]);
}

void SwitchControl::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setFont (Fonts::bold (12.0f));
    g.setColour (colours::silk);
    g.drawText (title, r.removeFromTop (16.0f), juce::Justification::centred, false);

    const int n = juce::jmax (1, (int) values.size());
    const float leverX = r.getX() + juce::jmin (26.0f, r.getWidth() * 0.32f);
    const float cy = r.getCentreY();
    const float L = juce::jmin (r.getHeight() * 0.36f, 22.0f);
    const int idx = currentIndex();

    // position labels
    g.setFont (Fonts::label (10.5f));
    for (int i = 0; i < n; ++i)
    {
        const float y = n == 1 ? cy : cy - L + 2.0f * L * (float) i / (float) (n - 1);
        g.setColour (i == idx ? colours::silk : colours::silkDim.withAlpha (0.75f));
        g.drawText (labels[i], juce::Rectangle<float> (leverX + 13.0f, y - 7.0f, r.getRight() - leverX - 13.0f, 14.0f), juce::Justification::centredLeft, false);
    }

    // escutcheon plate + hex nut
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (leverX - 11.0f, cy - 10.0f, 22.0f, 22.0f);
    juce::Path hex;
    for (int i = 0; i < 6; ++i)
    {
        const float a = juce::MathConstants<float>::twoPi * (float) i / 6.0f + 0.5236f;
        const juce::Point<float> p (leverX + std::cos (a) * 9.5f, cy + std::sin (a) * 9.5f);
        if (i == 0) hex.startNewSubPath (p); else hex.lineTo (p);
    }
    hex.closeSubPath();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffe8eaec), leverX - 8, cy - 9, juce::Colour (0xff6b6e72), leverX + 8, cy + 9, false));
    g.fillPath (hex);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.strokePath (hex, juce::PathStrokeType (0.7f));
    g.setColour (juce::Colour (0xff1a1b1c));
    g.fillEllipse (leverX - 4.5f, cy - 4.5f, 9.0f, 9.0f);

    // bat handle lever
    const float t = n == 1 ? 0.0f : -1.0f + 2.0f * (float) idx / (float) (n - 1);
    const float tipY = cy + t * L;
    const float tipR = std::abs (t) < 0.01f ? 6.5f : 4.6f;
    juce::Path lever;
    lever.startNewSubPath (leverX - 2.6f, cy);
    lever.lineTo (leverX - tipR * 0.75f, tipY);
    lever.lineTo (leverX + tipR * 0.75f, tipY);
    lever.lineTo (leverX + 2.6f, cy);
    lever.closeSubPath();
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillPath (lever, juce::AffineTransform::translation (1.5f, 2.0f));
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff4f6f8), leverX - 3, tipY, juce::Colour (0xff7d8186), leverX + 3, tipY, false));
    g.fillPath (lever);
    g.fillEllipse (leverX - tipR, tipY - tipR, tipR * 2, tipR * 2);
    g.setColour (juce::Colours::white.withAlpha (0.8f));
    g.fillEllipse (leverX - tipR * 0.55f, tipY - tipR * 0.7f, tipR * 0.7f, tipR * 0.6f);
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.drawEllipse (leverX - tipR, tipY - tipR, tipR * 2, tipR * 2, 0.6f);
}

//==============================================================================
LampSelector::LampSelector (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, juce::StringArray l, const juce::String& tooltip)
    : labels (std::move (l))
{
    setTooltip (tooltip);
    if (auto* p = state.getParameter (paramId))
    {
        attachment = std::make_unique<juce::ParameterAttachment> (*p, [this] (float v) { index = juce::roundToInt (v); repaint(); }, nullptr);
        attachment->sendInitialUpdate();
    }
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void LampSelector::mouseDown (const juce::MouseEvent& e)
{
    const int n = juce::jmax (1, labels.size());
    const int i = juce::jlimit (0, n - 1, (int) (e.position.x / ((float) getWidth() / (float) n)));
    if (attachment != nullptr) attachment->setValueAsCompleteGesture ((float) i);
}

void LampSelector::paint (juce::Graphics& g)
{
    const int n = juce::jmax (1, labels.size());
    const float w = (float) getWidth() / (float) n;
    for (int i = 0; i < n; ++i)
    {
        auto b = juce::Rectangle<float> (w * (float) i, 0.0f, w, (float) getHeight()).reduced (2.0f, 1.0f);
        const bool on = i == index;
        g.setGradientFill (juce::ColourGradient (on ? juce::Colour (0xff4a3a22) : juce::Colour (0xff36373a), b.getX(), b.getY(),
                                                 on ? juce::Colour (0xff22190e) : juce::Colour (0xff17181a), b.getX(), b.getBottom(), false));
        g.fillRoundedRectangle (b, 2.5f);
        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (b, 2.5f, 1.0f);
        const auto lamp = juce::Rectangle<float> (5.0f, 5.0f).withCentre ({ b.getX() + 8.0f, b.getCentreY() });
        if (on)
        {
            g.setColour (colours::amber.withAlpha (0.35f));
            g.fillEllipse (lamp.expanded (3.0f));
        }
        g.setColour (on ? colours::amber : juce::Colour (0xff4d3d26));
        g.fillEllipse (lamp);
        g.setFont (Fonts::bold (10.5f));
        g.setColour (on ? colours::amber : colours::silkDim);
        g.drawText (labels[i], b.withTrimmedLeft (12.0f), juce::Justification::centred, false);
    }
}

//==============================================================================
LampButton::LampButton (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& t, const juce::String& tooltip)
    : text (t)
{
    setTooltip (tooltip);
    if (auto* p = state.getParameter (paramId))
    {
        attachment = std::make_unique<juce::ParameterAttachment> (*p, [this] (float v) { on = v >= 0.5f; repaint(); }, state.undoManager);
        attachment->sendInitialUpdate();
    }
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void LampButton::mouseDown (const juce::MouseEvent&)
{
    if (attachment != nullptr) attachment->setValueAsCompleteGesture (on ? 0.0f : 1.0f);
}

void LampButton::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (1.0f);
    g.setGradientFill (juce::ColourGradient (on ? juce::Colour (0xff4a3a22) : juce::Colour (0xff36373a), b.getX(), b.getY(),
                                             on ? juce::Colour (0xff22190e) : juce::Colour (0xff17181a), b.getX(), b.getBottom(), false));
    g.fillRoundedRectangle (b, 3.0f);
    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (b, 3.0f, 1.0f);
    const auto lamp = juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ b.getX() + 10.0f, b.getCentreY() });
    if (on)
    {
        g.setColour (colours::amber.withAlpha (0.35f));
        g.fillEllipse (lamp.expanded (3.5f));
    }
    g.setColour (on ? colours::amber : juce::Colour (0xff4d3d26));
    g.fillEllipse (lamp);
    g.setFont (Fonts::bold (11.0f));
    g.setColour (on ? colours::amber : colours::silk);
    g.drawText (text, b.withTrimmedLeft (16.0f), juce::Justification::centred, false);
}

//==============================================================================
VUMeter::VUMeter (const juce::String& c) : caption (c) {}

float VUMeter::dbToFraction (float db)
{
    // moving-coil meter: deflection proportional to voltage, +3 VU = full scale
    return juce::jlimit (0.0f, 1.08f, std::pow (10.0f, db / 20.0f) / 1.4125375f);
}

void VUMeter::advance (double dt)
{
    const double u = dbToFraction (target);
    const double w = 13.8, z = 0.82; // 99 % in ~300 ms, ~1 % overshoot
    const int steps = 8;
    const double h = dt / steps;
    for (int i = 0; i < steps; ++i)
    {
        const double acc = w * w * (u - pos) - 2.0 * z * w * vel;
        vel += acc * h;
        pos += vel * h;
        if (pos < -0.02) { pos = -0.02; vel = 0.0; }    // end stops
        if (pos > 1.10) { pos = 1.10; vel = 0.0; }
    }
    repaint();
}

void VUMeter::renderFace (juce::Graphics& g, juce::Rectangle<float> r)
{
    // (local name 'plate' avoids shadowing the cached image member)
    // bezel
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a4b4f), r.getX(), r.getY(), juce::Colour (0xff0c0c0d), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, 6.0f);
    const auto fr = r.reduced (7.0f);
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (fr.expanded (1.5f), 4.0f);

    // lamp-lit cream fr
    juce::ColourGradient lit (colours::vuFace.brighter (0.08f), fr.getCentreX(), fr.getBottom() + fr.getHeight() * 0.2f,
                              colours::vuFace.darker (0.32f), fr.getX(), fr.getY(), true);
    g.setGradientFill (lit);
    g.fillRoundedRectangle (fr, 3.0f);

    const juce::Point<float> pivot (fr.getCentreX(), fr.getBottom() + fr.getHeight() * 0.42f);
    const float rs = fr.getHeight() * 1.02f;
    const float halfArc = kHalfArc;
    auto angleFor = [&] (float frac) { return -halfArc + 2.0f * halfArc * frac; };
    auto pt = [&] (float a, float radius) { return juce::Point<float> (pivot.x + std::sin (a) * radius, pivot.y - std::cos (a) * radius); };

    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (fr.toNearestInt());

    // red zone
    {
        juce::Path red;
        red.addCentredArc (pivot.x, pivot.y, rs, rs, 0.0f, angleFor (dbToFraction (0.0f)), angleFor (1.0f), true);
        g.setColour (colours::vuRed);
        g.strokePath (red, juce::PathStrokeType (fr.getHeight() * 0.07f));
        juce::Path black;
        black.addCentredArc (pivot.x, pivot.y, rs - fr.getHeight() * 0.03f, rs - fr.getHeight() * 0.03f, 0.0f, angleFor (0.0f), angleFor (dbToFraction (0.0f)), true);
        g.setColour (colours::vuInk);
        g.strokePath (black, juce::PathStrokeType (1.2f));
    }
    // ticks and numerals
    const int marks[] = { -20, -10, -7, -5, -3, -2, -1, 0, 1, 2, 3 };
    const float numH = juce::jlimit (8.0f, 12.0f, fr.getHeight() * 0.12f);
    for (int m : marks)
    {
        const float a = angleFor (dbToFraction ((float) m));
        g.setColour (m > 0 ? colours::vuRed : colours::vuInk);
        g.drawLine ({ pt (a, rs - fr.getHeight() * 0.06f), pt (a, rs + fr.getHeight() * 0.05f) }, m == 0 ? 2.0f : 1.3f);
        const auto p = pt (a, rs + fr.getHeight() * 0.13f);
        g.setFont (Fonts::bold (numH));
        const juce::String s = juce::String (std::abs (m));
        g.drawText (s, juce::Rectangle<float> (p.x - 12.0f, p.y - numH * 0.6f, 24.0f, numH * 1.2f), juce::Justification::centred, false);
    }
    for (int m = -6; m < 0; ++m)
    {
        if (m == -5 || m == -3 || m == -2 || m == -1) continue;
        const float a = angleFor (dbToFraction ((float) m));
        g.setColour (colours::vuInk);
        g.drawLine ({ pt (a, rs - fr.getHeight() * 0.04f), pt (a, rs + fr.getHeight() * 0.02f) }, 1.0f);
    }
    // percentage scale
    for (int i = 0; i <= 10; ++i)
    {
        const float a = angleFor ((float) i / 10.0f / 1.4125375f * 1.0f);
        g.setColour (colours::vuInk.withAlpha (0.6f));
        g.drawLine ({ pt (a, rs - fr.getHeight() * 0.13f), pt (a, rs - fr.getHeight() * 0.09f) }, 0.8f);
    }
    g.setFont (Fonts::label (numH * 0.75f));
    g.setColour (colours::vuInk.withAlpha (0.8f));
    {
        const auto pl = pt (angleFor (0.0f) - 0.02f, rs - fr.getHeight() * 0.22f);
        g.drawText ("-", juce::Rectangle<float> (pl.x - 6, pl.y - 8, 12, 16), juce::Justification::centred, false);
        const auto pr = pt (angleFor (1.0f) + 0.02f, rs - fr.getHeight() * 0.22f);
        g.setColour (colours::vuRed);
        g.drawText ("+", juce::Rectangle<float> (pr.x - 6, pr.y - 8, 12, 16), juce::Justification::centred, false);
    }
    g.setColour (colours::vuInk);
    g.setFont (Fonts::title (fr.getHeight() * 0.24f));
    g.drawText ("VU", fr.withTrimmedTop (fr.getHeight() * 0.50f).withTrimmedBottom (fr.getHeight() * 0.05f), juce::Justification::centred, false);
}

void VUMeter::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    const float scale = 2.0f;
    if (face.isNull() || face.getWidth() != (int) (r.getWidth() * scale))
    {
        face = juce::Image (juce::Image::ARGB, juce::jmax (1, (int) (r.getWidth() * scale)), juce::jmax (1, (int) (r.getHeight() * scale)), true);
        juce::Graphics fg (face);
        fg.addTransform (juce::AffineTransform::scale (scale));
        renderFace (fg, r);
    }
    g.drawImage (face, r, juce::RectanglePlacement::stretchToFit);

    auto faceR = r.reduced (7.0f);
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (faceR.toNearestInt());
        // caption
        g.setFont (Fonts::bold (juce::jlimit (8.0f, 11.0f, faceR.getHeight() * 0.10f)));
        g.setColour (colours::vuInk.withAlpha (0.85f));
        g.drawText (caption, faceR.reduced (6.0f, 4.0f).removeFromBottom (faceR.getHeight() * 0.18f), juce::Justification::centredLeft, false);

        // needle
        const juce::Point<float> pivot (faceR.getCentreX(), faceR.getBottom() + faceR.getHeight() * 0.42f);
        const float a = -kHalfArc + 2.0f * kHalfArc * (float) pos;
        const float len = faceR.getHeight() * 1.20f;
        const juce::Point<float> tip (pivot.x + std::sin (a) * len, pivot.y - std::cos (a) * len);
        const juce::Point<float> base (pivot.x + std::sin (a) * faceR.getHeight() * 0.45f, pivot.y - std::cos (a) * faceR.getHeight() * 0.45f);
        g.setColour (juce::Colours::black.withAlpha (0.18f));
        g.drawLine ({ base.translated (2.0f, 2.5f), tip.translated (2.0f, 2.5f) }, 1.6f);
        g.setColour (juce::Colour (0xff141210));
        g.drawLine ({ base, tip }, 1.4f);
        // pivot housing
        const float hr = faceR.getHeight() * 0.11f;
        const juce::Point<float> hc (faceR.getCentreX(), faceR.getBottom() + hr * 0.25f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3a3a), hc.x, hc.y - hr, juce::Colour (0xff050505), hc.x, hc.y + hr, false));
        g.fillEllipse (hc.x - hr * 2.2f, hc.y - hr, hr * 4.4f, hr * 2.0f);

        if (! powered)
        {
            g.setColour (juce::Colours::black.withAlpha (0.45f));
            g.fillRect (faceR);
        }
        // glass reflection
        juce::Path glass;
        glass.addRoundedRectangle (faceR.withHeight (faceR.getHeight() * 0.42f), 3.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.20f), faceR.getX(), faceR.getY(),
                                                 juce::Colours::white.withAlpha (0.0f), faceR.getX(), faceR.getY() + faceR.getHeight() * 0.42f, false));
        g.fillPath (glass);
    }
}

//==============================================================================
LedMeter::LedMeter (const juce::String& c) : caption (c) {}

void LedMeter::setLevels (float l, float r)
{
    const float in[2] = { l, r };
    for (int i = 0; i < 2; ++i)
    {
        level[i] = in[i] > level[i] ? in[i] : juce::jmax (in[i], level[i] - 1.2f); // ~36 dB/s fall at 30 Hz
        if (in[i] >= hold[i]) { hold[i] = in[i]; holdCount[i] = 45; }
        else if (--holdCount[i] <= 0) hold[i] = juce::jmax (-100.0f, hold[i] - 1.5f);
    }
    repaint();
}

void LedMeter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setFont (Fonts::bold (10.5f));
    g.setColour (colours::silk);
    g.drawText (caption, r.removeFromLeft (30.0f), juce::Justification::centredLeft, false);
    const auto peakText = juce::String (hold[0] > hold[1] ? hold[0] : hold[1], 1);
    g.setColour (juce::jmax (hold[0], hold[1]) >= 0.0f ? colours::ledRed : colours::silkDim);
    g.setFont (Fonts::medium (10.5f));
    g.drawText (juce::jmax (hold[0], hold[1]) <= -99.0f ? "-inf" : peakText, r.removeFromRight (34.0f), juce::Justification::centredRight, false);
    r.removeFromRight (4.0f);

    g.setColour (juce::Colour (0xff0b0b0c));
    g.fillRoundedRectangle (r, 2.0f);
    const int segs = 30;
    const float lo = -48.0f, hi = 6.0f;
    const float segW = (r.getWidth() - 4.0f) / (float) segs;
    for (int ch = 0; ch < 2; ++ch)
    {
        const float rowH = (r.getHeight() - 6.0f) * 0.5f;
        const float y = r.getY() + 2.0f + (float) ch * (rowH + 2.0f);
        for (int s = 0; s < segs; ++s)
        {
            const float db = lo + (hi - lo) * ((float) s + 0.5f) / (float) segs;
            const auto col = db >= 0.0f ? colours::ledRed : (db >= -12.0f ? colours::ledAmber : colours::ledGreen);
            const bool lit = db <= level[ch];
            const bool isHold = std::abs (db - hold[ch]) < (hi - lo) / (float) segs * 0.5f;
            g.setColour (lit || isHold ? col : col.withAlpha (0.10f));
            g.fillRect (juce::Rectangle<float> (r.getX() + 2.0f + segW * (float) s, y, segW - 1.5f, rowH));
        }
    }
}
} // namespace v76::gui
