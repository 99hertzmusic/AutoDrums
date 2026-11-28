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

    // ── Lanes ───────────────────────────────────────────────────────────────
    static const std::vector<DrumLane>& displayLanes();     // the on-screen order
    static juce::String laneName (DrumLane lane);
    static int laneCategory (DrumLane lane);                 // the DRUM FINDER category a lane browses
    bool laneLocked (DrumLane lane) const { return isUpgradeLane (lane) && ! ad::gate::newLanes (unlocked.load()); }

    juce::AudioProcessorValueTreeState& getApvts() { return apvts; }
    DrumEngine& getEngine() { return engine; }
    juce::CriticalSection& getEngineLock() { return engineLock; }

    juce::String getLoadedSampleName (DrumLane lane) const { const juce::ScopedLock l (engineLock); return engine.getSampleName (lane); }
    juce::String getLoadedSampleKey (DrumLane lane) const  { const juce::ScopedLock l (engineLock); return engine.getSampleKey (lane); }
    juce::String getSamplePath (DrumLane lane) const       { const juce::ScopedLock l (engineLock); return engine.getSamplePath (lane); }
    std::vector<float> getWaveformPeaks (DrumLane lane, int bins) const    { const juce::ScopedLock l (engineLock); return engine.getWaveformPeaks (lane, bins); }
    std::vector<float> getRawWaveformPeaks (DrumLane lane, int bins) const { const juce::ScopedLock l (engineLock); return engine.getRawWaveformPeaks (lane, bins); }

    // Decodes off the engine lock, then swaps the sound in (live, while the pattern plays).
    bool loadSample (DrumLane lane, const juce::File& file);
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
    void setStep (DrumLane lane, int step, bool on)
    {
        const juce::ScopedLock l (engineLock);
        if (engine.getStep (lane, step).active != on) engine.toggleStep (lane, step);
    }
    void toggleStep (DrumLane lane, int step) { const juce::ScopedLock l (engineLock); engine.toggleStep (lane, step); }
    // ── Patterns: styles, RANDOM, MUTATE, the per-lane dice, HISTORY ───────
    void randomizeMovementPattern();               // RANDOM: a new roll of the style (locked lanes kept)
    void applyCurrentStylePattern();               // the style's base pattern (same every time)
    void mutatePattern();                          // MUTATE: a few small edits
    void rollLane (DrumLane lane);                 // the lane's dice
    bool setStyleIndex (int style);                // false = needs the upgrade
    int currentStyleIndex() const;
    styles::Params patternParams() const;
    int randomSounds (juce::Random& rng);
    df::Features laneFeatures (DrumLane lane) const;   // the lane's sound, analysed like a DRUM FINDER sound          // RANDOM SOUNDS (upgrade): any matching sound per lane

    struct PatternSnap
    {
        juce::String label;
        int bars = 3, style = 0;
        std::vector<SequencerStep> steps;          // laneCount * maxSteps
    };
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
    // Picks a matching kick / snare / clap / closed + open hat from DRUM FINDER (upgrade). Returns lanes changed.
    int shuffleKit (juce::Random& rng);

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
    std::bitset<DrumEngine::laneCount> soloMask, muteMask, keepMask;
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
