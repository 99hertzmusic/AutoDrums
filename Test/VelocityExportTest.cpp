// AutoDrums 2.2.3: the dragged-out MIDI has exactly the velocities the grid shows (no hidden changes).
//   AutoDrumsVelocityExportTest
#include <JuceHeader.h>
#include "PluginProcessor.h"

static int fails = 0, passes = 0;
static void check (bool ok, const juce::String& what)
{
    (ok ? passes : fails)++;
    std::printf ("  %s  %s\n", ok ? "pass" : "FAIL", what.toRawUTF8());
}

// every note-on in the file, in time order: (step, velocity 0-127)
static std::vector<std::pair<int, int>> readHits (const juce::File& f)
{
    juce::FileInputStream in (f); juce::MidiFile mf; mf.readFrom (in);
    std::vector<std::pair<int, int>> out;
    auto* t = mf.getTrack (0);
    for (auto* e : *t)
        if (e->message.isNoteOn()) out.push_back ({ (int) std::round (e->message.getTimeStamp() / 240.0), (int) e->message.getVelocity() });
    return out;
}

static void clearAll (AutoDrumsAudioProcessor& p)
{
    auto& e = p.getEngine();
    for (int l = 0; l < DrumEngine::laneCount; ++l)
        for (int s = 0; s < DrumEngine::maxSteps; ++s)
            if (e.getStep ((DrumLane) l, s).active) e.toggleStep ((DrumLane) l, s);
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("AutoDrumsVelocityExportTest");
    tmp.deleteRecursively(); tmp.createDirectory();
    setenv ("AUTODRUMS_DATA_DIR", tmp.getFullPathName().toRawUTF8(), 1);
    const auto mid = tmp.getChildFile ("out.mid");

    {
        std::printf ("\n== Click four kicks, drag out the MIDI ==\n");
        AutoDrumsAudioProcessor p; clearAll (p);
        for (int s : { 0, 4, 8, 12 }) p.getEngine().toggleStep (DrumLane::kick, s);
        bool gridFull = true;
        for (int s : { 0, 4, 8, 12 }) gridFull = gridFull && p.getEngine().getStep (DrumLane::kick, s).velocity >= 0.999f;
        check (gridFull, "grid: all 4 kicks full");
        check (p.exportMidiPattern (mid), "export ok");
        const auto h = readHits (mid);
        bool all127 = h.size() == 4;
        juce::String vs; for (auto& x : h) { all127 = all127 && x.second == 127; vs << x.second << " "; }
        check (all127, "MIDI: 4 kicks, all 127 (got " + vs.trim() + ")");
    }
    {
        std::printf ("\n== A hit set by hand to half ==\n");
        AutoDrumsAudioProcessor p; clearAll (p);
        p.getEngine().toggleStep (DrumLane::kick, 0); p.getEngine().toggleStep (DrumLane::kick, 4);
        p.getEngine().setStepVelocity (DrumLane::kick, 4, 0.5f);
        p.exportMidiPattern (mid);
        const auto h = readHits (mid);
        check (h.size() == 2 && h[0].second == 127 && h[1].second == 64, "MIDI: 127 then 64");
    }
    {
        std::printf ("\n== Fresh plugin and 20 RANDOM rolls: every MIDI velocity = the grid ==\n");
        AutoDrumsAudioProcessor p;
        bool same = true; int hits = 0, bad = 0;
        for (int roll = 0; roll <= 20; ++roll)
        {
            if (roll > 0) p.randomizeMovementPattern();
            p.exportMidiPattern (mid);
            // grid velocities per step, all lanes (each lane has its own note; compare as a sorted multiset per step)
            std::map<int, std::vector<int>> grid, file;
            auto& e = p.getEngine();
            const int len = e.getPatternBars() * DrumEngine::stepsPerBar;
            for (int l = 0; l < DrumEngine::laneCount; ++l)
                for (int s = 0; s < len; ++s)
                {
                    const auto st = e.getStep ((DrumLane) l, s);
                    if (st.active) grid[s].push_back (juce::jlimit (1, 127, (int) std::round (st.velocity * 127.0f)));
                }
            for (auto& x : readHits (mid)) file[(int) x.first].push_back (x.second);
            for (auto* m : { &grid, &file }) for (auto& kv : *m) std::sort (kv.second.begin(), kv.second.end());
            for (auto& kv : grid) hits += (int) kv.second.size();
            if (grid != file) { same = false; ++bad; }
        }
        check (same, "all 21 patterns match (" + juce::String (hits) + " hits, " + juce::String (bad) + " patterns differ)");
    }

    std::printf ("\n%d passed, %d failed\n", passes, fails);
    tmp.deleteRecursively();
    return fails == 0 ? 0 : 1;
}
