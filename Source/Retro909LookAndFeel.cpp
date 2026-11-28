#include "Retro909LookAndFeel.h"

const juce::Colour Retro909LookAndFeel::chassisCream { 0xff141920 };
const juce::Colour Retro909LookAndFeel::accentOrange { 0xff00C8FF };
const juce::Colour Retro909LookAndFeel::darkCharcoal { 0xff253045 };
const juce::Colour Retro909LookAndFeel::ledRed       { 0xff00C8FF };
const juce::Colour Retro909LookAndFeel::plasticGrey  { 0xff1A2232 };
const juce::Colour Retro909LookAndFeel::panelGrey    { 0xff1C2330 };

namespace
{
void drawWaveformPad (juce::Graphics& g, juce::Rectangle<float> pad, const std::vector<float>& peaks, juce::Colour colour)
{
    g.setColour (colour.darker (0.5f));
    g.fillRect (pad);

    const auto barCount = (int) peaks.size();
    const auto barWidth = pad.getWidth() / (float) juce::jmax (1, barCount);
    const auto midY = pad.getCentreY();

    g.setColour (colour);
    for (int i = 0; i < barCount; ++i)
    {
        const auto amplitude = juce::jlimit (0.0f, 1.0f, peaks[(size_t) i]);
        const auto barHeight = juce::jmax (1.0f, amplitude * pad.getHeight());
        const auto x = pad.getX() + (float) i * barWidth;

        g.fillRect (juce::Rectangle<float> (juce::jmax (1.0f, barWidth - 0.6f), barHeight)
                        .withCentre ({ x + barWidth * 0.5f, midY }));
    }
}
}

Retro909LookAndFeel::Retro909LookAndFeel()
{
    setColour (juce::Slider::rotarySliderFillColourId, accentOrange);
    setColour (juce::Slider::rotarySliderOutlineColourId, darkCharcoal);
    setColour (juce::Slider::thumbColourId, accentOrange);
    setColour (juce::Slider::textBoxTextColourId, juce::Colour (0xffD8E2F0));
    setColour (juce::Slider::textBoxBackgroundColourId, plasticGrey);
    setColour (juce::Slider::textBoxOutlineColourId, darkCharcoal);

    setColour (juce::TextButton::buttonColourId, plasticGrey);
    setColour (juce::TextButton::buttonOnColourId, accentOrange.withAlpha (0.24f));
    setColour (juce::TextButton::textColourOffId, juce::Colour (0xffD8E2F0));
    setColour (juce::TextButton::textColourOnId, accentOrange);
    setColour (juce::ComboBox::backgroundColourId, plasticGrey);
    setColour (juce::ComboBox::outlineColourId, darkCharcoal);
    setColour (juce::ComboBox::textColourId, juce::Colour (0xffD8E2F0));
}

void Retro909LookAndFeel::drawRotarySlider (juce::Graphics& g,
                                            int x,
                                            int y,
                                            int width,
                                            int height,
                                            float sliderPosProportional,
                                            float rotaryStartAngle,
                                            float rotaryEndAngle,
                                            juce::Slider&)
{
    auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height)
                    .reduced (5.0f)
                    .withTrimmedBottom (14.0f);

    const auto diameter = juce::jmin (bounds.getWidth(), bounds.getHeight());
    auto knob = juce::Rectangle<float> (diameter, diameter).withCentre (bounds.getCentre());
    const auto radius = diameter * 0.5f;
    const auto centre = knob.getCentre();

    g.setColour (darkCharcoal.withAlpha (0.28f));
    g.fillEllipse (knob.translated (0.0f, 2.0f));

    juce::ColourGradient body (panelGrey.brighter (0.36f), knob.getX(), knob.getY(),
                               darkCharcoal, knob.getRight(), knob.getBottom(), false);
    g.setGradientFill (body);
    g.fillEllipse (knob);

    g.setColour (darkCharcoal);
    g.drawEllipse (knob, 1.5f);

    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawEllipse (knob.reduced (radius * 0.16f), 1.0f);
    g.setColour (darkCharcoal.withAlpha (0.55f));
    g.drawEllipse (knob.reduced (radius * 0.34f), 1.0f);

    const auto angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);
    const auto indicatorLength = radius * 0.66f;
    const auto start = centre.getPointOnCircumference (radius * 0.18f, angle);
    const auto end = centre.getPointOnCircumference (indicatorLength, angle);

    g.setColour (accentOrange);
    g.drawLine ({ start, end }, juce::jmax (2.0f, diameter * 0.055f));
    g.fillEllipse (juce::Rectangle<float> (diameter * 0.12f, diameter * 0.12f).withCentre (end));

    juce::Path lowerShadow;
    const auto shadow = knob.reduced (2.0f);
    lowerShadow.addArc (shadow.getX(), shadow.getY(), shadow.getWidth(), shadow.getHeight(),
                        juce::MathConstants<float>::pi * 0.08f,
                        juce::MathConstants<float>::pi * 0.92f,
                        true);
    g.setColour (juce::Colours::black.withAlpha (0.22f));
    g.strokePath (lowerShadow, juce::PathStrokeType (1.0f));
}

void Retro909LookAndFeel::drawToggleButton (juce::Graphics& g,
                                            juce::ToggleButton& button,
                                            bool shouldDrawButtonAsHighlighted,
                                            bool shouldDrawButtonAsDown)
{
    drawButtonBackground (g, button, plasticGrey, shouldDrawButtonAsHighlighted, shouldDrawButtonAsDown);

    auto area = button.getLocalBounds().reduced (8, 3);
    area.removeFromLeft (18);
    g.setColour (juce::Colour (0xffD8E2F0));
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawFittedText (button.getButtonText(), area, juce::Justification::centredLeft, 1);
}

void Retro909LookAndFeel::drawButtonBackground (juce::Graphics& g,
                                                juce::Button& button,
                                                const juce::Colour&,
                                                bool shouldDrawButtonAsHighlighted,
                                                bool shouldDrawButtonAsDown)
{
    auto bounds = button.getLocalBounds().toFloat().reduced (1.0f);
    const auto isOn = button.getToggleState();
    const auto isStepKey = button.getButtonText().isEmpty();

    const auto base = plasticGrey
        .withMultipliedBrightness (shouldDrawButtonAsDown ? 0.86f : 1.0f)
        .withMultipliedSaturation (shouldDrawButtonAsHighlighted ? 1.08f : 1.0f);

    g.setColour (darkCharcoal.withAlpha (0.30f));
    g.fillRect (bounds.translated (0.0f, 1.5f));

    g.setColour (base);
    g.fillRect (bounds);

    g.setColour (juce::Colours::white.withAlpha (0.28f));
    g.drawLine (bounds.getX(), bounds.getY(), bounds.getRight(), bounds.getY(), 1.0f);
    g.drawLine (bounds.getX(), bounds.getY(), bounds.getX(), bounds.getBottom(), 1.0f);
    g.setColour (darkCharcoal.withAlpha (0.45f));
    g.drawRect (bounds, 1.0f);

    if (isStepKey)
    {
        auto pad = bounds.reduced (bounds.getWidth() * 0.26f, bounds.getHeight() * 0.18f);

        g.setColour (darkCharcoal.withAlpha (0.45f));
        g.fillRect (pad.expanded (1.0f));

        if (isOn)
        {
            g.setColour (ledRed.withAlpha (0.22f));
            g.fillRect (pad.expanded (4.0f));

            const auto* waveSource = dynamic_cast<const WaveformPadSource*> (&button);
            const auto* peaks = waveSource != nullptr ? &waveSource->getStepWaveformPeaks() : nullptr;

            if (peaks != nullptr && ! peaks->empty())
            {
                drawWaveformPad (g, pad, *peaks, ledRed);
            }
            else
            {
                g.setColour (ledRed);
                g.fillRect (pad);
            }

            g.setColour (juce::Colours::white.withAlpha (0.42f));
            g.fillRect (pad.removeFromTop (juce::jmax (1.0f, pad.getHeight() * 0.22f)));
        }
        else
        {
            g.setColour (darkCharcoal.withAlpha (0.30f));
            g.fillRect (pad);
        }

        return;
    }

    if (isOn)
    {
        const auto ledSize = juce::jmin (10.0f, bounds.getHeight() * 0.34f);
        const auto ledCentre = juce::Point<float> (bounds.getX() + 12.0f, bounds.getCentreY());
        auto led = juce::Rectangle<float> (ledSize, ledSize).withCentre (ledCentre);

        g.setColour (darkCharcoal.withAlpha (0.62f));
        g.fillEllipse (led.expanded (1.5f));

        g.setColour (ledRed.withAlpha (0.26f));
        g.fillEllipse (led.expanded (5.0f));
        g.setColour (ledRed);
        g.fillEllipse (led);
        g.setColour (juce::Colours::white.withAlpha (0.58f));
        g.fillEllipse (led.reduced (ledSize * 0.27f).translated (-ledSize * 0.12f, -ledSize * 0.12f));
    }
}

void Retro909LookAndFeel::drawButtonText (juce::Graphics& g,
                                          juce::TextButton& button,
                                          bool,
                                          bool)
{
    auto area = button.getLocalBounds().reduced (5, 2);

    if (button.getButtonText().isEmpty())
        return;

    g.setColour (button.findColour (button.getToggleState() ? juce::TextButton::textColourOnId
                                                            : juce::TextButton::textColourOffId));
    g.setFont (juce::FontOptions (juce::jmin (13.0f, (float) area.getHeight() * 0.45f),
                                  juce::Font::bold));
    g.drawFittedText (button.getButtonText(), area.withTrimmedLeft (button.getToggleState() && button.getWidth() > 52 ? 16 : 0),
                      juce::Justification::centred, 1);
}
