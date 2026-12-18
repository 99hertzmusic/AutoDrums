// AutoDrums 2.2.2: UNDO after loading a sample (dragged in / picked in DRUM FINDER) brings the sound before it back.
//   AutoDrumsUndoSampleTest
#include <JuceHeader.h>
#include "PluginProcessor.h"

static int fails = 0, passes = 0;
static void check (bool ok, const juce::String& what)
{
    (ok ? passes : fails)++;
    std::printf ("  %s  %s\n", ok ? "pass" : "FAIL", what.toRawUTF8());
}

static juce::File writeTone (const juce::File& dir, const juce::String& name, float hz)
{
    auto f = dir.getChildFile (name + ".wav");
    juce::AudioBuffer<float> b (2, 4800);
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const float v = 0.8f * std::exp (-(float) i / 2000.0f) * std::sin (2.0f * juce::MathConstants<float>::pi * hz * (float) i / 48000.0f);
        b.setSample (0, i, v); b.setSample (1, i, v);
    }
    juce::WavAudioFormat wav;
    f.deleteFile();
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), 48000.0, 2, 24, {}, 0));
    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    return f;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("AutoDrumsUndoSampleTest");
    tmp.deleteRecursively(); tmp.createDirectory();
    setenv ("AUTODRUMS_DATA_DIR", tmp.getFullPathName().toRawUTF8(), 1);
    const auto a = writeTone (tmp, "KickA", 60.0f), b = writeTone (tmp, "KickB", 90.0f), c = writeTone (tmp, "KickC", 120.0f),
               s = writeTone (tmp, "SnareA", 300.0f);
    {
        std::printf ("\n== Fresh plugin: load a kick, UNDO ==\n");
        AutoDrumsAudioProcessor p;
        const auto before = p.getSlotForTest (DrumLane::kick).data;
        check (! p.canUndo(), "nothing to undo when it opens");
        check (p.loadSampleUndoable (DrumLane::kick, a), "kick A loads");
        check (p.getSlotForTest (DrumLane::kick).data != before, "the kick changed");
        check (p.canUndo(), "UNDO is on straight after loading a sound");
        check (p.undo(), "UNDO works");
        check (p.getSlotForTest (DrumLane::kick).data == before, "UNDO brings the old kick back");
        check (p.canRedo() && p.redo() && p.getSlotForTest (DrumLane::kick).data != before, "REDO puts kick A back");
    }
    {
        std::printf ("\n== Clicking through kicks is one step ==\n");
        AutoDrumsAudioProcessor p;
        const auto orig = p.getSlotForTest (DrumLane::kick).data;
        p.loadSampleUndoable (DrumLane::kick, a);
        p.loadSampleUndoable (DrumLane::kick, b);
        p.loadSampleUndoable (DrumLane::kick, c);
        const auto nowC = p.getSlotForTest (DrumLane::kick).data;
        check ((int) p.getHistory().size() == 2, "history: Start + one SOUND step (" + juce::String ((int) p.getHistory().size()) + ")");
        check (p.getHistory().back().label == "SOUND " + p.laneTitle (DrumLane::kick) + ": KickC", "the step is named after the last sound (" + p.getHistory().back().label + ")");
        p.undo();
        check (p.getSlotForTest (DrumLane::kick).data == orig, "UNDO goes back to the kick you started with");
        p.redo();
        check (p.getSlotForTest (DrumLane::kick).data == nowC, "REDO brings kick C back");
    }
    {
        std::printf ("\n== Different lanes are separate steps ==\n");
        AutoDrumsAudioProcessor p;
        const auto k0 = p.getSlotForTest (DrumLane::kick).data, s0 = p.getSlotForTest (DrumLane::snare).data;
        p.loadSampleUndoable (DrumLane::kick, a);
        const auto k1 = p.getSlotForTest (DrumLane::kick).data;
        p.loadSampleUndoable (DrumLane::snare, s);
        p.undo();
        check (p.getSlotForTest (DrumLane::snare).data == s0 && p.getSlotForTest (DrumLane::kick).data == k1, "first UNDO: snare back, new kick kept");
        p.undo();
        check (p.getSlotForTest (DrumLane::kick).data == k0, "second UNDO: kick back too");
    }
    {
        std::printf ("\n== A hand edit between two loads is kept as its own step ==\n");
        AutoDrumsAudioProcessor p;
        p.loadSampleUndoable (DrumLane::kick, a);
        const auto kA = p.getSlotForTest (DrumLane::kick).data;
        const bool was = p.getEngine().getStep (DrumLane::kick, 3).active;
        p.getEngine().setStep (DrumLane::kick, 3, ! was, 0.8f);   // a click on the grid
        p.loadSampleUndoable (DrumLane::kick, b);
        p.undo();
        check (p.getSlotForTest (DrumLane::kick).data == kA && p.getEngine().getStep (DrumLane::kick, 3).active != was, "UNDO: kick A back, your hit kept");
    }
    {
        std::printf ("\n== A file that won't load changes nothing ==\n");
        AutoDrumsAudioProcessor p;
        const auto n = p.getHistory().size();
        check (! p.loadSampleUndoable (DrumLane::kick, tmp.getChildFile ("missing.wav")), "missing file refused");
        check (p.getHistory().size() <= n + 1 && ! p.canUndo(), "no undo step for it");
    }
    tmp.deleteRecursively();
    unsetenv ("AUTODRUMS_DATA_DIR");
    std::printf ("\n%d passed, %d failed\n", passes, fails);
    return fails == 0 ? 0 : 1;
}
