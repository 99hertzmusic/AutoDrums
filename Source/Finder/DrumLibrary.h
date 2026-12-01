#pragma once
// DRUM FINDER library: the folders you add, a background indexer, the on-disk cache, favourites / recent,
// and the SIMILAR + SHUFFLE KIT searches. One library per process (juce::SharedResourcePointer), shared by every
// AutoDrums instance. Nothing here ever runs on the audio thread.
//
// Indexing is incremental: a file is only decoded when it's new or its size / date changed; everything else comes
// from the cache (~/Library/Application Support/99Hertz/AutoDrums/index.bin, %APPDATA%\99Hertz\AutoDrums on Windows).
// Stored features are re-classified on load, so a better classifier never needs a re-scan. A scan can be cancelled
// at any time; what's done so far is kept.
#include "DrumAnalysis.h"
#include <juce_events/juce_events.h>
#include <atomic>
#include <memory>
#include <unordered_map>

namespace df
{
struct Entry
{
    juce::String path, name;
    juce::int64 size = 0, mtime = 0;
    float seconds = 0.0f;
    int cat = other, audioCat = other, source = fromSound;
    int root = -1;                 // index into Snapshot::roots
    juce::uint32 pack = 0;         // hash of the pack folder (the first folder above the category folders)
    Features feat;
};

struct Snapshot
{
    std::vector<Entry> entries;
    std::array<std::vector<int>, numCats> byCat;   // sorted by name
    juce::StringArray roots;                       // the folder each entry came from (Entry::root)
    int find (const juce::String& path) const;
};

class DrumLibrary : public juce::ChangeBroadcaster, private juce::Thread, private juce::AsyncUpdater
{
public:
    DrumLibrary();
    ~DrumLibrary() override;

    // ── Folders ─────────────────────────────────────────────────────────────
    static constexpr const char* diskRoot = "@disk";   // SCAN MY DISK
    juce::StringArray folders() const;                 // in the order added (the free version uses the first)
    bool diskScan() const { return diskScanOn.load(); }
    bool addFolder (const juce::File& dir);            // false if it's already there (or inside one)
    void removeFolder (const juce::String& path);
    void setDiskScan (bool on);
    static juce::Array<juce::File> suggestedFolders(); // the Splice sounds folder (if Splice is installed), ~/Music
    static juce::File spliceFolder();                  // from Splice's own settings ("splice_folder"), else ~/Splice
    static juce::File dataDir();
    static juce::Array<juce::File> diskRoots();        // what SCAN MY DISK walks (your home folder)
    static bool skipDirectory (const juce::String& name, bool underHomeTop);

    // ── Indexing ────────────────────────────────────────────────────────────
    void rescan();
    // Starts DRUM FINDER (thread + first read of your folders). Nothing touches your sample folders until this
    // is called: from the plugin window opening or a DRUM FINDER action, never while a host only validates the
    // plugin (Logic's hidden AU check hung on folder access, 29 Nov 2026). Safe to call any number of times.
    void start();
    void cancelScan();
    struct Status
    {
        bool scanning = false, loaded = false;
        int found = 0, analysed = 0, toAnalyse = 0, sounds = 0;
        double lastScanSeconds = 0.0;
    };
    Status status() const;
    std::shared_ptr<const Snapshot> snapshot() const;

    // ── Queries (message thread) ────────────────────────────────────────────
    // unlocked = licence. Free version: only the first folder, no disk scan (Features.h).
    bool allowed (const Snapshot&, int idx, bool unlocked) const;
    enum Filter { all = 0, favourites, recentOnly };
    std::vector<int> list (const Snapshot&, int cat, bool unlocked, const juce::String& search, Filter) const;
    std::vector<std::pair<int, float>> similar (const Snapshot&, int idx, int n, bool unlocked) const;
    // the same search for a sound that isn't in the library (e.g. a built-in sound on a lane)
    std::vector<std::pair<int, float>> similarTo (const Snapshot&, const Features& f, int cat, int n, bool unlocked,
                                                  int excludeIdx = -1, juce::int64 excludeSize = -1, const juce::String& excludeName = {}) const;
    struct KitLane { int cat = kick; int current = -1; bool keep = false; };
    // scope: only sounds it allows (the DRUM FINDER folder you picked); empty = all your folders
    std::vector<int> shuffleKit (const Snapshot&, const std::vector<KitLane>&, bool unlocked, juce::Random&,
                                 const std::function<bool (int)>& scope = {}) const;

    // ── Favourites, recent, LIVE ────────────────────────────────────────────
    bool isFavourite (const juce::String& path) const;
    void toggleFavourite (const juce::String& path);
    void addRecent (const juce::String& path);
    juce::StringArray recent() const;
    bool live() const { return liveOn.load(); }
    void setLive (bool on);

    // ── Tests ───────────────────────────────────────────────────────────────
    void setDataDirForTests (const juce::File& dir);   // call before anything else
    bool waitUntilIdle (int timeoutMs) const;
    int workers = 0;                                   // analysis threads (0 = auto)

private:
    void run() override;
    void handleAsyncUpdate() override { sendChangeMessage(); }
    void scan();
    void loadCacheLocked();
    void saveCache (const std::vector<Entry>& all, const std::vector<std::pair<juce::String, std::pair<juce::int64, juce::int64>>>& bad);
    void publish (std::vector<Entry> entries, const juce::StringArray& roots);
    void loadSettings();
    void saveSettings() const;
    juce::StringArray scanRoots() const;
    juce::File dir() const;

    mutable juce::CriticalSection lock;            // settings + snapshot pointer
    juce::StringArray folderList, favs, recents;
    std::atomic<bool> diskScanOn { false }, liveOn { true };
    std::shared_ptr<const Snapshot> snap;
    std::unordered_map<std::string, Entry> cache;   // scan thread only
    std::unordered_map<std::string, std::pair<juce::int64, juce::int64>> badFiles;
    bool cacheLoaded = false;
    juce::File testDir;

    std::atomic<bool> scanning { false }, loaded { false }, cancel { false }, again { false }, started { false };
    std::atomic<int> found { 0 }, analysed { 0 }, toAnalyse { 0 }, sounds { 0 };
    std::atomic<double> lastSeconds { 0.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DrumLibrary)
};

juce::uint32 packHash (const juce::String& path);
} // namespace df
