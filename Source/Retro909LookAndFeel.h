#pragma once

#include <JuceHeader.h>
#include <vector>

// Implemented by step-sequencer pad buttons so the look-and-feel can render
// the loaded sample's waveform inside a lit pad instead of a flat LED block.
class WaveformPadSource
{
public:
    virtual ~WaveformPadSource() = default;
    virtual const std::vector<float>& getStepWaveformPeaks() const = 0;
};

class Retro909LookAndFeel final : public juce::LookAndFeel_V4
{
public:
    Retro909LookAndFeel();
    ~Retro909LookAndFeel() override = default;

    void drawRotarySlider (juce::Graphics& g,
                           int x,
                           int y,
                           int width,
                           int height,
                           float sliderPosProportional,
                           float rotaryStartAngle,
                           float rotaryEndAngle,
                           juce::Slider& slider) override;

    void drawToggleButton (juce::Graphics& g,
                           juce::ToggleButton& button,
                           bool shouldDrawButtonAsHighlighted,
                           bool shouldDrawButtonAsDown) override;

    void drawButtonBackground (juce::Graphics& g,
                               juce::Button& button,
                               const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown) override;

    void drawButtonText (juce::Graphics& g,
                         juce::TextButton& button,
                         bool shouldDrawButtonAsHighlighted,
                         bool shouldDrawButtonAsDown) override;

    static const juce::Colour chassisCream;
    static const juce::Colour accentOrange;
    static const juce::Colour darkCharcoal;
    static const juce::Colour ledRed;
    static const juce::Colour plasticGrey;
    static const juce::Colour panelGrey;
};
