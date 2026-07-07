#include <JuceHeader.h>
#include <bitset>
#include "../Source/DrumEngine.h"

namespace
{
const char* styleName (GrooveStyle style)
{
    juce::ignoreUnused (style);
    switch (style)
    {
        case GrooveStyle::house:       return "House";
    }

    return "Unknown";
}

bool bufferIsFiniteAndAudible (const juce::AudioBuffer<float>& buffer, float& peakOut)
{
    float peak = 0.0f;
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        const auto* data = buffer.getReadPointer (ch);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            if (! std::isfinite (data[i]))
                return false;

            peak = juce::jmax (peak, std::abs (data[i]));
        }
    }

    peakOut = peak;
    return peak > 0.0001f && peak < 8.0f;
}

float bufferPeak (const juce::AudioBuffer<float>& buffer)
{
    float peak = 0.0f;
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        const auto* data = buffer.getReadPointer (ch);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
            peak = juce::jmax (peak, std::abs (data[i]));
    }

    return peak;
}

bool stoppedPlayheadMoveIsSilent()
{
    DrumEngine engine;
    engine.prepare (44100.0, 512);
    engine.setFallbackBpm (130.0);
    engine.setPatternBars (2);
    engine.applyStylePattern (GrooveStyle::house);

    juce::MidiBuffer midi;
    juce::AudioPlayHead::PositionInfo position;
    position.setBpm (130.0);
    position.setIsPlaying (false);

    for (auto ppq : { 0.0, 0.25, 1.0, 2.75, 8.0 })
    {
        juce::AudioBuffer<float> buffer (2, 512);
        position.setPpqPosition (ppq);
        engine.render (buffer, midi, &position, true);

        const auto peak = bufferPeak (buffer);
        if (peak > 0.000001f)
        {
            juce::Logger::writeToLog ("  stopped playhead rendered peak=" + juce::String (peak));
            return false;
        }
    }

    return true;
}

bool soloFilteringWorks()
{
    DrumEngine engine;
    engine.prepare (44100.0, 512);
    engine.setFallbackBpm (130.0);
    engine.setPatternBars (1);
    engine.applyStylePattern (GrooveStyle::house);

    juce::MidiBuffer midi;
    juce::AudioBuffer<float> full (2, 4096);
    engine.render (full, midi, nullptr, true);
    const auto fullStartPeak = bufferPeak (full);

    engine.reset();
    engine.setSoloLane ((int) DrumLane::closedHat);
    juce::AudioBuffer<float> hatOnly (2, 4096);
    engine.render (hatOnly, midi, nullptr, true);
    const auto hatStartPeak = bufferPeak (hatOnly);

    if (fullStartPeak < 0.0001f || hatStartPeak > 0.000001f)
    {
        juce::Logger::writeToLog ("  solo audio filter failed fullStartPeak="
                                  + juce::String (fullStartPeak)
                                  + " hatStartPeak="
                                  + juce::String (hatStartPeak));
        return false;
    }

    std::bitset<DrumEngine::laneCount> soloMask;
    soloMask.set ((size_t) DrumLane::kick);
    soloMask.set ((size_t) DrumLane::clap);
    engine.setSoloMask (soloMask);

    const auto dir = juce::File ("/private/tmp/AutoDrumsStress");
    dir.createDirectory();
    const auto midiFile = dir.getChildFile ("Solo_Kick_Clap.mid");
    if (! engine.exportMidiPattern (midiFile))
        return false;

    juce::FileInputStream midiIn (midiFile);
    juce::MidiFile exportedMidi;
    if (! midiIn.openedOk() || ! exportedMidi.readFrom (midiIn))
        return false;

    int noteOns = 0;
    for (int t = 0; t < exportedMidi.getNumTracks(); ++t)
    {
        const auto* track = exportedMidi.getTrack (t);
        if (track == nullptr)
            continue;

        for (int i = 0; i < track->getNumEvents(); ++i)
            if (track->getEventPointer (i)->message.isNoteOn())
                ++noteOns;
    }

    if (noteOns != 6)
    {
        juce::Logger::writeToLog ("  solo midi filter failed noteOns=" + juce::String (noteOns));
        return false;
    }

    return true;
}

bool loopEndDoesNotPreTriggerWrappedKick()
{
    constexpr double bpm = 130.0;
    constexpr double sr = 44100.0;
    DrumEngine engine;
    engine.prepare (sr, 1024);
    engine.setFallbackBpm (bpm);
    engine.setPatternBars (1);
    engine.applyStylePattern (GrooveStyle::house);

    for (int lane = 0; lane < DrumEngine::laneCount; ++lane)
        for (int step = 0; step < DrumEngine::maxSteps; ++step)
            engine.setStep ((DrumLane) lane, step, false, 0.0f);

    engine.setStep (DrumLane::kick, 0, true, 1.0f);

    juce::AudioPlayHead::PositionInfo position;
    position.setBpm (bpm);
    position.setIsPlaying (true);
    position.setIsLooping (true);
    position.setLoopPoints (juce::AudioPlayHead::LoopPoints { 0.0, 4.0 });

    const auto samplesPerQuarter = sr * 60.0 / bpm;
    position.setPpqPosition (4.0 - (256.0 / samplesPerQuarter));

    juce::AudioBuffer<float> buffer (2, 1024);
    juce::MidiBuffer midi;
    engine.render (buffer, midi, &position, true);

    const auto peak = bufferPeak (buffer);
    if (peak > 0.000001f)
    {
        juce::Logger::writeToLog ("  loop-end wrap pre-triggered peak=" + juce::String (peak));
        return false;
    }

    engine.reset();
    position.setPpqPosition (0.0);
    engine.render (buffer, midi, &position, true);

    const auto downbeatPeak = bufferPeak (buffer);
    if (downbeatPeak < 0.0001f)
    {
        juce::Logger::writeToLog ("  loop-start downbeat missing peak=" + juce::String (downbeatPeak));
        return false;
    }

    return true;
}

bool embeddedSampleRoundTripWorks()
{
    juce::AudioBuffer<float> source (1, 1024);
    for (int i = 0; i < source.getNumSamples(); ++i)
        source.setSample (0, i, std::sin ((float) i * 0.08f) * std::exp ((float) -i / 420.0f));

    juce::MemoryBlock sourceWav;
    {
        juce::WavAudioFormat wav;
        auto stream = std::make_unique<juce::MemoryOutputStream> (sourceWav, false);
        auto writer = std::unique_ptr<juce::AudioFormatWriter> (
            wav.createWriterFor (stream.get(), 44100.0, 1, 24, {}, 0));
        if (writer == nullptr)
            return false;

        stream.release();
        if (! writer->writeFromAudioSampleBuffer (source, 0, source.getNumSamples()))
            return false;
    }

    DrumEngine engine;
    if (! engine.loadSampleFromMemory (DrumLane::kick, sourceWav.getData(), sourceWav.getSize(), "Embedded Test A", "embedded:kick"))
        return false;

    juce::MemoryBlock exportedWav;
    if (! engine.writeSampleAsWav (DrumLane::kick, exportedWav) || exportedWav.getSize() < 256)
        return false;

    DrumEngine restored;
    if (! restored.loadSampleFromMemory (DrumLane::kick, exportedWav.getData(), exportedWav.getSize(), "Embedded Test A", "embedded:kick"))
        return false;

    return restored.hasSample (DrumLane::kick)
        && restored.getSamplePath (DrumLane::kick) == "embedded:kick"
        && restored.getSampleName (DrumLane::kick) == "Embedded Test A";
}

bool runCase (GrooveStyle style, int bars, uint32_t seed)
{
    DrumEngine engine;
    engine.prepare (44100.0, 512);
    engine.setFallbackBpm (130.0);
    engine.setPatternBars (bars);
    engine.setStyle (style);
    engine.setDensity (0.82f);
    engine.setVariation (0.55f);
    engine.setSwing (0.22f);
    engine.applyStylePattern (style);

    for (int i = 0; i < 24; ++i)
        engine.randomizeMovement (seed + (uint32_t) i * 997u);

    const auto samples = (int) std::ceil ((60.0 / 130.0) * 4.0 * 44100.0 * (double) bars);
    juce::AudioBuffer<float> buffer (2, samples);
    juce::MidiBuffer midi;
    engine.render (buffer, midi, nullptr, true);

    float peak = 0.0f;
    if (! bufferIsFiniteAndAudible (buffer, peak))
    {
        juce::Logger::writeToLog ("  render peak failed: " + juce::String (peak));
        return false;
    }

    const auto dir = juce::File ("/private/tmp/AutoDrumsStress");
    dir.createDirectory();

    const auto stem = juce::String (styleName (style)).retainCharacters ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789")
                    + "_" + juce::String (bars) + "bars";
    const auto midiFile = dir.getChildFile (stem + ".mid");
    const auto wavFile = dir.getChildFile (stem + ".wav");

    if (! engine.exportMidiPattern (midiFile) || ! midiFile.existsAsFile() || midiFile.getSize() < 48)
    {
        juce::Logger::writeToLog ("  midi export failed size=" + juce::String (midiFile.getSize()));
        return false;
    }

    juce::FileInputStream midiIn (midiFile);
    juce::MidiFile exportedMidi;
    if (! midiIn.openedOk() || ! exportedMidi.readFrom (midiIn))
    {
        juce::Logger::writeToLog ("  midi parse failed");
        return false;
    }

    bool hasSwungTiming = false;
    for (int t = 0; t < exportedMidi.getNumTracks(); ++t)
    {
        const auto* track = exportedMidi.getTrack (t);
        if (track == nullptr)
            continue;

        for (int i = 0; i < track->getNumEvents(); ++i)
        {
            const auto& event = *track->getEventPointer (i);
            if (event.message.isNoteOn() && ((int) std::round (event.message.getTimeStamp())) % 240 != 0)
                hasSwungTiming = true;
        }
    }

    if (! hasSwungTiming)
    {
        juce::Logger::writeToLog ("  midi swing timing missing");
        return false;
    }

    if (! engine.exportAudioLoop (wavFile, 130.0)
        || ! wavFile.existsAsFile()
        || wavFile.getSize() < 4096)
    {
        juce::Logger::writeToLog ("  wav export failed size=" + juce::String (wavFile.getSize()));
        return false;
    }

    return true;
}
}

int main()
{
    const GrooveStyle styles[] { GrooveStyle::house };
    const int bars[] { 1, 2, 4, 8 };

    int failures = 0;
    if (! stoppedPlayheadMoveIsSilent())
    {
        juce::Logger::writeToLog ("FAIL stopped playhead movement");
        ++failures;
    }
    else
    {
        juce::Logger::writeToLog ("PASS stopped playhead movement");
    }

    if (! soloFilteringWorks())
    {
        juce::Logger::writeToLog ("FAIL solo filtering");
        ++failures;
    }
    else
    {
        juce::Logger::writeToLog ("PASS solo filtering");
    }

    if (! loopEndDoesNotPreTriggerWrappedKick())
    {
        juce::Logger::writeToLog ("FAIL loop-end pre-trigger guard");
        ++failures;
    }
    else
    {
        juce::Logger::writeToLog ("PASS loop-end pre-trigger guard");
    }

    if (! embeddedSampleRoundTripWorks())
    {
        juce::Logger::writeToLog ("FAIL embedded sample round-trip");
        ++failures;
    }
    else
    {
        juce::Logger::writeToLog ("PASS embedded sample round-trip");
    }

    for (auto style : styles)
    {
        for (auto barCount : bars)
        {
            const auto ok = runCase (style, barCount, (uint32_t) barCount * 12345u + (uint32_t) style * 999u);
            juce::Logger::writeToLog (juce::String (ok ? "PASS " : "FAIL ") + styleName (style) + " " + juce::String (barCount) + " bars");
            if (! ok)
                ++failures;
        }
    }

    return failures == 0 ? 0 : 1;
}
