#include "FinderPanel.h"
#include "UI/Look.h"
#include <map>

namespace
{
constexpr int chipOrder[] { df::kick, df::snare, df::clap, df::closedHat, df::openHat, df::rim, df::shaker,
                            df::tom, df::perc, df::cymbal, df::fx, df::loop, df::other };
constexpr int numChips = 13;

juce::String thousands (int n)
{
    juce::String s (n), out;
    for (int i = 0; i < s.length(); ++i)
    {
        if (i > 0 && (s.length() - i) % 3 == 0) out << ",";
        out << s[i];
    }
    return out;
}

void setLocked (juce::Button& b, bool locked)
{
    if ((bool) b.getProperties().getWithDefault ("locked", false) != locked)
    {
        b.getProperties().set ("locked", locked);
        b.repaint();
    }
}
}

// Free version: everything below the title sits behind this card, so you can see what DRUM FINDER is.
struct FinderVeil : juce::Component
{
    std::function<void()> onClick;
    juce::TextButton trial { "TRY FREE FOR 7 DAYS" };
    FinderVeil()
    {
        trial.getProperties().set ("lit", true);
        trial.onClick = [this] { if (onClick) onClick(); };
        addAndMakeVisible (trial);
    }
    juce::Rectangle<int> card() const { return getLocalBounds().withSizeKeepingCentre (getWidth() - 36, 236).translated (0, 10); }
    void resized() override { auto c = card(); trial.setBounds (c.getX() + 24, c.getBottom() - 66, c.getWidth() - 48, 48); }
    void mouseUp (const juce::MouseEvent&) override { if (onClick) onClick(); }
    void paint (juce::Graphics& g) override
    {
        g.setColour (Pal::panelBot.withAlpha (0.78f));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
        auto c = card().toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillRoundedRectangle (c.translated (0, 5.0f), 10.0f);
        g.setGradientFill (juce::ColourGradient (Pal::panelTop.brighter (0.05f), 0, c.getY(), Pal::panelBot, 0, c.getBottom(), false));
        g.fillRoundedRectangle (c, 10.0f);
        g.setColour (Pal::accent.withAlpha (0.6f));
        g.drawRoundedRectangle (c.reduced (0.5f), 10.0f, 1.0f);
        auto t = c.reduced (24.0f, 18.0f);
        padlock (g, { t.getX(), t.getY() + 3.0f, 11.0f, 14.0f }, Pal::accent);
        g.setFont (Fonts::silkBold (17.0f, 0.08f));
        g.setColour (Pal::silk);
        g.drawFittedText ("DRUM FINDER IS IN THE UPGRADE", t.withTrimmedLeft (20.0f).removeFromTop (20.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
        g.setFont (Fonts::silkMed (14.0f, 0.02f));
        g.setColour (Pal::silkMid);
        g.drawFittedText ("Point it at your sample folders (Splice too). It sorts every sound into kicks, snares, claps, hats and more, "
                          "so you can click through them while the beat plays. Plus SIMILAR and SHUFFLE KIT.",
                          t.withTrimmedTop (30.0f).withHeight (78.0f).toNearestInt(), juce::Justification::topLeft, 4);
        g.setFont (Fonts::silkSemi (11.5f, 0.16f));
        g.setColour (Pal::silkLo);
        g.drawText ("NO CARD NEEDED", t.withTrimmedTop (110.0f).withHeight (14.0f), juce::Justification::centredLeft);
    }
};

FinderPanel::FinderPanel (AutoDrumsAudioProcessor& p) : proc (p)
{
    auto* v = new FinderVeil();
    v->onClick = [this] { if (onLocked) onLocked ("DRUM FINDER IS IN THE UPGRADE"); };
    veil.reset (v);
    for (auto* b : { &foldersButton, &addButton, &diskButton, &favButton, &recentButton, &similarButton, &shuffleButton,
                     &liveButton, &backButton, &suggest1, &suggest2 })
        addAndMakeVisible (b);
    backButton.setVisible (false);
    addAndMakeVisible (clearButton);
    clearButton.setTooltip ("Clear the folder view (pick folders above to see their sounds)");
    clearButton.onClick = [this] { clearView(); };
    suggest1.setVisible (false);
    suggest2.setVisible (false);

    foldersButton.setTooltip ("Your DRUM FINDER folders: add, remove, rescan");
    foldersButton.onClick = [this] { openFolderMenu(); };
    addButton.setTooltip ("Add a folder of samples (e.g. your Splice folder)");
    addButton.onClick = [this] { chooseFolder(); };
    diskButton.setTooltip ("Find drum sounds in every folder in your home folder (skips system and library folders)");
    diskButton.onClick = [this]
    {
        if (! ad::gate::diskScan (unlocked())) { if (onLocked) onLocked ("SCAN MY DISK IS AN UPGRADE FEATURE"); return; }
        proc.library->setDiskScan (! proc.library->diskScan());
        refresh();
    };
    favButton.setTooltip ("Only your starred sounds");
    favButton.onClick = [this] { filter = filter == df::DrumLibrary::favourites ? df::DrumLibrary::all : df::DrumLibrary::favourites; similarTo.clear(); rebuild(); };
    recentButton.setTooltip ("The sounds you used last");
    recentButton.onClick = [this] { filter = filter == df::DrumLibrary::recentOnly ? df::DrumLibrary::all : df::DrumLibrary::recentOnly; similarTo.clear(); rebuild(); };
    similarButton.setTooltip ("The 20 sounds closest to the selected one (key: S, then arrows; Esc = back; F = star; Space = hear again)");
    similarButton.onClick = [this]
    {
        if (! ad::gate::similar (unlocked())) { if (onLocked) onLocked ("SIMILAR IS AN UPGRADE FEATURE"); return; }
        const int row = list.getSelectedRow();
        juce::String path = row >= 0 && row < (int) rows.size() && snap != nullptr ? snap->entries[(size_t) rows[(size_t) row]].path
                                                                                 : proc.getSamplePath (lane);
        showSimilar (path);
    };
    shuffleButton.setTooltip ("A new kick, snare, clap and hats that suit each other. Lock a lane (the dot by its name) to keep it.");
    shuffleButton.onClick = [this]
    {
        if (! ad::gate::shuffleKit (unlocked())) { if (onLocked) onLocked ("SHUFFLE KIT IS AN UPGRADE FEATURE"); return; }
        juce::Random rng;
        proc.shuffleKit (rng);
        if (onSampleLoaded) onSampleLoaded();
        rebuild();
    };
    liveButton.setTooltip ("LIVE on: clicking a sound swaps it into the lane, in time with the beat. Off: click only previews (double-click or Enter loads).");
    liveButton.onClick = [this] { proc.library->setLive (! proc.library->live()); refresh(); };
    backButton.onClick = [this] { similarTo.clear(); rebuild(); };

    search.setTextToShowWhenEmpty ("Search names and folders", Pal::silkLo);
    search.setColour (juce::TextEditor::backgroundColourId, Pal::screen);
    search.setColour (juce::TextEditor::textColourId, Pal::accent);
    search.setColour (juce::TextEditor::outlineColourId, Pal::lampOff);
    search.setColour (juce::TextEditor::focusedOutlineColourId, Pal::accent);
    search.setColour (juce::CaretComponent::caretColourId, Pal::accent);
    search.setFont (Fonts::led (13.0f, 0.02f));
    search.setIndents (8, 6);
    search.onTextChange = [this] { rebuild(); };
    search.onReturnKey = [this] { list.grabKeyboardFocus(); if (list.getSelectedRow() < 0 && ! rows.empty()) list.selectRow (0); };
    addAndMakeVisible (search);

    list.setRowHeight (24);
    list.setColour (juce::ListBox::backgroundColourId, Pal::screen);
    list.setColour (juce::ListBox::outlineColourId, Pal::lampOff);
    list.setOutlineThickness (1);
    list.setMultipleSelectionEnabled (false);
    list.getViewport()->setScrollBarThickness (8);
    addAndMakeVisible (list);
    list.addKeyListener (this);
    list.setWantsKeyboardFocus (true);

    suggest1.onClick = [this] { if (auto f = juce::File (suggest1.getProperties()["path"].toString()); f.isDirectory()) tryAddFolder (f); };
    suggest2.onClick = [this] { if (auto f = juce::File (suggest2.getProperties()["path"].toString()); f.isDirectory()) tryAddFolder (f); };

    addChildComponent (*veil);
    proc.library->addChangeListener (this);
    rebuild();
    startTimerHz (4);
}

FinderPanel::~FinderPanel()
{
    proc.library->removeChangeListener (this);
}

void FinderPanel::setLane (DrumLane l)
{
    lane = l;
    similarTo.clear();
    cat = AutoDrumsAudioProcessor::laneCategory (l);
    rebuild();
    selectPath (proc.getSamplePath (l));
}

void FinderPanel::setCategory (int c)
{
    cat = c;
    similarTo.clear();
    rebuild();
}

void FinderPanel::showSimilar (const juce::String& path)
{
    similarTo = path;
    rebuild();
    list.grabKeyboardFocus();
}

void FinderPanel::selectPath (const juce::String& path)
{
    if (snap == nullptr) return;
    for (int r = 0; r < (int) rows.size(); ++r)
        if (snap->entries[(size_t) rows[(size_t) r]].path == path)
        {
            const juce::ScopedValueSetter<bool> s (suppressAudition, true);
            list.selectRow (r);
            return;
        }
}

void FinderPanel::selectRow (int row) { list.selectRow (row); }

void FinderPanel::refresh() { rebuild(); }

void FinderPanel::rebuild()
{
    snap = proc.library->snapshot();
    const bool u = unlocked();
    juce::String keepPath;
    if (const int r = list.getSelectedRow(); r >= 0 && r < (int) rows.size() && snap != nullptr)
        if ((size_t) rows[(size_t) r] < snap->entries.size()) keepPath = snap->entries[(size_t) rows[(size_t) r]].path;

    {
        // forget folders you've since removed
        const auto folders = proc.library->folders();
        auto& v = view;
        for (int i = v.size(); --i >= 0;)
        {
            bool keep = v[i] == allFolders || (v[i] == df::DrumLibrary::diskRoot && u && proc.library->diskScan());
            for (auto& f : folders)
                if (v[i] == f || v[i].startsWith (f + juce::File::getSeparatorString())) keep = true;
            if (! keep) v.remove (i);
        }
    }
    rows.clear(); dists.clear();
    counts.fill (0);
    for (int c = 0; c < df::numCats; ++c)
        for (int i : snap->byCat[(size_t) c])
            if (proc.library->allowed (*snap, i, u) && (view.isEmpty() || inView (*snap, i))) ++counts[(size_t) c];

    if (similarTo.isNotEmpty() && ad::gate::similar (u))
    {
        const int idx = snap->find (similarTo);
        if (idx >= 0)
        {
            rows.push_back (idx); dists.push_back (0.0f);
            for (auto& [i, d] : proc.library->similar (*snap, idx, 20, u)) { rows.push_back (i); dists.push_back (d); }
        }
        else if (similarTo == proc.getSamplePath (lane))
        {
            // the lane's sound isn't in your folders (a built-in sound, or a file from elsewhere): analyse it here
            for (auto& [i, d] : proc.library->similarTo (*snap, proc.laneFeatures (lane), AutoDrumsAudioProcessor::laneCategory (lane), 20, u))
            { rows.push_back (i); dists.push_back (d); }
        }
    }
    else
    {
        similarTo.clear();
        rows = proc.library->list (*snap, cat, u, search.getText(), filter);
        if (filter == df::DrumLibrary::all && search.getText().trim().isEmpty() && view.isEmpty()) rows.clear();   // opens blank
        else if (! view.isEmpty()) rows.erase (std::remove_if (rows.begin(), rows.end(), [this] (int i) { return ! inView (*snap, i); }), rows.end());
    }
    list.updateContent();
    {
        const juce::ScopedValueSetter<bool> s (suppressAudition, true);
        list.deselectAllRows();
        if (keepPath.isNotEmpty()) selectPath (keepPath);
        if (similarTo.isNotEmpty() && list.getSelectedRow() < 0) list.selectRow (0);
    }
    list.repaint();

    // keys
    const auto folders = proc.library->folders();
    foldersButton.setButtonText (folders.isEmpty() ? "FOLDERS" : "FOLDERS (" + juce::String (folders.size()) + ")");
    setLocked (diskButton, ! ad::gate::diskScan (u));
    setLocked (similarButton, ! ad::gate::similar (u));
    setLocked (shuffleButton, ! ad::gate::shuffleKit (u));
    setLocked (addButton, folders.size() >= ad::gate::folderLimit (u));
    diskButton.setToggleState (u && proc.library->diskScan(), juce::dontSendNotification);
    liveButton.setToggleState (proc.library->live(), juce::dontSendNotification);
    favButton.setToggleState (filter == df::DrumLibrary::favourites, juce::dontSendNotification);
    recentButton.setToggleState (filter == df::DrumLibrary::recentOnly, juce::dontSendNotification);
    similarButton.setToggleState (similarTo.isNotEmpty(), juce::dontSendNotification);
    if (backButton.isVisible() != similarTo.isNotEmpty()) { backButton.setVisible (similarTo.isNotEmpty()); resized(); }

    veil->setVisible (! ad::gate::drumFinder (u));
    if (veil->isVisible()) veil->toFront (false);

    // first run: offer the folders we can see
    const bool none = folders.isEmpty() && ad::gate::drumFinder (u);
    const auto sug = df::DrumLibrary::suggestedFolders();
    auto setSuggest = [&] (juce::TextButton& b, int i)
    {
        const bool show = none && i < sug.size();
        b.setVisible (show);
        if (! show) return;
        const auto f = sug[i];
        const bool splice = f.getFullPathName().containsIgnoreCase ("splice");
        b.setButtonText (splice ? "USE MY SPLICE FOLDER" : "USE MY " + f.getFileName().toUpperCase() + " FOLDER");
        b.getProperties().set ("path", f.getFullPathName());
        b.setTooltip (f.getFullPathName());
    };
    setSuggest (suggest1, 0);
    setSuggest (suggest2, 1);
    layoutFolderTabs();
    repaint();
}

bool FinderPanel::inView (const df::Snapshot& s, int idx) const
{
    const auto& v = view;
    if (v.isEmpty() || v.contains (allFolders)) return true;
    const auto& e = s.entries[(size_t) idx];
    for (auto& f : v)
    {
        if (f == df::DrumLibrary::diskRoot)
        {
            if (e.root >= 0 && e.root < s.roots.size() && s.roots[e.root] == f) return true;
        }
        else if (e.path.startsWith (f + juce::File::getSeparatorString())) return true;
    }
    return false;
}

void FinderPanel::layoutFolderTabs()
{
    folderTabs.clear();
    const bool u = unlocked();
    const auto& v = view;
    const auto sep = juce::File::getSeparatorString();
    folderTabs.push_back ({ allFolders, "ALL", v.contains (allFolders), false, {} });
    auto folders = proc.library->folders();
    if (folders.size() > ad::gate::folderLimit (u)) folders.removeRange (ad::gate::folderLimit (u), folders.size());
    if (u && proc.library->diskScan()) folders.add (df::DrumLibrary::diskRoot);
    for (auto& f : folders)
    {
        const juce::String label = f == df::DrumLibrary::diskRoot ? juce::String ("MY DISK") : juce::File (f).getFileName().toUpperCase();
        folderTabs.push_back ({ f, label, v.contains (f), false, {} });
        for (auto& x : v)   // a pack you narrowed to, right after its folder
            if (x != f && f != df::DrumLibrary::diskRoot && x.startsWith (f + sep))
                folderTabs.push_back ({ x, juce::File (x).getFileName().toUpperCase(), true, true, {} });
    }

    // widths: fit the text, then squeeze evenly if they don't all fit
    const auto font = Fonts::silkSemi (11.5f, 0.1f);
    const int gap = 4, arrow = 14;
    clearButton.setEnabled (! v.isEmpty());
    std::vector<int> w;
    int total = 0;
    for (auto& t : folderTabs)
    {
        int tw = juce::roundToInt (juce::GlyphArrangement::getStringWidth (font, (t.pack ? "> " : "") + t.label)) + 16 + (t.path != allFolders && ! t.pack ? arrow : 0);
        tw = juce::jlimit (40, 190, tw);
        w.push_back (tw);
        total += tw + gap;
    }
    const int gaps = gap * (int) folderTabs.size(), room = folderArea.getWidth() - gaps;
    const float squeeze = total > folderArea.getWidth() && total - gaps > 0 ? (float) room / (float) (total - gaps) : 1.0f;
    int x = folderArea.getX();
    for (size_t i = 0; i < folderTabs.size(); ++i)
    {
        const int tw = juce::jmax (24, (int) ((float) w[i] * squeeze));
        folderTabs[i].r = { x, folderArea.getY(), tw, folderArea.getHeight() };
        x += tw + gap;
    }
}

void FinderPanel::clickFolderTab (int t, const juce::MouseEvent& e)
{
    auto& tab = folderTabs[(size_t) t];
    auto& v = view;
    const bool real = tab.path != allFolders && ! tab.pack;
    const bool onArrow = real && e.x >= tab.r.getRight() - 16;
    if (real && (onArrow || e.mods.isPopupMenu())) { openPackMenu (t); return; }
    const bool multi = e.mods.isCommandDown() || e.mods.isShiftDown();
    if (tab.path == allFolders) { const bool was = v.contains (allFolders); v.clear(); if (! was) v.add (allFolders); }   // ALL (again = blank)
    else if (tab.pack) v.removeString (tab.path);                                 // a pack tab: click = back out of it
    else if (multi) { v.removeString (allFolders); if (v.contains (tab.path)) v.removeString (tab.path); else v.add (tab.path); }
    else if (v.size() == 1 && v[0] == tab.path) v.clear();                        // click the only one again = blank
    else { v.clear(); v.add (tab.path); }
    similarTo.clear();
    rebuild();
}

void FinderPanel::openPackMenu (int t)
{
    if (snap == nullptr) return;
    const auto root = folderTabs[(size_t) t].path;
    const auto sep = juce::File::getSeparatorString();
    const bool u = unlocked();
    // the folders inside it, skipping single-folder levels (Splice keeps everything under sounds/packs/...)
    juce::StringArray rels;
    for (int i = 0; i < (int) snap->entries.size(); ++i)
        if (snap->entries[(size_t) i].path.startsWith (root + sep) && proc.library->allowed (*snap, i, u))
            rels.add (snap->entries[(size_t) i].path.substring (root.length() + 1));
    juce::String base = root;
    std::map<juce::String, int> kids;
    for (int depth = 0; depth < 6; ++depth)
    {
        kids.clear();
        for (auto& r : rels)
            if (r.contains (sep)) ++kids[r.upToFirstOccurrenceOf (sep, false, false)];
        if (kids.size() != 1) break;
        const auto only = kids.begin()->first;
        base += sep + only;
        juce::StringArray next;
        for (auto& r : rels) if (r.startsWith (only + sep)) next.add (r.fromFirstOccurrenceOf (sep, false, false));
        rels = next;
    }
    juce::PopupMenu m;
    m.addSectionHeader (juce::File (root).getFileName());
    m.addItem (1, "Only this folder", true, view.size() == 1 && view[0] == root);
    m.addItem (2, "Add it to the view (or Cmd-click the tab)", ! view.contains (root));
    juce::StringArray packs;
    if (! kids.empty())
    {
        m.addSeparator();
        m.addSectionHeader ("ONLY ONE FOLDER INSIDE IT");
        int id = 100;
        for (auto& [name, n] : kids)
        {
            packs.add (base + sep + name);
            m.addItem (id++, name + "   (" + juce::String (n) + ")", true, view.contains (packs[packs.size() - 1]));
        }
    }
    juce::Component::SafePointer<FinderPanel> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (folderTabs[(size_t) t].r)),
                     [safe, root, packs] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& v = safe->view;
        if (r == 1) { v.clear(); v.add (root); }
        else if (r == 2) { v.removeString (allFolders); v.addIfNotAlreadyThere (root); }
        else if (r >= 100 && r - 100 < packs.size()) { v.clear(); v.add (packs[r - 100]); }
        safe->similarTo.clear();
        safe->rebuild();
    });
}

juce::String FinderPanel::statusText() const
{
    const auto st = proc.library->status();
    const auto folders = proc.library->folders();
    if (! ad::gate::drumFinder (unlocked())) return "UPGRADE";
    if (st.scanning && st.toAnalyse > 0)
        return "READING " + thousands (st.analysed) + " / " + thousands (st.toAnalyse);
    if (st.scanning)
        return st.found > 0 ? "LOOKING... " + thousands (st.found) + " FILES" : "LOADING...";
    int total = 0;
    for (auto c : counts) total += c;
    if (folders.isEmpty() && ! proc.library->diskScan()) return "NO FOLDERS YET";
    juce::String s = thousands (total) + " SOUNDS";
    return s;
}

void FinderPanel::timerCallback()
{
    const auto s = statusText();
    if (s != lastStatus) { lastStatus = s; repaint (statusArea); }
}

juce::Rectangle<int> FinderPanel::chipBounds (int i) const
{
    const int perRow = 7, gap = 4;
    const int w = (chipArea.getWidth() - gap * (perRow - 1)) / perRow;
    const int row = i / perRow, col = i % perRow;
    return { chipArea.getX() + col * (w + gap), chipArea.getY() + row * 26, w, 22 };
}

void FinderPanel::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (24);
    statusArea = top.removeFromRight (200);
    r.removeFromTop (4);
    auto keys = r.removeFromTop (34);
    foldersButton.setBounds (keys.removeFromLeft (120)); keys.removeFromLeft (6);
    addButton.setBounds (keys.removeFromLeft (124)); keys.removeFromLeft (6);
    diskButton.setBounds (keys);
    r.removeFromTop (8);
    folderArea = r.removeFromTop (24);
    clearButton.setBounds (folderArea.removeFromRight (60));
    folderArea.removeFromRight (6);
    layoutFolderTabs();
    r.removeFromTop (6);
    chipArea = r.removeFromTop (48);
    r.removeFromTop (6);
    auto sr = r.removeFromTop (28);
    recentButton.setBounds (sr.removeFromRight (78).withTrimmedTop (-3).withTrimmedBottom (-3));
    sr.removeFromRight (4);
    favButton.setBounds (sr.removeFromRight (64).withTrimmedTop (-3).withTrimmedBottom (-3));
    sr.removeFromRight (6);
    search.setBounds (sr);
    r.removeFromTop (6);
    auto bottom = r.removeFromBottom (44);
    const int bw = (bottom.getWidth() - 12) / 3;
    similarButton.setBounds (bottom.removeFromLeft (bw)); bottom.removeFromLeft (6);
    shuffleButton.setBounds (bottom.removeFromLeft (bw)); bottom.removeFromLeft (6);
    liveButton.setBounds (bottom);
    r.removeFromBottom (6);
    headerArea = r.removeFromTop (0);
    if (similarTo.isNotEmpty() || backButton.isVisible())
    {
        headerArea = r.removeFromTop (28);
        backButton.setBounds (headerArea.removeFromRight (70).reduced (0, 0));
        r.removeFromTop (2);
    }
    list.setBounds (r);
    veil->setBounds (getLocalBounds().withTrimmedTop (28));
    auto s = r.reduced (40, 0).withSizeKeepingCentre (r.getWidth() - 60, 40).translated (0, 30);
    suggest1.setBounds (s);
    suggest2.setBounds (s.translated (0, 48));
}

void FinderPanel::paint (juce::Graphics& g)
{
    const bool u = unlocked();
    g.setFont (Fonts::silkBold (16.0f, 0.22f));
    g.setColour (Pal::silk);
    g.drawText ("DRUM FINDER", 0, 0, 200, 24, juce::Justification::centredLeft);
    g.setFont (Fonts::led (11.5f, 0.06f));
    glowText (g, lastStatus.isEmpty() ? statusText() : lastStatus, statusArea.toFloat(), juce::Justification::centredRight, Pal::accent);

    for (auto& t : folderTabs)
    {
        auto b = t.r.toFloat();
        g.setColour (t.on ? Pal::accent.withAlpha (0.18f) : juce::Colour (0xff1b1c1f));
        g.fillRoundedRectangle (b, 4.0f);
        g.setColour (t.on ? Pal::accent : juce::Colours::black);
        g.drawRoundedRectangle (b.reduced (0.5f), 4.0f, 1.0f);
        auto tb = b.reduced (5.0f, 0.0f);
        if (t.path != allFolders && ! t.pack)
        {
            auto a = tb.removeFromRight (9.0f);
            juce::Path tri;
            tri.addTriangle (a.getX(), a.getCentreY() - 2.0f, a.getRight(), a.getCentreY() - 2.0f, a.getCentreX(), a.getCentreY() + 3.0f);
            g.setColour (t.on ? Pal::accent : Pal::silkLo);
            g.fillPath (tri);
            tb.removeFromRight (3.0f);
        }
        g.setFont (Fonts::silkSemi (11.5f, 0.1f));
        g.setColour (t.on ? Pal::accent : Pal::silkMid);
        g.drawFittedText ((t.pack ? "> " : "") + t.label, tb.toNearestInt(), juce::Justification::centred, 1, 0.5f);
    }

    for (int i = 0; i < numChips; ++i)
    {
        const int c = chipOrder[i];
        auto b = chipBounds (i).toFloat();
        const bool on = similarTo.isEmpty() && c == cat;
        const auto cc = LaneCol::forCategory (c);
        g.setColour (on ? cc.withAlpha (0.2f) : juce::Colour (0xff1b1c1f));
        g.fillRoundedRectangle (b, 4.0f);
        g.setColour (on ? cc : juce::Colours::black);
        g.drawRoundedRectangle (b.reduced (0.5f), 4.0f, 1.0f);
        if (! on && counts[(size_t) c] > 0) { g.setColour (cc.withAlpha (0.8f)); g.fillRoundedRectangle (b.withHeight (2.0f).reduced (6.0f, 0.0f).translated (0.0f, b.getHeight() - 3.0f), 1.0f); }
        g.setFont (Fonts::silkSemi (11.5f, 0.1f));
        g.setColour (on ? cc : (counts[(size_t) c] > 0 ? Pal::silkMid : Pal::silkLo.withAlpha (0.6f)));
        g.drawText (df::catShort (c), b, juce::Justification::centred);
    }

    if (similarTo.isNotEmpty() && snap != nullptr)
    {
        const int idx = snap->find (similarTo);
        g.setFont (Fonts::silkSemi (13.0f, 0.12f));
        g.setColour (Pal::accent);
        g.drawFittedText ("SIMILAR TO  " + (idx >= 0 ? snap->entries[(size_t) idx].name.toUpperCase() : proc.getLoadedSampleName (lane).toUpperCase()),
                          headerArea.withTrimmedRight (6), juce::Justification::centredLeft, 1, 0.8f);
    }

}

void FinderPanel::paintOverChildren (juce::Graphics& g)
{
    if (veil->isVisible()) return;
    const bool u = unlocked();
    if (rows.empty())
    {
        auto r = list.getBounds().reduced (16).removeFromTop (60);
        g.setFont (Fonts::silkMed (14.0f, 0.03f));
        g.setColour (Pal::silkMid);
        juce::String msg;
        const auto folders = proc.library->folders();
        if (folders.isEmpty() && ! (u && proc.library->diskScan())) msg = "Add a folder of samples to start.";
        else if (proc.library->status().scanning) msg = "Reading your folders...";
        else if (view.isEmpty() && filter == df::DrumLibrary::all) msg = "Click a folder above to see its sounds, or ALL for every folder.";
        else if (filter == df::DrumLibrary::favourites) msg = "No starred sounds here yet. Click the star on a sound.";
        else if (filter == df::DrumLibrary::recentOnly) msg = "Nothing used yet.";
        else if (! view.isEmpty()) msg = juce::String ("No ") + df::catLabel (cat) + " sounds in this folder. Click ALL to see every folder.";
        else msg = juce::String ("No ") + df::catLabel (cat) + " sounds found in your folders.";
        g.drawFittedText (msg, r, juce::Justification::centredTop, 2);
    }
}

void FinderPanel::mouseMove (const juce::MouseEvent& e)
{
    juce::String tip;
    for (auto& t : folderTabs)
        if (t.r.contains (e.getPosition()))
            tip = t.path == allFolders ? juce::String ("Every folder")
                : t.path == df::DrumLibrary::diskRoot ? juce::String ("Your whole disk")
                : t.path + (t.pack ? "\n(click to go back to the whole folder)" : "\nClick: only this folder. Cmd-click: add it. Arrow: pick a pack inside it.");
    if (tip != getTooltip()) setTooltip (tip);
}

void FinderPanel::mouseUp (const juce::MouseEvent& e)
{
    if (veil->isVisible()) return;
    for (int t = 0; t < (int) folderTabs.size(); ++t)
        if (folderTabs[(size_t) t].r.contains (e.getPosition())) { clickFolderTab (t, e); return; }
    for (int i = 0; i < numChips; ++i)
        if (chipBounds (i).contains (e.getPosition())) { filter = df::DrumLibrary::all; setCategory (chipOrder[i]); return; }
}

void FinderPanel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (snap == nullptr || row < 0 || row >= (int) rows.size()) return;
    const auto& e = snap->entries[(size_t) rows[(size_t) row]];
    const bool current = e.path == proc.getSamplePath (lane);
    if (selected) { g.setColour (Pal::accent.withAlpha (0.16f)); g.fillRect (0, 0, w, h); }
    else if (row % 2) { g.setColour (juce::Colours::white.withAlpha (0.025f)); g.fillRect (0, 0, w, h); }
    // star
    const bool fav = proc.library->isFavourite (e.path);
    {
        juce::Path star;
        star.addStar ({ 13.0f, h * 0.5f }, 5, 3.2f, 7.5f, 0.0f);
        if (fav) { g.setColour (Pal::accent); g.fillPath (star); }
        else { g.setColour (Pal::silkLo.withAlpha (0.7f)); g.strokePath (star, juce::PathStrokeType (1.0f)); }
    }
    // how it was sorted: filled dot = name and sound agree, ring = name only, small = sound only
    {
        const float cx = 30.0f, cy = h * 0.5f;
        g.setColour (Pal::silkLo);
        if (e.source == df::fromBoth) g.fillEllipse (cx - 2.5f, cy - 2.5f, 5.0f, 5.0f);
        else if (e.source == df::fromName) g.drawEllipse (cx - 2.5f, cy - 2.5f, 5.0f, 5.0f, 1.0f);
        else g.fillEllipse (cx - 1.2f, cy - 1.2f, 2.4f, 2.4f);
    }
    const int right = similarTo.isNotEmpty() ? 96 : 56;
    g.setFont (Fonts::led (12.5f, 0.02f));
    g.setColour (current ? Pal::accent : (selected ? Pal::silk : Pal::silkMid));
    g.drawFittedText (e.name, juce::Rectangle<int> (40, 0, w - 40 - right, h), juce::Justification::centredLeft, 1, 0.8f);
    g.setFont (Fonts::silkMed (11.0f, 0.02f));
    g.setColour (Pal::silkLo);
    juce::String info = juce::String (juce::roundToInt (e.seconds * 1000.0f)) + " ms";
    if (e.seconds >= 1.0f) info = juce::String (e.seconds, 1) + " s";
    if (similarTo.isNotEmpty()) info = (e.path == similarTo ? juce::String ("PICKED") : juce::String (df::catShort (e.cat))) + "  " + info;
    g.drawText (info, w - right, 0, right - 8, h, juce::Justification::centredRight);
}

void FinderPanel::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (snap == nullptr || row < 0 || row >= (int) rows.size()) return;
    if (e.x < 22)
    {
        proc.library->toggleFavourite (snap->entries[(size_t) rows[(size_t) row]].path);
        list.repaintRow (row);
        return;
    }
    if (e.mods.isPopupMenu()) return;
    if (! suppressAudition) audition (row, false);   // clicking the selected row again replays it
}

void FinderPanel::listBoxItemDoubleClicked (int row, const juce::MouseEvent&) { audition (row, true); }
void FinderPanel::returnKeyPressed (int row) { audition (row, true); }

void FinderPanel::selectedRowsChanged (int row)
{
    if (! suppressAudition && row >= 0) audition (row, false);
}

void FinderPanel::audition (int row, bool forceLoad)
{
    if (snap == nullptr || row < 0 || row >= (int) rows.size() || ! ad::gate::drumFinder (unlocked())) return;
    const auto now = juce::Time::getMillisecondCounter();
    if (! forceLoad && row == lastAudRow && now - lastAudMs < 250) return;   // the same click, seen as select + click
    lastAudRow = row; lastAudMs = now;
    const auto& e = snap->entries[(size_t) rows[(size_t) row]];
    const juce::File f (e.path);
    const bool load = (forceLoad || proc.library->live()) && ! proc.laneLocked (lane);
    if (load && proc.loadSample (lane, f))
    {
        proc.library->addRecent (e.path);
        if (! proc.hostPlaying.load()) proc.previewFile (f);   // stopped: hear it now; playing: it lands on the next hit
        if (onSampleLoaded) onSampleLoaded();
        list.repaint();
    }
    else
        proc.previewFile (f);
    if (proc.laneLocked (lane) && forceLoad && onLocked) onLocked ("RIM, SHAKER AND TOM ARE IN THE UPGRADE");
}

juce::var FinderPanel::getDragSourceDescription (const juce::SparseSet<int>& sel)
{
    if (snap == nullptr || sel.isEmpty()) return {};
    const int row = sel[0];
    if (row < 0 || row >= (int) rows.size()) return {};
    return "adfile:" + snap->entries[(size_t) rows[(size_t) row]].path;
}

bool FinderPanel::tryAddFolder (const juce::File& dir)
{
    if (proc.library->folders().size() >= ad::gate::folderLimit (unlocked()))
    {
        if (onLocked) onLocked ("DRUM FINDER IS IN THE UPGRADE");
        return false;
    }
    const bool ok = proc.library->addFolder (dir);
    rebuild();
    return ok;
}

void FinderPanel::chooseFolder()
{
    if (proc.library->folders().size() >= ad::gate::folderLimit (unlocked()))
    {
        if (onLocked) onLocked ("DRUM FINDER IS IN THE UPGRADE");
        return;
    }
    auto start = df::DrumLibrary::spliceFolder();
    if (! start.isDirectory()) start = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
    chooser = std::make_unique<juce::FileChooser> ("Add a folder of samples to DRUM FINDER", start);
    juce::Component::SafePointer<FinderPanel> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [safe] (const juce::FileChooser& fc)
                          {
                              if (safe != nullptr && fc.getResult().isDirectory()) safe->tryAddFolder (fc.getResult());
                          });
}

void FinderPanel::openFolderMenu()
{
    juce::PopupMenu m;
    const auto folders = proc.library->folders();
    const bool u = unlocked();
    for (int i = 0; i < folders.size(); ++i)
    {
        juce::PopupMenu sub;
        sub.addItem (1000 + i, "Remove from DRUM FINDER");
        sub.addItem (3000 + i, "Show in Finder");
        const bool active = i < ad::gate::folderLimit (u);
        m.addSubMenu (folders[i] + (active ? "" : "   (upgrade to use)"), sub, true, nullptr, active);
    }
    if (! folders.isEmpty()) m.addSeparator();
    m.addItem (1, "Add folder...");
    const auto sug = df::DrumLibrary::suggestedFolders();
    for (int i = 0; i < sug.size(); ++i)
        if (! folders.contains (sug[i].getFullPathName()))
            m.addItem (2000 + i, "Add " + sug[i].getFullPathName());
    m.addSeparator();
    m.addItem (2, juce::String ("Scan my disk") + (ad::gate::diskScan (u) ? "" : "   (upgrade)"), true, u && proc.library->diskScan());
    m.addItem (3, "Rescan now");
    if (proc.library->status().scanning) m.addItem (4, "Stop reading");
    juce::Component::SafePointer<FinderPanel> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&foldersButton), [safe, folders, sug] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& self = *safe;
        if (r == 1) self.chooseFolder();
        else if (r == 2) self.diskButton.triggerClick();
        else if (r == 3) self.proc.library->rescan();
        else if (r == 4) self.proc.library->cancelScan();
        else if (r >= 3000) juce::File (folders[r - 3000]).revealToUser();
        else if (r >= 2000) self.tryAddFolder (sug[r - 2000]);
        else if (r >= 1000) { self.proc.library->removeFolder (folders[r - 1000]); self.rebuild(); }
    });
}

bool FinderPanel::keyPressed (const juce::KeyPress& k, juce::Component*)
{
    const int row = list.getSelectedRow();
    if (k.getTextCharacter() == 's' || k.getTextCharacter() == 'S')
    {
        similarButton.triggerClick();
        return true;
    }
    if ((k.getTextCharacter() == 'f' || k.getTextCharacter() == 'F') && snap != nullptr && row >= 0 && row < (int) rows.size())
    {
        proc.library->toggleFavourite (snap->entries[(size_t) rows[(size_t) row]].path);
        list.repaintRow (row);
        return true;
    }
    if (k == juce::KeyPress::escapeKey && similarTo.isNotEmpty()) { similarTo.clear(); rebuild(); return true; }
    if (k == juce::KeyPress::spaceKey && row >= 0) { lastAudRow = -1; audition (row, false); return true; }
    return false;
}
