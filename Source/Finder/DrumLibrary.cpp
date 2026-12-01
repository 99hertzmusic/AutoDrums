#include "DrumLibrary.h"
#include "../Features.h"
#include <filesystem>
#include <thread>
#include <unordered_set>
#include <algorithm>

namespace df
{
namespace fs = std::filesystem;

int Snapshot::find (const juce::String& path) const
{
    for (int i = 0; i < (int) entries.size(); ++i)
        if (entries[(size_t) i].path == path) return i;
    return -1;
}

// ── Pack folder ──────────────────────────────────────────────────────────────
juce::uint32 packHash (const juce::String& path)
{
    static const juce::StringArray generic { "one", "shot", "shots", "oneshot", "oneshots", "drums", "drum", "samples", "sample",
                                             "hits", "hit", "wav", "wavs", "audio", "sounds", "sound", "kit", "kits", "dry", "wet",
                                             "processed", "raw", "s", "c", "3", "and", "the", "x", "of" };
    auto dir = juce::File (path).getParentDirectory();
    for (int up = 0; up < 4; ++up)
    {
        juce::StringArray t;
        tokenize (dir.getFileName(), t);
        bool allGeneric = ! t.isEmpty();
        for (auto& w : t)
        {
            if (generic.contains (w) || w.containsOnly ("0123456789")) continue;
            if (classifyName ("/" + w + ".wav", 0).cat >= 0) continue;   // a category word (Kicks, Hats, FX...)
            allGeneric = false; break;
        }
        if (! allGeneric || dir.getParentDirectory() == dir) break;
        dir = dir.getParentDirectory();
    }
    return (juce::uint32) dir.getFullPathName().hashCode();
}

// ── Folders ──────────────────────────────────────────────────────────────────
juce::File DrumLibrary::dataDir()
{
    if (auto* env = std::getenv ("AUTODRUMS_DATA_DIR"); env != nullptr && *env != 0)   // tests
        return juce::File (juce::String::fromUTF8 (env));
   #if JUCE_MAC
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
             .getChildFile ("Application Support").getChildFile ("99Hertz").getChildFile ("AutoDrums");
   #else
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("99Hertz").getChildFile ("AutoDrums");
   #endif
}

juce::File DrumLibrary::dir() const { return testDir != juce::File() ? testDir : dataDir(); }

juce::File DrumLibrary::spliceFolder()
{
    // Splice's desktop app keeps its folder in <app data>/com.splice.Splice/users/default/<user>/settings.json
    // as "splice_folder" (default ~/Splice on macOS; ~/Documents/Splice on some Windows installs). Samples live in <folder>/sounds.
    const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
   #if JUCE_MAC
    const auto appData = home.getChildFile ("Library/Application Support/com.splice.Splice/users/default");
   #else
    const auto appData = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("com.splice.Splice/users/default");
   #endif
    juce::File folder;
    for (const auto& user : appData.findChildFiles (juce::File::findDirectories, false))
    {
        auto json = juce::JSON::parse (user.getChildFile ("settings.json"));
        const auto p = json.getProperty ("splice_folder", {}).toString();
        if (p.isNotEmpty() && juce::File::isAbsolutePath (p) && juce::File (p).isDirectory()) { folder = juce::File (p); break; }
    }
    if (folder == juce::File())
        for (auto c : { home.getChildFile ("Splice"), home.getChildFile ("Documents/Splice") })
            if (c.isDirectory()) { folder = c; break; }
    if (folder == juce::File()) return {};
    return folder.getChildFile ("sounds").isDirectory() ? folder.getChildFile ("sounds") : folder;
}

juce::Array<juce::File> DrumLibrary::suggestedFolders()
{
    juce::Array<juce::File> out;
    if (auto s = spliceFolder(); s.isDirectory()) out.add (s);
    auto music = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
    if (music.isDirectory()) out.add (music);
    return out;
}

juce::Array<juce::File> DrumLibrary::diskRoots()
{
    return { juce::File::getSpecialLocation (juce::File::userHomeDirectory) };
}

bool DrumLibrary::skipDirectory (const juce::String& name, bool underHomeTop)
{
    if (name.startsWithChar ('.') || name.startsWithChar ('$')) return true;
    static const juce::StringArray skipNames { "node_modules", "__MACOSX", "Caches", "Cache", "System", "Volumes", "proc",
                                               "Containers", "Group Containers", "site-packages", "build", "DerivedData" };
    if (skipNames.contains (name)) return true;
    if (underHomeTop && (name == "Library" || name == "Applications" || name == "AppData" || name == "Pictures" || name == "Movies"))
        return true;
    static const juce::StringArray bundles { ".app", ".bundle", ".framework", ".component", ".vst3", ".vst", ".aaxplugin", ".plugin",
                                             ".photoslibrary", ".musiclibrary", ".tvlibrary", ".kext", ".xcodeproj", ".xcworkspace",
                                             ".git", ".appex", ".pkg", ".dmg", ".logicx", ".band" };
    const auto ext = juce::File::createFileWithoutCheckingPath (name).getFileExtension().toLowerCase();
    return ext.isNotEmpty() && bundles.contains (ext);
}

juce::StringArray DrumLibrary::folders() const { const juce::ScopedLock sl (lock); return folderList; }

bool DrumLibrary::addFolder (const juce::File& d)
{
    if (! d.isDirectory()) return false;
    {
        const juce::ScopedLock sl (lock);
        for (auto& f : folderList)
            if (d == juce::File (f) || d.isAChildOf (juce::File (f))) return false;
        folderList.add (d.getFullPathName());
    }
    saveSettings();
    rescan();
    return true;
}

void DrumLibrary::removeFolder (const juce::String& path)
{
    { const juce::ScopedLock sl (lock); folderList.removeString (path); }
    saveSettings();
    rescan();
}

void DrumLibrary::setDiskScan (bool on)
{
    if (diskScanOn.exchange (on) == on) return;
    saveSettings();
    rescan();
}

juce::StringArray DrumLibrary::scanRoots() const
{
    auto r = folders();
    if (diskScanOn.load()) r.add (diskRoot);
    return r;
}

// ── Settings ─────────────────────────────────────────────────────────────────
void DrumLibrary::loadSettings()
{
    auto xml = juce::XmlDocument::parse (dir().getChildFile ("settings.xml"));
    const juce::ScopedLock sl (lock);
    folderList.clear(); favs.clear(); recents.clear();
    if (xml == nullptr) return;
    diskScanOn = xml->getBoolAttribute ("diskScan", false);
    liveOn = xml->getBoolAttribute ("live", true);
    for (auto* e : xml->getChildIterator())
    {
        const auto p = e->getStringAttribute ("path");
        if (p.isEmpty()) continue;
        if (e->hasTagName ("folder")) folderList.addIfNotAlreadyThere (p);
        else if (e->hasTagName ("fav")) favs.addIfNotAlreadyThere (p);
        else if (e->hasTagName ("recent")) recents.addIfNotAlreadyThere (p);
    }
}

void DrumLibrary::saveSettings() const
{
    juce::XmlElement xml ("AutoDrumsFinder");
    {
        const juce::ScopedLock sl (lock);
        xml.setAttribute ("diskScan", diskScanOn.load());
        xml.setAttribute ("live", liveOn.load());
        for (auto& p : folderList) xml.createNewChildElement ("folder")->setAttribute ("path", p);
        for (auto& p : favs)       xml.createNewChildElement ("fav")->setAttribute ("path", p);
        for (auto& p : recents)    xml.createNewChildElement ("recent")->setAttribute ("path", p);
    }
    dir().createDirectory();
    xml.writeTo (dir().getChildFile ("settings.xml"));
}

bool DrumLibrary::isFavourite (const juce::String& p) const { const juce::ScopedLock sl (lock); return favs.contains (p); }
void DrumLibrary::toggleFavourite (const juce::String& p)
{
    { const juce::ScopedLock sl (lock); if (favs.contains (p)) favs.removeString (p); else favs.add (p); }
    saveSettings();
    sendChangeMessage();
}
void DrumLibrary::addRecent (const juce::String& p)
{
    {
        const juce::ScopedLock sl (lock);
        recents.removeString (p);
        recents.insert (0, p);
        while (recents.size() > 60) recents.remove (recents.size() - 1);
    }
    saveSettings();
}
juce::StringArray DrumLibrary::recent() const { const juce::ScopedLock sl (lock); return recents; }
void DrumLibrary::setLive (bool on) { liveOn = on; saveSettings(); }

// ── Lifetime ─────────────────────────────────────────────────────────────────
DrumLibrary::DrumLibrary() : juce::Thread ("AutoDrums DRUM FINDER")
{
    juce::MessageManager::callAsync ([] {});   // make sure a message manager exists for change messages
    snap = std::make_shared<Snapshot>();
    loadSettings();   // our own settings file in Application Support only; no sample folder is read here
}

void DrumLibrary::start()
{
    if (! started.load()) rescan();
}

DrumLibrary::~DrumLibrary()
{
    cancel = true;
    signalThreadShouldExit();
    notify();
    stopThread (10000);
    cancelPendingUpdate();
}

void DrumLibrary::setDataDirForTests (const juce::File& d)
{
    cancelScan();
    waitUntilIdle (20000);
    testDir = d;
    d.createDirectory();
    {
        const juce::ScopedLock sl (lock);
        cache.clear(); badFiles.clear(); cacheLoaded = false;
        snap = std::make_shared<Snapshot>();
    }
    loadSettings();
}

void DrumLibrary::rescan()
{
    again = true;
    cancel = scanning.load();   // a scan in progress stops and starts over with the new folders
    if (! started.exchange (true)) startThread (juce::Thread::Priority::low);
    notify();
}

void DrumLibrary::cancelScan() { again = false; cancel = true; }

bool DrumLibrary::waitUntilIdle (int timeoutMs) const
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
    while (juce::Time::getMillisecondCounter() < end)
    {
        if (! scanning.load() && ! again.load()) return true;
        juce::Thread::sleep (5);
    }
    return false;
}

DrumLibrary::Status DrumLibrary::status() const
{
    Status s;
    s.scanning = scanning.load() || again.load();
    s.loaded = loaded.load();
    s.found = found.load(); s.analysed = analysed.load(); s.toAnalyse = toAnalyse.load(); s.sounds = sounds.load();
    s.lastScanSeconds = lastSeconds.load();
    return s;
}

std::shared_ptr<const Snapshot> DrumLibrary::snapshot() const { const juce::ScopedLock sl (lock); return snap; }

void DrumLibrary::run()
{
    while (! threadShouldExit())
    {
        if (! again.exchange (false)) { wait (-1); continue; }
        scanning = true;
        cancel = false;
        scan();
        scanning = false;
        triggerAsyncUpdate();
    }
}

// ── Cache ────────────────────────────────────────────────────────────────────
static constexpr int cacheVersion = 2;

void DrumLibrary::loadCacheLocked()
{
    cacheLoaded = true;
    juce::FileInputStream in (dir().getChildFile ("index.bin"));
    if (! in.openedOk()) return;
    char magic[4] {};
    if (in.read (magic, 4) != 4 || juce::String (magic, 4) != "ADFI") return;
    if (in.readInt() != cacheVersion || in.readInt() != numFeat) return;
    const int n = in.readInt();
    cache.reserve ((size_t) juce::jmax (0, n));
    for (int i = 0; i < n && ! in.isExhausted(); ++i)
    {
        Entry e;
        e.path = in.readString();
        e.size = in.readInt64(); e.mtime = in.readInt64();
        e.seconds = in.readFloat();
        const bool bad = in.readBool();
        e.feat.valid = in.readBool();
        for (auto& v : e.feat.v) v = in.readFloat();
        if (bad) badFiles[e.path.toStdString()] = { e.size, e.mtime };
        else cache[e.path.toStdString()] = std::move (e);
    }
}

void DrumLibrary::saveCache (const std::vector<Entry>& all, const std::vector<std::pair<juce::String, std::pair<juce::int64, juce::int64>>>& bad)
{
    dir().createDirectory();
    juce::TemporaryFile tmp (dir().getChildFile ("index.bin"));
    {
        juce::FileOutputStream out (tmp.getFile());
        if (! out.openedOk()) return;
        out.write ("ADFI", 4);
        out.writeInt (cacheVersion); out.writeInt (numFeat);
        out.writeInt ((int) (all.size() + bad.size()));
        for (auto& e : all)
        {
            out.writeString (e.path); out.writeInt64 (e.size); out.writeInt64 (e.mtime); out.writeFloat (e.seconds);
            out.writeBool (false); out.writeBool (e.feat.valid);
            for (auto v : e.feat.v) out.writeFloat (v);
        }
        for (auto& [p, sm] : bad)
        {
            out.writeString (p); out.writeInt64 (sm.first); out.writeInt64 (sm.second); out.writeFloat (0.0f);
            out.writeBool (true); out.writeBool (false);
            for (int i = 0; i < numFeat; ++i) out.writeFloat (0.0f);
        }
        out.flush();
        if (out.getStatus().failed()) return;
    }
    tmp.overwriteTargetFileWithTemporary();
}

void DrumLibrary::publish (std::vector<Entry> entries, const juce::StringArray& roots)
{
    auto s = std::make_shared<Snapshot>();
    s->roots = roots;
    s->entries = std::move (entries);
    for (int i = 0; i < (int) s->entries.size(); ++i)
        s->byCat[(size_t) juce::jlimit (0, numCats - 1, s->entries[(size_t) i].cat)].push_back (i);
    for (auto& v : s->byCat)
        std::sort (v.begin(), v.end(), [&] (int a, int b)
        {
            const auto& x = s->entries[(size_t) a]; const auto& y = s->entries[(size_t) b];
            const int c = x.name.compareNatural (y.name);
            return c != 0 ? c < 0 : x.path < y.path;
        });
    sounds = (int) s->entries.size();
    { const juce::ScopedLock sl (lock); snap = s; }
    triggerAsyncUpdate();
}

// ── Scan ─────────────────────────────────────────────────────────────────────
namespace
{
struct FileRec { juce::String path; juce::int64 size, mtime; int root; };

bool audioExt (const fs::path& p)
{
    auto e = p.extension().string();
    std::transform (e.begin(), e.end(), e.begin(), [] (unsigned char c) { return (char) std::tolower (c); });
    return e == ".wav" || e == ".aif" || e == ".aiff" || e == ".flac";
}

juce::String toJuce (const fs::path& p)
{
   #if JUCE_WINDOWS
    return juce::String (p.wstring().c_str());
   #else
    return juce::String::fromUTF8 (p.string().c_str());
   #endif
}
}

void DrumLibrary::scan()
{
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    if (! cacheLoaded) loadCacheLocked();
    const auto roots = scanRoots();
    found = 0; analysed = 0; toAnalyse = 0;

    auto stop = [this] { return cancel.load() || threadShouldExit(); };

    // 1. Walk every root (pruning system / library / bundle folders)
    std::vector<FileRec> files;
    std::unordered_set<std::string> seen;
    for (int r = 0; r < roots.size() && ! stop(); ++r)
    {
        juce::Array<juce::File> starts;
        const bool disk = roots[r] == diskRoot;
        if (disk) starts = diskRoots(); else starts.add (juce::File (roots[r]));
        for (auto& start : starts)
        {
            std::error_code ec;
           #if JUCE_WINDOWS
            fs::path base (start.getFullPathName().toWideCharPointer());
           #else
            fs::path base (start.getFullPathName().toStdString());
           #endif
            fs::recursive_directory_iterator it (base, fs::directory_options::skip_permission_denied, ec), end;
            while (! ec && it != end)
            {
                if (stop()) break;
                const auto& de = *it;
                std::error_code e2;
                const auto name = toJuce (de.path().filename());
                if (de.is_directory (e2))
                {
                    if (de.is_symlink (e2) || skipDirectory (name, disk && it.depth() == 0)) it.disable_recursion_pending();
                }
                else if (de.is_regular_file (e2) && ! name.startsWithChar ('.') && audioExt (de.path()))
                {
                    auto p = toJuce (de.path());
                    if (seen.insert (p.toStdString()).second)
                    {
                        const auto sz = (juce::int64) de.file_size (e2);
                        const auto mt = (juce::int64) de.last_write_time (e2).time_since_epoch().count();
                        files.push_back ({ std::move (p), sz, mt, r });
                        if ((++found & 255) == 0 && stop()) break;
                    }
                }
                it.increment (ec);
                if (ec) { ec.clear(); }   // unreadable entry: carry on
            }
        }
    }
    if (stop()) { lastSeconds = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0; return; }

    // 2. Reuse cached entries (re-classified: cheap), queue the rest
    std::vector<Entry> ready;
    std::vector<size_t> todo;
    ready.reserve (files.size());
    std::vector<std::pair<juce::String, std::pair<juce::int64, juce::int64>>> bad;
    for (size_t i = 0; i < files.size(); ++i)
    {
        const auto& f = files[i];
        const auto key = f.path.toStdString();
        auto it = cache.find (key);
        if (it != cache.end() && it->second.size == f.size && it->second.mtime == f.mtime)
        {
            Entry e = it->second;
            const auto res = classify (e.path, e.feat, e.seconds);
            e.cat = res.cat; e.audioCat = res.audioCat; e.source = res.source;
            e.root = f.root;
            e.name = juce::File (e.path).getFileNameWithoutExtension();
            e.pack = packHash (e.path);
            ready.push_back (std::move (e));
            continue;
        }
        auto b = badFiles.find (key);
        if (b != badFiles.end() && b->second.first == f.size && b->second.second == f.mtime) { bad.push_back ({ f.path, b->second }); continue; }
        todo.push_back (i);
    }
    toAnalyse = (int) todo.size();
    publish (ready, roots);

    // 3. Analyse new / changed files on worker threads
    std::vector<Entry> results (todo.size());
    std::vector<char> state (todo.size(), 0);   // 0 waiting, 1 ok, 2 unreadable
    std::atomic<size_t> next { 0 };
    const int nw = workers > 0 ? workers : juce::jlimit (1, 8, (int) std::thread::hardware_concurrency() - 2);
    std::vector<std::thread> pool;
    for (int w = 0; w < nw && ! todo.empty(); ++w)
        pool.emplace_back ([&]
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            for (;;)
            {
                if (stop()) return;
                const size_t k = next.fetch_add (1);
                if (k >= todo.size()) return;
                const auto& f = files[todo[k]];
                Entry e;
                e.path = f.path; e.size = f.size; e.mtime = f.mtime; e.root = f.root;
                double secs = 0.0;
                const bool ok = analyseFile (fm, juce::File (f.path), e.feat, secs, maxOneShotSeconds);
                e.seconds = (float) secs;
                if (ok)
                {
                    const auto res = classify (e.path, e.feat, secs);
                    e.cat = res.cat; e.audioCat = res.audioCat; e.source = res.source;
                    e.name = juce::File (e.path).getFileNameWithoutExtension();
                    e.pack = packHash (e.path);
                    results[k] = std::move (e);
                }
                std::atomic_thread_fence (std::memory_order_release);
                state[k] = ok ? 1 : 2;
                ++analysed;
            }
        });

    auto lastPublish = juce::Time::getMillisecondCounterHiRes();
    while (analysed.load() < (int) todo.size() && ! stop())
    {
        juce::Thread::sleep (50);
        if (juce::Time::getMillisecondCounterHiRes() - lastPublish > 1500.0)
        {
            std::atomic_thread_fence (std::memory_order_acquire);
            auto part = ready;
            for (size_t k = 0; k < todo.size(); ++k) if (state[k] == 1) part.push_back (results[k]);
            publish (std::move (part), roots);
            lastPublish = juce::Time::getMillisecondCounterHiRes();
        }
    }
    for (auto& t : pool) t.join();
    std::atomic_thread_fence (std::memory_order_acquire);

    // 4. Final list + cache (an interrupted scan keeps what it finished)
    for (size_t k = 0; k < todo.size(); ++k)
    {
        if (state[k] == 1)
        {
            cache[results[k].path.toStdString()] = results[k];
            ready.push_back (std::move (results[k]));
        }
        else if (state[k] == 2)
        {
            const auto& f = files[todo[k]];
            badFiles[f.path.toStdString()] = { f.size, f.mtime };
            bad.push_back ({ f.path, { f.size, f.mtime } });
        }
    }
    // files that no longer exist (or folders removed) drop out of the cache too, unless the walk was cut short
    if (! stop())
    {
        std::unordered_map<std::string, Entry> keep;
        keep.reserve (ready.size());
        for (auto& e : ready) keep[e.path.toStdString()] = e;
        cache.swap (keep);
    }
    saveCache (ready, bad);
    publish (std::move (ready), roots);
    loaded = true;
    lastSeconds = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
}

// ── Queries ──────────────────────────────────────────────────────────────────
bool DrumLibrary::allowed (const Snapshot& s, int idx, bool unlocked) const
{
    if (idx < 0 || idx >= (int) s.entries.size()) return false;
    if (s.entries[(size_t) idx].cat == loop) return false;          // one-shots only (Sam, 1 Dec): loops never show, play or get picked
    if (! ad::gate::drumFinder (unlocked)) return false;          // Features.h: DRUM FINDER is in the upgrade
    if (unlocked) return true;
    const int r = s.entries[(size_t) idx].root;                    // (if DRUM FINDER is ever made free again:)
    if (r < 0 || r >= s.roots.size() || s.roots[r] == diskRoot) return false;
    const auto f = folders();
    return f.indexOf (s.roots[r]) >= 0 && f.indexOf (s.roots[r]) < ad::gate::folderLimit (false);
}

std::vector<int> DrumLibrary::list (const Snapshot& s, int cat, bool unlocked, const juce::String& search, Filter filter) const
{
    std::vector<int> out;
    juce::StringArray terms;
    terms.addTokens (search.trim(), " ", "\"");
    terms.removeEmptyStrings();
    auto match = [&] (int i)
    {
        if (! allowed (s, i, unlocked)) return false;
        const auto& e = s.entries[(size_t) i];
        for (auto& t : terms) if (! e.path.containsIgnoreCase (t)) return false;
        return true;
    };
    if (filter == recentOnly)
    {
        for (auto& p : recent())
        {
            const int i = s.find (p);
            if (i >= 0 && (cat < 0 || s.entries[(size_t) i].cat == cat) && match (i)) out.push_back (i);
        }
        return out;
    }
    juce::StringArray favCopy;
    if (filter == favourites) { const juce::ScopedLock sl (lock); favCopy = favs; }
    auto consider = [&] (int i)
    {
        if (filter == favourites && ! favCopy.contains (s.entries[(size_t) i].path)) return;
        if (match (i)) out.push_back (i);
    };
    if (cat >= 0 && cat < numCats) for (int i : s.byCat[(size_t) cat]) consider (i);
    else for (auto& v : s.byCat) for (int i : v) consider (i);
    return out;
}

std::vector<std::pair<int, float>> DrumLibrary::similar (const Snapshot& s, int idx, int n, bool unlocked) const
{
    if (idx < 0 || idx >= (int) s.entries.size() || ! s.entries[(size_t) idx].feat.valid) return {};
    const auto& me = s.entries[(size_t) idx];
    return similarTo (s, me.feat, me.cat, n, unlocked, idx, me.size, me.name);
}

std::vector<std::pair<int, float>> DrumLibrary::similarTo (const Snapshot& s, const Features& f, int cat, int n, bool unlocked,
                                                           int excludeIdx, juce::int64 excludeSize, const juce::String& excludeName) const
{
    std::vector<std::pair<int, float>> out;
    if (! f.valid) return out;
    auto collect = [&] (bool sameCat)
    {
        for (int i = 0; i < (int) s.entries.size(); ++i)
        {
            const auto& e = s.entries[(size_t) i];
            if (i == excludeIdx || ! e.feat.valid || e.cat == loop || (e.cat == cat) != sameCat || ! allowed (s, i, unlocked)) continue;
            if (e.size == excludeSize && e.name == excludeName) continue;   // the same file in another folder
            out.push_back ({ i, distance (f, e.feat) + (sameCat ? 0.0f : 1.5f) });
        }
    };
    collect (true);
    if ((int) out.size() < n) collect (false);
    const int k = juce::jmin (n, (int) out.size());
    std::partial_sort (out.begin(), out.begin() + k, out.end(), [] (auto& a, auto& b) { return a.second < b.second; });
    out.resize ((size_t) k);
    return out;
}

// SHUFFLE KIT "character" features (namespace scope: MSVC won't use a lambda-captured local constexpr as a template argument)
static constexpr int ch[] = { fCentroid, fFlatness, fDecay, fHigh, fMfcc0 };
static constexpr int nch = 5;

std::vector<int> DrumLibrary::shuffleKit (const Snapshot& s, const std::vector<KitLane>& lanes, bool unlocked, juce::Random& rng,
                                         const std::function<bool (int)>& scope) const
{
    // A kit "suits" when its sounds have the same character relative to their own kind: a bright, short, noisy kick
    // goes with a bright, short, noisy snare. Character = brightness, noisiness, decay, top end and the first timbre
    // band, each as a z-score inside its own category. Sounds from the same pack as a sound already in the kit count
    // as closer still. Each lane then picks at random from its few closest matches, so every press gives a new kit.
    std::vector<int> result (lanes.size(), -1);
    std::array<std::array<float, nch>, numCats> mu {}, sd {};
    std::array<bool, numCats> haveStats {};
    auto stats = [&] (int c)
    {
        if (haveStats[(size_t) c]) return;
        haveStats[(size_t) c] = true;
        double m[nch] {}, v[nch] {}; int cnt = 0;
        for (int i : s.byCat[(size_t) c]) { auto& f = s.entries[(size_t) i].feat; if (! f.valid) continue; ++cnt; for (int k = 0; k < nch; ++k) m[k] += f.v[(size_t) ch[k]]; }
        for (int k = 0; k < nch; ++k) m[k] /= juce::jmax (1, cnt);
        for (int i : s.byCat[(size_t) c]) { auto& f = s.entries[(size_t) i].feat; if (! f.valid) continue; for (int k = 0; k < nch; ++k) { const double d = f.v[(size_t) ch[k]] - m[k]; v[k] += d * d; } }
        for (int k = 0; k < nch; ++k) { mu[(size_t) c][(size_t) k] = (float) m[k]; sd[(size_t) c][(size_t) k] = (float) juce::jmax (1.0e-3, std::sqrt ((double) v[k] / (double) juce::jmax (1, cnt))); }
    };
    auto character = [&] (int i)
    {
        const auto& e = s.entries[(size_t) i];
        stats (e.cat);
        std::array<float, nch> z {};
        for (int k = 0; k < nch; ++k) z[(size_t) k] = (e.feat.v[(size_t) ch[k]] - mu[(size_t) e.cat][(size_t) k]) / sd[(size_t) e.cat][(size_t) k];
        return z;
    };
    std::vector<int> anchors;
    for (size_t l = 0; l < lanes.size(); ++l)
        if (lanes[l].keep && lanes[l].current >= 0 && lanes[l].current < (int) s.entries.size() && s.entries[(size_t) lanes[l].current].feat.valid)
            anchors.push_back (lanes[l].current);

    for (size_t l = 0; l < lanes.size(); ++l)
    {
        if (lanes[l].keep) { result[l] = lanes[l].current; continue; }
        std::vector<std::pair<float, int>> cand;
        for (int i : s.byCat[(size_t) juce::jlimit (0, numCats - 1, lanes[l].cat)])
            if (s.entries[(size_t) i].feat.valid && allowed (s, i, unlocked) && i != lanes[l].current && (! scope || scope (i))) cand.push_back ({ 0.0f, i });
        if (cand.empty()) continue;
        if (anchors.empty())
        {
            const int pick = cand[(size_t) rng.nextInt ((int) cand.size())].second;
            result[l] = pick; anchors.push_back (pick); continue;
        }
        std::vector<std::array<float, nch>> az;
        for (int a : anchors) az.push_back (character (a));
        for (auto& [score, i] : cand)
        {
            const auto z = character (i);
            float d = 0.0f;
            for (auto& a : az) for (int k = 0; k < nch; ++k) { const float x = z[(size_t) k] - a[(size_t) k]; d += x * x; }
            d /= (float) az.size();
            for (int a : anchors) if (s.entries[(size_t) a].pack == s.entries[(size_t) i].pack) { d -= 1.5f; break; }
            score = d;
        }
        const int k = juce::jlimit (1, 12, juce::jmax (3, (int) cand.size() / 20));
        std::partial_sort (cand.begin(), cand.begin() + juce::jmin (k, (int) cand.size()), cand.end());
        // weighted toward the closest: index = k * u^2
        const float u = rng.nextFloat();
        const int pick = cand[(size_t) juce::jmin ((int) cand.size() - 1, (int) (u * u * (float) juce::jmin (k, (int) cand.size())))].second;
        result[l] = pick;
        anchors.push_back (pick);
    }
    return result;
}
} // namespace df
