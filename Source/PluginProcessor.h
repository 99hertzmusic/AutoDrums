#pragma once

#include <JuceHeader.h>
#include "DrumEngine.h"
#include "Features.h"
#include "Licence/Licence.h"
#include "Finder/DrumLibrary.h"
#include "Styles.h"

// AutoDrums 2.0: host-synced house / speed garage drum generator + sampler, with DRUM FINDER.
// The free / upgrade split lives in Features.h (ad::gate); the upgrade lanes are silenced in processBlock too.
class AutoDrumsAudioProcessor final : public juce::AudioProcessor, private juce::Timer
{
public:
    AutoDrumsAudioProcessor();
    ~AutoDrumsAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "AutoDrums"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ── Licence ─────────────────────────────────────────────────────────────
    hz::Licence licence { ad::licenceId };
    hz::LicenceInfo licenceInfo;                 // message thread
    std::atomic<bool> unlocked { false };        // audio thread reads this
    std::atomic<int> licenceVersion { 0 };
    void setLicenceInfo (const hz::LicenceInfo& i) { licenceInfo = i; unlocked.store (i.unlocked()); ++licenceVersion; }
    std::unique_ptr<hz::LicenceWatcher> licenceWatcher;

    // ── DRUM FINDER (one library per process) ──────────────────────────────
    juce::SharedResourcePointer<df::DrumLibrary> library;
    bool finderHidden = false;   // DRUM FINDER collapsed (the grid takes the room); saved with the song

    // ── Lanes ───────────────────────────────────────────────────────────────
    static const std::vector<DrumLane>& displayLanes();     // the on-screen order
    static juce::String laneName (DrumLane lane);
    // the name on screen: yours if you renamed the lane (double-click its name), else the default. Saved with the song.
    juce::String laneTitle (DrumLane lane) const { auto n = customLaneNames[(size_t) lane]; return n.isNotEmpty() ? n : laneName (lane); }
    void setLaneTitle (DrumLane lane, const juce::String& n) { customLaneNames[(size_t) lane] = n.trim().substring (0, 24); }
    std::array<juce::String, DrumEngine::laneCount> customLaneNames;
    static int laneCategory (DrumLane lane);                 // the DRUM FINDER category a lane browses
    bool laneLocked (DrumLane lane) const { return isUpgradeLane (lane) && ! ad::gate::newLanes (unlocked.load()); }

    juce::AudioProcessorValueTreeState& getApvts() { return apvts; }
    DrumEngine& getEngine() { return engine; }
    juce::CriticalSection& getEngineLock() { return engineLock; }

    juce::String getLoadedSampleName (DrumLane lane) const { const juce::ScopedLock l (engineLock); return engine.getSampleName (lane); }
    juce::String getLoadedSampleKey (DrumLane lane) const  { const juce::ScopedLock l (engineLock); return engine.getSampleKey (lane); }
    juce::String getSamplePath (DrumLane lane) const       { const juce::ScopedLock l (engineLock); return engine.getSamplePath (lane); }
    DrumEngine::SampleSlot getSlotForTest (DrumLane lane) const { const juce::ScopedLock l (engineLock); return engine.getSlot (lane); }
    std::vector<float> getWaveformPeaks (DrumLane lane, int bins) const    { const juce::ScopedLock l (engineLock); return engine.getWaveformPeaks (lane, bins); }
    std::vector<float> getRawWaveformPeaks (DrumLane lane, int bins) const { const juce::ScopedLock l (engineLock); return engine.getRawWaveformPeaks (lane, bins); }

    // Decodes off the engine lock, then swaps the sound in (live, while the pattern plays).
    bool loadSample (DrumLane lane, const juce::File& file);
    // A sound you picked (dragged in or clicked in DRUM FINDER): UNDO brings the sound before it back.
    // Clicking through several sounds on the same lane in a row is one UNDO step (back to where you started).
    bool loadSampleUndoable (DrumLane lane, const juce::File& file);
    // One-shot audition of a file, heard right away (transport running or not).
    bool previewFile (const juce::File& file, float gainDb = -3.0f);
    void stopPreview();

    bool importTemplatePackage (const juce::File& file);
    bool exportTemplatePackage (const juce::File& file);
    bool exportMidiPattern (const juce::File& file);
    bool exportAudioLoop (const juce::File& file);
    bool exportAudioStem (DrumLane lane, const juce::File& file);
    juce::StringArray exportAudioStems (const juce::File& directory);
    juce::StringArray exportKit (const juce::File& directory);   // KIT: each lane's one-shot + the loop (upgrade)

    SequencerStep getStep (DrumLane lane, int step) const { const juce::ScopedLock l (engineLock); return engine.getStep (lane, step); }
    // The name on the style screen: empty = the style's own name; "Custom" once you edit by hand; your preset's name.
    juce::String patternName;
    void markCustom() { if (patternName.isEmpty()) patternName = "Custom"; }
    void setStep (DrumLane lane, int step, bool on)
    {
        markCustom();
        const juce::ScopedLock l (engineLock);
        if (engine.getStep (lane, step).active != on) engine.toggleStep (lane, step);
    }
    void toggleStep (DrumLane lane, int step) { const juce::ScopedLock l (engineLock); engine.toggleStep (lane, step); }
    void setStepVelocity (DrumLane lane, int step, float v) { markCustom(); const juce::ScopedLock l (engineLock); engine.setStepVelocity (lane, step, v); }
    // ── Patterns: styles, RANDOM, MUTATE, the per-lane dice, HISTORY ───────
    void randomizeMovementPattern();               // RANDOM: a new roll of the style (locked lanes kept)
    // FILLS: new fill bars (newFill = a different fill each press), the rest of your pattern kept
    void applyFills (int oldFills, bool newFill);
    void clearLane (DrumLane lane);
    void clearPattern();   // CLEAR: every hit off (locked lanes stay); nothing locked = back to NO PRESET
    void resizePattern (int oldBars);             // BARS changed: your pattern kept (more bars = it repeats), never re-rolled               // every hit off (UNDO-able)
    // Fills on top of whatever pattern is there: un-fill the old fill bars (copy the bar before), then add the
    // generator's fill moves (what its fill bar adds over its own plain bar, same seed). Engine lock held.
    void addFillsLocked (int oldFills, int newFills, uint32_t seed);
    void writeClassicHouseLocked();
    std::vector<std::pair<int, SequencerStep>> oneBarFillUndo;   // 1-bar loop: what the last FILLS press replaced (the next press puts it back first)               // the Classic 4x4 groove, bar for bar (Sam's reference, 30 Nov)
    void applyCurrentStylePattern();               // the style's base pattern (same every time)
    void mutatePattern();                          // MUTATE: a few small edits
    void rollLane (DrumLane lane);                 // the lane's dice
    bool setStyleIndex (int style);                // false = needs the upgrade
    int currentStyleIndex() const;
    styles::Params patternParams() const;
    int randomSounds (juce::Random& rng, const std::function<bool (int)>& scope = {});   // scope: the DRUM FINDER folder you picked
    df::Features laneFeatures (DrumLane lane) const;   // the lane's sound, analysed like a DRUM FINDER sound          // RANDOM SOUNDS (upgrade): any matching sound per lane

    struct PatternSnap
    {
        juce::String label;
        int bars = 3, style = 0;
        std::vector<SequencerStep> steps;          // laneCount * maxSteps
        std::vector<DrumEngine::SampleSlot> kit;   // each lane's sound (shared audio), so UNDO brings a kit back
        juce::String name;                          // patternName at the time
    };
    // Before a change (RANDOM, SHUFFLE KIT, ...): saves what you have now if it isn't already the latest history
    // entry (hand-made edits, sounds picked in DRUM FINDER), so UNDO goes back to exactly that.
    void checkpoint();
    bool matchesLatest() const;                    // nothing changed since the current history entry
    PatternSnap capturePattern (const juce::String& label) const;
    void restorePattern (const PatternSnap&);
    void pushHistory (const juce::String& label);
    bool undo();
    bool redo();
    bool canUndo() const { return historyPos > 0; }
    bool canRedo() const { return historyPos + 1 < (int) history.size(); }
    const std::vector<PatternSnap>& getHistory() const { return history; }
    int getHistoryPos() const { return historyPos; }
    void restoreHistory (int i);
    void saveFavourite();                          // keep the current pattern (saved for every session)
    std::vector<PatternSnap> loadFavourites() const;
    static constexpr int historyMax = 20;

    // ── Presets ─────────────────────────────────────────────────────────────
    bool presetAllowed (int i) const;
    bool applyPreset (int i);                      // false = needs the upgrade
    int lastPreset = -1;
    static juce::File userPresetDir();
    juce::Array<juce::File> userPresets() const;
    bool saveUserPreset (const juce::String& name);
    bool loadUserPreset (const juce::File& f);
    void setPatternBarsFromChoice (int choiceIndex);
    int currentBars() const;
    GrooveStyle currentStyle() const;

    void toggleSoloLane (int lane);
    bool isLaneSoloed (int lane) const { return lane >= 0 && lane < DrumEngine::laneCount && soloMask.test ((size_t) lane); }
    bool hasSoloedLanes() const { return soloMask.any(); }
    juce::String getSoloLabel() const;
    void toggleMuteLane (int lane);
    bool isLaneMuted (int lane) const { return lane >= 0 && lane < DrumEngine::laneCount && muteMask.test ((size_t) lane); }
    // SHUFFLE KIT lane locks (kept with the session)
    void toggleKeepLane (int lane) { if (lane >= 0 && lane < DrumEngine::laneCount) keepMask.flip ((size_t) lane); }
    bool isLaneKept (int lane) const { return lane >= 0 && lane < DrumEngine::laneCount && keepMask.test ((size_t) lane); }
    // the × on a built-in lane hides it (+ LANE brings it back); kept with the session
    void setLaneHidden (int lane, bool h) { if (lane >= 0 && lane < DrumEngine::laneCount) hiddenMask.set ((size_t) lane, h); }
    bool isLaneHidden (int lane) const { return lane >= 0 && lane < DrumEngine::laneCount && hiddenMask.test ((size_t) lane); }
    // Picks a matching kick / snare / clap / closed + open hat from DRUM FINDER (upgrade). Returns lanes changed.
    int shuffleKit (juce::Random& rng, const std::function<bool (int)>& scope = {});

    void setLanePitch (DrumLane lane, float v)   { const juce::ScopedLock l (engineLock); engine.setLanePitchSemitones (lane, v); }
    void setLaneLevel (DrumLane lane, float v)   { const juce::ScopedLock l (engineLock); engine.setLaneLevelDb (lane, v); }
    void setLaneSwing (DrumLane lane, float v)   { const juce::ScopedLock l (engineLock); engine.setLaneSwing (lane, v); }
    void setLaneAttack (DrumLane lane, float v)  { const juce::ScopedLock l (engineLock); engine.setLaneAttackMs (lane, v); }
    void setLaneDecay (DrumLane lane, float v)   { const juce::ScopedLock l (engineLock); engine.setLaneDecayMs (lane, v); }
    void setLaneRelease (DrumLane lane, float v) { const juce::ScopedLock l (engineLock); engine.setLaneReleaseMs (lane, v); }
    float getLanePitch (DrumLane lane) const  { const juce::ScopedLock l (engineLock); return engine.getLanePitchSemitones (lane); }
    float getLaneLevel (DrumLane lane) const  { const juce::ScopedLock l (engineLock); return engine.getLaneLevelDb (lane); }
    float getLaneSwing (DrumLane lane) const  { const juce::ScopedLock l (engineLock); return engine.getLaneSwing (lane); }
    float getLaneAttack (DrumLane lane) const { const juce::ScopedLock l (engineLock); return engine.getLaneAttackMs (lane); }
    float getLaneDecay (DrumLane lane) const  { const juce::ScopedLock l (engineLock); return engine.getLaneDecayMs (lane); }

    std::atomic<bool> hostPlaying { false };
    // 2.2.0 MIDI IN (click the MIDI key): plays the notes on the track with the kit instead of the pattern. Off by
    // default (sessions from before 2.2 play the pattern as they did); saved with the song. Upgrade only: without a
    // licence / trial the switch is kept (it comes back with the licence) but the pattern plays and MIDI is ignored.
    std::atomic<bool> midiInMode { false };
    void setMidiInMode (bool on) { midiInMode.store (on); }
    bool getMidiInMode() const { return midiInMode.load(); }
    bool midiInActive() const { return midiInMode.load() && ad::gate::midiIn (unlocked.load()); }
    int liveHitStep (int lane) const { return engine.getLiveHitStep (lane); }
    uint32_t liveHitCount (int lane) const { return engine.getLiveHitCount (lane); }
    float liveHitVelocity (int lane) const { return engine.getLiveHitVelocity (lane); }
    int currentStep() const { return engine.getCurrentStep(); }
    double getLastBpm() const { return lastKnownBpm.load(); }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    void timerCallback() override;   // frees swapped-out sample data once no voice uses it
    void retire (std::shared_ptr<const juce::AudioBuffer<float>> old);

    juce::AudioProcessorValueTreeState apvts;
    DrumEngine engine;
    mutable juce::CriticalSection engineLock;
    juce::AudioFormatManager formats;
    uint32_t randomSeed = 1;
    uint32_t patternSeed = 1;   // the seed of the last whole-pattern roll (FILLS re-rolls only the fill bars with it)
    std::bitset<DrumEngine::laneCount> soloMask, muteMask, keepMask, hiddenMask;
    std::atomic<double> lastKnownBpm { 130.0 };

    // audition voice (under engineLock)
    std::shared_ptr<const juce::AudioBuffer<float>> previewData;
    double previewPos = 0.0, previewStep = 1.0;
    float previewGain = 0.7f;
    double sampleRate = 44100.0;

    std::vector<std::shared_ptr<const juce::AudioBuffer<float>>> retired;   // message thread
    std::vector<PatternSnap> history;
    int historyPos = -1;
    void setParam (const char* id, float value);

    void loadDefaultSamples();
    void syncEngineSettingsForRenderLocked();
    static const char* laneId (DrumLane lane);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AutoDrumsAudioProcessor)
};
