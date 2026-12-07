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

// A block that runs over the cycle end: the wrapped kick fires on the wrap sample (not a block late), and the next
// block (host now reports loop start + the overshoot) doesn't fire it again.
bool loopEndWrapFiresKickOnTheWrapSample()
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

    int first = -1;
    for (int i = 0; i < buffer.getNumSamples() && first < 0; ++i)
        if (std::abs (buffer.getSample (0, i)) > 1.0e-7f)
            first = i - 1;   // 1 ms declick: the hit's own first sample is 0
    if (first < 255 || first > 257 || engine.getTriggerCount() != 1)
    {
        juce::Logger::writeToLog ("  wrapped kick at sample " + juce::String (first) + " (want 256), triggers "
                                  + juce::String ((int) engine.getTriggerCount()));
        return false;
    }

    position.setPpqPosition (768.0 / samplesPerQuarter);
    engine.render (buffer, midi, &position, true);
    if (engine.getTriggerCount() != 1)
    {
        juce::Logger::writeToLog ("  wrapped kick fired again in the next block");
        return false;
    }

    return true;
}

// ── Cycle playback (Logic-style): the host wraps from loop end to loop start mid-block and only reports the new
// ppq at the start of the next block. Every hit must still land where it would in straight playback.
struct HostSim
{
    double sr = 44100.0, bpm = 128.0;
    double loopStartPpq = 0.0, loopEndPpq = 4.0;
    bool looping = true;
    bool splitAtLoopEnd = false;   // some hosts end the block exactly at the cycle end

    // Renders totalSamples from startPpq in host-sized blocks into out (mono sum of channel 0).
    void run (DrumEngine& engine, int blockSize, int totalSamples, double startPpq, std::vector<float>& out) const
    {
        const auto spq = sr * 60.0 / bpm;
        const auto loopStart = loopStartPpq * spq, loopEnd = loopEndPpq * spq;
        auto pos = startPpq * spq;
        out.assign ((size_t) totalSamples, 0.0f);
        juce::AudioBuffer<float> block (2, blockSize);
        juce::MidiBuffer midi;
        for (int done = 0; done < totalSamples;)
        {
            auto len = juce::jmin (blockSize, totalSamples - done);
            if (looping && splitAtLoopEnd && pos < loopEnd)
                len = juce::jmax (1, juce::jmin (len, (int) std::ceil (loopEnd - pos - 1.0e-9)));
            juce::AudioPlayHead::PositionInfo p;
            p.setBpm (bpm);
            p.setIsPlaying (true);
            p.setIsLooping (looping);
            p.setLoopPoints (juce::AudioPlayHead::LoopPoints { loopStartPpq, loopEndPpq });
            p.setPpqPosition (pos / spq);
            juce::AudioBuffer<float> view (block.getArrayOfWritePointers(), 2, 0, len);
            engine.render (view, midi, &p, true);
            std::copy (view.getReadPointer (0), view.getReadPointer (0) + len, out.begin() + done);
            done += len;
            pos += len;
            if (looping && pos >= loopEnd && pos - len < loopEnd)
                pos = loopStart + (pos - loopEnd);
        }
    }
};

void setupEmpty (DrumEngine& engine, int bars)
{
    engine.prepare (44100.0, 2048);
    engine.setPatternBars (bars);
    engine.applyStylePattern (GrooveStyle::house);
    for (int lane = 0; lane < DrumEngine::laneCount; ++lane)
        for (int step = 0; step < DrumEngine::maxSteps; ++step)
            engine.setStep ((DrumLane) lane, step, false, 0.0f);
}

// first sample of each hit (sample after silence of >= 64 samples), minus 1 for the 1 ms declick ramp's 0 at sample 0
std::vector<int> onsets (const std::vector<float>& x)
{
    std::vector<int> result;
    int quiet = 1000;
    for (int i = 0; i < (int) x.size(); ++i)
    {
        if (std::abs (x[(size_t) i]) > 1.0e-7f)
        {
            if (quiet >= 64)
                result.push_back (i - 1);
            quiet = 0;
        }
        else
            ++quiet;
    }
    return result;
}

bool cycleWrapIsSampleAccurate()
{
    const int blockSizes[] { 128, 512, 1024, 1037 };
    const double bpms[] { 128.0, 123.0 };
    constexpr int cycles = 6;
    double worstLate = 0.0, worstEarly = 0.0;
    double worstHatErr = 0.0;
    int countErrors = 0, cases = 0;

    for (auto split : { false, true })
    for (auto bars : { 1, 2 })
    for (auto bpm : bpms)
    for (auto bs : blockSizes)
    {
        HostSim host;
        host.bpm = bpm;
        host.loopStartPpq = bars == 1 ? 4.0 : 0.0;   // 1-bar cycle over bar 2, 2-bar cycle over bars 1-2
        host.loopEndPpq = host.loopStartPpq + 4.0 * bars;
        host.splitAtLoopEnd = split;
        const auto sps = (60.0 / bpm / 4.0) * host.sr;
        const auto loopLen = 16.0 * bars * sps;
        const auto total = (int) std::ceil (loopLen * cycles);
        const auto startStep = (int) std::llround (host.loopStartPpq * 4.0);

        // kick on the cycle's first step (short, so every hit is a separate onset); swung open hat on the last step
        DrumEngine engine;
        setupEmpty (engine, bars);
        const auto patternSteps = bars * 16;
        engine.setStep (DrumLane::kick, startStep % patternSteps, true, 1.0f);
        engine.setStep (DrumLane::openHat, (startStep + patternSteps - 1) % patternSteps, true, 0.8f);
        engine.setLaneDecayMs (DrumLane::kick, 5.0f);
        engine.setLaneDecayMs (DrumLane::openHat, 5.0f);
        engine.setSwing (0.9f);   // max swing: the last step's hat lands 0.405 steps late

        std::bitset<DrumEngine::laneCount> onlyKick, onlyHat;
        onlyKick.set(); onlyKick.reset ((size_t) DrumLane::kick);
        onlyHat.set(); onlyHat.reset ((size_t) DrumLane::openHat);

        // pass 1: count every trigger (kick + hat), pass 2/3: kick-only / hat-only timing
        std::vector<float> out;
        host.run (engine, bs, total, host.loopStartPpq, out);
        const auto triggers = (int) engine.getTriggerCount();
        const auto expectedTriggers = 2 * cycles;   // hat of the last cycle lands before total too

        engine.setMuteMask (onlyKick); engine.reset();
        host.run (engine, bs, total, host.loopStartPpq, out);
        const auto kicks = onsets (out);
        engine.setMuteMask (onlyHat); engine.reset();
        host.run (engine, bs, total, host.loopStartPpq, out);
        const auto hats = onsets (out);
        engine.setMuteMask ({});

        ++cases;
        bool ok = triggers == expectedTriggers && (int) kicks.size() == cycles && (int) hats.size() == cycles;
        double caseLate = 0.0, caseEarly = 0.0, caseHat = 0.0;
        for (int c = 0; c < juce::jmin (cycles, (int) kicks.size()); ++c)
        {
            const auto err = (double) kicks[(size_t) c] - c * loopLen;
            caseLate = juce::jmax (caseLate, err);
            caseEarly = juce::jmin (caseEarly, err);
        }
        for (int c = 0; c < juce::jmin (cycles, (int) hats.size()); ++c)
        {
            const auto ideal = c * loopLen + (patternSteps - 1) * sps + std::round (0.9 * 0.45 * sps);
            caseHat = juce::jmax (caseHat, std::abs ((double) hats[(size_t) c] - ideal));
        }
        worstLate = juce::jmax (worstLate, caseLate);
        worstEarly = juce::jmin (worstEarly, caseEarly);
        worstHatErr = juce::jmax (worstHatErr, caseHat);
        ok = ok && caseLate <= 1.0 && caseEarly >= -1.0 && caseHat <= 1.0;
        if (! ok)
        {
            ++countErrors;
            std::printf ("  cycle %s bars=%d bpm=%.0f block=%d: triggers %d/%d kicks %d hats %d downbeat err %+.1f..%+.1f hat err %.1f\n",
                         split ? "split" : "mid-block", bars, bpm, bs, triggers, expectedTriggers, (int) kicks.size(),
                         (int) hats.size(), caseEarly, caseLate, caseHat);
        }
    }

    std::printf ("  CYCLE TIMING: %d cases, %d failing; downbeat after wrap worst late %+.1f / early %+.1f samples; swung last-step hat worst err %.1f samples\n",
                 cases, countErrors, worstLate, worstEarly, worstHatErr);
    return countErrors == 0;
}

// A full house pattern (swing, long kick, open hats) in cycle mode vs the same pattern played straight:
// a 1-bar pattern in a 1-bar cycle must sound identical. Also the biggest sample-to-sample step near each wrap.
bool cycleMatchesStraightPlayback()
{
    double worstResidual = 0.0, worstJumpAtWrap = 0.0, worstJumpElsewhere = 0.0;
    bool ok = true;
    for (auto split : { false, true })
    for (auto bs : { 128, 512, 1024, 1037 })
    {
        HostSim cyc;  cyc.loopStartPpq = 0.0; cyc.loopEndPpq = 4.0; cyc.splitAtLoopEnd = split;
        HostSim lin = cyc; lin.looping = false;
        const auto sps = (60.0 / cyc.bpm / 4.0) * cyc.sr;
        const auto loopLen = 16.0 * sps;
        const auto total = (int) std::ceil (loopLen * 6);

        auto make = [] (DrumEngine& e)
        {
            e.prepare (44100.0, 2048);
            e.setPatternBars (1);
            e.applyStylePattern (GrooveStyle::house);
            e.setStep (DrumLane::openHat, 14, true, 0.9f);   // rings over the cycle end
            e.setStep (DrumLane::kick, 15, true, 0.8f);       // swung kick on the last step, still ringing at the wrap
            e.setSwing (0.5f);
        };
        DrumEngine a, b;
        make (a); make (b);
        std::vector<float> yc, yl;
        cyc.run (a, bs, total, 0.0, yc);
        lin.run (b, bs, total, 0.0, yl);

        double residual = 0.0, jumpWrap = 0.0, jumpElse = 0.0;
        for (int i = 1; i < total; ++i)
        {
            residual = juce::jmax (residual, (double) std::abs (yc[(size_t) i] - yl[(size_t) i]));
            const auto d = (double) std::abs (yc[(size_t) i] - yc[(size_t) i - 1]);
            const auto phase = std::fmod ((double) i, loopLen);
            const bool nearWrap = i > loopLen / 2 && (phase < 48.0 || phase > loopLen - 48.0);
            (nearWrap ? jumpWrap : jumpElse) = juce::jmax (nearWrap ? jumpWrap : jumpElse, d);
        }
        std::printf ("  CYCLE vs STRAIGHT %s block=%d: max residual %.4f, max sample step near wrap %.4f vs elsewhere %.4f\n",
                     split ? "split" : "mid-block", bs, residual, jumpWrap, jumpElse);
        worstResidual = juce::jmax (worstResidual, residual);
        worstJumpAtWrap = juce::jmax (worstJumpAtWrap, jumpWrap);
        worstJumpElsewhere = juce::jmax (worstJumpElsewhere, jumpElse);
    }
    ok = worstResidual < 1.0e-3 && worstJumpAtWrap <= worstJumpElsewhere;
    return ok;
}

// Relocating the playhead (or stopping) while a long kick rings: the kick fades out instead of being cut.
bool relocateFadesRingingVoices()
{
    DrumEngine engine;
    setupEmpty (engine, 1);
    engine.setStep (DrumLane::kick, 0, true, 1.0f);
    juce::AudioBuffer<float> buffer (2, 1024);
    juce::MidiBuffer midi;
    juce::AudioPlayHead::PositionInfo p;
    p.setBpm (128.0);
    p.setIsPlaying (true);
    const auto spq = 44100.0 * 60.0 / 128.0;
    std::vector<float> y;
    for (int blk = 0; blk < 4; ++blk)
    {
        p.setPpqPosition (blk == 3 ? 2.1 : blk * 1024.0 / spq);   // block 3 jumps to an empty part of the bar
        engine.render (buffer, midi, &p, true);
        y.insert (y.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + 1024);
    }
    double tail = 0.0, atJump = 0.0;
    for (int i = 1500; i < 3072; ++i) tail = juce::jmax (tail, (double) std::abs (y[(size_t) i] - y[(size_t) i - 1]));
    for (int i = 3072; i < 4096; ++i) atJump = juce::jmax (atJump, (double) std::abs (y[(size_t) i] - y[(size_t) i - 1]));

    // stop while ringing
    engine.reset();
    std::vector<float> z;
    for (int blk = 0; blk < 4; ++blk)
    {
        p.setIsPlaying (blk < 3);
        p.setPpqPosition (blk * 1024.0 / spq);
        engine.render (buffer, midi, &p, true);
        z.insert (z.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + 1024);
    }
    double atStop = 0.0;
    for (int i = 3072; i < 4096; ++i) atStop = juce::jmax (atStop, (double) std::abs (z[(size_t) i] - z[(size_t) i - 1]));

    std::printf ("  RELOCATE/STOP: kick tail max sample step %.4f; at relocate %.4f; at stop %.4f\n", tail, atJump, atStop);
    return atJump <= tail * 1.5 && atStop <= tail * 1.5;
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

    if (! loopEndWrapFiresKickOnTheWrapSample())
    {
        juce::Logger::writeToLog ("FAIL loop-end wrap fires kick on the wrap sample");
        ++failures;
    }
    else
    {
        juce::Logger::writeToLog ("PASS loop-end wrap fires kick on the wrap sample");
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

    for (auto [fn, name] : { std::pair<bool (*)(), const char*> { cycleWrapIsSampleAccurate, "cycle wrap sample-accurate" },
                             { cycleMatchesStraightPlayback, "cycle matches straight playback" },
                             { relocateFadesRingingVoices, "relocate / stop fades ringing voices" } })
    {
        const auto ok = fn();
        juce::Logger::writeToLog (juce::String (ok ? "PASS " : "FAIL ") + name);
        if (! ok)
            ++failures;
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
