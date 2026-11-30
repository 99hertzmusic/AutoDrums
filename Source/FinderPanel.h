#pragma once
// DRUM FINDER panel: folders, category chips (follow the selected lane), search, favourites / recent,
// the sound list (click or arrow keys = audition; with LIVE on the sound swaps into the lane in time with the beat),
// SIMILAR and SHUFFLE KIT.
#include "PluginProcessor.h"

class FinderPanel : public juce::Component,
                    public juce::SettableTooltipClient,
                    public juce::ListBoxModel,
                    private juce::ChangeListener,
                    private juce::KeyListener,
                    private juce::Timer
{
public:
    explicit FinderPanel (AutoDrumsAudioProcessor&);
    ~FinderPanel() override;

    void setLane (DrumLane lane);
    void setCategory (int cat);
    void refresh();                       // licence change etc.
    void showSimilar (const juce::String& path);
    void selectPath (const juce::String& path);   // tests / snapshots
    int numRows() const { return (int) rows.size(); }
    void selectRow (int row);
    // the folder view: opens blank; click folder tabs (or ALL) to see sounds, CLEAR = blank again
    void showAll() { view = juce::StringArray { allFolders }; rebuild(); }
    void clearView() { view.clear(); rebuild(); }
    bool blank() const { return view.isEmpty(); }
    void setViewForTests (const juce::StringArray& v) { view = v; rebuild(); }
    void similarTo_clearForTests() { similarTo.clear(); }

    std::function<void (const juce::String& reason)> onLocked;
    std::function<void()> onSampleLoaded;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;   // the empty-list message sits on top of the list
    void mouseMove (const juce::MouseEvent&) override;
    void resized() override;

    // ListBoxModel
    int getNumRows() override { return (int) rows.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void selectedRowsChanged (int lastRowSelected) override;
    void returnKeyPressed (int lastRowSelected) override;
    juce::var getDragSourceDescription (const juce::SparseSet<int>& rows) override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { rebuild(); }
    void timerCallback() override;
    bool keyPressed (const juce::KeyPress&, juce::Component*) override;   // S = SIMILAR, F = star, Esc = back
    void rebuild();
    void audition (int row, bool forceLoad);
    void openFolderMenu();
    void chooseFolder();
    bool tryAddFolder (const juce::File& dir);
    juce::String statusText() const;
    juce::Rectangle<int> chipBounds (int c) const;
    // the folder bar: ALL + one tab per folder you added (+ any pack you narrowed to)
    bool inView (const df::Snapshot&, int idx) const;
    void layoutFolderTabs();
    void clickFolderTab (int tab, const juce::MouseEvent&);
    void openPackMenu (int tab);
    struct FolderTab { juce::String path, label; bool on = false, pack = false; juce::Rectangle<int> r; };
    std::vector<FolderTab> folderTabs;
    juce::StringArray view;                         // empty = blank; allFolders = everything
    static constexpr const char* allFolders = "@all";
    juce::TextButton clearButton { "CLEAR" };
    juce::Rectangle<int> folderArea;
    void mouseUp (const juce::MouseEvent&) override;
    bool unlocked() const { return proc.unlocked.load(); }

    AutoDrumsAudioProcessor& proc;
    DrumLane lane = DrumLane::kick;
    int cat = df::kick;
    df::DrumLibrary::Filter filter = df::DrumLibrary::all;
    juce::String similarTo;
    std::shared_ptr<const df::Snapshot> snap;
    std::vector<int> rows;
    std::vector<float> dists;
    std::array<int, df::numCats> counts {};
    bool suppressAudition = false;
    int lastAudRow = -1;
    juce::uint32 lastAudMs = 0;

    juce::TextButton foldersButton { "FOLDERS" }, addButton { "ADD FOLDER" }, diskButton { "SCAN DISK" },
                     favButton { "FAVS" }, recentButton { "RECENT" }, similarButton { "SIMILAR" },
                     shuffleButton { "SHUFFLE KIT" }, liveButton { "LIVE" }, backButton { "BACK" },
                     suggest1, suggest2;
    juce::TextEditor search;
    juce::ListBox list { "sounds", this };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> chipArea, statusArea, headerArea;
    juce::String lastStatus;
    std::unique_ptr<juce::Component> veil;   // the free version: DRUM FINDER shown, with an UPGRADE / try-7-days card

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FinderPanel)
};
