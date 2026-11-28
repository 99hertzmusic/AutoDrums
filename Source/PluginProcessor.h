#pragma once

#include <JuceHeader.h>
#include "DrumEngine.h"

class AutoDrumsAudioProcessor final : public juce::AudioProcessor
{
public:
    AutoDrumsAudioProcessor();
    ~AutoDrumsAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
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

    juce::AudioProcessorValueTreeState& getApvts() { return apvts; }
    DrumEngine& getEngine() { return engine; }
    juce::String getLoadedSampleName (DrumLane lane) const
    {
        const juce::ScopedLock lock (engineLock);
        return engine.getSampleName (lane);
    }
    juce::String getLoadedSampleKey (DrumLane lane) const
    {
        const juce::ScopedLock lock (engineLock);
        return engine.getSampleKey (lane);
    }
    std::vector<float> getWaveformPeaks (DrumLane lane, int bins) const
    {
        const juce::ScopedLock lock (engineLock);
        return engine.getWaveformPeaks (lane, bins);
    }
    std::vector<float> getRawWaveformPeaks (DrumLane lane, int bins) const
    {
        const juce::ScopedLock lock (engineLock);
        return engine.getRawWaveformPeaks (lane, bins);
    }
    bool loadSample (DrumLane lane, const juce::File& file);
    bool importTemplatePackage (const juce::File& file);
    bool exportTemplatePackage (const juce::File& file);
    bool exportMidiPattern (const juce::File& file);
    bool exportAudioLoop (const juce::File& file);
    bool exportAudioStem (DrumLane lane, const juce::File& file);
    juce::StringArray exportAudioStems (const juce::File& directory);
    SequencerStep getStep (DrumLane lane, int step) const
    {
        const juce::ScopedLock lock (engineLock);
        return engine.getStep (lane, step);
    }
    void toggleStep (DrumLane lane, int step)
    {
        const juce::ScopedLock lock (engineLock);
        engine.toggleStep (lane, step);
    }
    void randomizeMovementPattern();
    void applyCurrentStylePattern();
    void setPatternBarsFromChoice (int choiceIndex);
    void setSoloLane (int lane)
    {
        const juce::ScopedLock lock (engineLock);
        soloMask.reset();
        if (lane >= 0 && lane < DrumEngine::laneCount)
            soloMask.set ((size_t) lane);

        engine.setSoloMask (soloMask);
    }
    void toggleSoloLane (int lane)
    {
        const juce::ScopedLock lock (engineLock);
        if (lane >= 0 && lane < DrumEngine::laneCount)
            soloMask.flip ((size_t) lane);

        engine.setSoloMask (soloMask);
    }
    bool isLaneSoloed (int lane) const
    {
        return lane >= 0 && lane < DrumEngine::laneCount && soloMask.test ((size_t) lane);
    }
    bool hasSoloedLanes() const { return soloMask.any(); }
    juce::String getSoloLabel() const;
    void toggleMuteLane (int lane)
    {
        const juce::ScopedLock lock (engineLock);
        if (lane >= 0 && lane < DrumEngine::laneCount)
            muteMask.flip ((size_t) lane);

        engine.setMuteMask (muteMask);
    }
    bool isLaneMuted (int lane) const
    {
        return lane >= 0 && lane < DrumEngine::laneCount && muteMask.test ((size_t) lane);
    }
    bool hasMutedLanes() const { return muteMask.any(); }
    void setLanePitch (DrumLane lane, float semitones)
    {
        const juce::ScopedLock lock (engineLock);
        engine.setLanePitchSemitones (lane, semitones);
    }
    void setLaneLevel (DrumLane lane, float db)
    {
        const juce::ScopedLock lock (engineLock);
        engine.setLaneLevelDb (lane, db);
    }
    void setLaneSwing (DrumLane lane, float amount)
    {
        const juce::ScopedLock lock (engineLock);
        engine.setLaneSwing (lane, amount);
    }
    void setLaneAttack (DrumLane lane, float ms)
    {
        const juce::ScopedLock lock (engineLock);
        engine.setLaneAttackMs (lane, ms);
    }
    void setLaneDecay (DrumLane lane, float ms)
    {
        const juce::ScopedLock lock (engineLock);
        engine.setLaneDecayMs (lane, ms);
    }
    void setLaneRelease (DrumLane lane, float ms)
    {
        const juce::ScopedLock lock (engineLock);
        engine.setLaneReleaseMs (lane, ms);
    }
    float getLanePitch (DrumLane lane) const
    {
        const juce::ScopedLock lock (engineLock);
        return engine.getLanePitchSemitones (lane);
    }
    float getLaneLevel (DrumLane lane) const
    {
        const juce::ScopedLock lock (engineLock);
        return engine.getLaneLevelDb (lane);
    }
    float getLaneSwing (DrumLane lane) const
    {
        const juce::ScopedLock lock (engineLock);
        return engine.getLaneSwing (lane);
    }
    float getLaneAttack (DrumLane lane) const
    {
        const juce::ScopedLock lock (engineLock);
        return engine.getLaneAttackMs (lane);
    }
    float getLaneDecay (DrumLane lane) const
    {
        const juce::ScopedLock lock (engineLock);
        return engine.getLaneDecayMs (lane);
    }
    float getLaneRelease (DrumLane lane) const
    {
        const juce::ScopedLock lock (engineLock);
        return engine.getLaneReleaseMs (lane);
    }
    float getLaneDurationMs (DrumLane lane) const
    {
        const juce::ScopedLock lock (engineLock);
        return engine.getSampleDurationMs (lane);
    }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    juce::AudioProcessorValueTreeState apvts;
    DrumEngine engine;
    mutable juce::CriticalSection engineLock;
    bool defaultsLoaded = false;
    uint32_t randomSeed = 1;
    std::bitset<DrumEngine::laneCount> soloMask;
    std::bitset<DrumEngine::laneCount> muteMask;
    std::atomic<double> lastKnownBpm { 130.0 };

    void loadDefaultSamples();
    void syncEngineSettingsForRenderLocked();
    static const char* laneId (DrumLane lane);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AutoDrumsAudioProcessor)
};
