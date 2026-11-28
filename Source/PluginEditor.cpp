#include "PluginEditor.h"

namespace
{
constexpr int laneLabelWidth = 132;
constexpr int soloWidth = 28;
constexpr int muteWidth = 28;
constexpr int stepGap = 4;

int barsFromChoice (int choice)
{
    static constexpr int values[] { 1, 2, 4, 8 };
    return values[juce::jlimit (0, 3, choice)];
}

namespace Pal
{
    static const juce::Colour cream    { 0xff141920 };
    static const juce::Colour orange   { 0xff00C8FF };
    static const juce::Colour charcoal { 0xff253045 };
    static const juce::Colour plastic  { 0xff1A2232 };
    static const juce::Colour panel    { 0xff1C2330 };
    static const juce::Colour ink      { 0xffD8E2F0 };
    static const juce::Colour muted    { 0xff7A8FA8 };
}

juce::String uniqueExportStamp()
{
    const auto now = juce::Time::getCurrentTime();
    return now.formatted ("%Y%m%d-%H%M%S") + "-" + juce::String (now.toMilliseconds());
}
}

AutoDrumsAudioProcessorEditor::AutoDrumsAudioProcessorEditor (AutoDrumsAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setLookAndFeel (&retro909LookAndFeel);
    setSize (1180, 860);

    addAndMakeVisible (generatorButton);
    generatorAttachment = std::make_unique<ButtonAttachment> (audioProcessor.getApvts(), "generator", generatorButton);

    barsBox.addItem ("1 Bar", 1);
    barsBox.addItem ("2 Bars", 2);
    barsBox.addItem ("4 Bars", 3);
    barsBox.addItem ("8 Bars", 4);
    addAndMakeVisible (barsBox);
    barsAttachment = std::make_unique<ComboAttachment> (audioProcessor.getApvts(), "bars", barsBox);
    barsBox.onChange = [this]
    {
        audioProcessor.applyCurrentStylePattern();
        refreshSequencerLayout();
        refreshStepButtons();
        repaint();
    };

    for (auto* slider : { &swingSlider, &densitySlider, &variationSlider, &outputSlider,
                          &samplePitchSlider, &sampleLevelSlider, &attackSlider, &lengthSlider })
        configureSlider (*slider);

    swingSlider.setRange (0.0, 0.65, 0.01);
    outputSlider.setTextValueSuffix (" dB");
    samplePitchSlider.setRange (-24.0, 24.0, 1.0);
    samplePitchSlider.setTextValueSuffix (" st");
    samplePitchSlider.textFromValueFunction = [] (double value) { return juce::String ((int) std::round (value)) + " st"; };
    sampleLevelSlider.setRange (-24.0, 12.0, 0.1);
    sampleLevelSlider.setTextValueSuffix (" dB");
    attackSlider.setRange (-100.0, 100.0, 1.0);
    attackSlider.setTextValueSuffix (" %");
    lengthSlider.setRange (5.0, 100.0, 1.0);
    lengthSlider.setTextValueSuffix (" %");

    addAndMakeVisible (swingSlider);
    addAndMakeVisible (densitySlider);
    addAndMakeVisible (variationSlider);
    addAndMakeVisible (outputSlider);
    addAndMakeVisible (samplePitchSlider);
    addAndMakeVisible (sampleLevelSlider);
    addAndMakeVisible (attackSlider);
    addAndMakeVisible (lengthSlider);

    densityAttachment = std::make_unique<SliderAttachment> (audioProcessor.getApvts(), "density", densitySlider);
    variationAttachment = std::make_unique<SliderAttachment> (audioProcessor.getApvts(), "variation", variationSlider);
    outputAttachment = std::make_unique<SliderAttachment> (audioProcessor.getApvts(), "output", outputSlider);

    swingSlider.onValueChange = [this] { audioProcessor.setLaneSwing (selectedLane, (float) swingSlider.getValue()); repaint(); };
    samplePitchSlider.onValueChange = [this] { audioProcessor.setLanePitch (selectedLane, (float) samplePitchSlider.getValue()); repaint(); };
    sampleLevelSlider.onValueChange = [this] { audioProcessor.setLaneLevel (selectedLane, (float) sampleLevelSlider.getValue()); repaint(); };
    attackSlider.onValueChange = [this] { audioProcessor.setLaneAttack (selectedLane, (float) attackSlider.getValue()); repaint(); };
    lengthSlider.onValueChange = [this]
    {
        audioProcessor.setLaneDecay (selectedLane, (float) lengthSlider.getValue());
        audioProcessor.setLaneRelease (selectedLane, 12.0f);
        repaint();
    };

    addAndMakeVisible (sequencerViewport);
    sequencerViewport.setViewedComponent (&sequencerContent, false);
    sequencerViewport.setScrollBarsShown (false, true);
    sequencerViewport.setScrollOnDragMode (juce::Viewport::ScrollOnDragMode::all);

    for (int lane = 0; lane < DrumEngine::laneCount; ++lane)
    {
        auto& laneButton = laneButtons[(size_t) lane];
        auto& soloButton = soloButtons[(size_t) lane];
        auto& muteButton = muteButtons[(size_t) lane];
        sequencerContent.addAndMakeVisible (laneButton);
        sequencerContent.addAndMakeVisible (soloButton);
        sequencerContent.addAndMakeVisible (muteButton);
        laneButton.setClickingTogglesState (false);
        soloButton.setClickingTogglesState (false);
        muteButton.setClickingTogglesState (false);
        laneButton.onClick = [this, lane] { selectLane ((DrumLane) lane); };
        soloButton.setButtonText ("S");
        soloButton.onClick = [this, lane]
        {
            audioProcessor.toggleSoloLane (lane);
            refreshLaneButtons();
        };
        muteButton.setButtonText ("M");
        muteButton.onClick = [this, lane]
        {
            audioProcessor.toggleMuteLane (lane);
            refreshLaneButtons();
        };

        for (int step = 0; step < DrumEngine::maxSteps; ++step)
        {
            auto& button = stepButtons[(size_t) lane][(size_t) step];
            sequencerContent.addAndMakeVisible (button);
            button.setButtonText ({});
            button.setClickingTogglesState (false);
            button.onClick = [this, lane, step]
            {
                audioProcessor.toggleStep ((DrumLane) lane, step);
                refreshStepButtons();
            };
        }
    }

    addAndMakeVisible (loadButton);
    loadButton.onClick = [this] { openSampleChooser(); };

    addAndMakeVisible (randomButton);
    randomButton.onClick = [this]
    {
        audioProcessor.randomizeMovementPattern();
        refreshStepButtons();
        repaint();
    };

    addAndMakeVisible (addButton);
    addButton.onClick = [this]
    {
        visibleLaneCount = juce::jmin (DrumEngine::laneCount, visibleLaneCount + 1);
        selectLane ((DrumLane) (visibleLaneCount - 1));
        audioProcessor.toggleStep (selectedLane, 7);
        refreshSequencerLayout();
        refreshStepButtons();
    };

    addAndMakeVisible (libraryButton);
    libraryButton.onClick = [this] { openLibraryMenu(); };

    addAndMakeVisible (libraryBrowser);
    libraryBrowser.setVisible (false);
    libraryBrowser.onClose = [this] { libraryBrowser.setVisible (false); };
    libraryBrowser.onFactory = [this]
    {
        audioProcessor.applyCurrentStylePattern();
        refreshAfterTemplateLoad();
        libraryBrowser.setVisible (false);
    };
    libraryBrowser.onImport = [this]
    {
        libraryBrowser.setVisible (false);
        openImportChooser();
    };
    libraryBrowser.onPreset = [this] (const juce::File& file)
    {
        if (audioProcessor.importTemplatePackage (file))
            refreshAfterTemplateLoad();

        libraryBrowser.setVisible (false);
    };

    addAndMakeVisible (importButton);
    importButton.onClick = [this] { openImportChooser(); };

#if JucePlugin_Build_Standalone
    addAndMakeVisible (savePackageButton);
    savePackageButton.onClick = [this] { openSavePackageChooser(); };
#endif

    addAndMakeVisible (exportMidiButton);
    exportMidiButton.onClick = [this] { exportMidiToDesktop(); };
    exportMidiButton.createExportFiles = [this]
    {
        const auto file = createMidiExportFile();
        return file.existsAsFile() ? juce::StringArray { file.getFullPathName() } : juce::StringArray {};
    };

    addAndMakeVisible (exportAudioButton);
    exportAudioButton.onClick = [this] { exportAudioToDesktop(); };
    exportAudioButton.createExportFiles = [this]
    {
        const auto file = createAudioExportFile();
        return file.existsAsFile() ? juce::StringArray { file.getFullPathName() } : juce::StringArray {};
    };

    addAndMakeVisible (exportStemsButton);
    exportStemsButton.onClick = [this] { exportStemsToDesktop(); };
    exportStemsButton.createExportFiles = [this] { return createAudioStemExportFiles(); };

    syncSampleControlsFromLane();
    refreshSequencerLayout();
    refreshLaneButtons();
    refreshStepButtons();
}

AutoDrumsAudioProcessorEditor::~AutoDrumsAudioProcessorEditor()
{
    setLookAndFeel (nullptr);
}

void AutoDrumsAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (Pal::cream);

    g.setColour (Pal::charcoal);
    g.fillRect (0, 0, getWidth(), 10);
    g.fillRect (0, getHeight() - 10, getWidth(), 10);

    g.setColour (Pal::panel);
    g.fillRect (20, 20, getWidth() - 40, 176);
    g.setColour (Pal::charcoal);
    g.drawRect (20, 20, getWidth() - 40, 176, 2);
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    g.drawHorizontalLine (22, 22.0f, (float) getWidth() - 22.0f);

    drawProductLogo (g, { 36, 33, 250, 36 });

    g.setFont (juce::FontOptions (11.0f));
    g.setColour (Pal::muted);
    g.drawText ("v1.0  |  99Hertz", 36, 36, getWidth() - 72, 22, juce::Justification::centredRight);

    g.setColour (Pal::orange);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText ("HOUSE DRUM GENERATOR", 38, 72, 280, 20, juce::Justification::centredLeft);

    g.setColour (Pal::muted);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("Drop WAV/AIFF onto a selected lane. Export MIDI or audio to Logic from the buttons.", 38, 98, 520, 20, juce::Justification::centredLeft);

    auto label = [&] (const juce::String& text, juce::Rectangle<int> area, juce::Colour colour)
    {
        g.setColour (colour);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (text, area, juce::Justification::centred);
    };

    auto sliderLabel = [&] (const juce::String& text, const juce::Slider& slider, juce::Colour colour)
    {
        label (text, slider.getBounds().withHeight (16).translated (0, -18), colour);
    };

    sliderLabel ("Density", densitySlider, Pal::ink);
    sliderLabel ("Variation", variationSlider, Pal::ink);
    sliderLabel ("Output", outputSlider, Pal::ink);

    g.setColour (Pal::charcoal);
    g.fillRect (20, 224, getWidth() - 40, 436);
    g.setColour (Pal::panel);
    g.fillRect (24, 228, getWidth() - 48, 428);
    g.setColour (Pal::charcoal);
    g.drawRect (20, 224, getWidth() - 40, 436, 2);

    g.setColour (Pal::plastic);
    g.fillRect (20, 682, getWidth() - 40, 142);
    g.setColour (Pal::charcoal);
    g.drawRect (20, 682, getWidth() - 40, 142, 2);

    g.setColour (Pal::ink);
    g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    g.drawText (laneName (selectedLane), 40, 696, 180, 24, juce::Justification::centredLeft);

    g.setFont (juce::FontOptions (14.0f));
    g.setColour (Pal::ink);
    g.drawText (audioProcessor.getLoadedSampleName (selectedLane), 40, 724, getWidth() - 260, 22, juce::Justification::centredLeft);
    g.setColour (Pal::muted);
    g.drawText ("Detected key: " + audioProcessor.getLoadedSampleKey (selectedLane),
                40, 748, getWidth() - 260, 22, juce::Justification::centredLeft);

    auto wave = juce::Rectangle<int> (300, 704, 330, 78);
    g.setColour (Pal::charcoal);
    g.fillRect (wave);
    g.setColour (Pal::charcoal);
    g.drawRect (wave, 1);

    const auto rawPeaks = audioProcessor.getRawWaveformPeaks (selectedLane, wave.getWidth());
    const auto peaks = audioProcessor.getWaveformPeaks (selectedLane, wave.getWidth());
    const auto midY = wave.getCentreY();

    g.setColour (Pal::muted.withAlpha (0.36f));
    for (int x = 0; x < wave.getWidth(); ++x)
    {
        const auto p = rawPeaks[(size_t) x];
        const auto h = juce::jmax (1.0f, p * (float) wave.getHeight() * 0.45f);
        g.drawVerticalLine (wave.getX() + x, (float) midY - h, (float) midY + h);
    }

    g.setColour (Pal::orange.withAlpha (0.94f));
    for (int x = 0; x < wave.getWidth(); ++x)
    {
        const auto p = peaks[(size_t) x];
        if (p > 0.0005f)
        {
            const auto h = p * (float) wave.getHeight() * 0.45f;
            g.drawVerticalLine (wave.getX() + x, (float) midY - h, (float) midY + h);
        }
    }

    sliderLabel ("Swing", swingSlider, Pal::ink);
    sliderLabel ("Pitch", samplePitchSlider, Pal::ink);
    sliderLabel ("Level", sampleLevelSlider, Pal::ink);
    sliderLabel ("Attack", attackSlider, Pal::ink);
    sliderLabel ("Length", lengthSlider, Pal::ink);
}

void AutoDrumsAudioProcessorEditor::resized()
{
    auto actions = juce::Rectangle<int> (360, 56, getWidth() - 410, 32);
    generatorButton.setBounds (actions.removeFromLeft (70));
    actions.removeFromLeft (8);
    barsBox.setBounds (actions.removeFromLeft (80));
    actions.removeFromLeft (8);
    randomButton.setBounds (actions.removeFromLeft (84));
    actions.removeFromLeft (8);
    addButton.setBounds (actions.removeFromLeft (40));
    actions.removeFromLeft (8);
    libraryButton.setBounds (actions.removeFromLeft (74));
    actions.removeFromLeft (8);
    importButton.setBounds (actions.removeFromLeft (74));
    actions.removeFromLeft (8);
#if JucePlugin_Build_Standalone
    savePackageButton.setBounds (actions.removeFromLeft (64));
    actions.removeFromLeft (8);
#endif
    exportMidiButton.setBounds (actions.removeFromLeft (68));
    actions.removeFromLeft (8);
    exportAudioButton.setBounds (actions.removeFromLeft (76));
    actions.removeFromLeft (8);
    exportStemsButton.setBounds (actions.removeFromLeft (76));

    const auto browserW = juce::jmin (560, getWidth() - 80);
    const auto browserH = juce::jmin (500, getHeight() - 110);
    libraryBrowser.setBounds ((getWidth() - browserW) / 2, (getHeight() - browserH) / 2, browserW, browserH);

    auto macros = juce::Rectangle<int> (36, 132, 390, 58);
    const auto macroW = macros.getWidth() / 3;
    densitySlider.setBounds (macros.removeFromLeft (macroW).reduced (10, 0));
    variationSlider.setBounds (macros.removeFromLeft (macroW).reduced (10, 0));
    outputSlider.setBounds (macros.removeFromLeft (macroW).reduced (10, 0));

    sequencerViewport.setBounds (36, 254, getWidth() - 72, 388);
    refreshSequencerLayout();

    loadButton.setBounds (40, 776, 126, 30);

    auto sampleControls = juce::Rectangle<int> (650, 724, getWidth() - 690, 76);
    const auto sampleW = sampleControls.getWidth() / 5;
    swingSlider.setBounds (sampleControls.removeFromLeft (sampleW).reduced (6, 0));
    samplePitchSlider.setBounds (sampleControls.removeFromLeft (sampleW).reduced (6, 0));
    sampleLevelSlider.setBounds (sampleControls.removeFromLeft (sampleW).reduced (6, 0));
    attackSlider.setBounds (sampleControls.removeFromLeft (sampleW).reduced (6, 0));
    lengthSlider.setBounds (sampleControls.reduced (6, 0));
}

bool AutoDrumsAudioProcessorEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& path : files)
    {
        const auto file = juce::File (path);
        if (file.getFileName() == "AutoDrums Loop.wav")
            continue;

        const auto ext = file.getFileExtension().toLowerCase();
        if (ext == ".autodrums" || ext == ".xml")
            return true;

        if (ext == ".wav" || ext == ".aif" || ext == ".aiff")
            return true;
    }

    return false;
}

void AutoDrumsAudioProcessorEditor::filesDropped (const juce::StringArray& files, int x, int y)
{
    const auto targetLane = laneAtEditorPosition (x, y).value_or (selectedLane);

    for (const auto& path : files)
    {
        const auto file = juce::File (path);
        if (file.getFileName() == "AutoDrums Loop.wav")
            continue;

        const auto ext = file.getFileExtension().toLowerCase();

        if (ext == ".autodrums" || ext == ".xml")
        {
            if (audioProcessor.importTemplatePackage (file))
            {
                syncSampleControlsFromLane();
                refreshSequencerLayout();
                refreshLaneButtons();
                refreshStepButtons();
                repaint();
            }
            return;
        }

        if (ext == ".wav" || ext == ".aif" || ext == ".aiff")
        {
            selectLane (targetLane);
            loadFileForSelectedLane (file);
            return;
        }
    }
}

void AutoDrumsAudioProcessorEditor::configureSlider (juce::Slider& slider, const juce::String& suffix)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 20);
    slider.setColour (juce::Slider::rotarySliderFillColourId, Pal::orange);
    slider.setColour (juce::Slider::rotarySliderOutlineColourId, Pal::charcoal);
    slider.setColour (juce::Slider::thumbColourId, Pal::orange);
    slider.setColour (juce::Slider::textBoxTextColourId, Pal::ink);
    slider.setColour (juce::Slider::textBoxBackgroundColourId, Pal::plastic);
    slider.setColour (juce::Slider::textBoxOutlineColourId, Pal::charcoal);
    slider.setTextValueSuffix (suffix);
}

void AutoDrumsAudioProcessorEditor::drawProductLogo (juce::Graphics& g, juce::Rectangle<int> area)
{
    const auto font = juce::FontOptions (31.0f, juce::Font::bold);
    g.setFont (font);

    const juce::String autoText = "Auto";
    juce::GlyphArrangement autoGlyphs;
    autoGlyphs.addLineOfText (g.getCurrentFont(), autoText, 0.0f, 0.0f);
    const auto autoWidth = (int) std::ceil (autoGlyphs.getBoundingBox (0, -1, true).getWidth());

    g.setColour (juce::Colours::white);
    g.drawText (autoText, area.getX(), area.getY(), autoWidth + 6, area.getHeight(),
                juce::Justification::centredLeft);

    g.setColour (Pal::orange);
    g.drawText ("Drums", area.getX() + autoWidth, area.getY(), area.getWidth() - autoWidth,
                area.getHeight(), juce::Justification::centredLeft);
}

void AutoDrumsAudioProcessorEditor::selectLane (DrumLane lane)
{
    selectedLane = lane;
    syncSampleControlsFromLane();
    refreshLaneButtons();
    repaint();
}

void AutoDrumsAudioProcessorEditor::loadFileForSelectedLane (const juce::File& file)
{
    if (audioProcessor.loadSample (selectedLane, file))
    {
        refreshLaneButtons();
        refreshStepButtons();
        repaint();
    }
}

void AutoDrumsAudioProcessorEditor::openSampleChooser()
{
    chooser = std::make_unique<juce::FileChooser> ("Load " + laneName (selectedLane) + " sample",
                                                   juce::File::getSpecialLocation (juce::File::userDesktopDirectory),
                                                   "*.wav;*.aif;*.aiff");

    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto file = fc.getResult();
                              if (file.existsAsFile())
                                  loadFileForSelectedLane (file);
                          });
}

void AutoDrumsAudioProcessorEditor::openLibraryMenu()
{
    libraryFiles.clear();

    for (const auto& dir : libraryDirectories())
    {
        dir.createDirectory();

        juce::Array<juce::File> found;
        dir.findChildFiles (found, juce::File::findFiles, true, "*.autodrums");

        for (const auto& file : found)
            libraryFiles.add (file);
    }

    libraryBrowser.setPresetFiles (libraryFiles);
    libraryBrowser.setVisible (true);
    libraryBrowser.toFront (false);
}

void AutoDrumsAudioProcessorEditor::openImportChooser()
{
    chooser = std::make_unique<juce::FileChooser> ("Import AutoDrums template",
                                                   juce::File::getSpecialLocation (juce::File::userDesktopDirectory),
                                                   "*.autodrums;*.xml");

    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto file = fc.getResult();
                              if (file.existsAsFile() && audioProcessor.importTemplatePackage (file))
                                  refreshAfterTemplateLoad();
                          });
}

void AutoDrumsAudioProcessorEditor::openSavePackageChooser()
{
    auto libraryDir = libraryDirectories().getFirst();
    libraryDir.createDirectory();

    chooser = std::make_unique<juce::FileChooser> ("Save AutoDrums template",
                                                   libraryDir
                                                       .getChildFile ("AutoDrums Template.autodrums"),
                                                   "*.autodrums");

    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              auto chosenFile = fc.getResult();
                              if (chosenFile == juce::File())
                                  return;

                              auto libraryDir = libraryDirectories().getFirst();
                              libraryDir.createDirectory();

                              auto fileName = chosenFile.getFileName();
                              if (juce::File (fileName).getFileExtension().isEmpty())
                                  fileName += ".autodrums";

                              const auto libraryFile = libraryDir.getChildFile (fileName);
                              if (audioProcessor.exportTemplatePackage (libraryFile))
                                  openLibraryMenu();
                          });
}

void AutoDrumsAudioProcessorEditor::refreshAfterTemplateLoad()
{
    syncSampleControlsFromLane();
    refreshSequencerLayout();
    refreshLaneButtons();
    refreshStepButtons();
    repaint();
}

juce::Array<juce::File> AutoDrumsAudioProcessorEditor::libraryDirectories()
{
    juce::Array<juce::File> dirs;
    dirs.add (juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                    .getChildFile ("99Hertz")
                    .getChildFile ("AutoDrums")
                    .getChildFile ("Library"));
    dirs.add (juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                    .getChildFile ("99Hertz")
                    .getChildFile ("AutoDrums")
                    .getChildFile ("Library"));
    return dirs;
}

juce::TextButton& AutoDrumsAudioProcessorEditor::buttonForLane (DrumLane lane)
{
    return laneButtons[(size_t) lane];
}

juce::String AutoDrumsAudioProcessorEditor::laneName (DrumLane lane) const
{
    switch (lane)
    {
        case DrumLane::kick:       return "Kick";
        case DrumLane::clap:       return "Clap";
        case DrumLane::snare:      return "Snare";
        case DrumLane::openHat:    return "Open Hat";
        case DrumLane::closedHat:  return "Closed Hat";
        case DrumLane::crash:      return "Crash";
        case DrumLane::percussion: return "Perc";
        case DrumLane::extra1:     return "+ Extra 1";
        case DrumLane::extra2:     return "+ Extra 2";
        case DrumLane::extra3:     return "+ Extra 3";
        case DrumLane::extra4:     return "+ Extra 4";
        case DrumLane::count:      break;
    }

    return "Kick";
}

void AutoDrumsAudioProcessorEditor::syncSampleControlsFromLane()
{
    samplePitchSlider.setValue (audioProcessor.getLanePitch (selectedLane), juce::dontSendNotification);
    sampleLevelSlider.setValue (audioProcessor.getLaneLevel (selectedLane), juce::dontSendNotification);
    swingSlider.setValue (audioProcessor.getLaneSwing (selectedLane), juce::dontSendNotification);
    attackSlider.setValue (audioProcessor.getLaneAttack (selectedLane), juce::dontSendNotification);
    lengthSlider.setValue (audioProcessor.getLaneDecay (selectedLane), juce::dontSendNotification);
}

juce::File AutoDrumsAudioProcessorEditor::createMidiExportFile()
{
    const auto file = juce::File::getSpecialLocation (juce::File::userDesktopDirectory)
                        .getChildFile ("AutoDrums " + audioProcessor.getSoloLabel() + " Pattern "
                                       + uniqueExportStamp() + ".mid");
    return audioProcessor.exportMidiPattern (file) ? file : juce::File();
}

juce::File AutoDrumsAudioProcessorEditor::createAudioExportFile()
{
    const auto file = juce::File::getSpecialLocation (juce::File::userDesktopDirectory)
                        .getChildFile ("AutoDrums " + audioProcessor.getSoloLabel() + " Loop "
                                       + uniqueExportStamp() + ".wav");
    return audioProcessor.exportAudioLoop (file) ? file : juce::File();
}

juce::StringArray AutoDrumsAudioProcessorEditor::createAudioStemExportFiles()
{
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                        .getChildFile ("AutoDrums")
                        .getChildFile ("StemExports")
                        .getChildFile (uniqueExportStamp());
    return audioProcessor.exportAudioStems (dir);
}

void AutoDrumsAudioProcessorEditor::exportMidiToDesktop()
{
    createMidiExportFile();
}

void AutoDrumsAudioProcessorEditor::exportAudioToDesktop()
{
    createAudioExportFile();
}

void AutoDrumsAudioProcessorEditor::exportStemsToDesktop()
{
    createAudioStemExportFiles();
}

void AutoDrumsAudioProcessorEditor::refreshStepButtons()
{
    constexpr int waveformBins = 10;
    const auto lengthSteps = currentPatternBars() * DrumEngine::stepsPerBar;

    for (int lane = 0; lane < DrumEngine::laneCount; ++lane)
    {
        const auto lanePeaks = audioProcessor.getWaveformPeaks ((DrumLane) lane, waveformBins);

        for (int step = 0; step < DrumEngine::maxSteps; ++step)
        {
            const auto s = audioProcessor.getStep ((DrumLane) lane, step);
            auto& button = stepButtons[(size_t) lane][(size_t) step];
            button.setVisible (lane < visibleLaneCount && step < lengthSteps);
            button.setToggleState (s.active, juce::dontSendNotification);
            button.setAlpha (0.74f + 0.26f * s.velocity);
            button.setColour (juce::TextButton::buttonColourId, Pal::plastic);
            button.setColour (juce::TextButton::textColourOffId, Pal::ink);
            button.setStepWaveformPeaks (lanePeaks);
        }
    }
}

void AutoDrumsAudioProcessorEditor::refreshLaneButtons()
{
    for (int lane = 0; lane < DrumEngine::laneCount; ++lane)
    {
        auto& button = laneButtons[(size_t) lane];
        button.setVisible (lane < visibleLaneCount);
        button.setButtonText (laneName ((DrumLane) lane));
        button.setToggleState (lane == (int) selectedLane, juce::dontSendNotification);
        button.setColour (juce::TextButton::buttonColourId, Pal::plastic);
        button.setColour (juce::TextButton::textColourOffId, Pal::ink);
        button.setColour (juce::TextButton::textColourOnId, Pal::orange);

        auto& solo = soloButtons[(size_t) lane];
        solo.setVisible (lane < visibleLaneCount);
        solo.setToggleState (audioProcessor.isLaneSoloed (lane), juce::dontSendNotification);
        solo.setColour (juce::TextButton::buttonColourId, Pal::plastic);
        solo.setColour (juce::TextButton::textColourOffId, Pal::ink);
        solo.setColour (juce::TextButton::textColourOnId, Pal::orange);

        auto& mute = muteButtons[(size_t) lane];
        mute.setVisible (lane < visibleLaneCount);
        mute.setToggleState (audioProcessor.isLaneMuted (lane), juce::dontSendNotification);
        mute.setColour (juce::TextButton::buttonColourId, Pal::plastic);
        mute.setColour (juce::TextButton::textColourOffId, Pal::ink);
        mute.setColour (juce::TextButton::textColourOnId, Retro909LookAndFeel::ledRed);
    }
}

void AutoDrumsAudioProcessorEditor::refreshSequencerLayout()
{
    const auto bars = currentPatternBars();
    const auto lengthSteps = bars * DrumEngine::stepsPerBar;
    const auto rowHeight = 30;
    const auto rowGap = 5;
    const auto stepWidth = 48;
    const auto contentWidth = laneLabelWidth + soloWidth + muteWidth + lengthSteps * stepWidth + (lengthSteps - 1) * stepGap + 12;
    const auto contentHeight = visibleLaneCount * rowHeight + juce::jmax (0, visibleLaneCount - 1) * rowGap + 22;

    sequencerContent.setViewState (bars, visibleLaneCount);
    sequencerContent.setSize (juce::jmax (sequencerViewport.getWidth(), contentWidth),
                              juce::jmax (sequencerViewport.getHeight(), contentHeight));

    auto y = 22;
    for (int lane = 0; lane < DrumEngine::laneCount; ++lane)
    {
        const auto visible = lane < visibleLaneCount;
        laneButtons[(size_t) lane].setVisible (visible);
        soloButtons[(size_t) lane].setVisible (visible);
        muteButtons[(size_t) lane].setVisible (visible);

        if (! visible)
        {
            for (int step = 0; step < DrumEngine::maxSteps; ++step)
                stepButtons[(size_t) lane][(size_t) step].setVisible (false);
            continue;
        }

        auto row = juce::Rectangle<int> (0, y, contentWidth, rowHeight);
        laneButtons[(size_t) lane].setBounds (row.removeFromLeft (laneLabelWidth).reduced (0, 2));
        soloButtons[(size_t) lane].setBounds (row.removeFromLeft (soloWidth).reduced (3, 2));
        muteButtons[(size_t) lane].setBounds (row.removeFromLeft (muteWidth).reduced (3, 2));

        for (int step = 0; step < DrumEngine::maxSteps; ++step)
        {
            auto& button = stepButtons[(size_t) lane][(size_t) step];
            const auto showStep = step < lengthSteps;
            button.setVisible (showStep);
            if (showStep)
            {
                button.setBounds (row.removeFromLeft (stepWidth).reduced (0, 2));
                if (step != lengthSteps - 1)
                    row.removeFromLeft (stepGap);
            }
        }

        y += rowHeight + rowGap;
    }
}

std::optional<DrumLane> AutoDrumsAudioProcessorEditor::laneAtEditorPosition (int x, int y) const
{
    if (! sequencerViewport.getBounds().contains (x, y))
        return std::nullopt;

    const auto local = juce::Point<int> (x, y) - sequencerViewport.getPosition();
    const auto contentY = local.y + sequencerViewport.getViewPositionY();

    constexpr int headerHeight = 22;
    constexpr int rowHeight = 30;
    constexpr int rowGap = 5;
    const auto rowStride = rowHeight + rowGap;
    const auto yInRows = contentY - headerHeight;

    if (yInRows < 0)
        return std::nullopt;

    const auto lane = yInRows / rowStride;
    const auto withinRow = yInRows % rowStride;
    if (lane < 0 || lane >= visibleLaneCount || lane >= DrumEngine::laneCount || withinRow >= rowHeight)
        return std::nullopt;

    return (DrumLane) lane;
}

int AutoDrumsAudioProcessorEditor::currentPatternBars() const
{
    return barsFromChoice ((int) audioProcessor.getApvts().getRawParameterValue ("bars")->load());
}
