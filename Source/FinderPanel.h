#pragma once
// DRUM FINDER panel (redesigned 30 Nov): category chips (follow the selected lane) on top; a folder list on the left
// (Favourites, Recent, All folders, each folder you added with its packs, + Add folder); search + the sound list (click or arrow keys = audition; with LIVE on the sound swaps into the lane in time with the beat),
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
    // the folder list: opens with nothing picked (blank); click a folder to see only its sounds, click it again = blank
    void showAll() { selectFolder (allFolders); }
    void clearView() { selectFolder ({}); }
    bool blank() const { return view.isEmpty(); }
    void setViewForTests (const juce::StringArray& v) { if (v.size() == 1) selectFolder (v[0]); else { view = v; rebuild(); } }
    void selectFolder (const juce::String& key);
    // which sounds SHUFFLE KIT / RANDOM SOUNDS may use: the picked folder or pack (nothing / All folders = everything)
    std::function<bool (int)> scope() const;
    juce::String statusText() const;
    bool showTitle = true;   // the editor shows the title on its DRUM FINDER button instead   // "" = nothing, allFolders, favKey, recentKey, or a folder / pack path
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
    void chooseFolder();
    bool tryAddFolder (const juce::File& dir);
    juce::Rectangle<int> chipBounds (int c) const;
    bool inView (const df::Snapshot&, int idx) const;
    // the folder list (left column)
    enum RowKind { rowFav, rowRecent, rowAll, rowFolder, rowPack, rowDisk, rowAdd, rowGap };
    struct FolderRow { RowKind kind; juce::String key, label; bool expandable = false, expanded = false; int count = -1; juce::Rectangle<int> r; };
    std::vector<FolderRow> folderRows;
    void layoutFolderRows();
    void clickFolderRow (int i, const juce::MouseEvent&);
    void folderRowMenu (int i);
    std::vector<std::pair<juce::String, int>> packsIn (const juce::String& root) const;
    juce::StringArray expanded;
    juce::String selected;                          // the picked row's key
    int folderScroll = 0;
    juce::StringArray view;                         // empty = blank; allFolders = everything
    static constexpr const char* allFolders = "@all";
    static constexpr const char* favKey = "@fav";
    static constexpr const char* recentKey = "@recent";
    juce::Rectangle<int> folderArea;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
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

    juce::TextButton similarButton { "SIMILAR" },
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
