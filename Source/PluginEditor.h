#pragma once
#include <bitset>

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "FinderPanel.h"

class HardwareLookAndFeel;
class AutoDrumsAudioProcessorEditor;

// Upgrade panel (family component): what the upgrade adds, the 7-day trial, paste a key, or buy.
class ProPanel : public juce::Component
{
public:
    explicit ProPanel (AutoDrumsAudioProcessor& p);
    void show (const juce::String& reason);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override;
    void licenceChanged() { if (isVisible()) refresh(); }
    std::function<void()> onLicenceChanged;
    void setMessage (const juce::String& text, bool isError);
private:
    void refresh();
    void licenceResult (const juce::String& error, const juce::String& okMessage);
    juce::Rectangle<int> card() const;
    AutoDrumsAudioProcessor& proc;
    juce::String reason, message;
    bool messageIsError = false, busy = false;
    juce::TextEditor emailBox, keyBox;
    juce::ToggleButton subscribe { "Send me tips and offers" };
    juce::TextButton trialButton { "START 7-DAY FREE TRIAL" }, unlockButton { "UNLOCK" },
                     buyButton { "UPGRADE" }, closeButton { "CLOSE" },
                     activateButton { "ACTIVATE THIS COMPUTER" }, moveButton { "MOVE TO ANOTHER COMPUTER" };
};

// Factory presets by style (genre + feel starting points), your own presets, save / import.
class PresetPanel : public juce::Component
{
public:
    explicit PresetPanel (AutoDrumsAudioProcessorEditor& e);
    void show();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
private:
    juce::Rectangle<int> card() const;
    juce::Rectangle<int> styleRow (int i) const;
    juce::Rectangle<int> itemRow (int i) const;
    std::vector<int> items() const;      // preset indices (or user presets when style == -1)
    AutoDrumsAudioProcessorEditor& ed;
    int style = 0, hot = -1;
    juce::TextEditor nameBox;
    juce::TextButton saveButton { "SAVE MY PRESET" }, importButton { "IMPORT" }, closeButton { "CLOSE" };
    std::unique_ptr<juce::FileChooser> chooser;
};

// The style name on an LED screen. Click = the list of styles.
class StyleScreen : public juce::Component, public juce::SettableTooltipClient
{
public:
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override { if (onClick) onClick(); }
    std::function<void()> onClick;
    juce::String name, sub;
    bool locked = false;
};

// Lane names (left, fixed) + the step grid (scrolls sideways past 2 bars). One component paints every lane.
class LaneGrid : public juce::Component, public juce::DragAndDropTarget
{
public:
    explicit LaneGrid (AutoDrumsAudioProcessorEditor& e);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { paintRow = -1; velRow = -1; velStep = -1; repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override;   // on a lane name: rename it
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;   // trackpad: scroll across the bars
    std::function<void (float)> onScroll;
    void laneMenu (int row);
    void renameLane (int row);
    bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.toString().startsWith ("adfile:"); }
    void itemDragEnter (const SourceDetails& d) override { dropRow = rowAt (d.localPosition.y); repaint(); }
    void itemDragMove (const SourceDetails& d) override { if (rowAt (d.localPosition.y) != dropRow) { dropRow = rowAt (d.localPosition.y); repaint(); } }
    void itemDragExit (const SourceDetails&) override { dropRow = -1; repaint(); }
    void itemDropped (const SourceDetails& d) override;

    std::vector<DrumLane> lanes;           // what's shown, top to bottom
    int bars = 1;
    float cellW = 34.0f;
    static constexpr int nameW = 220, headerH = 20;   // (220: room for × at the end of every lane)
    int rowH = 25;                         // bigger in FULL VIEW (for videos)
    int rowAt (int y) const { const int r = (y - headerH) / rowH; return y >= headerH && r >= 0 && r < (int) lanes.size() ? r : -1; }
    int contentWidth() const { return nameW + (int) std::ceil (cellW * bars * DrumEngine::stepsPerBar) + 4; }
    int scrollX = 0;                       // grid scroll (the names stay put)
    int playStep = -1;
    // MIDI IN: the playhead column follows the host, and only the hits coming in light up (on their own step, even
    // where the pattern has no hit), not the pattern's cells under the playhead
    bool midiIn = false;
    std::array<int, DrumEngine::laneCount> liveStep {};
    std::array<juce::uint32, DrumEngine::laneCount> liveUntil {};
    std::array<float, DrumEngine::laneCount> liveVel {};   // incoming velocity 0-1: the light fades with it
    bool liveLit (int lane, int step) const { return midiIn && liveStep[(size_t) lane] == step && juce::Time::getMillisecondCounter() < liveUntil[(size_t) lane]; }

private:
    juce::Rectangle<float> cellRect (int row, int step) const;
    AutoDrumsAudioProcessorEditor& ed;
    int paintRow = -1, dropRow = -1;
    bool paintValue = false;
    int velRow = -1, velStep = -1;          // Alt-drag (or right-drag) on a hit: its velocity
    float velStart = 1.0f;
    std::unique_ptr<juce::TextEditor> nameEditor;
public:
    void toggleLaneLock (DrumLane lane);   // the padlock left of a lane name
    void flash (const juce::String& text);  // a short message over the grid (so a click always shows it did something)
private:
    juce::String flashText;
    juce::uint32 flashUntil = 0;
};

// A key you can click or drag straight into the DAW. A drag starts once the mouse moves past JUCE's drag threshold,
// and a press that moved that far is never a click (2.2.0: so dragging MIDI out never toggles MIDI IN).
class DragKey : public juce::TextButton
{
public:
    using juce::TextButton::TextButton;
    std::function<juce::StringArray()> makeFiles;
    std::function<bool()> allowed;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
private:
    bool dragged = false;
};

class AutoDrumsAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                           public juce::FileDragAndDropTarget,
                                           public juce::DragAndDropContainer,
                                           private juce::Timer
{
public:
    explicit AutoDrumsAudioProcessorEditor (AutoDrumsAudioProcessor&);
    ~AutoDrumsAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;   // the ▾ on FILLS
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

    void selectLane (DrumLane lane);
    DrumLane getSelectedLane() const { return selectedLane; }
    void openPro (const juce::String& reason) { proPanel.show (reason); }
    void openPresets() { presetPanel.show(); }
    void laneChanged();          // a sound or step changed
    void loadIntoLane (DrumLane lane, const juce::File& f);
    AutoDrumsAudioProcessor& proc;
    FinderPanel finder;

    // test / video hooks
    void tick() { timerCallback(); }
    void pressRandomKey (bool down) { randomButton.setState (down ? juce::Button::buttonDown : juce::Button::buttonNormal); randomButton.repaint(); }
    bool bigView = false;
    void setBigView (bool on);
    void layoutGrid();
    void setExtraLanes (int n) { extraShown.reset(); for (int i = 0; i < juce::jlimit (0, 4, n); ++i) extraShown.set ((size_t) i); refreshLanes(); }
    void removeLane (DrumLane lane);
    void resetLanes();   // + LANE → RESET LANES: every built-in lane shows again
    void setFinderHidden (bool hidden);
    int gridWidth() const;   // an extra lane: cleared and hidden (UNDO brings the hits back)
    LaneGrid& laneGrid() { return grid; }
    DragKey& midiKeyForTests() { return midiKey; }
    void syncMidiInKey();   // the MIDI key: lit + "MIDI IN" while MIDI IN is on
    juce::String styleScreenName() const { return styleScreen.name; }
    std::vector<juce::Button*> toolbar() { return { &mutateButton, &undoButton, &redoButton, &historyButton, &clearButton, &fillsButton, &soundsButton, &addLaneButton, &viewButton }; }

private:
    void timerCallback() override;
    juce::TooltipWindow tooltipWindow { this, 500 };   // hover help on every button (there was no tooltip window, so none ever showed)
    int footTip = -1;
    void renderBackground();
    void refreshLanes();
    void updateLocks();
    void syncLaneControls();
    void openLibraryMenu();
    void openStyleMenu();
    void openHistoryMenu();
    friend class PresetPanel;
    void configureKnob (juce::Slider& s);
    juce::File stampFile (const juce::String& what, const juce::String& ext) const;

    std::unique_ptr<HardwareLookAndFeel> laf;
    DrumLane selectedLane = DrumLane::kick;
    std::bitset<4> extraShown;
    juce::TextButton finderButton { "DRUM FINDER" };   // lit = DRUM FINDER open; click to close / open it
    juce::String lastFinderStatus;   // which extra lanes you added (+ LANE); a lane with hits always shows

    juce::TextButton runButton { "RUN" }, prevStyle { "<" }, nextStyle { ">" }, fillsButton { "AUTO" },
                     presetsButton { "PRESETS" }, randomButton { "RANDOM" }, mutateButton { "MUTATE" },
                     undoButton { "UNDO" }, redoButton { "REDO" }, historyButton { "HISTORY" },
                     soundsButton { "RANDOM SOUNDS" }, addLaneButton { "+ LANE" }, clearButton { "CLEAR" }, viewButton { "FULL VIEW" },
                     loadButton { "LOAD FILE" }, licenceButton;
    StyleScreen styleScreen, bpmScreen;   // bpmScreen: your track's tempo (AutoDrums always plays at it)
    std::array<juce::TextButton, 4> barButtons { juce::TextButton ("1"), juce::TextButton ("2"), juce::TextButton ("4"), juce::TextButton ("8") };
    DragKey midiKey { "MIDI" }, audioKey { "AUDIO" }, stemsKey { "STEMS" }, kitKey { "KIT" };
    juce::Slider amountKnob, densityKnob, variationKnob, outputKnob, swingKnob, pitchKnob, levelKnob, attackKnob, lengthKnob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> amountAtt, densityAtt, variationAtt, outputAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> runAtt;
    juce::ScrollBar gridScroll { false };
    LaneGrid grid;
    ProPanel proPanel;
    PresetPanel presetPanel;
    std::unique_ptr<juce::FileChooser> chooser;

    juce::Image background;
    float bgScale = 0.0f;   // the pixel scale the background was drawn at (0 = not known yet: 2x)
    juce::Rectangle<int> waveArea, infoArea;
    int seenLicenceVersion = -1;
    std::array<uint32_t, DrumEngine::laneCount> seenLiveHits {};
    juce::String lastInfo;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AutoDrumsAudioProcessorEditor)
};
