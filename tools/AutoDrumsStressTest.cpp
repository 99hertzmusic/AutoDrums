#include <JuceHeader.h>
#include <bitset>
#ifndef AUTODRUMS_BEFORE_212_FIX
 #define AUTODRUMS_TEST_HOOKS 1
#endif
#include "../Source/DrumEngine.h"

#ifdef AUTODRUMS_BEFORE_212_FIX   // builds the tests against the first 2.1.2 engine for before/after numbers
 #define SET_OFFLINE(engine, offline) juce::ignoreUnused (engine, offline)
#else
 #define SET_OFFLINE(engine, offline) (engine).setNonRealtime (offline)
#endif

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
    bool wraps = true;             // false: reports the cycle but renders straight on past its end (bounce + tail)
    bool nonRealtime = false;      // offline render (bounce)
    bool boundaryWrap = false;     // wraps only at a block boundary, boundaryOffset samples after (+) / before (-) the loop end
    int boundaryOffset = 0;
    bool landExact = false;        // boundary wrap lands exactly on loop start (else loop start + the overshoot)

    // Renders totalSamples from startPpq in host-sized blocks into out (mono sum of channel 0).
    void run (DrumEngine& engine, int blockSize, int totalSamples, double startPpq, std::vector<float>& out) const
    {
        const auto spq = sr * 60.0 / bpm;
        const auto loopStart = loopStartPpq * spq, loopEnd = loopEndPpq * spq;
        auto pos = startPpq * spq;
        out.assign ((size_t) totalSamples, 0.0f);
        juce::AudioBuffer<float> block (2, blockSize);
        juce::MidiBuffer midi;
        SET_OFFLINE (engine, nonRealtime);
        const auto wrapAt = loopEnd + (boundaryWrap ? boundaryOffset : 0);
        for (int done = 0; done < totalSamples;)
        {
            auto len = juce::jmin (blockSize, totalSamples - done);
            if (looping && wraps && (splitAtLoopEnd || boundaryWrap) && pos < wrapAt)
            {
                const auto rem = (int) std::ceil (wrapAt - pos - 1.0e-9);
                len = juce::jmax (1, juce::jmin (len, rem));
                if (boundaryWrap && rem > blockSize && rem < 2 * blockSize)
                    len = rem - blockSize;   // so that exactly one block runs from before the loop end to the wrap
            }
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
            if (! looping || ! wraps)
                continue;
            if (boundaryWrap)
            {
                if (pos >= wrapAt && pos - len < wrapAt)
                    pos = landExact ? loopStart : loopStart + juce::jmax (0.0, pos - loopEnd);
            }
            else if (pos >= loopEnd && pos - len < loopEnd)
                pos = loopStart + std::fmod (pos - loopEnd, loopEnd - loopStart);   // a cycle shorter than a block wraps more than once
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

    // the 4 ms fade (176 samples) must reach silence: nothing left 4 ms + a small margin after the jump / stop
    double leftAfterJump = 0.0, leftAfterStop = 0.0;
    for (int i = 3072 + 176 + 16; i < 4096; ++i)
    {
        leftAfterJump = juce::jmax (leftAfterJump, (double) std::abs (y[(size_t) i]));
        leftAfterStop = juce::jmax (leftAfterStop, (double) std::abs (z[(size_t) i]));
    }
    std::printf ("  RELOCATE/STOP: kick tail max sample step %.4f; at relocate %.4f; at stop %.4f; left 4 ms after: relocate %.7f, stop %.7f\n",
                 tail, atJump, atStop, leftAfterJump, leftAfterStop);
    return atJump <= tail * 1.5 && atStop <= tail * 1.5 && leftAfterJump < 1.0e-6 && leftAfterStop < 1.0e-6;
}

// ── 2.1.2 review fixes ───────────────────────────────────────────────────────────────────────────────────────────────

std::bitset<DrumEngine::laneCount> muteAllBut (DrumLane keep)
{
    std::bitset<DrumEngine::laneCount> m;
    m.set();
    m.reset ((size_t) keep);
    return m;
}

int countOnsets (const std::vector<float>& y) { return (int) onsets (y).size(); }

double maxAbs (const std::vector<float>& y, int from, int to)
{
    double m = 0.0;
    for (int i = juce::jmax (0, from); i < juce::jmin ((int) y.size(), to); ++i)
        m = juce::jmax (m, (double) std::abs (y[(size_t) i]));
    return m;
}

double maxDiff (const std::vector<float>& a, const std::vector<float>& b, int from = 0, int to = INT_MAX)
{
    double m = 0.0;
    for (int i = juce::jmax (0, from); i < std::min ({ (int) a.size(), (int) b.size(), to }); ++i)
        m = juce::jmax (m, (double) std::abs (a[(size_t) i] - b[(size_t) i]));
    return m;
}

// A bounce with cycle on and a tail: the host reports the cycle (0-4 ppq) but renders straight on past its end.
// 2-bar pattern, so bar 2's step 16 (clap) is not the cycle's first step (kick): a wrong fold would show as a stray kick.
bool bouncePastLoopEndPlaysStraight()
{
    bool ok = true;
    for (auto bs : { 512, 1024, 1037, 4096 })
    {
        auto make = [] (DrumEngine& e)
        {
            setupEmpty (e, 2);
            e.setStep (DrumLane::kick, 0, true, 1.0f);
            e.setStep (DrumLane::clap, 16, true, 1.0f);
            e.setStep (DrumLane::openHat, 15, true, 0.8f);   // swung, rings over the loop end
            e.setLaneDecayMs (DrumLane::clap, 5.0f);
            e.setSwing (0.6f);
        };
        HostSim straight; straight.looping = false;
        HostSim off; off.loopEndPpq = 4.0; off.wraps = false; off.nonRealtime = true;
        HostSim rt = off; rt.nonRealtime = false;
        const auto sps = (60.0 / straight.bpm / 4.0) * straight.sr;
        const auto total = (int) std::ceil (48.0 * sps);   // 3 bars: the cycle, then 2 bars of tail

        DrumEngine a, b, c;
        make (a); make (b); make (c);
        std::vector<float> ys, yo, yr, yr2, ysClap, yrClap, ysKick, yrKick;
        straight.run (a, bs, total, 0.0, ys);
        const auto straightTriggers = (int) a.getTriggerCount();
        off.run (b, bs, total, 0.0, yo);
        const auto offTriggers = (int) b.getTriggerCount();
        const auto offResidual = maxDiff (ys, yo);

        // realtime host that reports a cycle but plays on (e.g. realtime bounce): one provisional fold, then straight
        rt.run (c, bs, total, 0.0, yr);
        const auto rtTriggers = (int) c.getTriggerCount();
        const auto loopEnd = (int) std::ceil (16.0 * sps);
        const auto nextBlock = ((loopEnd + bs - 1) / bs) * bs;   // where the host's next block starts
        a.setMuteMask (muteAllBut (DrumLane::clap)); a.reset(); straight.run (a, bs, total, 0.0, ysClap);
        c.setMuteMask (muteAllBut (DrumLane::clap)); c.reset(); rt.run (c, bs, total, 0.0, yrClap);
        a.setMuteMask (muteAllBut (DrumLane::kick)); a.reset(); straight.run (a, bs, total, 0.0, ysKick);
        c.setMuteMask (muteAllBut (DrumLane::kick)); c.reset(); rt.run (c, bs, total, 0.0, yrKick);
        const auto clapS = onsets (ysClap), clapR = onsets (yrClap);
        const auto clapLate = clapS.empty() || clapR.empty() ? 1.0e9 : (double) (clapR[0] - clapS[0]);
        const auto strayAfter = maxDiff (ysKick, yrKick, nextBlock + 176 + 32, (int) std::floor (32.0 * sps));
        // the engine has now learnt this host plays on: a second pass (transport restarted) is exactly straight
        c.setMuteMask ({});
        {
            juce::AudioBuffer<float> stop (2, 64); juce::MidiBuffer m; juce::AudioPlayHead::PositionInfo p;
            p.setIsPlaying (false); c.render (stop, m, &p, true);
        }
        HostSim rtRun2 = rt;
        rtRun2.run (c, bs, total, 0.0, yr2);
        const auto rt2Residual = maxDiff (ys, yr2);

        std::printf ("  BOUNCE PAST LOOP END block=%d: offline residual %.6f, triggers %d/%d; realtime (cycle reported, host plays on): "
                     "triggers %d (stray %d), step 16 late %+.0f samples, stray kick after next block+fade %.6f, 2nd pass residual %.6f\n",
                     bs, offResidual, offTriggers, straightTriggers, rtTriggers, rtTriggers - straightTriggers, clapLate, strayAfter, rt2Residual);
        ok = ok && offResidual < 1.0e-6 && offTriggers == straightTriggers
                && rtTriggers <= straightTriggers + 1 && clapLate >= 0.0 && clapLate <= bs
                && strayAfter < 1.0e-6 && rt2Residual < 1.0e-6;
    }
    return ok;
}

// A host that only wraps at block boundaries, a few samples before / after the loop end, at 4096-sample blocks and
// 175 BPM (blocks longer than a step): counts as the cycle going round (no fade, tails ring, swung hat kept).
bool blockBoundaryWrapIsNotARelocate()
{
    bool ok = true;
    int cases = 0, failing = 0;
    double weakestTail = 1.0e9;
    for (auto offline : { false, true })
    for (auto k : { -3900, -40, -8, -3, 3, 8, 40, 3900 })   // +-3900: more than a step (3780), less than a block
    for (auto exact : { true, false })
    {
        HostSim host;
        host.bpm = 175.0; host.loopStartPpq = 0.0; host.loopEndPpq = 4.0;
        host.boundaryWrap = true; host.boundaryOffset = k; host.landExact = exact; host.nonRealtime = offline;
        const auto sps = (60.0 / host.bpm / 4.0) * host.sr;   // 3780 samples
        const auto loopLen = (int) std::llround (16.0 * sps);
        const auto hostCycle = (exact || k < 0) ? loopLen + k : loopLen;
        constexpr int cycles = 6;
        const auto total = cycles * hostCycle + 600;

        DrumEngine e;
        setupEmpty (e, 1);
        e.setStep (DrumLane::kick, 14, true, 1.0f);     // long (320 ms), still ringing at the wrap
        e.setStep (DrumLane::clap, 0, true, 1.0f);      // the cycle's downbeat
        e.setStep (DrumLane::openHat, 15, true, 0.8f);  // swung last step
        e.setLaneDecayMs (DrumLane::clap, 5.0f);
        e.setLaneDecayMs (DrumLane::openHat, 5.0f);
        e.setSwing (0.9f);

        std::vector<float> y, yCrash, yClap, yHat;
        host.run (e, 4096, total, 0.0, y);
        const auto triggers = (int) e.getTriggerCount();
        e.setMuteMask (muteAllBut (DrumLane::kick)); e.reset(); host.run (e, 4096, total, 0.0, yCrash);
        e.setMuteMask (muteAllBut (DrumLane::clap)); e.reset(); host.run (e, 4096, total, 0.0, yClap);
        e.setMuteMask (muteAllBut (DrumLane::openHat)); e.reset(); host.run (e, 4096, total, 0.0, yHat);
        e.setMuteMask ({});

        // a fade would make the kick silent 176 samples after the wrap: compare its level just after vs just before
        double tail = 1.0e9;
        for (int c = 1; c < cycles; ++c)
        {
            const auto w = c * hostCycle;
            const auto pre = maxAbs (yCrash, w - 400, w - 200);
            tail = juce::jmin (tail, pre > 1.0e-7 ? maxAbs (yCrash, w + 200, w + 400) / pre : 0.0);
        }
        weakestTail = juce::jmin (weakestTail, tail);
        const auto claps = countOnsets (yClap), hats = countOnsets (yHat);
        const auto hatStart = (int) std::llround (15.0 * sps + std::round (0.9 * 0.45 * sps));
        const auto hatsExpected = hatStart < loopLen + juce::jmin (0, k) ? cycles : 0;   // a host that wraps 3900 early never reaches it
        const auto expected = (cycles + 1) + cycles + hatsExpected;
        ++cases;
        const bool caseOk = triggers == expected && claps == cycles + 1 && hats == hatsExpected && tail > 0.3;
        if (! caseOk)
        {
            ++failing;
            std::printf ("  BOUNDARY-WRAP %s k=%+d %s: triggers %d/%d claps %d/%d hats %d/%d kick after/before wrap %.3f\n",
                         offline ? "offline" : "realtime", k, exact ? "lands on loop start" : "lands + overshoot",
                         triggers, expected, claps, cycles + 1, hats, hatsExpected, tail);
        }
        ok = ok && caseOk;
    }
    std::printf ("  BLOCK-BOUNDARY WRAP (175 BPM, 4096 blocks, +-3/8/40/3900 samples): %d cases, %d failing; kick ringing over the wrap, level after / before >= %.3f\n",
                 cases, failing, weakestTail);
    return ok;
}

// A cycle of one step or less retriggers every pass.
bool subStepCycleRetriggers()
{
    bool ok = true;
    for (auto lenPpq : { 0.25, 0.125 })
    for (auto split : { false, true })
    for (auto offline : { false, true })
    for (auto bs : { 128, 512, 1037, 4096 })
    {
        if (offline && ! split)
            continue;   // offline hosts don't wrap mid-block (and the fold is off there)
        HostSim host;
        host.loopStartPpq = 1.0; host.loopEndPpq = 1.0 + lenPpq; host.splitAtLoopEnd = split; host.nonRealtime = offline;
        const auto loopLen = lenPpq * host.sr * 60.0 / host.bpm;
        const auto total = (int) (loopLen * 20.5);
        DrumEngine e;
        setupEmpty (e, 1);
        e.setStep (DrumLane::kick, 4, true, 1.0f);
        std::vector<float> y;
        host.run (e, bs, total, host.loopStartPpq, y);
        const auto kicks = (int) e.getTriggerCount();
        if (kicks != 21)
        {
            std::printf ("  SUB-STEP CYCLE %.3f ppq %s %s block=%d: %d kicks, want 21\n", lenPpq, split ? "split" : "mid-block",
                         offline ? "offline" : "realtime", bs, kicks);
            ok = false;
        }
    }
    std::printf ("  SUB-STEP CYCLE (1/16 and 1/32 cycles, blocks 128-4096): %s\n", ok ? "every pass retriggers" : "missing retriggers");
    return ok;
}

// Loop start halfway into a step: that step (which started before the loop) never fires late at the loop start; the
// next step fires on its boundary.
bool offGridLoopStartDoesNotFireLate()
{
    bool ok = true;
    int lateKicks = 0;
    double worstHatErr = 0.0;
    for (auto split : { false, true })
    for (auto bs : { 512, 1037, 4096 })
    {
        HostSim host;
        host.loopStartPpq = 1.125; host.loopEndPpq = 2.125;   // steps 4.5 .. 8.5
        host.splitAtLoopEnd = split;
        const auto sps = (60.0 / host.bpm / 4.0) * host.sr;
        const auto loopLen = 4.0 * sps;
        const auto total = (int) (loopLen * 10.0 - 100.0);
        DrumEngine e;
        setupEmpty (e, 1);
        e.setStep (DrumLane::kick, 4, true, 1.0f);     // starts before the loop: would be 0.5 step late
        e.setStep (DrumLane::openHat, 5, true, 1.0f);
        e.setStep (DrumLane::clap, 8, true, 1.0f);
        e.setLaneDecayMs (DrumLane::openHat, 5.0f);
        e.setLaneDecayMs (DrumLane::clap, 5.0f);
        e.setSwing (0.0f);
        std::vector<float> y, yKick, yHat;
        host.run (e, bs, total, host.loopStartPpq, y);
        const auto triggers = (int) e.getTriggerCount();
        e.setMuteMask (muteAllBut (DrumLane::kick)); e.reset(); host.run (e, bs, total, host.loopStartPpq, yKick);
        e.setMuteMask (muteAllBut (DrumLane::openHat)); e.reset(); host.run (e, bs, total, host.loopStartPpq, yHat);
        const auto kicks = countOnsets (yKick);
        const auto hats = onsets (yHat);
        lateKicks += kicks;
        double hatErr = 0.0;
        for (int c = 0; c < (int) hats.size(); ++c)
            hatErr = juce::jmax (hatErr, std::abs ((double) hats[(size_t) c] - (c * loopLen + 0.5 * sps)));
        worstHatErr = juce::jmax (worstHatErr, hatErr);
        const bool caseOk = kicks == 0 && triggers == 20 && (int) hats.size() == 10 && hatErr <= 1.0;
        if (! caseOk)
            std::printf ("  OFF-GRID LOOP START %s block=%d: late kicks %d, triggers %d/20, hats %d/10, hat err %.1f\n",
                         split ? "split" : "mid-block", bs, kicks, triggers, (int) hats.size(), hatErr);
        ok = ok && caseOk;
    }
    std::printf ("  OFF-GRID LOOP START (cycle 4.5-8.5 steps): late mid-step hits %d; next-step hat worst err %.1f samples\n", lateKicks, worstHatErr);
    return ok;
}

// A relocate in the middle of a block keeps (and fades) a hit that started earlier in the same block.
bool midBlockRelocateKeepsEarlierHits()
{
   #ifdef AUTODRUMS_TEST_HOOKS
    DrumEngine e;
    setupEmpty (e, 1);
    e.setStep (DrumLane::kick, 0, true, 1.0f);
    juce::AudioBuffer<float> buffer (2, 2048);
    juce::MidiBuffer midi;
    juce::AudioPlayHead::PositionInfo p;
    p.setBpm (128.0); p.setIsPlaying (true); p.setPpqPosition (0.0);
    e.testJumpAtSample = 600;
    e.render (buffer, midi, &p, true);
    e.testJumpAtSample = -1;
    std::vector<float> y (buffer.getReadPointer (0), buffer.getReadPointer (0) + 2048);
    const auto before = maxAbs (y, 0, 600);
    const auto after = maxAbs (y, 600 + 176 + 8, 2048);
    std::printf ("  MID-BLOCK RELOCATE at sample 600: kick fired at 0 peaks %.4f before the jump, %.7f once faded\n", before, after);
    return before > 0.01 && after < 1.0e-6;
   #else
    std::printf ("  MID-BLOCK RELOCATE: n/a in this build\n");
    return true;
   #endif
}

// Stop with the generator off: ringing hits still fade out.
bool stopWithGeneratorOffFades()
{
    DrumEngine e;
    setupEmpty (e, 1);
    e.setStep (DrumLane::crash, 0, true, 1.0f);
    juce::AudioBuffer<float> buffer (2, 1024);
    juce::MidiBuffer midi;
    juce::AudioPlayHead::PositionInfo p;
    p.setBpm (128.0);
    const auto spq = 44100.0 * 60.0 / 128.0;
    std::vector<float> y;
    for (int blk = 0; blk < 4; ++blk)
    {
        p.setIsPlaying (blk < 3);
        p.setPpqPosition (blk * 1024.0 / spq);
        e.render (buffer, midi, &p, blk < 2);   // generator switched off in block 2, transport stops in block 3
        y.insert (y.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + 1024);
    }
    const auto ringing = maxAbs (y, 2048, 3072);
    const auto afterStop = maxAbs (y, 3072 + 176 + 8, 4096);
    std::printf ("  STOP WITH GENERATOR OFF: crash ringing %.4f, %.7f after stop + 4 ms\n", ringing, afterStop);
    return ringing > 1.0e-3 && afterStop < 1.0e-6;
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
                             { relocateFadesRingingVoices, "relocate / stop fades ringing voices" },
                             { bouncePastLoopEndPlaysStraight, "bounce past the loop end plays straight" },
                             { blockBoundaryWrapIsNotARelocate, "block-boundary wrap (early / late) rings on" },
                             { subStepCycleRetriggers, "cycle of a step or less retriggers" },
                             { offGridLoopStartDoesNotFireLate, "off-grid loop start doesn't fire late" },
                             { midBlockRelocateKeepsEarlierHits, "mid-block relocate keeps earlier hits" },
                             { stopWithGeneratorOffFades, "stop with the generator off fades" } })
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
