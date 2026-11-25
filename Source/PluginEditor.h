#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

namespace qk::ui
{
// Paleta de Nazari Software (igual que GainDuck)
namespace colours
{
    const juce::Colour background  { 0xff12141b };
    const juce::Colour panel       { 0xff1a1d27 };
    const juce::Colour panelLight  { 0xff242836 };
    const juce::Colour outline     { 0xff2e3344 };
    const juce::Colour teal        { 0xff2fa39a };
    const juce::Colour blue        { 0xff3d4f9e };
    const juce::Colour purple      { 0xff8b5cb4 };
    const juce::Colour text        { 0xffe8eaf2 };
    const juce::Colour textDim     { 0xff8a90a6 };
    const juce::Colour hot         { 0xffd9576b };
}

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
};

//==============================================================================
class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState&, const juce::String& paramId, const juce::String& title, bool big = false);
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::Slider slider;
private:
    juce::String title;
    bool big;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

class Selector : public juce::Component
{
public:
    Selector (juce::AudioProcessorValueTreeState&, const juce::String& paramId, const juce::String& title);
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::ComboBox box;
private:
    juce::String title;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
};

//==============================================================================
// Medidor vertical: RMS (barra) + pico (línea), con zona objetivo opcional.
class LevelMeter : public juce::Component
{
public:
    explicit LevelMeter (bool showTarget) : target (showTarget) {}
    void setLevels (float rmsDb, float peakDb);
    void paint (juce::Graphics&) override;
private:
    float yFor (float db, juce::Rectangle<float> bar) const;
    bool target;
    float rms = -100.0f, peak = -100.0f;
};

// Barra horizontal de reducción de ganancia.
class GrBar : public juce::Component
{
public:
    GrBar (const juce::String& label, float maxDb) : name (label), range (maxDb) {}
    void setGr (float db) { if (std::abs (db - gr) > 0.01f) { gr = db; repaint(); } }
    void paint (juce::Graphics&) override;
private:
    juce::String name;
    float range, gr = 0.0f;
};
} // namespace qk::ui

//==============================================================================
class MastermindAudioProcessorEditor : public juce::AudioProcessorEditor,
                                  private juce::Timer
{
public:
    explicit MastermindAudioProcessorEditor (MastermindAudioProcessor&);
    ~MastermindAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void pollMeters() { timerCallback(); }   // usado por la prueba offline

private:
    void timerCallback() override;
    void drawPanel (juce::Graphics&, juce::Rectangle<int>, const juce::String& title);

    MastermindAudioProcessor& proc;
    qk::ui::LookAndFeel lnf;
    juce::Image logo, titleImage, companyImage;

    juce::Rectangle<int> inputPanel, corePanel, tonePanel, limiterPanel, outputPanel;

    qk::ui::Knob inputKnob, amountKnob, lowKnob, midKnob, highKnob, driveKnob, ceilingKnob, outputKnob;
    qk::ui::Selector sidechainSel;
    juce::ToggleButton limiterToggle;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> limiterAttachment;

    qk::ui::LevelMeter inMeter { true }, outMeter { false };
    qk::ui::GrBar lowGr { "LOW", 12.0f }, midGr { "MID", 12.0f }, highGr { "HIGH", 12.0f }, limGr { "GR", 12.0f };

    float inPeakDb = -100.0f, outPeakDb = -100.0f, bandGr[3] {}, limGrDb = 0.0f, glow = 0.0f;
    juce::String statusText;
    juce::Colour statusColour;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MastermindAudioProcessorEditor)
};
