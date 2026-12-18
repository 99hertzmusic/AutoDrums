#pragma once

#include <JuceHeader.h>
#include <bitset>

enum class DrumLane
{
    kick = 0,
    clap,
    snare,
    openHat,
    closedHat,
    crash,
    percussion,
    extra1,
    extra2,
    extra3,
    extra4,
    rim,        // 2.0 (upgrade)
    shaker,     // 2.0 (upgrade)
    tom,        // 2.0 (upgrade)
    count
};

inline bool isUpgradeLane (DrumLane l) { return l == DrumLane::rim || l == DrumLane::shaker || l == DrumLane::tom; }

enum class GrooveStyle
{
    house = 0,
    speedGarage
};

struct SequencerStep
{
    bool active = false;
    float velocity = 0.0f;
    bool userVel = false;   // you changed this hit's velocity (only then is it drawn faded)
};

class DrumEngine
{
public:
    static constexpr int stepsPerBar = 16;
    static constexpr int maxBars = 8;
    static constexpr int maxSteps = stepsPerBar * maxBars;
    static constexpr int laneCount = (int) DrumLane::count;

    DrumEngine()
    {
        laneSwing.fill (0.18f);
        laneDecayMs.fill (100.0f);
        laneReleaseMs.fill (12.0f);
        for (int l = 0; l < laneCount; ++l) { liveHitStep[(size_t) l].store (-1); liveHitCount[(size_t) l].store (0); liveHitVel[(size_t) l].store (1.0f); }
    }

    void prepare (double sampleRate, int maxBlockSize)
    {
        sr = sampleRate;
        temp.clear();
        temp.setSize (2, juce::jmax (maxBlockSize + 8192, 16384));
        readerFormats.registerBasicFormats();
        activeVoices.reserve (512);
        reset();
    }

    void reset()
    {
        activeVoices.clear();
        freeRunSamples = 0.0;
        lastStep = -1;
        forgetTransport();
        hostPlaysThroughLoopEnd = false;
        livePlaying = false;
        triggerCount.store (0, std::memory_order_relaxed);
    }

    // Offline render (bounce / export): the host never wraps the cycle mid-block there, and a bounce with cycle on
    // plus a tail renders straight on past the loop end, so the mid-block fold is off.
    void setNonRealtime (bool offline) { nonRealtime = offline; }

    void setStyle (GrooveStyle newStyle) { style = newStyle; }
    void setSwing (float newSwing) { laneSwing.fill (juce::jlimit (0.0f, maxSwing, newSwing)); }
    void setDensity (float newDensity) { density = juce::jlimit (0.0f, 1.0f, newDensity); }
    void setVariation (float newVariation) { variation = juce::jlimit (0.0f, 1.0f, newVariation); }
    void setFallbackBpm (double bpm) { fallbackBpm = juce::jlimit (20.0, 300.0, bpm); }
    void setPatternBars (int bars) { patternBars = juce::jlimit (1, maxBars, bars); }
    void setKickPitchSemitones (float semitones) { lanePitch[(size_t) DrumLane::kick] = juce::jlimit (-24.0f, 24.0f, semitones); }
    void setLanePitchSemitones (DrumLane lane, float semitones) { lanePitch[(size_t) lane] = juce::jlimit (-24.0f, 24.0f, semitones); }
    void setLaneLevelDb (DrumLane lane, float db) { laneLevelDb[(size_t) lane] = juce::jlimit (-24.0f, 12.0f, db); }
    void setLaneSwing (DrumLane lane, float newSwing) { laneSwing[(size_t) lane] = juce::jlimit (0.0f, maxSwing, newSwing); }
    // 2.0: the cap went from 0.65 (~0.29 of a 16th late, MPC ~63 %) to 0.9 (~0.4 of a 16th, MPC ~70 %) so garage / UKG 4x4
    // can reach their real swing (MPC 64-67 %). Values below 0.65 mean exactly what they did in 1.x.
    static constexpr float maxSwing = 0.9f;
    void setLaneAttackMs (DrumLane lane, float amount) { laneAttackMs[(size_t) lane] = juce::jlimit (-100.0f, 100.0f, amount); }
    void setLaneDecayMs (DrumLane lane, float percent) { laneDecayMs[(size_t) lane] = juce::jlimit (5.0f, 100.0f, percent); }
    void setLaneReleaseMs (DrumLane lane, float ms) { laneReleaseMs[(size_t) lane] = juce::jlimit (1.0f, 100.0f, ms); }
    float getLanePitchSemitones (DrumLane lane) const { return lanePitch[(size_t) lane]; }
    float getLaneLevelDb (DrumLane lane) const { return laneLevelDb[(size_t) lane]; }
    float getLaneSwing (DrumLane lane) const { return laneSwing[(size_t) lane]; }
    float getLaneAttackMs (DrumLane lane) const { return laneAttackMs[(size_t) lane]; }
    float getLaneDecayMs (DrumLane lane) const { return laneDecayMs[(size_t) lane]; }
    float getLaneReleaseMs (DrumLane lane) const { return laneReleaseMs[(size_t) lane]; }
    bool laneHasActiveSteps (DrumLane lane) const
    {
        const auto lengthSteps = patternBars * stepsPerBar;
        for (int step = 0; step < lengthSteps; ++step)
            if (pattern[(size_t) lane][(size_t) step].active)
                return true;

        return false;
    }
    void setSoloLane (int lane)
    {
        soloMask.reset();
        if (lane >= 0 && lane < laneCount)
            soloMask.set ((size_t) lane);
    }
    void setSoloMask (const std::bitset<laneCount>& mask) { soloMask = mask; }
    std::bitset<laneCount> getSoloMask() const { return soloMask; }
    void setMuteMask (const std::bitset<laneCount>& mask) { muteMask = mask; }
    void setLockedMask (const std::bitset<laneCount>& mask) { lockedMask = mask; }   // upgrade lanes in the free version: silent
    int getCurrentStep() const { return currentStep.load(); }
    GrooveStyle getStyle() const { return style; }
    std::bitset<laneCount> getMuteMask() const { return muteMask; }

    void clearLaneSteps (DrumLane lane) { clearLane (lane); }
    int getPatternBars() const { return patternBars; }
    void setMidiTrackName (const juce::String& n) { midiTrackName = n; }

    // 2.2.0 MIDI IN: on = the internal pattern stops and the notes coming in on the track play the kit instead
    // (same note map as the MIDI export, so a dragged-out pattern plays back the same). Off = the pattern, as before.
    void setMidiInMode (bool on) { midiIn = on; }
    bool getMidiInMode() const { return midiIn; }
    // The lane a note plays: first the exact note the MIDI export writes for each lane (so exported MIDI is 1:1),
    // then the 2.1 export notes + GM aliases on the black keys / high notes. Else -1 = ignored.
    static int laneForLiveNote (int note)
    {
        for (int l = 0; l < laneCount; ++l)
            if (midiNoteForLane ((DrumLane) l) == note)
                return l;
        // the black keys and high notes keep their 2.1 / GM meaning, so MIDI dragged out of older versions
        // and GM drum files still play the right lanes (white keys C1-B2 are the new layout above)
        switch (note)
        {
            case 35: return (int) DrumLane::kick;
            case 37: return (int) DrumLane::rim;
            case 39: return (int) DrumLane::clap;
            case 42: case 44: return (int) DrumLane::closedHat;
            case 46: return (int) DrumLane::openHat;
            case 49: return (int) DrumLane::crash;
            case 69: case 70: return (int) DrumLane::shaker;
            case 75: return (int) DrumLane::percussion;
            case 76: return (int) DrumLane::extra1;
            case 77: return (int) DrumLane::extra2;
            case 78: return (int) DrumLane::extra3;
            case 79: return (int) DrumLane::extra4;
            default: return -1;
        }
    }
    // For the grid: the step each lane's last incoming hit landed on, and a count that goes up on every hit.
    int getLiveHitStep (int lane) const { return liveHitStep[(size_t) lane].load (std::memory_order_relaxed); }
    uint32_t getLiveHitCount (int lane) const { return liveHitCount[(size_t) lane].load (std::memory_order_relaxed); }
    float getLiveHitVelocity (int lane) const { return liveHitVel[(size_t) lane].load (std::memory_order_relaxed); }
    void setExportGainDb (float db) { exportGainDb = db; }

    void setDefaultPattern()
    {
        applyStylePattern (style);
    }

    void applyStylePattern (GrooveStyle newStyle)
    {
        style = newStyle;
        clearPattern();

        for (int bar = 0; bar < patternBars; ++bar)
        {
            const auto base = bar * stepsPerBar;

            for (auto step : { 0, 4, 8, 12 })
                setStep (DrumLane::kick, base + step, true, 1.0f);   // four-on-the-floor kicks all full

            for (auto step : { 4, 12 })
                setStep (DrumLane::clap, base + step, true, 0.92f);

            for (auto step : { 11, 15 })
                setStep (DrumLane::snare, base + step, true, 0.22f);

            for (auto step : { 2, 6, 10, 14 })
                setStep (DrumLane::openHat, base + step, true, 0.70f);

            for (auto step : { 1, 3, 5, 7, 9, 11, 13, 15 })
                setStep (DrumLane::closedHat, base + step, true, step % 4 == 1 ? 0.56f : 0.40f);

            applyNewLanes (base, 0u, bar, newStyle);
        }

        if (newStyle == GrooveStyle::speedGarage)
            for (int bar = 0; bar < patternBars; ++bar)
            {
                const auto base = bar * stepsPerBar;
                clearLaneStepsInBar (DrumLane::snare, base);
                for (auto step : { 4, 12 }) setStep (DrumLane::snare, base + step, true, 0.62f);
                for (auto step : { 7, 15 }) setStep (DrumLane::snare, base + step, true, 0.24f);
                clearLaneStepsInBar (DrumLane::closedHat, base);
                for (auto step : { 1, 3, 5, 7, 9, 11, 13, 15 }) setStep (DrumLane::closedHat, base + step, true, 0.40f);
                for (auto step : { 0, 4, 8, 12 }) setStep (DrumLane::closedHat, base + step, true, 0.22f);
            }
    }

    void randomizeMovement (uint32_t seed)
    {
        for (auto lane : { DrumLane::kick, DrumLane::clap, DrumLane::snare, DrumLane::openHat, DrumLane::closedHat,
                           DrumLane::percussion, DrumLane::extra1, DrumLane::extra2, DrumLane::extra3, DrumLane::extra4,
                           DrumLane::rim, DrumLane::shaker, DrumLane::tom })
            clearLane (lane);

        for (int bar = 0; bar < patternBars; ++bar)
        {
            const auto barSeed = seed + (uint32_t) bar * 97u;
            applyRandomBankForBar (bar * stepsPerBar, barSeed, bar);
        }
    }

    bool loadSample (DrumLane lane, const juce::File& file)
    {
        readerFormats.registerBasicFormats();

        std::unique_ptr<juce::AudioFormatReader> reader (readerFormats.createReaderFor (file));
        if (reader == nullptr)
            return false;

        SampleSlot slot;
        if (! decodeFile (reader.get(), file, slot))
            return false;
        installSlot (lane, std::move (slot));
        return true;
    }

    bool loadSampleFromMemory (DrumLane lane, const void* data, size_t size, const juce::String& assetName)
    {
        return loadSampleFromMemory (lane, data, size, assetName, "factory:" + assetName);
    }

    bool loadSampleFromMemory (DrumLane lane, const void* data, size_t size, const juce::String& assetName, const juce::String& pathLabel)
    {
        readerFormats.registerBasicFormats();

        std::unique_ptr<juce::AudioFormatReader> reader (
            readerFormats.createReaderFor (std::make_unique<juce::MemoryInputStream> (data, size, false)));

        if (reader == nullptr)
            return false;

        SampleSlot slot;
        auto b = std::make_shared<juce::AudioBuffer<float>> ((int) reader->numChannels, (int) reader->lengthInSamples);
        reader->read (b.get(), 0, (int) reader->lengthInSamples, 0, true, true);
        slot.data = b;
        slot.sourceRate = reader->sampleRate;
        slot.name = assetName;
        slot.path = pathLabel;
        slot.key = detectKeyFromName (assetName);
        if (slot.key.isEmpty())
            slot.key = detectKey (juce::File (assetName), slot.buf(), slot.sourceRate);
        installSlot (lane, std::move (slot));
        return true;
    }

    bool loadMidiPattern (const juce::File& file)
    {
        juce::FileInputStream stream (file);
        if (! stream.openedOk())
            return false;

        juce::MidiFile midiFile;
        if (! midiFile.readFrom (stream))
            return false;

        clearPattern();
        setDefaultPattern();
        clearLane (DrumLane::closedHat);
        clearLane (DrumLane::snare);

        midiFile.convertTimestampTicksToSeconds();
        double maxTime = 0.0;

        for (int t = 0; t < midiFile.getNumTracks(); ++t)
        {
            const auto* track = midiFile.getTrack (t);
            if (track == nullptr)
                continue;

            for (int i = 0; i < track->getNumEvents(); ++i)
                maxTime = juce::jmax (maxTime, track->getEventTime (i));
        }

        if (maxTime <= 0.0)
            maxTime = 1.0;

        for (int t = 0; t < midiFile.getNumTracks(); ++t)
        {
            const auto* track = midiFile.getTrack (t);
            if (track == nullptr)
                continue;

            for (int i = 0; i < track->getNumEvents(); ++i)
            {
                const auto msg = track->getEventPointer (i)->message;
                if (! msg.isNoteOn())
                    continue;

                const auto step = juce::jlimit (0, stepsPerBar - 1, (int) std::round ((msg.getTimeStamp() / maxTime) * (stepsPerBar - 1)));
                const auto lane = laneForMidiNote (msg.getNoteNumber());
                setStep (lane, step, true, juce::jlimit (0.15f, 1.0f, msg.getVelocity() / 127.0f));
            }
        }

        return true;
    }

    juce::String getSampleName (DrumLane lane) const
    {
        const auto& slot = sampleSlots[(size_t) lane];
        return slot.buf().getNumSamples() > 0 ? slot.name : "Synthetic";
    }

    juce::String getSampleKey (DrumLane lane) const
    {
        const auto& slot = sampleSlots[(size_t) lane];
        return transposedKeyName (slot.key, lanePitch[(size_t) lane]);
    }

    juce::String getSamplePath (DrumLane lane) const
    {
        return sampleSlots[(size_t) lane].path;
    }

    bool writeSampleAsWav (DrumLane lane, juce::MemoryBlock& destination) const
    {
        const auto& slot = sampleSlots[(size_t) lane];
        if (slot.buf().getNumSamples() <= 0 || slot.buf().getNumChannels() <= 0)
            return false;

        juce::WavAudioFormat wav;
        auto stream = std::make_unique<juce::MemoryOutputStream> (destination, false);
        auto writer = std::unique_ptr<juce::AudioFormatWriter> (
            wav.createWriterFor (stream.get(),
                                 slot.sourceRate > 0.0 ? slot.sourceRate : 44100.0,
                                 (unsigned int) slot.buf().getNumChannels(),
                                 24,
                                 {},
                                 0));

        if (writer == nullptr)
            return false;

        stream.release();
        return writer->writeFromAudioSampleBuffer (slot.buf(), 0, slot.buf().getNumSamples());
    }

    std::vector<float> getWaveformPeaks (DrumLane lane, int bins) const
    {
        return getWaveformPeaksForDisplay (lane, bins, true);
    }

    std::vector<float> getRawWaveformPeaks (DrumLane lane, int bins) const
    {
        return getWaveformPeaksForDisplay (lane, bins, false);
    }

    std::vector<float> getWaveformPeaksForDisplay (DrumLane lane, int bins, bool shaped) const
    {
        std::vector<float> peaks ((size_t) juce::jmax (1, bins), 0.0f);
        const auto& slot = sampleSlots[(size_t) lane];
        const auto samples = slot.buf().getNumSamples();
        if (samples <= 0)
            return peaks;

        const auto channels = slot.buf().getNumChannels();
        for (int bin = 0; bin < (int) peaks.size(); ++bin)
        {
            const auto start = (bin * samples) / (int) peaks.size();
            const auto end = juce::jmax (start + 1, ((bin + 1) * samples) / (int) peaks.size());
            float peak = 0.0f;

            for (int i = start; i < end; ++i)
            {
                float value = 0.0f;
                const auto env = shaped ? ampEnvelope (lane, i, samples) * juce::Decibels::decibelsToGain (laneLevelDb[(size_t) lane])
                                        : 1.0f;
                for (int ch = 0; ch < channels; ++ch)
                    value += std::abs (slot.buf().getSample (ch, i)) * env;
                peak = juce::jmax (peak, value / (float) channels);
            }

            peaks[(size_t) bin] = juce::jlimit (0.0f, 1.0f, peak);
        }

        return peaks;
    }

    float getSampleDurationMs (DrumLane lane) const
    {
        const auto& slot = sampleSlots[(size_t) lane];
        if (slot.buf().getNumSamples() > 0 && slot.sourceRate > 0.0)
            return (float) slot.buf().getNumSamples() * 1000.0f / (float) slot.sourceRate;

        return (float) syntheticLength (lane) * 1000.0f / (float) sr;
    }

    bool getSampleMono (DrumLane lane, std::vector<float>& out, double& rate) const
    {
        const auto& b = sampleSlots[(size_t) lane].buf();
        if (b.getNumSamples() == 0) return false;
        out.assign ((size_t) b.getNumSamples(), 0.0f);
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = 0; i < b.getNumSamples(); ++i) out[(size_t) i] += b.getSample (c, i) / (float) b.getNumChannels();
        rate = sampleSlots[(size_t) lane].sourceRate;
        return true;
    }

    bool hasSample (DrumLane lane) const
    {
        return sampleSlots[(size_t) lane].buf().getNumSamples() > 0;
    }

    void setStep (DrumLane lane, int step, bool active, float velocity)
    {
        if (step < 0 || step >= maxSteps)
            return;

        auto& s = pattern[(size_t) lane][(size_t) step];
        s.active = active;
        s.velocity = active ? juce::jlimit (0.0f, 1.0f, velocity) : 0.0f;
        s.userVel = false;
    }

    // velocity you set by hand (Alt-drag on a hit): marks the hit so the grid shows it
    void setStepVelocity (DrumLane lane, int step, float velocity, bool byUser = true)
    {
        if (step < 0 || step >= maxSteps) return;
        auto& s = pattern[(size_t) lane][(size_t) step];
        if (! s.active) return;
        s.velocity = juce::jlimit (0.05f, 1.0f, velocity);
        s.userVel = byUser;
    }

    SequencerStep getStep (DrumLane lane, int step) const
    {
        if (step < 0 || step >= maxSteps)
            return {};

        return pattern[(size_t) lane][(size_t) step];
    }

    void toggleStep (DrumLane lane, int step)
    {
        const auto s = getStep (lane, step);
        setStep (lane, step, ! s.active, ! s.active ? defaultVelocity (lane, step) : 0.0f);
    }

    bool exportMidiPattern (const juce::File& file) const
    {
        file.deleteFile();

        juce::MidiFile midiFile;
        midiFile.setTicksPerQuarterNote (960);
        juce::MidiMessageSequence seq;
        seq.addEvent (juce::MidiMessage::textMetaEvent (3, midiTrackName), 0);   // track name
        seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0);
        seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::round (60000000.0 / juce::jlimit (20.0, 300.0, fallbackBpm))), 0);

        const auto lengthSteps = patternBars * stepsPerBar;
        for (int lane = 0; lane < laneCount; ++lane)
        {
            if (! shouldRenderLane (lane))
                continue;

            for (int step = 0; step < lengthSteps; ++step)
            {
                const auto s = pattern[(size_t) lane][(size_t) step];
                if (! s.active)
                    continue;

                const auto tick = midiTickForStep ((DrumLane) lane, step);
                const auto note = midiNoteForLane ((DrumLane) lane);
                // the MIDI is exactly what the grid shows (Sam 18 Dec): no hidden velocity changes
                const auto vel = (juce::uint8) juce::jlimit (1, 127, (int) std::round (s.velocity * 127.0f));
                seq.addEvent (juce::MidiMessage::noteOn (10, note, vel), tick);
                seq.addEvent (juce::MidiMessage::noteOff (10, note), tick + 80);
            }
        }

        seq.updateMatchedPairs();
        midiFile.addTrack (seq);
        auto out = file.createOutputStream();
        if (out == nullptr || ! out->openedOk())
            return false;

        const auto ok = midiFile.writeTo (*out);
        out->flush();
        return ok;
    }

    bool exportAudioLoop (const juce::File& file, double bpm)
    {
        file.deleteFile();

        const auto oldSr = sr;
        const auto oldFreeRunSamples = freeRunSamples;
        const auto oldLastStep = lastStep;
        const auto oldLastAbsoluteStep = lastAbsoluteStep;
        const auto oldFallbackBpm = fallbackBpm;
        const auto oldTransport = transport;
        const auto oldPlaysThrough = hostPlaysThroughLoopEnd;
        const auto oldTriggerCount = triggerCount.load (std::memory_order_relaxed);
        auto oldVoices = activeVoices;
        auto restoreState = [&]
        {
            sr = oldSr;
            freeRunSamples = oldFreeRunSamples;
            lastStep = oldLastStep;
            lastAbsoluteStep = oldLastAbsoluteStep;
            transport = oldTransport;
            hostPlaysThroughLoopEnd = oldPlaysThrough;
            triggerCount.store (oldTriggerCount, std::memory_order_relaxed);   // the export's hits don't count
            fallbackBpm = oldFallbackBpm;
            activeVoices = oldVoices;
        };

        sr = 44100.0;
        fallbackBpm = juce::jlimit (20.0, 300.0, bpm);
        reset();

        const auto totalSamples = (int) std::llround ((60.0 / fallbackBpm) * 4.0 * sr * (double) patternBars);
        // Render the pattern twice and keep the second pass: the tails of the last hits then ring over into the
        // start, so the WAV loops seamlessly (no cut-off tails, no click at the loop point) at any tempo.
        juce::AudioBuffer<float> twice (2, totalSamples * 2);
        juce::MidiBuffer dummyMidi;
        for (int pos = 0; pos < twice.getNumSamples(); pos += 1024)
        {
            const int len = juce::jmin (1024, twice.getNumSamples() - pos);
            juce::AudioBuffer<float> blk (twice.getArrayOfWritePointers(), 2, pos, len);
            render (blk, dummyMidi, nullptr, true);
        }
        juce::AudioBuffer<float> loop (2, totalSamples);
        for (int ch = 0; ch < 2; ++ch) loop.copyFrom (ch, 0, twice, ch, totalSamples, totalSamples);
        // what you hear (the OUTPUT knob), and never over -1 dBFS in the file
        loop.applyGain (juce::Decibels::decibelsToGain (exportGainDb));
        if (const auto pk = loop.getMagnitude (0, loop.getNumSamples()); pk > 0.891f)
            loop.applyGain (0.891f / pk);

        juce::WavAudioFormat wav;
        std::unique_ptr<juce::FileOutputStream> stream (file.createOutputStream());
        if (stream == nullptr || ! stream->openedOk())
        {
            restoreState();
            return false;
        }

        std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (stream.get(), sr, 2, 24, {}, 0));
        if (writer == nullptr)
        {
            restoreState();
            return false;
        }

        stream.release();
        const auto ok = writer->writeFromAudioSampleBuffer (loop, 0, loop.getNumSamples());

        restoreState();

        return ok;
    }

    bool exportAudioLoopForSoloMask (const juce::File& file, double bpm, const std::bitset<laneCount>& mask)
    {
        const auto oldSoloMask = soloMask;
        soloMask = mask;
        const auto ok = exportAudioLoop (file, bpm);
        soloMask = oldSoloMask;
        return ok;
    }

    void render (juce::AudioBuffer<float>& buffer,
                 juce::MidiBuffer& midi,
                 const juce::AudioPlayHead::PositionInfo* position,
                 bool generatorEnabled)
    {
        buffer.clear();
        const auto numSamples = buffer.getNumSamples();
        if (sr <= 0.0 || numSamples <= 0)
            return;

        if (midiIn)
            scheduleMidiHits (midi, numSamples, position, generatorEnabled);
        else
            schedulePatternHits (numSamples, position, generatorEnabled);
        livePlaying = midiIn && position != nullptr && position->getIsPlaying();
        renderVoices (buffer);
    }

    // A decoded one-shot. Decode with decodeFile() OFF the engine lock, then installSlot() under it: the swap is a
    // pointer move, so live swapping a sound while the pattern plays never blocks the audio thread on disk I/O.
    // Voices hold their own reference, so a sound that's still ringing keeps playing the old sample to its end.
    struct SampleSlot
    {
        std::shared_ptr<const juce::AudioBuffer<float>> data;
        double sourceRate = 44100.0;
        juce::String name;
        juce::String path;
        juce::String key;
        const juce::AudioBuffer<float>& buf() const { static const juce::AudioBuffer<float> none; return data != nullptr ? *data : none; }
    };

    uint64_t getTriggerCount() const { return triggerCount.load (std::memory_order_relaxed); }   // hits fired since reset() (tests count doubled / missing hits)

    SampleSlot getSlot (DrumLane lane) const { return sampleSlots[(size_t) lane]; }   // shares the audio (for UNDO)

    static bool decodeFile (juce::AudioFormatReader* reader, const juce::File& file, SampleSlot& slot, double maxSeconds = 12.0)
    {
        if (reader == nullptr || reader->sampleRate <= 0.0 || reader->lengthInSamples <= 0)
            return false;
        const auto len = (int) juce::jmin<juce::int64> (reader->lengthInSamples, (juce::int64) (maxSeconds * reader->sampleRate));
        auto b = std::make_shared<juce::AudioBuffer<float>> ((int) juce::jlimit (1u, 2u, reader->numChannels), len);
        if (! reader->read (b.get(), 0, len, 0, true, true))
            return false;
        slot.data = b;
        slot.sourceRate = reader->sampleRate;
        slot.name = file.getFileNameWithoutExtension();
        slot.path = file.getFullPathName();
        slot.key = detectKey (file, *b, slot.sourceRate);
        return true;
    }

    static bool decodeFile (juce::AudioFormatManager& fm, const juce::File& file, SampleSlot& slot)
    {
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
        return decodeFile (reader.get(), file, slot);
    }

    // Where the sound really starts: the first sample above -50 dB under the sample's peak (and above -70 dBFS),
    // stepped back to the zero crossing just before it (max 1 ms) so the attack starts clean, with no click.
    // 0 = it already starts on the sound. (Sam, 8 Dec 2026: silence at the start of a kick makes it late.)
    static int soundStart (const juce::AudioBuffer<float>& b)
    {
        const int n = b.getNumSamples(), chs = b.getNumChannels();
        if (n == 0 || chs == 0) return 0;
        float peak = 0.0f;
        for (int c = 0; c < chs; ++c) peak = juce::jmax (peak, b.getMagnitude (c, 0, n));
        if (peak <= 0.0f) return 0;
        const float thr = juce::jmax (peak * 0.0031623f, 0.00031623f);   // -50 dB under the peak, at least -70 dBFS
        auto mag = [&] (int i) { float m = 0.0f; for (int c = 0; c < chs; ++c) m = juce::jmax (m, std::abs (b.getSample (c, i))); return m; };
        auto sum = [&] (int i) { float v = 0.0f; for (int c = 0; c < chs; ++c) v += b.getSample (c, i); return v; };
        int first = 0;
        while (first < n && mag (first) <= thr) ++first;
        if (first == 0 || first >= n) return 0;
        // back to the zero crossing before the first loud sample (keeps the very start of the attack)
        constexpr int maxBack = 48;   // ~1 ms
        int start = first;
        for (int i = first; i > juce::jmax (0, first - maxBack); --i)
        {
            const float v = sum (i), u = sum (i - 1);
            if (u == 0.0f || (u < 0.0f) != (v < 0.0f)) { start = i - 1; break; }
        }
        return start;
    }

    // The slot with the silence before its sound removed (shares the audio when there's nothing to trim).
    static void trimLeadingSilence (SampleSlot& slot)
    {
        if (slot.data == nullptr) return;
        const auto& src = *slot.data;
        const int start = soundStart (src);
        if (start <= 0) return;
        auto b = std::make_shared<juce::AudioBuffer<float>> (src.getNumChannels(), src.getNumSamples() - start);
        for (int c = 0; c < src.getNumChannels(); ++c) b->copyFrom (c, 0, src, c, start, b->getNumSamples());
        slot.data = b;
    }

    // Returns the old sample data (keep it alive off the audio thread until voices let go of it).
    std::shared_ptr<const juce::AudioBuffer<float>> installSlot (DrumLane lane, SampleSlot&& slot)
    {
        trimLeadingSilence (slot);
        auto old = sampleSlots[(size_t) lane].data;
        sampleSlots[(size_t) lane] = std::move (slot);
        return old;
    }

private:

    struct Voice
    {
        DrumLane lane = DrumLane::kick;
        int offset = 0;
        int age = 0;
        int length = 0;
        float velocity = 1.0f;
        bool sample = false;
        float samplePos = 0.0f;
        float pitchRatio = 1.0f;
        int fadeLeft = -1;   // >= 0: fading out (jump / stop), samples left
        int fadeLen = 0;
        int fadeAtAge = 0;   // the fade starts at this age (the jump's sample, not the block start)
        bool provisional = false;   // fired by the mid-block cycle fold; faded if the host turns out to play on
        std::shared_ptr<const juce::AudioBuffer<float>> data;
    };

    std::array<SampleSlot, laneCount> sampleSlots;
    std::array<std::array<SequencerStep, maxSteps>, laneCount> pattern {};
    std::array<float, laneCount> lanePitch {};
    std::array<float, laneCount> laneLevelDb {};
    std::array<float, laneCount> laneSwing {};
    std::array<float, laneCount> laneAttackMs {};
    std::array<float, laneCount> laneDecayMs {};
    std::array<float, laneCount> laneReleaseMs {};
    juce::AudioFormatManager readerFormats;
    juce::AudioBuffer<float> temp;
    std::vector<Voice> activeVoices;

    double sr = 44100.0;
    GrooveStyle style = GrooveStyle::house;
    float density = 0.72f;
    float variation = 0.25f;
    int patternBars = 2;
    double fallbackBpm = 130.0;
    double freeRunSamples = 0.0;
    static constexpr int unsetStep = std::numeric_limits<int>::min();
    int lastStep = -1;
    int lastAbsoluteStep = unsetStep;
    std::atomic<uint64_t> triggerCount { 0 };
    bool nonRealtime = false;
    bool hostPlaysThroughLoopEnd = false;   // seen: host reports a cycle but renders on past its end (no fold)
    bool firingProvisional = false;   // hits fired now come from the mid-block fold (not yet confirmed by the host)
    bool provisionalLive = false;
   #ifdef AUTODRUMS_TEST_HOOKS
public:
    int testJumpAtSample = -1;   // tests: a relocate on this sample of the next blocks (mid-block jump)
private:
   #endif

    // Where the last block left the playhead, to tell the next block's ppq apart: carrying on, the cycle going
    // round, the host playing on past the loop end after we folded, or a relocate.
    struct TransportTrack
    {
        bool valid = false;
        double expectedPhase = 0.0;      // step phase the next block should start at (after any fold)
        double expectedRawPhase = 0.0;   // same without the fold (= where a host that plays on will be)
        bool folded = false;             // the last block's end was folded back to loop start
        bool wrapAtBoundary = false;     // the fold falls exactly on the block boundary: wrap at the next sample 0
        double lastBlockSteps = 0.0;
    };
    TransportTrack transport;

    void forgetTransport()
    {
        lastAbsoluteStep = unsetStep;
        transport = {};
    }
    std::bitset<laneCount> soloMask;
    std::bitset<laneCount> muteMask;
    std::bitset<laneCount> lockedMask;
    std::atomic<int> currentStep { -1 };
    juce::String midiTrackName { "AutoDrums" };
    float exportGainDb = 0.0f;
    bool midiIn = false;
    bool livePlaying = false;   // MIDI IN: the host was playing last block (a stop fades what's ringing, once)
    std::array<std::atomic<int>, laneCount> liveHitStep;
    std::array<std::atomic<uint32_t>, laneCount> liveHitCount;
    std::array<std::atomic<float>, laneCount> liveHitVel;   // MIDI IN: the last hit's velocity, so its light fades like the grid

    // MIDI IN: every note-on fires its lane on the note's own sample in the block (sample-accurate), at the note's
    // velocity x the lane's level; mute / solo / the free version's locked lanes apply like the pattern. The swing
    // is already in the notes' timing. Note-offs are ignored (one-shots, no choke). Notes played while the host is
    // stopped still sound (play the kit from a keyboard); stopping the host fades what's ringing, like the pattern.
    void scheduleMidiHits (const juce::MidiBuffer& midi, int numSamples,
                           const juce::AudioPlayHead::PositionInfo* position, bool generatorEnabled)
    {
        // the pattern starts fresh (on the next step boundary) when MIDI IN goes off again
        forgetTransport();
        lastStep = -1;

        const bool playing = position != nullptr && position->getIsPlaying();
        if (livePlaying && ! playing)
            fadeOutVoices (0);

        const auto bpm = position != nullptr && position->getBpm().hasValue() ? *position->getBpm() : fallbackBpm;
        const auto samplesPerStep = (60.0 / juce::jmax (1.0, bpm) / 4.0) * sr;
        const auto ppq = playing ? position->getPpqPosition() : std::optional<double>();
        const auto lengthSteps = patternBars * stepsPerBar;
        // the grid's playhead follows the host, the lit cells show the hits
        currentStep.store (ppq.hasValue() ? positiveModulo ((int) std::floor (*ppq * 4.0 + 1.0e-9), lengthSteps) : -1);

        if (! generatorEnabled)
            return;

        for (const auto meta : midi)
        {
            const auto msg = meta.getMessage();
            if (! msg.isNoteOn())
                continue;
            const auto lane = laneForLiveNote (msg.getNoteNumber());
            if (lane < 0 || ! shouldRenderLane (lane))
                continue;

            const auto offset = juce::jlimit (0, numSamples - 1, meta.samplePosition);
            const auto laneGain = juce::Decibels::decibelsToGain (laneLevelDb[(size_t) lane]);
            trigger ((DrumLane) lane, offset, msg.getFloatVelocity() * laneGain);

            // the step it lands on (a swung or slightly early hit still shows on its own step)
            const auto step = ppq.hasValue() ? positiveModulo ((int) std::floor (*ppq * 4.0 + (double) offset / samplesPerStep + 0.25), lengthSteps)
                                             : currentStep.load();
            liveHitStep[(size_t) lane].store (step, std::memory_order_relaxed);
            liveHitVel[(size_t) lane].store (msg.getFloatVelocity(), std::memory_order_relaxed);
            liveHitCount[(size_t) lane].fetch_add (1, std::memory_order_relaxed);
        }
    }

    void clearPattern()
    {
        for (auto lane = 0; lane < laneCount; ++lane)
            for (auto step = 0; step < maxSteps; ++step)
                pattern[(size_t) lane][(size_t) step] = {};
    }

    void clearLane (DrumLane lane)
    {
        for (auto step = 0; step < maxSteps; ++step)
            pattern[(size_t) lane][(size_t) step] = {};
    }

    void clearLaneStepsInBar (DrumLane lane, int baseStep)
    {
        for (auto step = 0; step < stepsPerBar; ++step)
            pattern[(size_t) lane][(size_t) (baseStep + step)] = {};
    }

    void applySteps (DrumLane lane, int baseStep, std::initializer_list<int> steps, float velocity, int seed = 0)
    {
        for (auto step : steps)
        {
            const auto human = seed == 0 ? 0.0f : 0.07f * pseudoRandom01 (seed + step * 31 + (int) lane * 97);
            setStep (lane, baseStep + step, true, juce::jlimit (0.05f, 1.0f, velocity + human));
        }
    }

    void applyRandomBankForBar (int baseStep, uint32_t seed, int bar)
    {
        applyHouseBank (baseStep, seed, bar);
        if (style == GrooveStyle::speedGarage)
            applyGarageBank (baseStep, seed);
        applyNewLanes (baseStep, seed, bar, style);
    }

    // Speed garage on top of the house bank: snare on 2 + 4 with skippy ghosts, busier swung hats, a skip kick.
    void applyGarageBank (int baseStep, uint32_t seed)
    {
        clearLaneStepsInBar (DrumLane::snare, baseStep);
        applySteps (DrumLane::snare, baseStep, { 4, 12 }, 0.60f, (int) seed);
        switch (seed % 4u)
        {
            case 0:  applySteps (DrumLane::snare, baseStep, { 7, 15 }, 0.22f + 0.15f * variation, (int) seed); break;
            case 1:  applySteps (DrumLane::snare, baseStep, { 7, 10, 15 }, 0.22f + 0.15f * variation, (int) seed); break;
            case 2:  applySteps (DrumLane::snare, baseStep, { 3, 11, 14 }, 0.20f + 0.15f * variation, (int) seed); break;
            default: applySteps (DrumLane::snare, baseStep, { 6, 15 }, 0.24f + 0.15f * variation, (int) seed); break;
        }
        clearLaneStepsInBar (DrumLane::closedHat, baseStep);
        applySteps (DrumLane::closedHat, baseStep, { 1, 3, 5, 7, 9, 11, 13, 15 }, 0.34f + density * 0.2f, (int) seed);
        if (density > 0.5f)
            applySteps (DrumLane::closedHat, baseStep, { 0, 4, 8, 12 }, 0.18f + density * 0.1f, (int) seed);
        if (seed % 3u == 0u)
            applySteps (DrumLane::kick, baseStep, { 14 }, 0.62f, (int) seed);
    }

    // 2.0 lanes. Rim: garage off-beat clicks. Shaker: 16ths with the off-beats up. Tom: a fill into the next phrase.
    void applyNewLanes (int baseStep, uint32_t seed, int bar, GrooveStyle st)
    {
        const bool garage = st == GrooveStyle::speedGarage;
        clearLaneStepsInBar (DrumLane::rim, baseStep);
        clearLaneStepsInBar (DrumLane::shaker, baseStep);
        clearLaneStepsInBar (DrumLane::tom, baseStep);
        switch (seed % 3u)
        {
            case 0:  applySteps (DrumLane::rim, baseStep, garage ? std::initializer_list<int> { 3, 10 } : std::initializer_list<int> { 7, 14 }, 0.50f, (int) seed); break;
            case 1:  applySteps (DrumLane::rim, baseStep, garage ? std::initializer_list<int> { 3, 6, 11 } : std::initializer_list<int> { 3, 11 }, 0.46f, (int) seed); break;
            default: applySteps (DrumLane::rim, baseStep, garage ? std::initializer_list<int> { 2, 10, 13 } : std::initializer_list<int> { 10 }, 0.48f, (int) seed); break;
        }
        for (int s = 0; s < stepsPerBar; ++s)
        {
            if (density < 0.45f && (s & 1) == 0) continue;
            const float v = s % 4 == 2 ? 0.46f : (s & 1) ? 0.30f : 0.20f;
            setStep (DrumLane::shaker, baseStep + s, true, juce::jlimit (0.05f, 1.0f, v + 0.05f * pseudoRandom01 ((int) seed + s * 7)));
        }
        if (bar == patternBars - 1 && patternBars >= 2)
            applySteps (DrumLane::tom, baseStep, seed % 2u == 0u ? std::initializer_list<int> { 13, 14, 15 }
                                                                  : std::initializer_list<int> { 10, 13, 15 }, 0.62f, (int) seed);
        else if (patternBars == 1 && seed % 2u == 1u)
            applySteps (DrumLane::tom, baseStep, { 15 }, 0.55f, (int) seed);
    }

    void applyHouseBank (int baseStep, uint32_t seed, int bar)
    {
        juce::ignoreUnused (bar);
        applySteps (DrumLane::kick, baseStep, { 0, 4, 8, 12 }, 0.94f, (int) seed);
        setStep (DrumLane::kick, baseStep, true, 1.0f);
        applySteps (DrumLane::clap, baseStep, { 4, 12 }, 0.90f, (int) seed);

        switch (seed % 8u)
        {
            case 0: applySteps (DrumLane::closedHat, baseStep, { 1, 3, 5, 7, 9, 11, 13, 15 }, 0.36f + density * 0.22f, (int) seed); break;
            case 1: applySteps (DrumLane::closedHat, baseStep, { 1, 3, 5, 8, 9, 11, 13, 15 }, 0.35f + density * 0.23f, (int) seed); break;
            case 2: applySteps (DrumLane::closedHat, baseStep, { 1, 2, 5, 7, 9, 10, 13, 15 }, 0.34f + density * 0.24f, (int) seed); break;
            case 3: applySteps (DrumLane::closedHat, baseStep, { 1, 3, 4, 7, 9, 11, 12, 15 }, 0.35f + density * 0.22f, (int) seed); break;
            case 4: applySteps (DrumLane::closedHat, baseStep, { 1, 3, 5, 6, 9, 11, 13, 14 }, 0.34f + density * 0.24f, (int) seed); break;
            case 5: applySteps (DrumLane::closedHat, baseStep, { 0, 3, 5, 7, 8, 11, 13, 15 }, 0.33f + density * 0.22f, (int) seed); break;
            case 6: applySteps (DrumLane::closedHat, baseStep, { 1, 3, 5, 7, 9, 10, 11, 13, 15 }, 0.32f + density * 0.22f, (int) seed); break;
            default: applySteps (DrumLane::closedHat, baseStep, { 1, 3, 5, 7, 10, 11, 13, 15 }, 0.35f + density * 0.22f, (int) seed); break;
        }

        applySteps (DrumLane::openHat, baseStep, seed % 2u == 0 ? std::initializer_list<int> { 2, 6, 10, 14 }
                                                               : std::initializer_list<int> { 6, 14 }, 0.62f + 0.12f * variation, (int) seed);
        if (density > 0.55f)
            applySteps (DrumLane::snare, baseStep, { 11, 15 }, 0.16f + 0.18f * variation, (int) seed);
        if (density > 0.48f)
            applySteps (DrumLane::snare, baseStep, seed % 2u == 0 ? std::initializer_list<int> { 6, 14 }
                                                                  : std::initializer_list<int> { 7, 11, 15 }, 0.20f + 0.18f * variation, (int) seed);
        if (density > 0.78f)
            applySteps (DrumLane::percussion, baseStep, { 3, 10 }, 0.34f + 0.14f * variation, (int) seed);
        if (density > 0.62f)
            applySteps (DrumLane::percussion, baseStep, seed % 2u == 0 ? std::initializer_list<int> { 7 }
                                                                       : std::initializer_list<int> { 3, 7, 13 }, 0.32f + 0.14f * variation, (int) seed);
    }

    void schedulePatternHits (int numSamples,
                              const juce::AudioPlayHead::PositionInfo* position,
                              bool generatorEnabled)
    {
        // Stop first, even with the generator off: ringing hits fade out instead of being cut.
        if (position != nullptr && ! position->getIsPlaying())
        {
            fadeOutVoices (0);
            lastStep = -1;
            forgetTransport();
            currentStep.store (-1);
            return;
        }

        if (! generatorEnabled)
        {
            forgetTransport();   // switched back on mid-play = a fresh start (waits for the next step boundary)
            return;
        }

        const auto bpm = position != nullptr && position->getBpm().hasValue() ? *position->getBpm() : fallbackBpm;
        const auto samplesPerStep = (60.0 / juce::jmax (1.0, bpm) / 4.0) * sr;
        const auto ppq = position != nullptr ? position->getPpqPosition() : std::optional<double>();
        const auto loopPoints = position != nullptr && position->getIsLooping() ? position->getLoopPoints()
                                                                                : std::optional<juce::AudioPlayHead::LoopPoints>();
        const bool hostLoop = loopPoints.hasValue() && loopPoints->ppqEnd > loopPoints->ppqStart;
        const auto loopStartStep = hostLoop ? loopPoints->ppqStart * 4.0 : 0.0;
        const auto loopEndStep = hostLoop ? loopPoints->ppqEnd * 4.0 : 0.0;
        const auto loopLengthSteps = loopEndStep - loopStartStep;
        const auto blockSteps = (double) numSamples / samplesPerStep;

        // After a start / relocate / wrap, the step under the playhead fires only if the playhead is within ~3 ms of
        // its start (starting on a bar fires beat 1); further in, it would be a late hit, so wait for the next step.
        const auto entryWindowSteps = juce::jmin (0.25, juce::jmax (2.0, 0.003 * sr) / samplesPerStep);
        const auto loopStartOnGrid = hostLoop && std::abs (loopStartStep - std::round (loopStartStep)) <= entryWindowSteps;

        auto enter = [&] (double phase, bool wrap, int lastBefore)
        {
            const auto absoluteStep = (int) std::floor (phase);
            auto fire = phase - (double) absoluteStep <= entryWindowSteps;
            if (wrap)
            {
                // Played straight past the loop end before the host jumped back (wrap at a block boundary, not folded):
                // the step on the loop end already gave this pass its downbeat, so don't flam it with the loop start's.
                const bool loopEndStepPlayed = lastBefore != unsetStep && lastBefore >= (int) std::ceil (loopEndStep - 1.0e-9);
                if (loopEndStepPlayed)
                    fire = false;
                // The host wrapped at a block boundary past the cycle's first step start (offline / unknown host) and
                // that downbeat hasn't played: a late downbeat beats a missing one.
                else if (! fire && loopStartOnGrid && absoluteStep == (int) std::round (loopStartStep))
                    fire = true;
            }
            lastAbsoluteStep = fire ? absoluteStep - 1 : absoluteStep;
            lastStep = -1;
        };

        auto fireIfDue = [&] (double phase, int sample)
        {
            // (2.2.0: + 1e-9 of a step: a step that starts exactly on this sample fires on it, not one sample late
            // when the block's ppq + sample / samplesPerStep rounds to x.999999)
            const auto absoluteStep = (int) std::floor (phase + 1.0e-9);
            if (absoluteStep > lastAbsoluteStep)
            {
                const auto step = positiveModulo (absoluteStep, patternBars * stepsPerBar);
                triggerStep (step, sample, samplesPerStep);
                currentStep.store (step);
                lastStep = step;
                lastAbsoluteStep = absoluteStep;
            }
        };

        if (! ppq.hasValue())
        {
            transport = {};
            for (int sample = 0; sample < numSamples; ++sample)
            {
                const auto phase = freeRunSamples / samplesPerStep;
                if (lastAbsoluteStep == unsetStep)
                    enter (phase, false, unsetStep);
                fireIfDue (phase, sample);
                freeRunSamples += 1.0;
            }
            return;
        }

        // ── Where does this block start, compared with where the last one left off?
        const auto blockStart = *ppq * 4.0;
        bool entry = false, entryIsWrap = false;
        const auto lastBefore = lastAbsoluteStep;

        if (! transport.valid || lastAbsoluteStep == unsetStep)
        {
            entry = true;   // play start
        }
        else
        {
            constexpr double carryOnTolerance = 0.25;   // ppq rounding, tempo changes, tiny nudges: carry on
            const auto blockTolerance = juce::jmax (blockSteps, transport.lastBlockSteps) + 1.0;
            const bool carriesOn = std::abs (blockStart - transport.expectedPhase) <= carryOnTolerance;
            const bool playedOnPastLoopEnd = transport.folded && std::abs (blockStart - transport.expectedRawPhase) <= carryOnTolerance;
            const bool landsAtLoopStart = hostLoop && blockStart >= loopStartStep - carryOnTolerance
                                                    && blockStart < loopStartStep + blockTolerance;
            const bool cameFromLoopEnd = hostLoop && std::abs (transport.expectedRawPhase - loopEndStep) <= blockTolerance;

            if (playedOnPastLoopEnd && ! carriesOn)
            {
                // We folded at the loop end, but the host rendered on past it (a bounce with cycle on and a tail, or a
                // host that reports the cycle without wrapping). The hits fired at the fold were wrong: fade them, carry
                // on straight from the loop end (its step fires now if we're still in it), and stop folding for this
                // host until it's seen to wrap.
                fadeOutVoices (0, true);
                hostPlaysThroughLoopEnd = true;
                lastAbsoluteStep = (int) std::floor (loopEndStep - 1.0e-9);
                lastStep = -1;
            }
            else if (carriesOn)
            {
                if (transport.wrapAtBoundary)   // our fold landed exactly on the block boundary: the cycle goes round now
                {
                    entry = true;
                    entryIsWrap = true;
                }
            }
            else if (transport.folded && landsAtLoopStart)
            {
                // We folded; the host wrapped too, just not to the exact same place (e.g. it jumped back at a block
                // boundary a little after the loop end). Same wrap: resync, and steps already fired don't fire again.
            }
            else if (blockStart < transport.expectedRawPhase && cameFromLoopEnd && landsAtLoopStart)
            {
                // The cycle went round at a block boundary (a little before or after the exact loop end): ringing hits
                // and swung hits still to come carry on, like straight playback.
                entry = true;
                entryIsWrap = true;
                hostPlaysThroughLoopEnd = false;   // this host does wrap
            }
            else
            {
                fadeOutVoices (0);   // relocate / scrub: what's ringing fades; hits not started yet are dropped
                entry = true;
            }
        }

        if (provisionalLive)
        {
            for (auto& v : activeVoices)
                v.provisional = false;   // the fold was right (or its hits were faded above)
            provisionalLive = false;
        }

        if (entry)
            enter (blockStart, entryIsWrap, lastBefore);

        // Hosts (Logic) wrap the cycle in the middle of a block but report only the block start's ppq, so the block
        // runs on past the loop end. Fold that part back to the loop start: the cycle's first step fires on the exact
        // sample of the wrap and the next block (loop start + the overshoot) carries on with no jump. Realtime only,
        // and only while the block starts inside the cycle; if the host turns out to play on, see above.
        const bool canFold = hostLoop && ! nonRealtime && ! hostPlaysThroughLoopEnd && blockStart < loopEndStep;
        auto foldIndexAt = [&] (double raw)
        {
            return canFold && raw >= loopEndStep ? (int) std::floor ((raw - loopEndStep) / loopLengthSteps) + 1 : 0;
        };
        int foldIndex = 0;

        for (int sample = 0; sample < numSamples; ++sample)
        {
            const auto raw = blockStart + (double) sample / samplesPerStep;
            auto phase = raw;
            if (const auto f = foldIndexAt (raw); f != foldIndex)
            {
                // the cycle goes round on this sample: its first step fires again even when the cycle is a step or
                // shorter (same step number as the last hit)
                foldIndex = f;
                firingProvisional = true;
                phase = loopStartStep + std::fmod (raw - loopEndStep, loopLengthSteps);
                enter (phase, true, lastAbsoluteStep);
            }
            else if (foldIndex > 0)
            {
                phase = loopStartStep + std::fmod (raw - loopEndStep, loopLengthSteps);
            }

           #ifdef AUTODRUMS_TEST_HOOKS
            if (sample == testJumpAtSample)
            {
                fadeOutVoices (sample);
                enter (phase, false, lastAbsoluteStep);
            }
           #endif

            fireIfDue (phase, sample);
            freeRunSamples += 1.0;
        }
        if (firingProvisional)
            provisionalLive = true;
        firingProvisional = false;

        const auto rawEnd = blockStart + blockSteps;
        const auto endFold = foldIndexAt (rawEnd);
        transport.valid = true;
        transport.expectedRawPhase = rawEnd;
        transport.expectedPhase = endFold > 0 ? loopStartStep + std::fmod (rawEnd - loopEndStep, loopLengthSteps) : rawEnd;
        transport.folded = endFold > 0;
        transport.wrapAtBoundary = endFold != foldIndex;
        transport.lastBlockSteps = blockSteps;
    }

    // Jump or stop at `atSample` of this block: ringing voices fade out over ~4 ms from that sample instead of being
    // cut (a hard cut clicks); hits that haven't started by then (swung, or scheduled past it) belong to the old
    // position and are dropped. Hits that started earlier in this block are kept and fade from the jump.
    void fadeOutVoices (int atSample, bool onlyProvisional = false)
    {
        const auto fadeSamples = juce::jmax (16, (int) std::round (sr * 0.004));
        for (auto it = activeVoices.begin(); it != activeVoices.end();)
        {
            if (onlyProvisional && ! it->provisional)
            {
                ++it;
                continue;
            }
            const auto startInBlock = it->offset - it->age;   // age = samples rendered so far, before this block
            if (startInBlock >= atSample)
            {
                it = activeVoices.erase (it);
                continue;
            }
            if (it->fadeLeft < 0)
            {
                it->fadeLen = fadeSamples;
                it->fadeLeft = fadeSamples;
                it->fadeAtAge = it->age + atSample;
            }
            ++it;
        }
    }

    void triggerStep (int step, int offset, double samplesPerStep)
    {
        for (auto lane = 0; lane < laneCount; ++lane)
        {
            const auto drumLane = (DrumLane) lane;
            if (! shouldRenderLane (lane))
                continue;

            const auto s = pattern[(size_t) lane][(size_t) step];
            if (! s.active)
                continue;

            const auto laneGain = juce::Decibels::decibelsToGain (laneLevelDb[(size_t) lane]);
            const auto laneOffset = (int) std::round (swingOffsetForStep (drumLane, step) * samplesPerStep);
            trigger (drumLane, offset + laneOffset, s.velocity * laneGain);   // what you see is what plays
        }
    }

    bool shouldRenderLane (int lane) const
    {
        if (muteMask.test ((size_t) lane) || lockedMask.test ((size_t) lane))
            return false;

        return soloMask.none() || soloMask.test ((size_t) lane);
    }

    double swingOffsetForStep (DrumLane lane, int step) const
    {
        return (step & 1) != 0 ? laneSwing[(size_t) lane] * 0.45 : 0.0;
    }

    int midiTickForStep (DrumLane lane, int step) const
    {
        constexpr int ticksPerStep = 240;
        const auto swung = ((double) step + swingOffsetForStep (lane, step)) * (double) ticksPerStep;
        return juce::jmax (0, (int) std::round (swung));
    }

    void trigger (DrumLane lane, int offset, float velocity)
    {
        triggerCount.fetch_add (1, std::memory_order_relaxed);
        Voice voice;
        voice.lane = lane;
        voice.offset = offset;
        voice.velocity = velocity;
        voice.provisional = firingProvisional;
        voice.pitchRatio = std::pow (2.0f, lanePitch[(size_t) lane] / 12.0f);

        const auto& slot = sampleSlots[(size_t) lane];
        voice.sample = slot.buf().getNumSamples() > 0;
        voice.data = slot.data;
        voice.length = voice.sample ? (int) std::ceil ((float) slot.buf().getNumSamples() / voice.pitchRatio)
                                    : syntheticLength (lane);
        if (activeVoices.size() >= 500)
            activeVoices.erase (activeVoices.begin());
        activeVoices.push_back (std::move (voice));
    }

    void renderVoices (juce::AudioBuffer<float>& output)
    {
        for (auto it = activeVoices.begin(); it != activeVoices.end();)
        {
            renderVoice (*it, output);
            if (it->age >= it->length + it->offset || it->fadeLeft == 0)
                it = activeVoices.erase (it);
            else
                ++it;
        }
    }

    void renderVoice (Voice& voice, juce::AudioBuffer<float>& output)
    {
        const auto channels = output.getNumChannels();
        const auto samples = output.getNumSamples();

        for (int i = 0; i < samples; ++i)
        {
            if (voice.fadeLeft == 0)
                break;
            const auto local = voice.age - voice.offset;
            if (local >= 0 && local < voice.length)
            {
                auto s = (voice.sample ? sampleValue (voice)
                                       : synthValue (voice.lane, local, voice.length))
                         * ampEnvelope (voice.lane, local, voice.length);
                if (voice.fadeLeft > 0 && voice.age >= voice.fadeAtAge)
                    s *= (float) voice.fadeLeft-- / (float) voice.fadeLen;
                for (int ch = 0; ch < channels; ++ch)
                    output.addSample (ch, i, s * voice.velocity);

                voice.samplePos += voice.pitchRatio;
            }

            ++voice.age;
        }
    }

    float sampleValue (const Voice& voice) const
    {
        if (voice.data == nullptr || voice.data->getNumSamples() == 0)
            return 0.0f;
        const auto& buffer = *voice.data;
        if (buffer.getNumSamples() == 0)
            return 0.0f;

        const auto pos = juce::jlimit (0.0f, (float) buffer.getNumSamples() - 1.001f, voice.samplePos);
        const auto idx = (int) pos;
        const auto frac = pos - (float) idx;
        const auto idx2 = juce::jmin (idx + 1, buffer.getNumSamples() - 1);

        const auto ch0 = buffer.getReadPointer (0);
        const auto ch1 = buffer.getNumChannels() > 1 ? buffer.getReadPointer (1) : ch0;
        const auto a = 0.5f * (ch0[idx] + ch1[idx]);
        const auto b = 0.5f * (ch0[idx2] + ch1[idx2]);
        return a + (b - a) * frac;
    }

    float synthValue (DrumLane lane, int sample, int length) const
    {
        const auto t = (float) sample / (float) sr;
        const auto x = (float) sample / (float) juce::jmax (1, length);
        const auto env = juce::jlimit (0.0f, 1.0f, std::pow (1.0f - x, 2.0f));

        switch (lane)
        {
            case DrumLane::kick:
            {
                const auto pitchRatio = std::pow (2.0f, lanePitch[(size_t) DrumLane::kick] / 12.0f);
                const auto freq = (44.0f + 70.0f * std::exp (-t * 34.0f)) * pitchRatio;
                const auto body = std::sin (2.0f * juce::MathConstants<float>::pi * freq * t);
                const auto click = sample < 32 ? 0.35f * (1.0f - (float) sample / 32.0f) : 0.0f;
                return std::tanh ((body * env * 1.65f) + click) * 0.82f;
            }

            case DrumLane::snare:
                return noise (sample * 17) * env * 0.48f
                       + std::sin (2.0f * juce::MathConstants<float>::pi * 185.0f * t) * env * 0.2f;

            case DrumLane::clap:
            {
                const auto burst = clapEnvelope (sample);
                return noise (sample * 31 + 7) * burst * 0.62f;
            }

            case DrumLane::openHat:
            {
                const auto brightNoise = noise (sample * 53 + 13) - noise (sample * 29 + 3) * 0.55f;
                return brightNoise * std::pow (1.0f - x, 2.2f) * 0.24f;
            }

            case DrumLane::closedHat:
            {
                const auto brightNoise = noise (sample * 53 + 13) - noise (sample * 29 + 3) * 0.55f;
                return brightNoise * std::pow (1.0f - x, 5.0f) * 0.28f;
            }

            case DrumLane::crash:
                return noise (sample * 41 + 17) * std::pow (1.0f - x, 1.4f) * 0.32f;

            case DrumLane::percussion:
                return noise (sample * 23 + 11) * env * 0.28f
                       + std::sin (2.0f * juce::MathConstants<float>::pi * 420.0f * t) * env * 0.18f;

            case DrumLane::extra1:
            case DrumLane::extra2:
            case DrumLane::extra3:
            case DrumLane::extra4:
                return noise (sample * 37 + 5) * env * 0.25f;

            case DrumLane::rim:
                return (std::sin (2.0f * juce::MathConstants<float>::pi * 1650.0f * t) * 0.35f + noise (sample * 19 + 3) * 0.2f)
                       * std::pow (1.0f - x, 6.0f);

            case DrumLane::shaker:
                return (noise (sample * 61 + 9) - noise (sample * 43 + 1) * 0.6f) * std::sin (juce::MathConstants<float>::pi * x) * 0.22f;

            case DrumLane::tom:
            {
                const auto freq = (110.0f + 60.0f * std::exp (-t * 20.0f)) * std::pow (2.0f, lanePitch[(size_t) DrumLane::tom] / 12.0f);
                return std::sin (2.0f * juce::MathConstants<float>::pi * freq * t) * env * 0.7f;
            }

            case DrumLane::count:
                break;
        }

        return 0.0f;
    }

    int syntheticLength (DrumLane lane) const
    {
        switch (lane)
        {
            case DrumLane::kick:         return (int) (sr * 0.32);
            case DrumLane::clap:         return (int) (sr * 0.20);
            case DrumLane::snare:        return (int) (sr * 0.16);
            case DrumLane::openHat:      return (int) (sr * 0.28);
            case DrumLane::closedHat:    return (int) (sr * 0.075);
            case DrumLane::crash:        return (int) (sr * 0.70);
            case DrumLane::percussion:   return (int) (sr * 0.18);
            case DrumLane::extra1:
            case DrumLane::extra2:
            case DrumLane::extra3:
            case DrumLane::extra4:       return (int) (sr * 0.16);
            case DrumLane::rim:          return (int) (sr * 0.06);
            case DrumLane::shaker:       return (int) (sr * 0.09);
            case DrumLane::tom:          return (int) (sr * 0.35);
            case DrumLane::count:        break;
        }

        return (int) (sr * 0.1);
    }

    float defaultVelocity (DrumLane lane, int step) const
    {
        switch (lane)
        {
            case DrumLane::kick:         return 1.0f;   // every kick you click is full (Sam 18 Dec: beats 2 + 4 came out quieter)
            case DrumLane::clap:         return 0.92f;
            case DrumLane::snare:        return 0.30f;
            case DrumLane::openHat:      return 0.70f;
            case DrumLane::closedHat:    return step % 4 == 1 ? 0.56f : 0.42f;
            case DrumLane::crash:        return 0.70f;
            case DrumLane::percussion:   return 0.55f;
            case DrumLane::extra1:
            case DrumLane::extra2:
            case DrumLane::extra3:
            case DrumLane::extra4:       return 0.55f;
            case DrumLane::rim:          return 0.50f;
            case DrumLane::shaker:       return 0.32f;
            case DrumLane::tom:          return 0.62f;
            case DrumLane::count:        break;
        }

        return 0.7f;
    }

    float ampEnvelope (DrumLane lane, int sample, int length) const
    {
        const auto attackAmount = laneAttackMs[(size_t) lane] / 100.0f;
        const auto lengthPercent = juce::jlimit (5.0f, 100.0f, laneDecayMs[(size_t) lane]);
        const auto fadeSamples = juce::jmax (16, (int) (sr * laneReleaseMs[(size_t) lane] / 1000.0f));
        const auto keepSamples = juce::jlimit (fadeSamples, length, (int) std::round ((float) length * lengthPercent / 100.0f));

        if (sample >= keepSamples)
            return 0.0f;

        float env = 1.0f;
        const auto declickSamples = juce::jmax (1, (int) std::round (sr * 0.001));
        if (sample < declickSamples)
            env *= (float) sample / (float) declickSamples;

        const auto fadeStart = juce::jmax (0, keepSamples - fadeSamples);
        if (sample >= fadeStart)
            env *= juce::jlimit (0.0f, 1.0f, (float) (keepSamples - sample) / (float) fadeSamples);

        const auto transientSamples = juce::jmax (1, (int) (sr * 0.022));
        if (sample < transientSamples)
        {
            const auto phase = 1.0f - (float) sample / (float) transientSamples;
            env *= juce::jlimit (0.15f, 1.75f, 1.0f + attackAmount * 0.75f * phase);
        }
        else if (attackAmount > 0.0f)
        {
            env *= juce::jlimit (0.55f, 1.0f, 1.0f - attackAmount * 0.18f);
        }

        return env;
    }

 public:   // the note map (tests check it)
    // 2.2.0 (Sam, 8 Dec): white keys from C1 in the on-screen lane order, so the piano roll reads like the grid
    // (upside down): kick C1, clap D1, snare E1, closed hat F1, open hat G1, rim A1, shaker B1, tom C2,
    // perc D2, crash E2, extras F2 G2 A2 B2.
    static int midiNoteForLane (DrumLane lane)
    {
        switch (lane)
        {
            case DrumLane::kick:       return 36;
            case DrumLane::clap:       return 38;
            case DrumLane::snare:      return 40;
            case DrumLane::closedHat:  return 41;
            case DrumLane::openHat:    return 43;
            case DrumLane::rim:        return 45;
            case DrumLane::shaker:     return 47;
            case DrumLane::tom:        return 48;
            case DrumLane::percussion: return 50;
            case DrumLane::crash:      return 52;
            case DrumLane::extra1:     return 53;
            case DrumLane::extra2:     return 55;
            case DrumLane::extra3:     return 57;
            case DrumLane::extra4:     return 59;
            case DrumLane::count:      break;
        }

        return 36;
    }

    // MIDI files dropped in as a pattern: the same map as MIDI IN (old exports and GM files still land right);
    // anything else goes to extra 1, as before.
    static DrumLane laneForMidiNote (int note)
    {
        const auto l = laneForLiveNote (note);
        return l >= 0 ? (DrumLane) l : DrumLane::extra1;
    }

 private:
    static juce::String detectKey (const juce::File& file, const juce::AudioBuffer<float>& buffer, double sampleRate)
    {
        const auto fromName = detectKeyFromName (file.getFileNameWithoutExtension());
        if (fromName.isNotEmpty())
            return fromName;

        const auto hz = estimateFundamentalHz (buffer, sampleRate);
        if (hz <= 0.0f)
            return {};

        static constexpr const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const auto midi = (int) std::round (69.0f + 12.0f * std::log2 (hz / 440.0f));
        return names[positiveModulo (midi, 12)];
    }

    static juce::String detectKeyFromName (juce::String name)
    {
        const auto upper = name.toUpperCase();
        static constexpr const char* keys[] = { "C#", "D#", "F#", "G#", "A#", "C", "D", "E", "F", "G", "A", "B" };

        for (auto* key : keys)
        {
            const auto token = juce::String (key);
            if (upper.endsWith (" - " + token) || upper.endsWith (" " + token) || upper.contains (" - " + token + " "))
                return token;
        }

        return {};
    }

    static juce::String transposedKeyName (const juce::String& key, float semitones)
    {
        if (key.isEmpty())
            return "Key ?";

        static constexpr const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        for (int i = 0; i < 12; ++i)
        {
            if (key == names[i])
            {
                const auto shifted = positiveModulo (i + (int) std::round (semitones), 12);
                return names[shifted];
            }
        }

        return key;
    }

    static float estimateFundamentalHz (const juce::AudioBuffer<float>& buffer, double sampleRate)
    {
        if (buffer.getNumSamples() < 64 || sampleRate <= 0.0)
            return 0.0f;

        const auto* data = buffer.getReadPointer (0);
        const auto maxSamples = juce::jmin (buffer.getNumSamples(), (int) (sampleRate * 0.18));
        int crossings = 0;
        float last = data[0];

        for (int i = 1; i < maxSamples; ++i)
        {
            const auto v = data[i];
            if ((last <= 0.0f && v > 0.0f) || (last >= 0.0f && v < 0.0f))
                ++crossings;
            last = v;
        }

        const auto seconds = (float) maxSamples / (float) sampleRate;
        const auto hz = (float) crossings / (2.0f * seconds);
        return hz >= 25.0f && hz <= 220.0f ? hz : 0.0f;
    }

    static int positiveModulo (int value, int modulo)
    {
        return ((value % modulo) + modulo) % modulo;
    }

    static float pseudoRandom01 (int seed)
    {
        auto x = (uint32_t) seed * 747796405u + 2891336453u;
        x = ((x >> ((x >> 28u) + 4u)) ^ x) * 277803737u;
        x = (x >> 22u) ^ x;
        return (float) x / (float) std::numeric_limits<uint32_t>::max();
    }

    static float noise (int seed)
    {
        return pseudoRandom01 (seed) * 2.0f - 1.0f;
    }

    float clapEnvelope (int sample) const
    {
        const auto ms = (float) sample * 1000.0f / (float) sr;
        const auto burst = (ms < 8.0f || (ms > 16.0f && ms < 24.0f) || (ms > 33.0f && ms < 48.0f)) ? 1.0f : 0.45f;
        return burst * std::exp (-ms / 70.0f);
    }
};
