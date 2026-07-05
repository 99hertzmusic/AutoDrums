#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "Retro909LookAndFeel.h"

class AutoDrumsAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                           public juce::FileDragAndDropTarget
{
public:
    explicit AutoDrumsAudioProcessorEditor (AutoDrumsAudioProcessor&);
    ~AutoDrumsAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    class ExportButton final : public juce::TextButton
    {
    public:
        explicit ExportButton (const juce::String& name) : juce::TextButton (name) {}

        std::function<juce::StringArray()> createExportFiles;

        void mouseDrag (const juce::MouseEvent& event) override
        {
            juce::TextButton::mouseDrag (event);

            if (dragStarted || event.getDistanceFromDragStart() < 7 || createExportFiles == nullptr)
                return;

            dragStarted = true;
            const auto files = createExportFiles();
            if (! files.isEmpty())
                juce::DragAndDropContainer::performExternalDragDropOfFiles (files, false, this);
        }

        void mouseUp (const juce::MouseEvent& event) override
        {
            juce::TextButton::mouseUp (event);
            dragStarted = false;
        }

    private:
        bool dragStarted = false;
    };

    class SequencerContent final : public juce::Component
    {
    public:
        void setViewState (int newBars, int newVisibleLanes)
        {
            bars = juce::jlimit (1, DrumEngine::maxBars, newBars);
            visibleLanes = juce::jlimit (1, DrumEngine::laneCount, newVisibleLanes);
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            constexpr int labelW = 132;
            constexpr int soloW = 28;
            constexpr int gap = 4;
            constexpr int stepW = 48;
            constexpr int top = 22;
            constexpr int rowH = 30;
            constexpr int rowGap = 5;

            const auto gridX = labelW + soloW;
            const auto gridH = visibleLanes * rowH + juce::jmax (0, visibleLanes - 1) * rowGap;

            g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
            for (int bar = 0; bar < bars; ++bar)
            {
                const auto barX = gridX + bar * DrumEngine::stepsPerBar * (stepW + gap);
                const auto barW = DrumEngine::stepsPerBar * stepW + (DrumEngine::stepsPerBar - 1) * gap;

                g.setColour (juce::Colour (0xff7A8FA8).withAlpha (0.72f));
                g.drawText ("Bar " + juce::String (bar + 1), barX, 0, barW, 18, juce::Justification::centred);

                if (bar > 0)
                {
                    g.setColour (juce::Colour (0xff00C8FF).withAlpha (0.70f));
                    g.fillRect (barX - gap / 2 - 1, top - 2, 2, gridH + 4);
                }
            }
        }

    private:
        int bars = 2;
        int visibleLanes = 7;
    };

    AutoDrumsAudioProcessor& audioProcessor;

    juce::ToggleButton generatorButton { "Run" };
    juce::ComboBox barsBox;
    juce::Slider swingSlider;
    juce::Slider densitySlider;
    juce::Slider variationSlider;
    juce::Slider outputSlider;

    std::array<juce::TextButton, DrumEngine::laneCount> laneButtons;
    std::array<juce::TextButton, DrumEngine::laneCount> soloButtons;
    juce::TextButton loadButton { "Load Sample" };
    juce::TextButton randomButton { "Random" };
    juce::TextButton addButton { "+" };
    juce::TextButton libraryButton { "LIBRARY" };
    juce::TextButton importButton { "IMPORT" };
    juce::TextButton savePackageButton { "SAVE" };
    ExportButton exportMidiButton { "MIDI" };
    ExportButton exportAudioButton { "AUDIO" };
    ExportButton exportStemsButton { "STEMS" };
    juce::Viewport sequencerViewport;
    SequencerContent sequencerContent;
    std::array<std::array<juce::TextButton, DrumEngine::maxSteps>, DrumEngine::laneCount> stepButtons;
    juce::Slider samplePitchSlider;
    juce::Slider sampleLevelSlider;
    juce::Slider attackSlider;
    juce::Slider lengthSlider;

    std::unique_ptr<ButtonAttachment> generatorAttachment;
    std::unique_ptr<ComboAttachment> barsAttachment;
    std::unique_ptr<SliderAttachment> swingAttachment;
    std::unique_ptr<SliderAttachment> densityAttachment;
    std::unique_ptr<SliderAttachment> variationAttachment;
    std::unique_ptr<SliderAttachment> outputAttachment;

    std::unique_ptr<juce::FileChooser> chooser;
    juce::Array<juce::File> libraryFiles;
    Retro909LookAndFeel retro909LookAndFeel;
    DrumLane selectedLane = DrumLane::kick;
    int visibleLaneCount = 7;

    void configureSlider (juce::Slider& slider, const juce::String& suffix = {});
    void selectLane (DrumLane lane);
    void loadFileForSelectedLane (const juce::File& file);
    void openSampleChooser();
    void openLibraryMenu();
    void openImportChooser();
    void openSavePackageChooser();
    void refreshAfterTemplateLoad();
    static juce::Array<juce::File> libraryDirectories();
    juce::TextButton& buttonForLane (DrumLane lane);
    juce::String laneName (DrumLane lane) const;
    void drawProductLogo (juce::Graphics&, juce::Rectangle<int>);
    void syncSampleControlsFromLane();
    juce::File createMidiExportFile();
    juce::File createAudioExportFile();
    juce::StringArray createAudioStemExportFiles();
    void exportMidiToDesktop();
    void exportAudioToDesktop();
    void exportStemsToDesktop();
    void refreshStepButtons();
    void refreshLaneButtons();
    void refreshSequencerLayout();
    std::optional<DrumLane> laneAtEditorPosition (int x, int y) const;
    int currentPatternBars() const;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AutoDrumsAudioProcessorEditor)
};
