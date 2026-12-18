// AutoDrums 2.2.0 MIDI IN tests (offline): exported pattern fed back as MIDI = the internal sequencer, sample-accurate
// at any block size, the pattern stays silent while MIDI IN is on, mode off ignores MIDI, state save / reload, the
// MIDI key's click vs drag, and a picture of the editor with MIDI IN on.
//   AutoDrumsMidiInTest [outDir]
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"

static int fails = 0, passes = 0;
static void check (bool ok, const juce::String& what)
{
    (ok ? passes : fails)++;
    std::printf ("  %s  %s\n", ok ? "pass" : "FAIL", what.toRawUTF8());
}

namespace
{
constexpr double sr = 48000.0, bpm = 120.0;   // 6000 samples a step, 25 samples a MIDI tick (960 PPQ): no rounding
constexpr int samplesPerTick = 25;

struct Head : juce::AudioPlayHead
{
    juce::int64 pos = 0;   // the host's sample position (ppq computed from it, like a real host)
    bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (bpm);
        p.setPpqPosition ((double) pos / sr * bpm / 60.0);
        p.setIsPlaying (playing);
        p.setTimeSignature (TimeSignature { 4, 4 });
        return p;
    }
};

struct Note { juce::int64 sample; int note; int vel; };

juce::AudioBuffer<float> run (AutoDrumsAudioProcessor& p, Head& head, juce::int64 total, int block, const std::vector<Note>& notes = {})
{
    juce::AudioBuffer<float> out (2, (int) total), buf;
    size_t next = 0;
    for (juce::int64 at = 0; at < total;)
    {
        const int len = (int) juce::jmin<juce::int64> (block, total - at);
        buf.setSize (2, len, false, false, true);
        juce::MidiBuffer midi;
        while (next < notes.size() && notes[next].sample < at + len)
        {
            const auto& n = notes[next++];
            if (n.sample >= at)
            {
                midi.addEvent (juce::MidiMessage::noteOn (10, n.note, (juce::uint8) n.vel), (int) (n.sample - at));
                midi.addEvent (juce::MidiMessage::noteOff (10, n.note), juce::jmin (len - 1, (int) (n.sample - at) + 40));
            }
        }
        p.processBlock (buf, midi);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, (int) at, buf, c, 0, len);
        at += len;
        if (head.playing) head.pos += len;
    }
    return out;
}

float peak (const juce::AudioBuffer<float>& b, int from = 0, int to = -1)
{
    if (to < 0) to = b.getNumSamples();
    return b.getMagnitude (from, juce::jmax (0, to - from));
}

float residualDb (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    float diff = 0.0f;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < a.getNumSamples(); ++i)
            diff = juce::jmax (diff, std::abs (a.getSample (c, i) - b.getSample (c, i)));
    if (diff == 0.0f) return -999.0f;
    return juce::Decibels::gainToDecibels (diff / juce::jmax (1.0e-9f, peak (a)));
}

void setLicence (AutoDrumsAudioProcessor& p, hz::LicenceInfo::Kind kind)
{
    hz::LicenceInfo li;
    li.kind = kind;
    li.email = kind == hz::LicenceInfo::none ? "" : "you@example.com";
    li.product = "autodrums";
    if (kind == hz::LicenceInfo::trial || kind == hz::LicenceInfo::trialExpired)
        li.expires = (juce::Time::getCurrentTime() + juce::RelativeTime::days (kind == hz::LicenceInfo::trial ? 5 : -2)).toMilliseconds() / 1000;   // (unix seconds)
    p.setLicenceInfo (li);
}
void setUnlocked (AutoDrumsAudioProcessor& p) { setLicence (p, hz::LicenceInfo::pro); }

void prepare (AutoDrumsAudioProcessor& p, Head& head)
{
    p.setPlayHead (&head);
    p.prepareToPlay (sr, 1024);
    setUnlocked (p);
    p.applyCurrentStylePattern();
}

// The pattern's MIDI export, read back as notes on the host's timeline (looped `loops` times).
std::vector<Note> exportedNotes (AutoDrumsAudioProcessor& p, int loops, juce::int64 loopSamples)
{
    auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("AutoDrumsMidiInTest.mid");
    std::vector<Note> notes;
    if (! p.exportMidiPattern (f)) return notes;
    juce::FileInputStream in (f);
    juce::MidiFile mf;
    if (! mf.readFrom (in) || mf.getTimeFormat() != 960) return notes;
    for (int loop = 0; loop < loops; ++loop)
        for (int t = 0; t < mf.getNumTracks(); ++t)
            for (const auto* e : *mf.getTrack (t))
                if (e->message.isNoteOn())
                    notes.push_back ({ (juce::int64) std::llround (e->message.getTimeStamp()) * samplesPerTick + loop * loopSamples,
                                       e->message.getNoteNumber(), e->message.getVelocity() });
    std::stable_sort (notes.begin(), notes.end(), [] (const Note& a, const Note& b) { return a.sample < b.sample; });
    f.deleteFile();
    return notes;
}

void setAllSwing (AutoDrumsAudioProcessor& p, float s)
{
    for (int l = 0; l < DrumEngine::laneCount; ++l) p.setLaneSwing ((DrumLane) l, s);
}

int barsOf (AutoDrumsAudioProcessor& p) { return p.getEngine().getPatternBars(); }

void roundTrip()
{
    std::printf ("\n== exported MIDI fed back in = the internal sequencer ==\n");
    struct Case { float swing; const char* what; bool exact; };
    for (auto c : { Case { 0.0f, "swing 0", true }, Case { 0.5f, "swing 0.50 (lands on a MIDI tick)", true },
                    Case { 0.18f, "swing 0.18 (default, between ticks)", false } })
    {
        Head head;
        AutoDrumsAudioProcessor p;
        prepare (p, head);
        setAllSwing (p, c.swing);
        const auto loopSamples = (juce::int64) barsOf (p) * 16 * 6000;
        const auto total = loopSamples * 2 + 48000;
        auto notes = exportedNotes (p, 3, loopSamples);   // (the pattern plays on into the last second: so does the MIDI)
        check (! notes.empty(), juce::String (c.what) + ": the export has " + juce::String ((int) notes.size() / 3) + " hits a loop");

        head.pos = 0;
        const auto ref = run (p, head, total, 512);
        p.prepareToPlay (sr, 1024);
        p.setMidiInMode (true);
        head.pos = 0;
        const auto viaMidi = run (p, head, total, 512, notes);
        const auto r = residualDb (ref, viaMidi);
        // the only difference left: velocity in the file is a whole number 0-127 (up to 0.4 % of a hit's level)
        std::printf ("        residual %.1f dB of peak (%.3f peak)\n", r, peak (ref));
        if (c.exact)
        {
            check (peak (ref) > 0.05f && r < -45.0f, juce::String (c.what) + ": MIDI IN render = pattern render (residual " + juce::String (r, 1) + " dB: velocity 0-127 rounding only)");
        }
        else
        {
            // Swing between MIDI ticks: the 960 PPQ file can only hold it to the nearest tick (25 samples here), so the
            // exported hits sit up to half a tick off the pattern. Check that, then move each note to the pattern's own
            // sample: the playback is then the pattern's again (the file rounds the swing, not the playback).
            const auto swingSamples = (juce::int64) std::llround (0.45 * c.swing * 6000.0);
            juce::int64 worst = 0;
            auto snapped = notes;
            for (auto& n : snapped)
            {
                const auto k = (juce::int64) std::floor ((double) n.sample / 6000.0 + 0.01);
                const auto want = k * 6000 + ((k & 1) != 0 ? swingSamples : 0);
                worst = juce::jmax (worst, std::abs (n.sample - want));
                n.sample = want;
            }
            check (r < 0.0f && worst <= 13, juce::String (c.what) + ": the file's swung hits are within " + juce::String ((int) worst)
                                              + " samples (" + juce::String (worst / 48.0, 2) + " ms) of the pattern = half a MIDI tick");
            p.prepareToPlay (sr, 1024);
            head.pos = 0;
            const auto viaSnapped = run (p, head, total, 512, snapped);
            const auto r2 = residualDb (ref, viaSnapped);
            check (r2 < -45.0f, juce::String (c.what) + ": the same notes on the pattern's samples = pattern render (residual " + juce::String (r2, 1) + " dB)");
        }
    }
}

void blockSizes()
{
    std::printf ("\n== sample-accurate at any block size ==\n");
    Head head;
    AutoDrumsAudioProcessor p;
    prepare (p, head);
    setAllSwing (p, 0.0f);
    const auto loopSamples = (juce::int64) barsOf (p) * 16 * 6000;
    auto notes = exportedNotes (p, 2, loopSamples);
    const auto total = loopSamples * 2 + 24000;   // (MIDI only here: the tail after the last loop just rings out)
    p.setMidiInMode (true);
    head.pos = 0; p.prepareToPlay (sr, 1);
    const auto oneByOne = run (p, head, total, 1, notes);   // every note on its own block: the timing reference
    for (int block : { 128, 1024, 997, 4096 })
    {
        p.prepareToPlay (sr, block);
        head.pos = 0;
        const auto out = run (p, head, total, block, notes);
        const auto r = residualDb (oneByOne, out);
        check (r < -120.0f, "block " + juce::String (block) + ": identical to sample-by-sample (" + (r < -900.0f ? juce::String ("bit-exact") : juce::String (r, 1) + " dB") + ")");
    }
    // one kick on an odd sample: the sound starts on exactly that sample
    for (int block : { 128, 1024, 997 })
    {
        p.prepareToPlay (sr, block);
        head.pos = 0;
        const juce::int64 at = 12345;
        const auto out = run (p, head, 24000, block, { { at, 36, 127 } });
        int first = -1;
        for (int i = 0; i < out.getNumSamples() && first < 0; ++i)
            if (std::abs (out.getSample (0, i)) > 1.0e-7f) first = i;
        check (first >= at && first <= at + 2 && peak (out, 0, (int) at) == 0.0f,
               "block " + juce::String (block) + ": a kick sent on sample 12345 starts on sample " + juce::String (first) + " (nothing before it)");
    }
}

void modes()
{
    std::printf ("\n== MIDI IN on / off ==\n");
    Head head;
    AutoDrumsAudioProcessor p;
    prepare (p, head);
    check (! p.getMidiInMode(), "a new AutoDrums starts with MIDI IN off (plays the pattern, as before)");
    const juce::int64 bar = 16 * 6000;

    // off: incoming notes are ignored, the pattern plays exactly as with no MIDI
    head.pos = 0;
    const auto plain = run (p, head, bar * 4, 512);
    p.prepareToPlay (sr, 1024);
    head.pos = 0;
    std::vector<Note> notes;
    for (int i = 0; i < 16; ++i) notes.push_back ({ bar * 2 + 1000 + i * 3000, 49, 127 });   // a crash roll
    const auto offWithMidi = run (p, head, bar * 4, 512, notes);
    check (peak (plain) > 0.05f && residualDb (plain, offWithMidi) < -900.0f, "MIDI IN off: notes coming in are ignored (bit-exact to no MIDI)");

    // on, no notes: silent (the pattern doesn't play)
    p.setMidiInMode (true);
    p.prepareToPlay (sr, 1024);
    head.pos = 0;
    const auto onNoNotes = run (p, head, bar * 4, 512);
    check (peak (onNoNotes) == 0.0f, "MIDI IN on with no notes: silent (the pattern stops)");

    // on, notes only in bar 1: bars 3 and 4 stay silent (an empty part of the arrangement is empty)
    p.prepareToPlay (sr, 1024);
    head.pos = 0;
    const auto bar1 = run (p, head, bar * 4, 512, { { 0, 36, 120 }, { 24000, 36, 120 }, { 48000, 38, 100 }, { 72000, 36, 120 } });
    check (peak (bar1, 0, (int) bar) > 0.05f && peak (bar1, (int) bar * 2, (int) bar * 4) == 0.0f,
           "MIDI IN on: bar 1's notes play, bars 3-4 with no notes are silent");

    // notes that aren't a lane are ignored; a muted lane stays muted; GM aliases work
    p.prepareToPlay (sr, 1024);
    head.pos = 0;
    check (peak (run (p, head, 24000, 512, { { 100, 60, 127 }, { 200, 61, 127 }, { 300, 100, 127 } })) == 0.0f, "notes with no lane (60, 61, 100) are ignored");
    p.toggleMuteLane ((int) DrumLane::kick);
    p.prepareToPlay (sr, 1024);
    head.pos = 0;
    check (peak (run (p, head, 24000, 512, { { 100, 36, 127 } })) == 0.0f, "a muted lane stays muted with MIDI IN");
    p.toggleMuteLane ((int) DrumLane::kick);
    p.prepareToPlay (sr, 1024);
    head.pos = 0;
    check (peak (run (p, head, 24000, 512, { { 100, 35, 127 } })) > 0.05f, "GM alias: note 35 plays the kick");
    {   // 8 Dec layout: white keys from C1 in the on-screen order, every lane round-trips, old 2.1 notes still land
        const int white[] = { 36, 38, 40, 41, 43, 45, 47, 48, 50, 52, 53, 55, 57, 59 };
        const auto& order = AutoDrumsAudioProcessor::displayLanes();
        bool ok = order.size() == 14;
        for (size_t i = 0; ok && i < order.size(); ++i)
            ok = DrumEngine::midiNoteForLane (order[i]) == white[i] && DrumEngine::laneForLiveNote (white[i]) == (int) order[i]
                 && DrumEngine::laneForMidiNote (white[i]) == order[i];
        check (ok, "note map: lanes sit on C1 D1 E1 F1 G1 A1 B1 C2 D2 E2 F2 G2 A2 B2 in screen order, export = import");
        check (DrumEngine::laneForLiveNote (70) == (int) DrumLane::shaker && DrumEngine::laneForLiveNote (75) == (int) DrumLane::percussion
               && DrumEngine::laneForLiveNote (42) == (int) DrumLane::closedHat && DrumEngine::laneForLiveNote (79) == (int) DrumLane::extra4,
               "2.1 export notes (shaker 70, perc 75, hat 42, extra 4 79) still play their lanes");
    }
    // velocity: half the velocity, half the level
    p.prepareToPlay (sr, 1024); head.pos = 0;
    const auto loud = peak (run (p, head, 24000, 512, { { 100, 36, 127 } }));
    p.prepareToPlay (sr, 1024); head.pos = 0;
    const auto soft = peak (run (p, head, 24000, 512, { { 100, 36, 64 } }));
    check (std::abs (soft / loud - 64.0f / 127.0f) < 0.01f, "velocity 64 plays at " + juce::String (soft / loud, 3) + " of velocity 127");
    check (std::abs (p.liveHitVelocity ((int) DrumLane::kick) - 64.0f / 127.0f) < 0.001f, "the grid light for that hit fades to 64/127 (shown, not just heard)");
    for (int v : { 1, 30, 100, 127 })
    {   // every velocity you set in the DAW plays at exactly that level
        p.prepareToPlay (sr, 1024); head.pos = 0;
        const auto lvl = peak (run (p, head, 24000, 512, { { 100, 36, v } }));
        check (std::abs (lvl / loud - (float) v / 127.0f) < 0.005f, "velocity " + juce::String (v) + " plays at " + juce::String (lvl / loud, 4) + " (want " + juce::String ((float) v / 127.0f, 4) + ")");
    }
    // the lane's level knob applies
    p.setLaneLevel (DrumLane::kick, -6.0f);
    p.prepareToPlay (sr, 1024); head.pos = 0;
    const auto quieter = peak (run (p, head, 24000, 512, { { 100, 36, 127 } }));
    check (std::abs (quieter / loud - juce::Decibels::decibelsToGain (-6.0f)) < 0.01f, "the lane LEVEL applies (-6 dB = " + juce::String (quieter / loud, 3) + ")");
    p.setLaneLevel (DrumLane::kick, 0.0f);

    // stopped: a note still sounds (play the kit from a keyboard), the grid playhead is off
    head.playing = false;
    p.prepareToPlay (sr, 1024); head.pos = 0;
    check (peak (run (p, head, 24000, 512, { { 100, 36, 127 } })) > 0.05f, "host stopped: a note played on a keyboard still sounds");
    head.playing = true;

    // switching back off mid-play: the pattern comes back on the next step
    p.prepareToPlay (sr, 1024); head.pos = 0;
    run (p, head, bar, 512);
    p.setMidiInMode (false);
    const auto back = run (p, head, bar, 512);
    check (peak (back) > 0.05f, "MIDI IN switched off while playing: the pattern plays again");
}

void state()
{
    std::printf ("\n== saved with the song ==\n");
    Head head;
    AutoDrumsAudioProcessor p;
    prepare (p, head);
    juce::MemoryBlock off;
    p.getStateInformation (off);
    p.setMidiInMode (true);
    juce::MemoryBlock on;
    p.getStateInformation (on);
    AutoDrumsAudioProcessor q;
    q.setStateInformation (on.getData(), (int) on.getSize());
    check (q.getMidiInMode(), "MIDI IN on survives save + reload");
    q.setStateInformation (off.getData(), (int) off.getSize());
    check (! q.getMidiInMode(), "MIDI IN off survives save + reload");
    // a song saved before 2.2 (no midiIn attribute): off
    auto xml = juce::AudioProcessor::getXmlFromBinary (on.getData(), (int) on.getSize());
    xml->removeAttribute ("midiIn");
    juce::MemoryBlock old;
    juce::AudioProcessor::copyXmlToBinary (*xml, old);
    q.setMidiInMode (true);
    q.setStateInformation (old.getData(), (int) old.getSize());
    check (! q.getMidiInMode(), "a song from before 2.2 opens with MIDI IN off");
}

void save (juce::Component& c, const juce::File& f)
{
    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 2.0f);
    f.deleteFile();
    juce::FileOutputStream fo (f);
    juce::PNGImageFormat().writeImageToStream (img, fo);
}

juce::MouseEvent mouse (juce::Component& c, bool dragged)
{
    const auto at = c.getLocalBounds().getCentre().toFloat();
    return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                             &c, &c, juce::Time::getCurrentTime(), at, juce::Time::getCurrentTime(), 1, dragged);
}

void ui (const juce::File& outDir)
{
    std::printf ("\n== the MIDI key ==\n");
    Head head;
    AutoDrumsAudioProcessor p;
    prepare (p, head);
    std::unique_ptr<AutoDrumsAudioProcessorEditor> ed (dynamic_cast<AutoDrumsAudioProcessorEditor*> (p.createEditor()));
    auto& key = ed->midiKeyForTests();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
    check (key.getButtonText() == "MIDI" && ! key.getToggleState(), "MIDI IN off: the key reads MIDI, lamp off");
    save (*ed, outDir.getChildFile ("midi-in-off.png"));

    // a press that moved past the drag threshold is a drag: never toggles
    key.setState (juce::Button::buttonDown);
    key.mouseUp (mouse (key, true));
    check (! p.getMidiInMode(), "dragging the MIDI key out doesn't toggle MIDI IN");
    // a click (no movement): toggles
    key.setState (juce::Button::buttonDown);
    key.mouseUp (mouse (key, false));
    check (p.getMidiInMode(), "clicking the MIDI key turns MIDI IN on");
    ed->tick();
    check (key.getButtonText() == "MIDI IN" && key.getToggleState(), "MIDI IN on: the key reads MIDI IN, lamp lit");

    // hits coming in light the grid: a kick on step 3, clap on 5, closed hat on 7 (2.2 s into the song)
    juce::MessageManager::getInstance()->runDispatchLoopUntil (2800);   // the click's message over the grid has gone
    head.pos = 0;
    run (p, head, 6000 * 9 + 600, 512, { { 6000 * 3, 36, 127 }, { 6000 * 5, 39, 110 }, { 6000 * 7 + 1350, 42, 90 }, { 6000 * 9, 36, 127 } });
    ed->tick();
    auto& g = ed->laneGrid();
    check (g.liveLit ((int) DrumLane::kick, 9) && g.liveLit ((int) DrumLane::clap, 5) && g.liveLit ((int) DrumLane::closedHat, 7),
           "the grid lights each incoming hit on its own step (kick 10, clap 6, swung hat 8)");
    check (p.currentStep() == 9, "the playhead follows the host (step " + juce::String (p.currentStep() + 1) + ")");
    save (*ed, outDir.getChildFile ("midi-in-on.png"));

    // the mode comes back with a loaded song
    juce::MemoryBlock mb;
    p.getStateInformation (mb);
    p.setMidiInMode (false);
    ed->tick();
    check (key.getButtonText() == "MIDI", "MIDI IN off again: the key reads MIDI");
    p.setStateInformation (mb.getData(), (int) mb.getSize());
    ed->tick();
    check (key.getToggleState(), "a song saved with MIDI IN on lights the key when it opens");
    ed = nullptr;
    p.setPlayHead (nullptr);
}

void licences (const juce::File& outDir)
{
    std::printf ("\n== MIDI IN is an upgrade feature ==\n");
    const juce::int64 bar = 16 * 6000;
    const std::vector<Note> kicks { { 100, 36, 127 }, { 24100, 36, 127 } };
    struct L { hz::LicenceInfo::Kind kind; const char* name; bool works; };
    for (auto l : { L { hz::LicenceInfo::none, "free", false }, L { hz::LicenceInfo::trialExpired, "trial expired", false },
                    L { hz::LicenceInfo::trial, "7-day trial", true }, L { hz::LicenceInfo::pro, "Pro", true } })
    {
        Head head;
        AutoDrumsAudioProcessor p;
        prepare (p, head);
        setLicence (p, l.kind);
        // the pattern with no MIDI, for comparison
        head.pos = 0;
        const auto plain = run (p, head, bar * 2, 512);
        // a session saved with MIDI IN on (or the switch flipped by the host): only Pro / trial follow the MIDI
        p.setMidiInMode (true);
        p.prepareToPlay (sr, 1024);
        head.pos = 0;
        const auto withMidi = run (p, head, bar * 2, 512, { { 100, 49, 127 }, { 30000, 49, 127 } });
        if (l.works)
            check (p.midiInActive() && peak (withMidi) > 0.05f && residualDb (plain, withMidi) > -20.0f,
                   juce::String (l.name) + ": MIDI IN on plays the MIDI, not the pattern");
        else
            check (! p.midiInActive() && residualDb (plain, withMidi) < -900.0f,
                   juce::String (l.name) + ": MIDI IN saved on falls back to the pattern, MIDI ignored (bit-exact to no MIDI)");

        // the MIDI key
        p.setMidiInMode (false);
        std::unique_ptr<AutoDrumsAudioProcessorEditor> ed (dynamic_cast<AutoDrumsAudioProcessorEditor*> (p.createEditor()));
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        ed->tick();
        auto& key = ed->midiKeyForTests();
        const bool padlock = (bool) key.getProperties().getWithDefault ("locked", false);
        key.setState (juce::Button::buttonDown);
        key.mouseUp (mouse (key, false));
        ed->tick();
        if (l.works)
        {
            check (! padlock && p.getMidiInMode() && key.getButtonText() == "MIDI IN", juce::String (l.name) + ": no padlock, a click turns MIDI IN on");
        }
        else
        {
            check (padlock && ! p.getMidiInMode() && ! key.getToggleState() && key.getButtonText() == "MIDI",
                   juce::String (l.name) + ": padlock on the MIDI key, a click doesn't turn MIDI IN on");
            bool panel = false;
            for (auto* c : ed->getChildren()) if (dynamic_cast<ProPanel*> (c) != nullptr && c->isVisible()) panel = true;
            check (panel, juce::String (l.name) + ": the click opens the upgrade panel (MIDI IN IS AN UPGRADE FEATURE)");
            if (l.kind == hz::LicenceInfo::none)
            {
                save (*ed, outDir.getChildFile ("midi-in-free-click.png"));
                for (auto* c : ed->getChildren()) if (dynamic_cast<ProPanel*> (c) != nullptr) c->setVisible (false);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                save (*ed, outDir.getChildFile ("midi-in-free.png"));
            }
            // dragging the pattern out as MIDI stays free: the export works
            auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("AutoDrumsMidiInFree.mid");
            check (p.exportMidiPattern (f) && f.getSize() > 100, juce::String (l.name) + ": MIDI drag-out (export) still works");
            f.deleteFile();
        }
        ed = nullptr;
        p.setPlayHead (nullptr);
    }

    // licence lost and back: a Pro session with MIDI IN on, opened free = the pattern; with the licence back = MIDI IN
    Head head;
    AutoDrumsAudioProcessor p;
    prepare (p, head);
    p.setMidiInMode (true);
    juce::MemoryBlock mb;
    p.getStateInformation (mb);
    AutoDrumsAudioProcessor q;
    q.setPlayHead (&head);
    q.prepareToPlay (sr, 1024);
    setLicence (q, hz::LicenceInfo::none);
    q.setStateInformation (mb.getData(), (int) mb.getSize());
    head.pos = 0;
    const auto freeRun = run (q, head, bar, 512);
    check (! q.midiInActive() && peak (freeRun) > 0.05f, "a Pro song with MIDI IN on, opened free: the pattern plays");
    setLicence (q, hz::LicenceInfo::pro);
    q.prepareToPlay (sr, 1024);
    head.pos = 0;
    check (q.midiInActive() && peak (run (q, head, bar, 512)) == 0.0f, "licence back: MIDI IN is on again (silent with no notes)");
    q.setPlayHead (nullptr);
    p.setPlayHead (nullptr);
}
}

// Leading silence (Sam, 8 Dec 2026: "if there is any silence at the start of a sample it also cuts it off... for kicks
// this is a nightmare"): every sample put on a lane starts where its sound starts.
static void silenceTrim()
{
    std::printf ("\n== Silence at the start of a sample is cut ==\n");
    auto kick = [] (int pad, float floorLevel)
    {
        juce::AudioBuffer<float> b (2, pad + 9600);
        juce::Random r (7);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            float v = floorLevel * (r.nextFloat() * 2.0f - 1.0f);   // noise floor / dither before the hit
            if (i >= pad) { const float t = (float) (i - pad) / 48000.0f; v = 0.9f * std::exp (-t * 18.0f) * std::sin (2.0f * juce::MathConstants<float>::pi * (55.0f + 120.0f * std::exp (-t * 40.0f)) * t); }
            b.setSample (0, i, v); b.setSample (1, i, v);
        }
        return b;
    };
    {
        const auto b = kick (2400, 0.0f);   // 50 ms of digital silence
        const int st = DrumEngine::soundStart (b);
        check (st >= 2400 - 48 && st <= 2401, "50 ms of silence before a kick: starts at the hit (" + juce::String (st) + " of 2400)");
    }
    {
        const auto b = kick (4800, 0.00005f);   // 100 ms of -86 dB noise floor
        const int st = DrumEngine::soundStart (b);
        check (st >= 4800 - 48 && st <= 4801, "100 ms of noise floor before a kick: starts at the hit (" + juce::String (st) + ")");
    }
    check (DrumEngine::soundStart (kick (0, 0.0f)) == 0, "a kick that starts on the hit is left alone");
    { juce::AudioBuffer<float> z (2, 1000); z.clear(); check (DrumEngine::soundStart (z) == 0, "a silent file is left alone"); }
    {
        // through the real load path: a WAV with 30 ms of silence first
        auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ad-trim-kick.wav");
        f.deleteFile();
        const auto b = kick (1440, 0.0f);
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), 48000.0, 2, 24, {}, 0));
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
        AutoDrumsAudioProcessor p;
        check (p.loadSample (DrumLane::kick, f), "kick WAV with silence first loads");
        const auto slot = p.getSlotForTest (DrumLane::kick);
        const auto& sb = slot.buf();
        check (sb.getNumSamples() <= b.getNumSamples() - 1440 + 48 && sb.getNumSamples() >= b.getNumSamples() - 1441, "the lane's sample has the 30 ms cut off (" + juce::String (b.getNumSamples() - sb.getNumSamples()) + " samples)");
        check (std::abs (sb.getSample (0, 0)) < 0.01f, "it starts on a zero crossing (no click)");
        f.deleteFile();
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File outDir (argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]) : juce::File::getCurrentWorkingDirectory().getChildFile ("out"));
    outDir.createDirectory();
    auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("AutoDrumsMidiInTest");
    tmp.deleteRecursively();
    setenv ("AUTODRUMS_DATA_DIR", tmp.getFullPathName().toRawUTF8(), 1);

    roundTrip();
    blockSizes();
    modes();
    state();
    ui (outDir);
    licences (outDir);
    silenceTrim();

    unsetenv ("AUTODRUMS_DATA_DIR");
    std::printf ("\n%d passed, %d failed\n", passes, fails);
    return fails == 0 ? 0 : 1;
}
