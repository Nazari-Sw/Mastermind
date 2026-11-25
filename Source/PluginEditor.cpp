#include "PluginEditor.h"
#include "BinaryData.h"

using namespace juce;

namespace qk::ui
{
static Font makeFont (float size, bool bold = false)
{
   #if JUCE_MAJOR_VERSION >= 8
    return Font (FontOptions (size, bold ? Font::bold : Font::plain));
   #else
    return Font (size, bold ? Font::bold : Font::plain);
   #endif
}

static ColourGradient brandGradient (Rectangle<float> r, float alpha = 1.0f)
{
    ColourGradient g (colours::teal.withAlpha (alpha), r.getX(), r.getY(),
                      colours::purple.withAlpha (alpha), r.getRight(), r.getBottom(), false);
    g.addColour (0.5, colours::blue.withAlpha (alpha));
    return g;
}

static String dbText (float db, int decimals = 1)
{
    if (db <= -99.0f) return String::fromUTF8 ("-\xe2\x88\x9e");
    return String (db, decimals);
}

//==============================================================================
LookAndFeel::LookAndFeel()
{
    setColour (ComboBox::backgroundColourId, colours::panelLight);
    setColour (ComboBox::textColourId, colours::text);
    setColour (ComboBox::outlineColourId, colours::outline);
    setColour (ComboBox::arrowColourId, colours::teal);
    setColour (PopupMenu::backgroundColourId, colours::panel);
    setColour (PopupMenu::textColourId, colours::text);
    setColour (PopupMenu::highlightedBackgroundColourId, colours::blue);
    setColour (PopupMenu::highlightedTextColourId, colours::text);
    setColour (Slider::textBoxTextColourId, colours::text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (Slider::textBoxHighlightColourId, colours::blue);
    setColour (Label::textWhenEditingColourId, colours::text);
    setColour (TextEditor::backgroundColourId, colours::panelLight);
    setColour (TextEditor::textColourId, colours::text);
    setColour (TextEditor::focusedOutlineColourId, colours::teal);
}

void LookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                    float startAngle, float endAngle, Slider& s)
{
    const auto bounds = Rectangle<int> (x, y, w, h).toFloat().reduced (4.0f);
    const float radius = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const float alpha = s.isEnabled() ? 1.0f : 0.3f;
    const float trackW = jmax (4.5f, radius * 0.055f);
    const float arcR = radius - trackW * 0.5f;
    const float angle = startAngle + pos * (endAngle - startAngle);

    Path track;
    track.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour (colours::outline.withMultipliedAlpha (alpha));
    g.strokePath (track, PathStrokeType (trackW, PathStrokeType::curved, PathStrokeType::rounded));

    // Parámetros bipolares: el arco parte del centro
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0 && std::abs (s.getMinimum() + s.getMaximum()) < 1.0e-6;
    const float fromAngle = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;

    Path value;
    value.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, jmin (fromAngle, angle), jmax (fromAngle, angle), true);
    g.setGradientFill (brandGradient (bounds, alpha));
    g.strokePath (value, PathStrokeType (trackW, PathStrokeType::curved, PathStrokeType::rounded));

    const float bodyR = radius - trackW - jmax (5.0f, radius * 0.06f);
    g.setColour (Colours::black.withAlpha (0.35f * alpha));
    g.fillEllipse (Rectangle<float> (bodyR * 2, bodyR * 2).withCentre (centre.translated (0, 2)));
    g.setGradientFill (ColourGradient (colours::panelLight.brighter (0.15f).withAlpha (alpha), centre.x, centre.y - bodyR,
                                       colours::panel.withAlpha (alpha), centre.x, centre.y + bodyR, false));
    g.fillEllipse (Rectangle<float> (bodyR * 2, bodyR * 2).withCentre (centre));
    g.setColour (colours::outline.withAlpha (alpha));
    g.drawEllipse (Rectangle<float> (bodyR * 2, bodyR * 2).withCentre (centre), 1.0f);

    const auto tip = centre.getPointOnCircumference (bodyR - jmax (4.0f, bodyR * 0.08f), angle);
    const auto base = centre.getPointOnCircumference (bodyR * 0.35f, angle);
    g.setColour (colours::text.withAlpha (alpha));
    g.drawLine ({ base, tip }, jmax (2.5f, radius * 0.03f));
}

void LookAndFeel::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box)
{
    const auto r = Rectangle<int> (w, h).toFloat().reduced (0.5f);
    g.setColour (box.findColour (ComboBox::backgroundColourId));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (box.hasKeyboardFocus (false) ? colours::teal : colours::outline);
    g.drawRoundedRectangle (r, 6.0f, 1.0f);

    Path arrow;
    const float ax = (float) w - 20.0f, ay = (float) h * 0.5f;
    arrow.startNewSubPath (ax - 4.0f, ay - 2.0f);
    arrow.lineTo (ax, ay + 2.5f);
    arrow.lineTo (ax + 4.0f, ay - 2.0f);
    g.setColour (colours::teal);
    g.strokePath (arrow, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
}

Font LookAndFeel::getComboBoxFont (ComboBox&) { return makeFont (14.0f); }

void LookAndFeel::positionComboBoxText (ComboBox& box, Label& label)
{
    label.setBounds (10, 1, box.getWidth() - 34, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

Label* LookAndFeel::createSliderTextBox (Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    const bool big = (bool) s.getProperties().getWithDefault ("big", false);
    l->setFont (makeFont (big ? 20.0f : 13.0f, big));
    l->setJustificationType (Justification::centred);
    return l;
}

void LookAndFeel::drawToggleButton (Graphics& g, ToggleButton& b, bool highlighted, bool)
{
    const auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = b.getToggleState();
    const float hgt = r.getHeight();

    if (on) g.setGradientFill (brandGradient (r));
    else    g.setColour (colours::panelLight);
    g.fillRoundedRectangle (r, hgt * 0.5f);
    g.setColour (highlighted ? colours::teal : colours::outline);
    g.drawRoundedRectangle (r, hgt * 0.5f, 1.0f);

    const float d = hgt - 6.0f;
    const float cx = on ? r.getRight() - 3.0f - d : r.getX() + 3.0f;
    g.setColour (on ? colours::text : colours::textDim);
    g.fillEllipse (cx, r.getY() + 3.0f, d, d);
}

//==============================================================================
Knob::Knob (AudioProcessorValueTreeState& st, const String& paramId, const String& t, bool isBig)
    : title (t), big (isBig)
{
    slider.getProperties().set ("big", big);
    slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (Slider::TextBoxBelow, false, big ? 120 : 90, big ? 28 : 20);
    slider.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    slider.setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    slider.setColour (Slider::textBoxTextColourId, colours::text);
    slider.setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    auto* param = st.getParameter (paramId);
    slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
    addAndMakeVisible (slider);
    attachment = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (st, paramId, slider);
}

void Knob::resized() { slider.setBounds (getLocalBounds().withTrimmedTop (big ? 22 : 18)); }

void Knob::paint (Graphics& g)
{
    g.setColour (isEnabled() ? colours::textDim : colours::textDim.withAlpha (0.35f));
    g.setFont (makeFont (big ? 14.0f : 11.5f, true));
    g.drawText (title.toUpperCase(), getLocalBounds().removeFromTop (big ? 20 : 16), Justification::centred);
}

Selector::Selector (AudioProcessorValueTreeState& st, const String& paramId, const String& t) : title (t)
{
    if (auto* choice = dynamic_cast<AudioParameterChoice*> (st.getParameter (paramId)))
        box.addItemList (choice->choices, 1);
    addAndMakeVisible (box);
    attachment = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (st, paramId, box);
}

void Selector::resized() { box.setBounds (getLocalBounds().withTrimmedTop (18)); }

void Selector::paint (Graphics& g)
{
    g.setColour (colours::textDim);
    g.setFont (makeFont (11.5f, true));
    g.drawText (title.toUpperCase(), getLocalBounds().removeFromTop (16), Justification::centredLeft);
}

//==============================================================================
static constexpr float meterMin = -48.0f, meterMax = 3.0f;

void LevelMeter::setLevels (float rmsDb, float peakDb)
{
    if (std::abs (rmsDb - rms) > 0.05f || std::abs (peakDb - peak) > 0.05f)
    {
        rms = rmsDb; peak = peakDb;
        repaint();
    }
}

float LevelMeter::yFor (float db, Rectangle<float> bar) const
{
    const float t = jlimit (0.0f, 1.0f, (db - meterMin) / (meterMax - meterMin));
    return bar.getBottom() - t * bar.getHeight();
}

void LevelMeter::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    auto scale = r.removeFromRight (30.0f);
    auto bar = r.withSizeKeepingCentre (jmin (r.getWidth(), 22.0f), r.getHeight());

    g.setColour (colours::background);
    g.fillRoundedRectangle (bar, 4.0f);

    if (target)
    {
        const float yHi = yFor (MastermindAudioProcessor::targetHighDb, bar);
        const float yLo = yFor (MastermindAudioProcessor::targetLowDb, bar);
        const auto zone = Rectangle<float> (bar.getX() - 4.0f, yHi, bar.getWidth() + 8.0f, yLo - yHi);
        g.setColour (colours::teal.withAlpha (0.16f));
        g.fillRect (zone);
        g.setColour (colours::teal.withAlpha (0.8f));
        g.drawHorizontalLine ((int) yHi, zone.getX(), zone.getRight());
        g.drawHorizontalLine ((int) yLo, zone.getX(), zone.getRight());
    }

    // Barra RMS
    if (rms > meterMin)
    {
        const float y = yFor (rms, bar);
        auto fill = bar.reduced (3.0f, 0.0f).withTop (y).withBottom (bar.getBottom() - 2.0f);
        ColourGradient grad (colours::teal, 0, bar.getBottom(), colours::purple, 0, bar.getY(), false);
        grad.addColour (0.55, colours::blue);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (fill, 2.0f);
    }

    // Línea de pico
    if (peak > meterMin)
    {
        const float y = yFor (peak, bar);
        g.setColour (peak > 0.0f ? colours::hot : colours::text);
        g.fillRect (bar.getX() + 2.0f, y - 1.0f, bar.getWidth() - 4.0f, 2.0f);
    }

    g.setColour (colours::outline);
    g.drawRoundedRectangle (bar, 4.0f, 1.0f);

    // Escala
    g.setFont (makeFont (10.0f));
    for (float db : { 0.0f, -6.0f, -12.0f, -18.0f, -24.0f, -36.0f, -48.0f })
    {
        const float y = yFor (db, bar);
        g.setColour (colours::outline);
        g.drawHorizontalLine ((int) y, bar.getRight() + 2.0f, bar.getRight() + 6.0f);
        g.setColour (colours::textDim);
        const float ty = jlimit (0.0f, (float) getHeight() - 12.0f, y - 6.0f);
        g.drawText (String ((int) db), Rectangle<float> (scale.getX() + 4.0f, ty, 26.0f, 12.0f), Justification::centredLeft);
    }
}

void GrBar::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    Rectangle<float> label, value, bar;
    if (r.getWidth() < 160.0f)   // compacto: texto arriba, barra abajo
    {
        auto row = r.removeFromTop (16.0f);
        label = row; value = row;
        bar = r.withSizeKeepingCentre (r.getWidth(), jmin (r.getHeight(), 12.0f));
    }
    else
    {
        label = r.removeFromLeft (44.0f);
        value = r.removeFromRight (58.0f);
        bar = r.withSizeKeepingCentre (r.getWidth(), jmin (r.getHeight(), 12.0f));
    }

    g.setFont (makeFont (11.0f, true));
    g.setColour (colours::textDim);
    g.drawText (name, label, Justification::centredLeft);

    g.setColour (colours::background);
    g.fillRoundedRectangle (bar, 3.0f);
    const float t = jlimit (0.0f, 1.0f, gr / range);
    if (t > 0.0f)
    {
        auto fill = bar.withWidth (bar.getWidth() * t);
        g.setGradientFill (brandGradient (bar));
        g.fillRoundedRectangle (fill, 3.0f);
    }
    g.setColour (colours::outline);
    g.drawRoundedRectangle (bar, 3.0f, 1.0f);

    g.setFont (makeFont (12.0f));
    g.setColour (gr > 0.05f ? colours::text : colours::textDim);
    g.drawText (gr > 0.05f ? "-" + String (gr, 1) + " dB" : "0.0 dB", value, Justification::centredRight);
}
} // namespace qk::ui

//==============================================================================
using namespace qk::ui;

MastermindAudioProcessorEditor::MastermindAudioProcessorEditor (MastermindAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      inputKnob   (p.apvts, "input", "Gain"),
      amountKnob  (p.apvts, "amount", "Amount", true),
      lowKnob     (p.apvts, "low", "Low"),
      midKnob     (p.apvts, "mid", "Mid"),
      highKnob    (p.apvts, "high", "High"),
      driveKnob   (p.apvts, "drive", "Gain"),
      ceilingKnob (p.apvts, "ceiling", "Ceiling"),
      outputKnob  (p.apvts, "output", "Gain"),
      sidechainSel (p.apvts, "sidechain", "Detector")
{
    setLookAndFeel (&lnf);
    logo         = ImageCache::getFromMemory (BinaryData::logo_png, BinaryData::logo_pngSize);
    titleImage   = ImageCache::getFromMemory (BinaryData::title_mastermind_png, BinaryData::title_mastermind_pngSize);
    companyImage = ImageCache::getFromMemory (BinaryData::title_nazari_png, BinaryData::title_nazari_pngSize);

    limiterToggle.setTooltip ("Limiter on/off");
    limiterAttachment = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "limiter", limiterToggle);

    for (auto* c : std::initializer_list<Component*> { &inputKnob, &amountKnob, &lowKnob, &midKnob, &highKnob,
                                                       &driveKnob, &ceilingKnob, &outputKnob, &sidechainSel,
                                                       &limiterToggle, &inMeter, &outMeter,
                                                       &lowGr, &midGr, &highGr, &limGr })
        addAndMakeVisible (c);

    setSize (900, 566);
    startTimerHz (30);
}

MastermindAudioProcessorEditor::~MastermindAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void MastermindAudioProcessorEditor::drawPanel (Graphics& g, Rectangle<int> area, const String& title)
{
    const auto r = area.toFloat();
    g.setColour (colours::panel);
    g.fillRoundedRectangle (r, 10.0f);
    g.setColour (colours::outline);
    g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);
    g.setColour (colours::text);
    g.setFont (makeFont (12.5f, true));
    g.drawText (title, area.reduced (14, 10).removeFromTop (16), Justification::centredLeft);
}

void MastermindAudioProcessorEditor::paint (Graphics& g)
{
    g.fillAll (colours::background);

    // Cabecera
    auto header = getLocalBounds().removeFromTop (72).toFloat();
    g.setGradientFill (ColourGradient (colours::panel, 0, 0, colours::background, 0, header.getBottom(), false));
    g.fillRect (header);
    g.setGradientFill (brandGradient (header.withHeight (2.0f).withY (header.getBottom() - 2.0f)));
    g.fillRect (header.withHeight (2.0f).withY (header.getBottom() - 2.0f));

    const auto drawTitle = [&g] (const Image& img, float x, float y, float h, bool alignRight)
    {
        if (! img.isValid()) return;
        const float w = h * (float) img.getWidth() / (float) img.getHeight();
        g.drawImage (img, Rectangle<float> (alignRight ? x - w : x, y, w, h), RectanglePlacement::stretchToFit);
    };

    // 139 px = altura de mayúsculas en las imágenes de título; la "Q" tiene cola
    drawTitle (titleImage, 22.0f, 13.0f, 30.0f * (float) jmax (1, titleImage.getHeight()) / 139.0f, false);
    g.setColour (colours::textDim);
    g.setFont (makeFont (11.5f, true));
    g.drawText ("MIX  BUS  PROCESSOR", Rectangle<int> (23, 48, 300, 16), Justification::centredLeft);

    const float logoSize = 52.0f;
    const float logoX = (float) getWidth() - 20.0f - logoSize;
    if (logo.isValid())
        g.drawImage (logo, Rectangle<float> (logoX, 10.0f, logoSize, logoSize), RectanglePlacement::centred);

    const float textRight = logoX - 14.0f;
    auto pill = Rectangle<float> (textRight - 52.0f, 13.0f, 52.0f, 20.0f);
    g.setGradientFill (brandGradient (pill));
    g.fillRoundedRectangle (pill, 10.0f);
    g.setColour (colours::text);
    g.setFont (makeFont (11.5f, true));
    g.drawText ("VST3", pill, Justification::centred);
    drawTitle (companyImage, textRight, 41.0f, 15.0f, true);

    // Paneles
    drawPanel (g, inputPanel, "INPUT");
    drawPanel (g, corePanel, "CORE");
    drawPanel (g, tonePanel, "TONE");
    drawPanel (g, limiterPanel, "LIMITER");
    drawPanel (g, outputPanel, "OUTPUT");

    // Halo del Amount: se ilumina con la compresión
    {
        const auto c = amountKnob.getBounds().toFloat().withTrimmedTop (22.0f).withTrimmedBottom (28.0f).getCentre();
        const float rad = 150.0f;
        ColourGradient halo (colours::teal.withAlpha (0.05f + 0.30f * glow), c.x, c.y,
                             colours::panel.withAlpha (0.0f), c.x + rad, c.y, true);
        halo.addColour (0.55, colours::blue.withAlpha (0.03f + 0.15f * glow));
        g.setGradientFill (halo);
        g.fillEllipse (Rectangle<float> (rad * 2.0f, rad * 2.0f).withCentre (c));
    }

    g.setColour (colours::textDim);
    g.setFont (makeFont (11.0f, true));
    g.drawText ("MULTIBAND GAIN REDUCTION", corePanel.getX() + 20, lowGr.getY() - 22, 260, 16, Justification::centredLeft);
    g.drawText ("TARGET ZONE", inputPanel.getX(), inMeter.getBottom() + 6, inputPanel.getWidth(), 14, Justification::centred);

    // Valores de pico bajo los medidores
    g.setFont (makeFont (12.0f));
    g.setColour (inPeakDb > 0.0f ? colours::hot : colours::text);
    g.drawText ("Peak " + dbText (inPeakDb), inputPanel.getX(), inMeter.getBottom() + 22, inputPanel.getWidth(), 16, Justification::centred);
    g.setColour (outPeakDb > 0.0f ? colours::hot : colours::text);
    g.drawText ("Peak " + dbText (outPeakDb), outputPanel.getX(), outMeter.getBottom() + 22, outputPanel.getWidth(), 16, Justification::centred);

    // Pie
    auto footer = getLocalBounds().removeFromBottom (28).reduced (20, 0);
    g.setColour (colours::outline);
    g.drawHorizontalLine (getHeight() - 28, 20.0f, (float) getWidth() - 20.0f);
    g.setColour (colours::textDim);
    g.setFont (makeFont (11.5f));
    g.drawText (String::fromUTF8 ("Mastermind VST3 v" JucePlugin_VersionString "  \xc2\xb7  \xc2\xa9 2026 Nazari Software"),
                footer, Justification::centredLeft);
    if (statusText.isNotEmpty())
    {
        g.setColour (statusColour);
        g.drawText (statusText, footer, Justification::centredRight);
    }
}

void MastermindAudioProcessorEditor::resized()
{
    const int top = 86, h = getHeight() - 28 - 12 - top;
    inputPanel   = { 20, top, 130, h };
    corePanel    = { 164, top, 330, h };
    tonePanel    = { 508, top, 120, h };
    limiterPanel = { 642, top, 120, h };
    outputPanel  = { 776, top, 104, h };

    // Entrada
    inputKnob.setBounds (inputPanel.getX() + 15, top + 30, 100, 104);
    inMeter.setBounds (inputPanel.getX() + 38, top + 146, 66, h - 146 - 48);

    // Núcleo
    amountKnob.setBounds (corePanel.getX() + 45, top + 26, 240, 254);
    const int gx = corePanel.getX() + 20, gw = corePanel.getWidth() - 40;
    lowGr.setBounds  (gx, top + 304, gw, 18);
    midGr.setBounds  (gx, top + 326, gw, 18);
    highGr.setBounds (gx, top + 348, gw, 18);
    sidechainSel.setBounds (gx, top + h - 58, 150, 46);

    // Tono
    const int kh = (h - 34) / 3;
    lowKnob.setBounds  (tonePanel.getX() + 10, top + 30, 100, kh);
    midKnob.setBounds  (tonePanel.getX() + 10, top + 30 + kh, 100, kh);
    highKnob.setBounds (tonePanel.getX() + 10, top + 30 + 2 * kh, 100, kh);

    // Limitador
    limiterToggle.setBounds (limiterPanel.getRight() - 50, top + 9, 38, 20);
    driveKnob.setBounds   (limiterPanel.getX() + 10, top + 30, 100, kh);
    ceilingKnob.setBounds (limiterPanel.getX() + 10, top + 30 + kh, 100, kh);
    limGr.setBounds (limiterPanel.getX() + 14, top + 30 + 2 * kh + 10, limiterPanel.getWidth() - 28, 36);

    // Salida
    outputKnob.setBounds (outputPanel.getX() + 2, top + 30, 100, 104);
    outMeter.setBounds (outputPanel.getX() + 26, top + 146, 66, h - 146 - 48);
}

void MastermindAudioProcessorEditor::timerCallback()
{
    const auto peakDb = [] (std::atomic<float>& a) { return qk::gainToDb (a.exchange (0.0f)) ; };

    // Picos con caída suave
    inPeakDb  = jmax (peakDb (proc.uiInPeak),  inPeakDb  - 0.8f);
    outPeakDb = jmax (peakDb (proc.uiOutPeak), outPeakDb - 0.8f);
    if (inPeakDb < -99.0f)  inPeakDb = -100.0f;
    if (outPeakDb < -99.0f) outPeakDb = -100.0f;

    const float inRms = proc.uiInRms.load(), outRms = proc.uiOutRms.load();
    inMeter.setLevels (inRms, inPeakDb);
    outMeter.setLevels (outRms, outPeakDb);

    float total = 0.0f;
    GrBar* bars[3] = { &lowGr, &midGr, &highGr };
    for (int b = 0; b < 3; ++b)
    {
        bandGr[b] = jmax (proc.uiBandGr[b].exchange (0.0f), bandGr[b] * 0.85f);
        bars[b]->setGr (bandGr[b]);
        total += bandGr[b];
    }
    limGrDb = jmax (proc.uiLimGr.exchange (0.0f), limGrDb * 0.85f);
    limGr.setGr (limGrDb);

    const bool limOn = proc.apvts.getRawParameterValue ("limiter")->load() > 0.5f;
    driveKnob.setEnabled (limOn);
    ceilingKnob.setEnabled (limOn);
    limGr.setEnabled (limOn);

    const float newGlow = jlimit (0.0f, 1.0f, total / 12.0f);
    const bool glowChanged = std::abs (newGlow - glow) > 0.01f;
    glow = newGlow;

    // Mensaje de estado
    String status;
    Colour col = colours::textDim;
    const bool ext = (int) proc.apvts.getRawParameterValue ("sidechain")->load() == MastermindAudioProcessor::scExternal;
    if (ext && ! proc.uiSidechainConnected.load())
    {
        status = "Connect a sidechain input in your DAW (using internal detector)";
        col = colours::purple.brighter (0.4f);
    }
    else if (inRms > -60.0f)
    {
        if (inRms < MastermindAudioProcessor::targetLowDb)       { status = "Input low: raise INPUT gain to reach the target zone"; col = colours::textDim; }
        else if (inRms > MastermindAudioProcessor::targetHighDb) { status = "Input hot: lower INPUT gain to the target zone"; col = colours::hot; }
        else                                                { status = "Input in target zone"; col = colours::teal; }
    }

    if (status != statusText || col != statusColour)
    {
        statusText = status;
        statusColour = col;
        repaint (getLocalBounds().removeFromBottom (28));
    }

    repaint (inputPanel.getX(), inMeter.getBottom(), inputPanel.getWidth(), 42);
    repaint (outputPanel.getX(), outMeter.getBottom(), outputPanel.getWidth(), 42);
    if (glowChanged) repaint (corePanel.withHeight (320));
}
