#include "PluginEditor.h"

using namespace v76;
using namespace v76::gui;
using KS = KnobControl::Style;

namespace
{
    const juce::StringArray eqLabels { "-9", "", "", "-3", "", "0", "", "+3", "", "", "+9" };
    const juce::StringArray attLabels { "48", "42", "36", "30", "24", "18", "12", "6", "0" };
}

V76AudioProcessorEditor::V76AudioProcessorEditor (V76AudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      preOn (p.apvts, ids::preOn, "POWER", { "ON", "OFF" }, { 1.0f, 0.0f }, "Tube preamp section in / out (relay bypass)"),
      inputSel (p.apvts, ids::preInput, "INPUT", { "MIC", "LINE", "HI-Z" }, { 0.0f, 1.0f, 2.0f },
                "Input select. MIC adds ~30 dB of tube gain through the mic transformer (drive!). LINE is the clean path. HI-Z goes straight to the grid."),
      impedance (p.apvts, ids::preImp, "IMPEDANCE", { "HI", "LO" }, { 1.0f, 0.0f },
                 "Mic: 2 kOhm (HI, brighter, +1.7 dB) or 500 Ohm (LO, damped).  Hi-Z: 2.2 MOhm or 47 kOhm pickup loading."),
      pad (p.apvts, ids::prePad, "PAD", { "-15", "OFF" }, { 1.0f, 0.0f }, "-15 dB pad before the mic transformer / Hi-Z input"),
      polarity (p.apvts, ids::prePhase, "POLARITY", { "INV", "NORM" }, { 1.0f, 0.0f }, "Polarity (phase) inversion"),
      lowCut (p.apvts, ids::preLowCut, "LOW CUT", KS::chicken, { "OFF", "50", "80", "120" },
              "12 dB/oct low cut ahead of the tubes (an addition: the original 6176 has no low cut)"),
      gain (p.apvts, ids::preGain, "GAIN", KS::chicken, { "-10", "-5", "0", "+5", "+10" },
            "Stage-1 negative feedback. Higher = more gain, less feedback, more 2nd/3rd harmonic colour"),
      level (p.apvts, ids::preLevel, "LEVEL", KS::big, { "0", "2", "4", "6", "8", "10" },
             "Interstage level into the 6072A output stage. Lower Level + higher Gain = more first-stage saturation"),
      loGain (p.apvts, ids::eqLoGain, "LOW", KS::chicken, eqLabels, "Low shelf boost/cut (dB). The EQ sits in the output-stage feedback loop: boosting also lowers feedback there"),
      loFreq (p.apvts, ids::eqLoFreq, "LOW FREQ", KS::chicken, { "70", "100", "200" }, "Low shelf corner (Hz)"),
      hiGain (p.apvts, ids::eqHiGain, "HIGH", KS::chicken, eqLabels, "High shelf boost/cut (dB)"),
      hiFreq (p.apvts, ids::eqHiFreq, "HIGH FREQ", KS::chicken, { "4.5k", "7k", "10k" }, "High shelf corner (Hz)"),
      compIn (p.apvts, ids::compInput, "INPUT", KS::big, attLabels, "Input attenuator: sets the drive into the FET stage and so the amount of compression"),
      compOut (p.apvts, ids::compOutput, "OUTPUT", KS::big, attLabels, "Output attenuator (make-up). Does not change the compression amount"),
      attack (p.apvts, ids::compAttack, "ATTACK", KS::small, { "OFF", "1", "2", "3", "4", "5", "6", "7" },
              "Attack 800 us (1) to 20 us (7). Fully counter-clockwise = OFF: no gain reduction, signal still passes the circuit"),
      release (p.apvts, ids::compRelease, "RELEASE", KS::small, { "1", "2", "3", "4", "5", "6", "7" }, "Release 1.1 s (1) to 50 ms (7), programme dependent"),
      ratio (p.apvts, ids::compRatio, "RATIO", KS::chicken, { "BP", "1", "4", "8", "12", "20", "ALL" },
             "BP = limiter bypassed. 1 = circuit colour, no compression. ALL = all-buttons-in mode"),
      meterSel (p.apvts, ids::meterMode, { "GR", "PRE", "COMP" }, "Limiter meter: gain reduction, preamp output or limiter output"),
      routing (p.apvts, ids::routing, "ROUTING", { "PRE>COMP", "COMP>PRE" }, { 0.0f, 1.0f }, "Join (preamp into limiter, as the hardware) or reversed order"),
      load (p.apvts, ids::compLoad, "LIMITER LOAD", { "15k", "600R" }, { 0.0f, 1.0f },
            "Limiter input loading (rear switch on the hardware). 600R loads the preamp output transformer"),
      link (p.apvts, ids::link, "LINK", "Stereo link: both channels share one sidechain"),
      autoGain (p.apvts, ids::autoGain, "AUTO GAIN", "Compensates the static gain of all gain controls (not the gain reduction), for level-matched comparison"),
      noise (p.apvts, ids::noise, "NOISE", "Analog hiss of the tube and FET stages at realistic levels"),
      mix (p.apvts, ids::mix, "MIX", KS::small, {}, "Wet / dry (dry is latency-aligned: phase-coherent parallel compression)"),
      inTrim (p.apvts, ids::inTrim, "IN TRIM", KS::small, {}, "Digital input trim: drives the whole analog chain harder or softer"),
      outTrim (p.apvts, ids::outTrim, "OUT TRIM", KS::small, {}, "Digital output trim"),
      vuCal (p.apvts, ids::vuCal, "VU CAL", KS::small, {}, "VU calibration: digital level that reads 0 VU (meters only)")
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (panel);
    panel.setSize (baseWidth, baseHeight);

    for (auto* c : std::initializer_list<juce::Component*> { &prevPreset, &nextPreset, &savePreset, &presetBox, &slotA, &slotB, &copyAB, &undo, &redo, &osBox,
                                                            &preOn, &inputSel, &impedance, &pad, &polarity, &lowCut, &gain, &level, &loGain, &loFreq, &hiGain, &hiFreq,
                                                            &compIn, &compOut, &attack, &release, &ratio, &vuPre, &vuComp, &meterSel, &ledIn, &ledOut,
                                                            &routing, &load, &link, &autoGain, &noise, &mix, &inTrim, &outTrim, &vuCal })
        panel.addAndMakeVisible (c);
    panel.addChildComponent (saveOverlay);

    gain.setScaleRadius (1.05f);
    ratio.setScaleRadius (1.0f);
    ratio.setKnobScale (0.58f);
    lowCut.setKnobScale (0.48f);
    lowCut.setScaleRadius (1.18f);
    loFreq.setKnobScale (0.50f);
    hiFreq.setKnobScale (0.50f);
    loGain.setKnobScale (0.60f);
    hiGain.setKnobScale (0.60f);
    attack.setKnobScale (0.60f);
    release.setKnobScale (0.60f);
    for (auto* k : { &mix, &inTrim, &outTrim, &vuCal }) k->setTitleBelow (false);

    // preset bar
    presetBox.setTooltip ("Factory and user presets");
    presetBox.onChange = [this] {
        const int id = presetBox.getSelectedId();
        if (id <= 0) return;
        if (id < 1000) proc.presets.loadFactoryPreset (id - 1);
        else if (juce::isPositiveAndBelow (id - 1000, (int) userPresetFiles.size())) proc.presets.loadUserPreset (userPresetFiles[(size_t) (id - 1000)]);
        rebuildPresetMenu();
    };
    prevPreset.onClick = [this] { stepPreset (-1); };
    nextPreset.onClick = [this] { stepPreset (1); };
    savePreset.onClick = [this] { saveOverlay.show (proc.presets.getCurrentPresetName()); };
    prevPreset.setTooltip ("Previous preset");
    nextPreset.setTooltip ("Next preset");
    savePreset.setTooltip ("Save the current settings as a user preset");

    slotA.setClickingTogglesState (false);
    slotB.setClickingTogglesState (false);
    slotA.onClick = [this] { proc.presets.switchToSlot (0); updateAbButtons(); rebuildPresetMenu(); };
    slotB.onClick = [this] { proc.presets.switchToSlot (1); updateAbButtons(); rebuildPresetMenu(); };
    copyAB.onClick = [this] { proc.presets.copyActiveToOther(); };
    slotA.setTooltip ("A/B comparison: recall setting A");
    slotB.setTooltip ("A/B comparison: recall setting B");
    copyAB.setTooltip ("Copy the active setting to the other slot");
    undo.onClick = [this] { proc.undoManager.undo(); };
    redo.onClick = [this] { proc.undoManager.redo(); };
    undo.setTooltip ("Undo last parameter change");
    redo.setTooltip ("Redo");

    osBox.addItemList ({ "1x", "2x", "4x", "8x", "16x" }, 1);
    osBox.setTooltip ("Oversampling of the analog stages. 4x is a good default; 8x/16x for heavy drive or final render (more CPU)");
    osAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, ids::oversamp, osBox);

    rebuildPresetMenu();
    updateAbButtons();

    setResizable (true, true);
    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio ((double) baseWidth / (double) baseHeight);
        c->setSizeLimits (baseWidth * 6 / 10, baseHeight * 6 / 10, baseWidth * 2, baseHeight * 2);
    }
    setSize (baseWidth, baseHeight);
    startTimerHz (30);
}

V76AudioProcessorEditor::~V76AudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void V76AudioProcessorEditor::paint (juce::Graphics& g) { g.fillAll (juce::Colours::black); }

void V76AudioProcessorEditor::resized()
{
    const float s = (float) getWidth() / (float) baseWidth;
    panel.setTransform (juce::AffineTransform::scale (s));
    panel.setBounds (0, 0, baseWidth, baseHeight);

    // top bar
    prevPreset.setBounds (288, 10, 26, 26);
    presetBox.setBounds (318, 10, 260, 26);
    nextPreset.setBounds (582, 10, 26, 26);
    savePreset.setBounds (614, 10, 58, 26);
    slotA.setBounds (694, 10, 32, 26);
    slotB.setBounds (728, 10, 32, 26);
    copyAB.setBounds (764, 10, 46, 26);
    undo.setBounds (832, 10, 58, 26);
    redo.setBounds (894, 10, 58, 26);
    osBox.setBounds (1094, 10, 70, 26);

    // tube preamp: switch row
    preOn.setBounds (46, 96, 74, 80);
    inputSel.setBounds (124, 96, 86, 80);
    impedance.setBounds (212, 96, 80, 80);
    pad.setBounds (294, 96, 72, 80);
    polarity.setBounds (366, 96, 78, 80);
    lowCut.setBounds (444, 86, 108, 104);
    // tube preamp: knob row
    gain.setBounds (40, 200, 150, 186);
    level.setBounds (186, 200, 150, 186);
    loGain.setBounds (338, 202, 106, 120);
    hiGain.setBounds (446, 202, 106, 120);
    loFreq.setBounds (338, 330, 106, 104);
    hiFreq.setBounds (446, 330, 106, 104);

    // meters
    vuPre.setBounds (562, 66, 208, 128);
    vuComp.setBounds (562, 208, 208, 128);
    meterSel.setBounds (572, 342, 188, 22);

    // FET limiter
    compIn.setBounds (790, 88, 172, 202);
    compOut.setBounds (964, 88, 172, 202);
    attack.setBounds (786, 302, 110, 126);
    release.setBounds (898, 302, 110, 126);
    ratio.setBounds (1012, 296, 128, 138);

    // service strip
    routing.setBounds (14, 528, 104, 66);
    load.setBounds (124, 528, 96, 66);
    link.setBounds (232, 534, 76, 24);
    autoGain.setBounds (312, 534, 96, 24);
    noise.setBounds (232, 564, 76, 24);
    mix.setBounds (420, 524, 72, 72);
    inTrim.setBounds (494, 524, 72, 72);
    outTrim.setBounds (568, 524, 72, 72);
    vuCal.setBounds (642, 524, 72, 72);
    ledIn.setBounds (730, 532, 260, 24);
    ledOut.setBounds (730, 564, 260, 24);

    saveOverlay.setBounds (0, 0, baseWidth, baseHeight);
}

//==============================================================================
void V76AudioProcessorEditor::Panel::paint (juce::Graphics& g)
{
    const auto full = getLocalBounds().toFloat();

    // ---- top bar
    auto top = full.withHeight (46.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff222326), 0, 0, juce::Colour (0xff0f1011), 0, 46, false));
    g.fillRect (top);
    g.setColour (juce::Colours::black);
    g.drawHorizontalLine (45, 0, full.getWidth());
    g.setFont (Fonts::title (27.0f));
    g.setColour (colours::silk);
    g.drawText ("V76", juce::Rectangle<float> (16, 5, 70, 36), juce::Justification::centredLeft, false);
    g.setColour (colours::accent);
    g.fillRect (juce::Rectangle<float> (72, 13, 2, 20));
    g.setFont (Fonts::bold (11.0f));
    g.setColour (colours::silk);
    g.drawText ("VINTAGE CHANNEL STRIP", juce::Rectangle<float> (82, 9, 200, 14), juce::Justification::centredLeft, false);
    g.setFont (Fonts::medium (10.0f));
    g.setColour (colours::silkDim);
    g.drawText ("TUBE PREAMP  +  FET LIMITER", juce::Rectangle<float> (82, 23, 200, 14), juce::Justification::centredLeft, false);
    g.setFont (Fonts::bold (10.5f));
    g.drawText ("OVERSAMPLING", juce::Rectangle<float> (990, 10, 100, 26), juce::Justification::centredRight, false);

    // ---- faceplate (brushed dark anodised aluminium)
    const auto plate = juce::Rectangle<float> (0, 46, full.getWidth(), 474);
    if (brushed.isNull())
    {
        brushed = juce::Image (juce::Image::RGB, (int) plate.getWidth() * 2, (int) plate.getHeight() * 2, true);
        juce::Graphics bg (brushed);
        bg.setGradientFill (juce::ColourGradient (juce::Colour (0xff2e3033), 0, 0, juce::Colour (0xff17181a), 0, (float) brushed.getHeight(), false));
        bg.fillAll();
        juce::Random rnd (0x76);
        for (int i = 0; i < 2600; ++i)
        {
            const float y = rnd.nextFloat() * (float) brushed.getHeight();
            const float x0 = rnd.nextFloat() * (float) brushed.getWidth() * 0.9f - 100.0f;
            const float len = 200.0f + rnd.nextFloat() * 900.0f;
            bg.setColour ((rnd.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (0.015f + 0.035f * rnd.nextFloat()));
            bg.drawHorizontalLine ((int) y, x0, x0 + len);
        }
    }
    g.drawImage (brushed, plate, juce::RectanglePlacement::stretchToFit);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.06f), 0, plate.getY(), juce::Colours::transparentWhite, 0, plate.getY() + 120, false));
    g.fillRect (plate);

    // rack ears + screws
    for (int side = 0; side < 2; ++side)
    {
        const bool left = side == 0;
        const float ex = left ? 0.0f : full.getWidth() - 34.0f;
        const auto ear = juce::Rectangle<float> (ex, plate.getY(), 34.0f, plate.getHeight());
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3c40), ear.getX(), 0, juce::Colour (0xff1c1d1f), ear.getRight(), 0, false));
        g.fillRect (ear);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawVerticalLine ((int) (left ? ear.getRight() : ear.getX()), ear.getY(), ear.getBottom());
        for (float sy : { plate.getY() + 34.0f, plate.getBottom() - 34.0f })
        {
            g.setColour (juce::Colours::black.withAlpha (0.7f));
            g.fillRoundedRectangle (ear.getCentreX() - 7.0f, sy - 11.0f, 14.0f, 22.0f, 7.0f);
            V76LookAndFeel::drawScrew (g, { ear.getCentreX(), sy }, 6.0f, left ? 0.4f : 1.2f);
        }
    }

    // section headers
    auto header = [&] (float x, float w, const juce::String& name, const juce::String& sub) {
        g.setFont (Fonts::title (21.0f));
        g.setColour (colours::silk);
        g.drawText (name, juce::Rectangle<float> (x, 52, w, 28), juce::Justification::centredLeft, false);
        const float tw = juce::GlyphArrangement::getStringWidth (Fonts::title (21.0f), name);
        g.setFont (Fonts::medium (10.0f));
        g.setColour (colours::silkDim);
        g.drawText (sub, juce::Rectangle<float> (x + tw + 10.0f, 60, w - tw - 10.0f, 16), juce::Justification::centredLeft, false);
        g.setColour (colours::accent);
        g.fillRect (juce::Rectangle<float> (x, 82, w, 2.0f));
    };
    header (46, 504, "TUBE PREAMP", "TWO STAGES, CLASS A  |  12AX7A + 6072A  |  TRANSFORMER COUPLED");
    header (790, 346, "FET LIMITER", "CLASS A  |  FEEDBACK GAIN REDUCTION");

    // EQ legend
    g.setFont (Fonts::bold (10.5f));
    g.setColour (colours::silkDim);
    g.drawText ("SHELVING EQ", juce::Rectangle<float> (338, 190, 214, 12), juce::Justification::centred, false);
    g.setColour (colours::silk.withAlpha (0.25f));
    g.drawHorizontalLine (196, 340, 400);
    g.drawHorizontalLine (196, 490, 550);

    // section dividers (engraved)
    for (float x : { 556.0f, 778.0f })
    {
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.drawVerticalLine ((int) x, 58, 506);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawVerticalLine ((int) x + 1, 58, 506);
    }

    // centre brand plate
    {
        const auto bp = juce::Rectangle<float> (572, 380, 188, 120);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff121314), bp.getX(), bp.getY(), juce::Colour (0xff050505), bp.getX(), bp.getBottom(), false));
        g.fillRoundedRectangle (bp, 4.0f);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.drawRoundedRectangle (bp, 4.0f, 1.0f);
        g.setFont (Fonts::title (46.0f));
        g.setColour (colours::silk);
        g.drawText ("V76", bp.withHeight (66).translated (0, 6), juce::Justification::centred, false);
        g.setFont (Fonts::bold (10.0f));
        g.setColour (colours::accent);
        g.drawText ("VINTAGE CHANNEL STRIP", bp.withTrimmedTop (70).withHeight (14), juce::Justification::centred, false);
        g.setFont (Fonts::medium (9.0f));
        g.setColour (colours::silkDim);
        g.drawText ("ANALOG-MODELLED  |  64-BIT", bp.withTrimmedTop (88).withHeight (14), juce::Justification::centred, false);
        for (float sx : { bp.getX() + 10.0f, bp.getRight() - 10.0f })
            for (float sy : { bp.getY() + 10.0f, bp.getBottom() - 10.0f })
                V76LookAndFeel::drawScrew (g, { sx, sy }, 3.2f, sx * 0.03f);
    }

    // ---- service strip (rear-panel style)
    const auto strip = juce::Rectangle<float> (0, 520, full.getWidth(), 80);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff141516), 0, strip.getY(), juce::Colour (0xff0a0a0b), 0, strip.getBottom(), false));
    g.fillRect (strip);
    g.setColour (juce::Colours::black);
    g.drawHorizontalLine (520, 0, full.getWidth());
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawHorizontalLine (521, 0, full.getWidth());
    g.setFont (Fonts::medium (10.0f));
    g.setColour (colours::silkDim);
    g.drawFittedText (owner.infoText, juce::Rectangle<int> (1000, 528, 170, 64), juce::Justification::centredRight, 4);
}

//==============================================================================
V76AudioProcessorEditor::SaveOverlay::SaveOverlay (V76AudioProcessorEditor& e) : owner (e)
{
    addAndMakeVisible (name);
    addAndMakeVisible (save);
    addAndMakeVisible (cancel);
    name.setFont (Fonts::medium (15.0f));
    name.setJustification (juce::Justification::centredLeft);
    name.onReturnKey = [this] { commit(); };
    name.onEscapeKey = [this] { setVisible (false); };
    save.onClick = [this] { commit(); };
    cancel.onClick = [this] { setVisible (false); };
}

void V76AudioProcessorEditor::SaveOverlay::show (const juce::String& initialName)
{
    name.setText (initialName, juce::dontSendNotification);
    setVisible (true);
    toFront (true);
    name.grabKeyboardFocus();
    name.selectAll();
}

void V76AudioProcessorEditor::SaveOverlay::commit()
{
    if (owner.proc.presets.saveUserPreset (name.getText()))
    {
        setVisible (false);
        owner.rebuildPresetMenu();
    }
    else
    {
        name.setColour (juce::TextEditor::outlineColourId, colours::ledRed);
        name.repaint();
    }
}

void V76AudioProcessorEditor::SaveOverlay::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.65f));
    const auto box = juce::Rectangle<float> (400, 220, 380, 150);
    g.setColour (juce::Colour (0xff1e1f22));
    g.fillRoundedRectangle (box, 6.0f);
    g.setColour (colours::accent);
    g.drawRoundedRectangle (box, 6.0f, 1.5f);
    g.setFont (Fonts::title (20.0f));
    g.setColour (colours::silk);
    g.drawText ("SAVE USER PRESET", box.withHeight (44).reduced (18, 0), juce::Justification::centredLeft, false);
    g.setFont (Fonts::medium (10.0f));
    g.setColour (colours::silkDim);
    g.drawText (PresetManager::getUserPresetFolder().getFullPathName(), juce::Rectangle<float> (418, 336, 344, 22), juce::Justification::centredLeft, true);
}

void V76AudioProcessorEditor::SaveOverlay::resized()
{
    name.setBounds (418, 268, 344, 30);
    save.setBounds (604, 306, 76, 26);
    cancel.setBounds (686, 306, 76, 26);
}

//==============================================================================
void V76AudioProcessorEditor::rebuildPresetMenu()
{
    presetBox.clear (juce::dontSendNotification);
    const auto& factory = getFactoryPresets();
    juce::String lastCat;
    int selected = 0;
    const auto current = proc.presets.getCurrentPresetName();
    for (int i = 0; i < (int) factory.size(); ++i)
    {
        if (factory[(size_t) i].category != lastCat)
        {
            presetBox.addSectionHeading (factory[(size_t) i].category.toUpperCase());
            lastCat = factory[(size_t) i].category;
        }
        presetBox.addItem (factory[(size_t) i].name, i + 1);
        if (factory[(size_t) i].name == current) selected = i + 1;
    }
    userPresetFiles.clear();
    for (auto& f : proc.presets.getUserPresetFiles()) userPresetFiles.push_back (f);
    if (! userPresetFiles.empty())
    {
        presetBox.addSectionHeading ("USER");
        for (int i = 0; i < (int) userPresetFiles.size(); ++i)
        {
            presetBox.addItem (userPresetFiles[(size_t) i].getFileNameWithoutExtension(), 1000 + i);
            if (userPresetFiles[(size_t) i].getFileNameWithoutExtension() == current) selected = 1000 + i;
        }
    }
    if (selected > 0) presetBox.setSelectedId (selected, juce::dontSendNotification);
    else presetBox.setText (current, juce::dontSendNotification);
}

void V76AudioProcessorEditor::stepPreset (int delta)
{
    std::vector<int> idsList;
    for (int i = 0; i < presetBox.getNumItems(); ++i) idsList.push_back (presetBox.getItemId (i));
    if (idsList.empty()) return;
    const int cur = presetBox.getSelectedId();
    int pos = 0;
    for (int i = 0; i < (int) idsList.size(); ++i) if (idsList[(size_t) i] == cur) pos = i;
    if (cur == 0) pos = delta > 0 ? -1 : 0;
    pos = (pos + delta + (int) idsList.size()) % (int) idsList.size();
    presetBox.setSelectedId (idsList[(size_t) pos], juce::sendNotificationSync);
}

void V76AudioProcessorEditor::updateAbButtons()
{
    slotA.setToggleState (proc.presets.getActiveSlot() == 0, juce::dontSendNotification);
    slotB.setToggleState (proc.presets.getActiveSlot() == 1, juce::dontSendNotification);
}

void V76AudioProcessorEditor::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const double dt = lastTick > 0.0 ? juce::jlimit (0.001, 0.1, now - lastTick) : 1.0 / 30.0;
    lastTick = now;

    auto& m = proc.meters;
    const float cal = proc.apvts.getRawParameterValue (ids::vuCal)->load();
    auto dbuToVu = [cal] (float dbu) { return (dbu - 22.0f) - cal; };   // dBu -> dBFS -> VU

    vuPre.setTargetDb (dbuToVu (m.preDbu.load()));
    vuPre.setPowered (proc.apvts.getRawParameterValue (ids::preOn)->load() > 0.5f);
    const int mode = juce::roundToInt (proc.apvts.getRawParameterValue (ids::meterMode)->load());
    const bool bypassed = juce::roundToInt (proc.apvts.getRawParameterValue (ids::compRatio)->load()) == 0;
    if (mode == 0) { vuComp.setTargetDb (bypassed ? 0.0f : -m.grDb.load()); vuComp.setCaption (m.allButtons.load() ? "LIMITER  GR  ALL" : "LIMITER  GR"); }
    else if (mode == 1) { vuComp.setTargetDb (dbuToVu (m.preDbu.load())); vuComp.setCaption ("LIMITER  PRE"); }
    else { vuComp.setTargetDb (dbuToVu (m.compDbu.load())); vuComp.setCaption ("LIMITER  COMP"); }
    vuComp.setPowered (! bypassed);
    vuPre.advance (dt);
    vuComp.advance (dt);

    ledIn.setLevels (m.inPeak[0].exchange (-100.0f), m.inPeak[1].exchange (-100.0f));
    ledOut.setLevels (m.outPeak[0].exchange (-100.0f), m.outPeak[1].exchange (-100.0f));
    const float grPk = m.grPeakDb.exchange (0.0f);

    const auto txt = "GR " + juce::String (grPk, 1) + " dB\nLATENCY " + juce::String (m.latency.load()) + " smp\nOVERSAMPLING " + juce::String (m.oversampling.load()) + "x";
    if (txt != infoText)
    {
        infoText = txt;
        panel.repaint (1000, 524, 176, 72);
    }
    undo.setEnabled (proc.undoManager.canUndo());
    redo.setEnabled (proc.undoManager.canRedo());
    if (presetBox.getText() != proc.presets.getCurrentPresetName() && ! presetBox.isPopupActive())
        rebuildPresetMenu();
}
