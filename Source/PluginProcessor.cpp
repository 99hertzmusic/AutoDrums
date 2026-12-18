#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BinaryData.h"
#if AUTODRUMS_HAS_RULES
 #include "RulesData.h"
#endif

namespace
{
juce::String laneDisplayName (DrumLane lane)
{
    switch (lane)
    {
        case DrumLane::kick:       return "Kick";
        case DrumLane::clap:       return "Clap";
        case DrumLane::snare:      return "Snare";
        case DrumLane::openHat:    return "Open Hat";
        case DrumLane::closedHat:  return "Closed Hat";
        case DrumLane::crash:      return "Crash";
        case DrumLane::percussion: return "Perc";
        case DrumLane::extra1:     return "Extra 1";
        case DrumLane::extra2:     return "Extra 2";
        case DrumLane::extra3:     return "Extra 3";
        case DrumLane::extra4:     return "Extra 4";
        case DrumLane::rim:        return "Rim";
        case DrumLane::shaker:     return "Shaker";
        case DrumLane::tom:        return "Tom";
        case DrumLane::count:      break;
    }

    return "Loop";
}

int firstSoloLane (const std::bitset<DrumEngine::laneCount>& mask)
{
    for (int lane = 0; lane < DrumEngine::laneCount; ++lane)
        if (mask.test ((size_t) lane))
            return lane;

    return -1;
}

juce::String safeLaneFileName (DrumLane lane)
{
    return laneDisplayName (lane).retainCharacters ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789");
}

bool loadFactorySampleForLane (DrumEngine& engine, DrumLane lane)
{
    struct FactorySample
    {
        DrumLane lane;
        const void* data;
        size_t size;
        const char* name;
    };

    const FactorySample defaults[] {
        { DrumLane::kick, BinaryData::kick_909_a_wav, BinaryData::kick_909_a_wavSize, "Kick - 909 - A" },
        { DrumLane::clap, BinaryData::clap_909_f_wav, BinaryData::clap_909_f_wavSize, "Clap - 909 - F" },
        { DrumLane::snare, BinaryData::snare_garagey_ds_wav, BinaryData::snare_garagey_ds_wavSize, "Snare - Garagey - D#" },
        { DrumLane::openHat, BinaryData::open_hat_909_a_wav, BinaryData::open_hat_909_a_wavSize, "Open Hat - 909 - A" },
        { DrumLane::closedHat, BinaryData::closed_hat_crispy_808_b_wav, BinaryData::closed_hat_crispy_808_b_wavSize, "Closed Hat - Crispy 808 - B" },
        { DrumLane::crash, BinaryData::crash_909_long_b_wav, BinaryData::crash_909_long_b_wavSize, "Crash - 909 Long - B" },
        { DrumLane::percussion, BinaryData::perc_baker_bongo_c_wav, BinaryData::perc_baker_bongo_c_wavSize, "Perc - Baker Bongo - C" },
        { DrumLane::rim, BinaryData::rim_99hz_standard_wav, BinaryData::rim_99hz_standard_wavSize, "Rim - 99Hertz Standard" },
        { DrumLane::shaker, BinaryData::shaker_99hz_mid_wav, BinaryData::shaker_99hz_mid_wavSize, "Shaker - 99Hertz Mid" },
        { DrumLane::tom, BinaryData::tom_99hz_low_wav, BinaryData::tom_99hz_low_wavSize, "Tom - 99Hertz Low Echo" }
    };

    for (const auto& item : defaults)
        if (item.lane == lane)
            return engine.loadSampleFromMemory (item.lane, item.data, item.size, item.name);

    return false;
}
}

AutoDrumsAudioProcessor::AutoDrumsAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    formats.registerBasicFormats();
    randomSeed = (uint32_t) juce::Time::currentTimeMillis() | 1u;
    setLicenceInfo (licence.check());
    licenceWatcher = std::make_unique<hz::LicenceWatcher> (licence, licenceInfo, [this] (const hz::LicenceInfo& i) { setLicenceInfo (i); });
    {
        // learned style rules: a file in the data folder wins, else the copy built into the plugin (if any)
        static const bool rulesLoaded = [] {
            if (styles::loadRules (df::DrumLibrary::dataDir().getChildFile ("style_rules.json"))) return true;
           #if AUTODRUMS_HAS_RULES
            return styles::loadRulesText (juce::String::fromUTF8 (RulesData::style_rules_json, RulesData::style_rules_jsonSize), "built in");
           #else
            return false;
           #endif
        }();
        juce::ignoreUnused (rulesLoaded);
    }
    loadDefaultSamples();
    {
        // a new instance: blank, 1 bar, no preset (Sam, 1 Dec): click steps, press RANDOM, or pick a preset
        setPatternBarsFromChoice ((int) apvts.getRawParameterValue ("bars")->load());
        for (int l = 0; l < DrumEngine::laneCount; ++l) engine.clearLaneSteps ((DrumLane) l);
        patternSeed = styles::preset (0).seed;
        styles::applySwing (engine, 0, keepMask);
    }
    startTimer (2000);
}

AutoDrumsAudioProcessor::~AutoDrumsAudioProcessor()
{
    stopTimer();
}

void AutoDrumsAudioProcessor::timerCallback()
{
    retired.erase (std::remove_if (retired.begin(), retired.end(), [] (auto& p) { return p.use_count() <= 1; }), retired.end());
}

void AutoDrumsAudioProcessor::retire (std::shared_ptr<const juce::AudioBuffer<float>> old)
{
    if (old != nullptr) retired.push_back (std::move (old));
}

const std::vector<DrumLane>& AutoDrumsAudioProcessor::displayLanes()
{
    static const std::vector<DrumLane> order { DrumLane::kick, DrumLane::clap, DrumLane::snare, DrumLane::closedHat, DrumLane::openHat,
                                               DrumLane::rim, DrumLane::shaker, DrumLane::tom, DrumLane::percussion, DrumLane::crash,
                                               DrumLane::extra1, DrumLane::extra2, DrumLane::extra3, DrumLane::extra4 };
    return order;
}

juce::String AutoDrumsAudioProcessor::laneName (DrumLane lane) { return laneDisplayName (lane); }

int AutoDrumsAudioProcessor::laneCategory (DrumLane lane)
{
    switch (lane)
    {
        case DrumLane::kick:      return df::kick;
        case DrumLane::clap:      return df::clap;
        case DrumLane::snare:     return df::snare;
        case DrumLane::openHat:   return df::openHat;
        case DrumLane::closedHat: return df::closedHat;
        case DrumLane::crash:     return df::cymbal;
        case DrumLane::rim:       return df::rim;
        case DrumLane::shaker:    return df::shaker;
        case DrumLane::tom:       return df::tom;
        default:                  return df::perc;
    }
}

void AutoDrumsAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const juce::ScopedLock lock (engineLock);
    this->sampleRate = sampleRate;
    engine.prepare (sampleRate, samplesPerBlock);
}

void AutoDrumsAudioProcessor::releaseResources()
{
    const juce::ScopedLock lock (engineLock);
    engine.reset();
}



bool AutoDrumsAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void AutoDrumsAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const juce::ScopedLock lock (engineLock);

    const auto enabled = apvts.getRawParameterValue ("generator")->load() > 0.5f;
    syncEngineSettingsForRenderLocked();

    const auto position = getPlayHead() != nullptr ? getPlayHead()->getPosition() : std::optional<juce::AudioPlayHead::PositionInfo>();
    if (position.hasValue() && position->getBpm().hasValue())
        lastKnownBpm.store (*position->getBpm());

    hostPlaying.store (position.hasValue() && position->getIsPlaying());

    std::bitset<DrumEngine::laneCount> locked;
    if (! ad::gate::newLanes (unlocked.load()))
        for (auto l : { DrumLane::rim, DrumLane::shaker, DrumLane::tom }) locked.set ((size_t) l);
    engine.setLockedMask (locked);

    engine.setFallbackBpm (lastKnownBpm.load());
    engine.setNonRealtime (isNonRealtime());
    engine.setMidiInMode (midiInActive());   // (upgrade only: without a licence the pattern plays, MIDI is ignored)   // offline bounce: no mid-block cycle fold (renders straight past the loop end)
    engine.render (buffer, midi, position.hasValue() ? &*position : nullptr, enabled);

    buffer.applyGain (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));

    // DRUM FINDER audition (after the output gain, so it's always heard at the same level)
    if (previewData != nullptr)
    {
        const auto& p = *previewData;
        const int len = p.getNumSamples();
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const auto idx = (int) previewPos;
            if (idx + 1 >= len) { previewData.reset(); break; }   // ends on the audio thread: data is kept alive by `retired`
            const auto frac = (float) (previewPos - idx);
            const float fade = idx < 32 ? (float) idx / 32.0f : 1.0f;
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            {
                const auto* src = p.getReadPointer (juce::jmin (ch, p.getNumChannels() - 1));
                buffer.addSample (ch, i, (src[idx] + (src[idx + 1] - src[idx]) * frac) * previewGain * fade);
            }
            previewPos += previewStep;
        }
    }
}

bool AutoDrumsAudioProcessor::loadSample (DrumLane lane, const juce::File& file)
{
    DrumEngine::SampleSlot slot;
    if (! DrumEngine::decodeFile (formats, file, slot))   // disk + decode with no lock held
        return false;
    std::shared_ptr<const juce::AudioBuffer<float>> old;
    {
        const juce::ScopedLock lock (engineLock);
        old = engine.installSlot (lane, std::move (slot));
    }
    retire (std::move (old));
    return true;
}

bool AutoDrumsAudioProcessor::previewFile (const juce::File& file, float gainDb)
{
    DrumEngine::SampleSlot slot;
    if (! DrumEngine::decodeFile (formats, file, slot))
        return false;
    retire (slot.data);   // the audio thread may drop its reference: never free there
    const juce::ScopedLock lock (engineLock);
    previewData = slot.data;
    previewPos = 0.0;
    previewStep = slot.sourceRate / juce::jmax (1.0, sampleRate);
    previewGain = juce::Decibels::decibelsToGain (gainDb);
    return true;
}

void AutoDrumsAudioProcessor::stopPreview()
{
    const juce::ScopedLock lock (engineLock);
    previewData.reset();
}

int AutoDrumsAudioProcessor::shuffleKit (juce::Random& rng, const std::function<bool (int)>& scope)
{
    if (! ad::gate::shuffleKit (unlocked.load())) return 0;
    library->start();
    auto snap = library->snapshot();
    const DrumLane lanes[] { DrumLane::kick, DrumLane::snare, DrumLane::clap, DrumLane::closedHat, DrumLane::openHat };
    std::vector<df::DrumLibrary::KitLane> req;
    for (auto l : lanes)
    {
        df::DrumLibrary::KitLane k;
        k.cat = laneCategory (l);
        k.current = snap->find (getSamplePath (l));
        k.keep = isLaneKept ((int) l);
        req.push_back (k);
    }
    const auto picks = library->shuffleKit (*snap, req, unlocked.load(), rng, scope);
    checkpoint();
    int changed = 0;
    for (size_t i = 0; i < picks.size(); ++i)
        if (! req[i].keep && picks[i] >= 0 && picks[i] != req[i].current)
            if (loadSample (lanes[i], juce::File (snap->entries[(size_t) picks[i]].path)))
            {
                library->addRecent (snap->entries[(size_t) picks[i]].path);
                ++changed;
            }
    if (changed > 0) pushHistory ("SHUFFLE KIT");
    return changed;
}

juce::StringArray AutoDrumsAudioProcessor::exportKit (const juce::File& directory)
{
    juce::StringArray files;
    if (! ad::gate::kitDrag (unlocked.load()) || ! directory.createDirectory()) return files;
    const juce::ScopedLock lock (engineLock);
    syncEngineSettingsForRenderLocked();
    for (auto lane : displayLanes())
    {
        if (! engine.hasSample (lane) || ! engine.laneHasActiveSteps (lane)) continue;
        juce::MemoryBlock wav;
        if (! engine.writeSampleAsWav (lane, wav)) continue;
        const auto f = directory.getChildFile ("AutoDrums Kit - " + laneDisplayName (lane) + " - "
                                               + juce::File::createLegalFileName (engine.getSampleName (lane)) + ".wav");
        if (f.replaceWithData (wav.getData(), wav.getSize())) files.add (f.getFullPathName());
    }
    const auto loop = directory.getChildFile ("AutoDrums Kit - Loop " + juce::String (juce::roundToInt (lastKnownBpm.load())) + " BPM.wav");
    if (engine.exportAudioLoop (loop, lastKnownBpm.load())) files.add (loop.getFullPathName());
    return files;
}

void AutoDrumsAudioProcessor::toggleSoloLane (int lane)
{
    const juce::ScopedLock lock (engineLock);
    if (lane >= 0 && lane < DrumEngine::laneCount) soloMask.flip ((size_t) lane);
    engine.setSoloMask (soloMask);
}

void AutoDrumsAudioProcessor::toggleMuteLane (int lane)
{
    const juce::ScopedLock lock (engineLock);
    if (lane >= 0 && lane < DrumEngine::laneCount) muteMask.flip ((size_t) lane);
    engine.setMuteMask (muteMask);
}

int AutoDrumsAudioProcessor::currentBars() const
{
    static constexpr int barsByChoice[] { 1, 2, 4, 8 };
    return barsByChoice[juce::jlimit (0, 3, (int) apvts.getRawParameterValue ("bars")->load())];
}

GrooveStyle AutoDrumsAudioProcessor::currentStyle() const
{
    return currentStyleIndex() == 1 ? GrooveStyle::speedGarage : GrooveStyle::house;
}

bool AutoDrumsAudioProcessor::importTemplatePackage (const juce::File& file)
{
    std::unique_ptr<juce::XmlElement> xml (juce::XmlDocument::parse (file));
    if (xml == nullptr)
        return false;

    juce::XmlElement* stateXml = xml.get();
    if (xml->hasTagName ("AutoDrumsPackage") || xml->hasTagName ("AutoDrumsTemplate"))
    {
        if (auto* child = xml->getChildByName (apvts.state.getType()))
            stateXml = child;
    }

    if (! stateXml->hasTagName (apvts.state.getType()))
        return false;

    juce::MemoryBlock block;
    copyXmlToBinary (*stateXml, block);
    setStateInformation (block.getData(), (int) block.getSize());
    return true;
}

bool AutoDrumsAudioProcessor::exportTemplatePackage (const juce::File& file)
{
    juce::MemoryBlock block;
    getStateInformation (block);

    std::unique_ptr<juce::XmlElement> stateXml (getXmlFromBinary (block.getData(), (int) block.getSize()));
    if (stateXml == nullptr)
        return false;

    juce::XmlElement package ("AutoDrumsPackage");
    package.setAttribute ("formatVersion", 2);
    package.setAttribute ("product", "AutoDrums");
    package.setAttribute ("maker", "99Hertz");
    package.addChildElement (stateXml.release());

    file.deleteFile();
    return package.writeTo (file);
}

bool AutoDrumsAudioProcessor::exportMidiPattern (const juce::File& file)
{
    const juce::ScopedLock lock (engineLock);
    syncEngineSettingsForRenderLocked();
    engine.setMidiTrackName ("AutoDrums - " + styles::get (currentStyleIndex()).name);
    return engine.exportMidiPattern (file);
}

bool AutoDrumsAudioProcessor::exportAudioLoop (const juce::File& file)
{
    const juce::ScopedLock lock (engineLock);
    syncEngineSettingsForRenderLocked();
    return engine.exportAudioLoop (file, lastKnownBpm.load());
}

bool AutoDrumsAudioProcessor::exportAudioStem (DrumLane lane, const juce::File& file)
{
    const juce::ScopedLock lock (engineLock);
    syncEngineSettingsForRenderLocked();

    std::bitset<DrumEngine::laneCount> mask;
    mask.set ((size_t) lane);
    return engine.exportAudioLoopForSoloMask (file, lastKnownBpm.load(), mask);
}

juce::StringArray AutoDrumsAudioProcessor::exportAudioStems (const juce::File& directory)
{
    const juce::ScopedLock lock (engineLock);
    syncEngineSettingsForRenderLocked();

    juce::StringArray files;

    if (! directory.createDirectory())
        return files;

    for (int lane = 0; lane < DrumEngine::laneCount; ++lane)
    {
        const auto drumLane = (DrumLane) lane;
        if (! engine.laneHasActiveSteps (drumLane))
            continue;

        std::bitset<DrumEngine::laneCount> mask;
        mask.set ((size_t) lane);

        const auto file = directory.getChildFile ("AutoDrums "
                                                  + juce::String (lane + 1).paddedLeft ('0', 2)
                                                  + " " + safeLaneFileName (drumLane) + ".wav");
        if (engine.exportAudioLoopForSoloMask (file, lastKnownBpm.load(), mask) && file.existsAsFile())
            files.add (file.getFullPathName());
    }

    return files;
}

void AutoDrumsAudioProcessor::setParam (const char* id, float value)
{
    if (auto* p = apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (value));
        p->endChangeGesture();
    }
}

int AutoDrumsAudioProcessor::currentStyleIndex() const
{
    return juce::jlimit (0, styles::numStyles() - 1, (int) std::lround (apvts.getRawParameterValue ("style")->load()));
}

styles::Params AutoDrumsAudioProcessor::patternParams() const
{
    styles::Params p;
    p.style = currentStyleIndex();
    p.bars = currentBars();
    p.fills = (int) std::lround (apvts.getRawParameterValue ("fills")->load());
    p.density = apvts.getRawParameterValue ("density")->load();
    p.amount = apvts.getRawParameterValue ("amount")->load();
    p.variation = apvts.getRawParameterValue ("variation")->load();
    p.keep = keepMask;
    return p;
}

void AutoDrumsAudioProcessor::randomizeMovementPattern()
{
    checkpoint();
    patternName.clear();
    {
        const juce::ScopedLock lock (engineLock);
        randomSeed = randomSeed * 1664525u + 1013904223u;
        setPatternBarsFromChoice ((int) apvts.getRawParameterValue ("bars")->load());
        auto p = patternParams();
        p.seed = randomSeed;
        styles::generate (engine, p);
        patternSeed = p.seed;
    }
    pushHistory ("RANDOM " + styles::get (currentStyleIndex()).name + " " + juce::String (juce::roundToInt (apvts.getRawParameterValue ("amount")->load() * 100)) + "%");
}

// FILLS: change only the fill bars (and the crash after them); the rest of your pattern stays as it is.
void AutoDrumsAudioProcessor::applyFills (int oldFills, bool newFill)
{
    checkpoint();
    markCustom();
    {
        const juce::ScopedLock lock (engineLock);
        const int now = (int) std::lround (apvts.getRawParameterValue ("fills")->load());
        auto snapshot = [&] { juce::String s; for (int l = 0; l < DrumEngine::laneCount; ++l) for (int i = 0; i < DrumEngine::maxSteps; ++i) { s << (engine.getStep ((DrumLane) l, i).active ? "x" : "."); } return s; };   // (what you see: on / off)
        const auto before = snapshot();
        for (int tries = 0; tries < 12; ++tries)   // every press gives a different fill (a seed can roll the same one)
        {
            if (newFill) randomSeed = randomSeed * 1664525u + 1013904223u;
            addFillsLocked (oldFills, now, newFill ? randomSeed : patternSeed);
            if (! newFill || snapshot() != before) break;
            oldFills = now;
        }
    }
    pushHistory (juce::String ("FILLS ") + styles::fillsName ((int) std::lround (apvts.getRawParameterValue ("fills")->load())));
}

void AutoDrumsAudioProcessor::addFillsLocked (int oldFills, int newFills, uint32_t seed)
{
    const int N = DrumEngine::laneCount * DrumEngine::maxSteps;
    auto grab = [&] { std::vector<SequencerStep> v; v.reserve ((size_t) N);
                      for (int l = 0; l < DrumEngine::laneCount; ++l) for (int i = 0; i < DrumEngine::maxSteps; ++i) v.push_back (engine.getStep ((DrumLane) l, i));
                      return v; };
    auto put = [&] (int l, int i, const SequencerStep& st)
    {
        engine.setStep ((DrumLane) l, i, st.active, st.velocity);
        if (st.active && st.userVel) engine.setStepVelocity ((DrumLane) l, i, st.velocity);
    };
    auto mine = grab();
    auto p = patternParams();
    const int bars = juce::jlimit (1, DrumEngine::maxBars, p.bars);
    p.seed = seed;
    auto same0 = [] (const SequencerStep& a, const SequencerStep& b) { return a.active == b.active && (! a.active || std::abs (a.velocity - b.velocity) < 0.001f); };
    if (bars == 1)
    {   // 1-bar loop: AUTO never puts a fill in it by itself, but pressing FILLS does (a small one on the last beat).
        // Made at 2 bars (bar 2 is then a small fill) and copied onto the bar.
        for (auto& [k, st] : oneBarFillUndo) put (k / DrumEngine::maxSteps, k % DrumEngine::maxSteps, st);
        oneBarFillUndo.clear();
        if (newFills == styles::fillsOff) return;
        mine = grab();
        p.bars = 2;
        p.fills = styles::fillsOff;   styles::generate (engine, p);  const auto a0 = grab();
        p.fills = styles::fillsAuto;  styles::generate (engine, p);  const auto a1 = grab();
        for (int k = 0; k < N; ++k) put (k / DrumEngine::maxSteps, k % DrumEngine::maxSteps, mine[(size_t) k]);
        for (int l = 0; l < DrumEngine::laneCount; ++l)
        {
            if (keepMask.test ((size_t) l)) continue;
            for (int s = 0; s < DrumEngine::stepsPerBar; ++s)
            {
                const int k1 = l * DrumEngine::maxSteps + DrumEngine::stepsPerBar + s, k0 = l * DrumEngine::maxSteps + s;
                if (same0 (a0[(size_t) k1], a1[(size_t) k1])) continue;
                oneBarFillUndo.push_back ({ k0, mine[(size_t) k0] });
                put (l, s, a1[(size_t) k1]);
            }
        }
        return;
    }
    p.fills = styles::fillsOff;  styles::generate (engine, p);  const auto g0 = grab();
    p.fills = newFills;          styles::generate (engine, p);  const auto g1 = grab();
    for (int k = 0; k < N; ++k) put (k / DrumEngine::maxSteps, k % DrumEngine::maxSteps, mine[(size_t) k]);
    auto same = [] (const SequencerStep& a, const SequencerStep& b) { return a.active == b.active && (! a.active || std::abs (a.velocity - b.velocity) < 0.001f); };
    const int S = DrumEngine::stepsPerBar;
    for (int bar = 0; bar < bars; ++bar)
    {
        const bool oldF = oldFills != styles::fillsOff && styles::isFillBar (bar, bars, oldFills);
        const bool newF = newFills != styles::fillsOff && styles::isFillBar (bar, bars, newFills);
        if (! oldF && ! newF) continue;
        for (int l = 0; l < DrumEngine::laneCount; ++l)
        {
            if (keepMask.test ((size_t) l)) continue;
            for (int s = 0; s < S; ++s)
            {
                const int i = bar * S + s, k = l * DrumEngine::maxSteps + i;
                if (oldF && bar > 0) put (l, i, engine.getStep ((DrumLane) l, i - S));      // the old fill out: the bar before
                if (newF && ! same (g0[(size_t) k], g1[(size_t) k])) put (l, i, g1[(size_t) k]);   // the new fill's moves in
            }
            if ((DrumLane) l == DrumLane::crash && bar + 1 < bars)   // the crash on the bar after a fill
            {
                const int i = (bar + 1) * S, k = l * DrumEngine::maxSteps + i;
                if (newF && ! same (g0[(size_t) k], g1[(size_t) k])) put (l, i, g1[(size_t) k]);
                else if (oldF && ! newF) engine.setStep (DrumLane::crash, i, false, 0.0f);
            }
        }
    }
}

void AutoDrumsAudioProcessor::writeClassicHouseLocked()
{
    // 1 bar, repeated: kick 4x4, clap 2 + 4, a ghost snare, syncopated closed hats, open hats on the off-beat, one rim
    struct Row { DrumLane lane; const char* hits; float vel; };
    static const Row rows[] {
        { DrumLane::kick,      "X...X...X...X...", 1.0f  },
        { DrumLane::clap,      "....X.......X...", 0.9f  },
        { DrumLane::snare,     "......x.........", 0.9f  },   // full, like Sam's reference (it was a hidden 0.45 ghost)
        { DrumLane::closedHat, "XX.X...X...XX..X", 0.7f  },
        { DrumLane::openHat,   "..X...X...X...X.", 0.8f  },
        { DrumLane::rim,       ".............X..", 0.6f  },
    };
    const int bars = juce::jlimit (1, DrumEngine::maxBars, patternParams().bars);
    for (int l = 0; l < DrumEngine::laneCount; ++l)
        if (! keepMask.test ((size_t) l)) engine.clearLaneSteps ((DrumLane) l);
    for (auto& r : rows)
    {
        if (keepMask.test ((size_t) r.lane)) continue;
        for (int b = 0; b < bars; ++b)
            for (int s = 0; s < 16; ++s)
                if (r.hits[s] != '.')
                {   // a touch of human feel on the hats (off-beats a bit softer), the rest as written
                    float v = r.vel;
                    if (r.lane == DrumLane::closedHat) v = (s % 4 == 0) ? 0.75f : (s % 2 == 0 ? 0.62f : 0.55f);
                    engine.setStep (r.lane, b * 16 + s, true, v);
                }
    }
    if (! keepMask.test ((size_t) DrumLane::crash)) engine.setStep (DrumLane::crash, 0, true, 0.7f);
}

void AutoDrumsAudioProcessor::resizePattern (int oldBars)
{
    checkpoint();
    int newBars = 1;
    {
        const juce::ScopedLock lock (engineLock);
        setPatternBarsFromChoice ((int) apvts.getRawParameterValue ("bars")->load());
        newBars = juce::jlimit (1, DrumEngine::maxBars, patternParams().bars);
        oldBars = juce::jlimit (1, DrumEngine::maxBars, oldBars);
        const int S = DrumEngine::stepsPerBar;
        if (newBars > oldBars)
            for (int l = 0; l < DrumEngine::laneCount; ++l)
                for (int b = oldBars; b < newBars; ++b)
                    for (int s = 0; s < S; ++s)
                    {
                        const auto st = engine.getStep ((DrumLane) l, (b % oldBars) * S + s);   // your bars, repeated
                        engine.setStep ((DrumLane) l, b * S + s, st.active, st.velocity);
                        if (st.active && st.userVel) engine.setStepVelocity ((DrumLane) l, b * S + s, st.velocity);
                    }
        oneBarFillUndo.clear();
    }
    pushHistory ("BARS " + juce::String (newBars));
}

void AutoDrumsAudioProcessor::clearLane (DrumLane lane)
{
    checkpoint();
    markCustom();
    {
        const juce::ScopedLock lock (engineLock);
        engine.clearLaneSteps (lane);
    }
    pushHistory ("CLEAR " + laneTitle (lane));
}

void AutoDrumsAudioProcessor::clearPattern()
{
    checkpoint();
    bool anyLocked = false;
    {
        const juce::ScopedLock lock (engineLock);
        for (int l = 0; l < DrumEngine::laneCount; ++l)
        {
            if (keepMask.test ((size_t) l)) { anyLocked = true; continue; }
            engine.clearLaneSteps ((DrumLane) l);
        }
    }
    if (anyLocked) markCustom(); else patternName.clear();
    oneBarFillUndo.clear();
    pushHistory ("CLEAR");
}

void AutoDrumsAudioProcessor::applyCurrentStylePattern()
{
    checkpoint();
    patternName.clear();
    {
        const juce::ScopedLock lock (engineLock);
        setPatternBarsFromChoice ((int) apvts.getRawParameterValue ("bars")->load());
        auto p = patternParams();
        p.seed = 1u + (juce::uint32) p.style * 1000u;
        styles::generate (engine, p);
        patternSeed = p.seed;
    }
    pushHistory (styles::get (currentStyleIndex()).name);
}

void AutoDrumsAudioProcessor::mutatePattern()
{
    checkpoint();
    markCustom();
    {
        const juce::ScopedLock lock (engineLock);
        randomSeed = randomSeed * 1664525u + 1013904223u;
        auto p = patternParams();
        p.seed = randomSeed;
        styles::mutate (engine, p);
    }
    pushHistory ("MUTATE");
}

void AutoDrumsAudioProcessor::rollLane (DrumLane lane)
{
    checkpoint();
    markCustom();
    {
        const juce::ScopedLock lock (engineLock);
        // A new pattern for this lane only (the sound stays). The dice rolls freer than the knobs (at calm settings
        // every roll came out the same: Sam, 30 Nov) and keeps rolling until the hits you see change.
        auto bits = [&] { juce::String b; for (int i = 0; i < DrumEngine::maxSteps; ++i) b << (engine.getStep (lane, i).active ? "x" : "."); return b; };
        const auto before = bits();
        std::vector<SequencerStep> mine;
        for (int i = 0; i < DrumEngine::maxSteps; ++i) mine.push_back (engine.getStep (lane, i));
        for (int tries = 0; tries < 16; ++tries)
        {
            randomSeed = randomSeed * 1664525u + 1013904223u;
            juce::Random r ((juce::int64) randomSeed);
            auto p = patternParams();
            p.seed = randomSeed;
            p.keep.reset();
            p.onlyLane = (int) lane;
            p.amount = juce::jmax (p.amount, 0.55f);
            p.density = juce::jlimit (0.3f, 0.9f, p.density + (r.nextFloat() - 0.4f) * 0.5f);
            p.variation = juce::jmin (p.variation, 0.1f);   // (the new pattern repeats bar to bar)
            styles::generate (engine, p);
            const auto now = bits();
            if (now != before && now.containsChar ('x')) break;
            if (tries == 15) for (int i = 0; i < DrumEngine::maxSteps; ++i) engine.setStep (lane, i, mine[(size_t) i].active, mine[(size_t) i].velocity);
        }
    }
    pushHistory ("DICE " + laneDisplayName (lane));
}

bool AutoDrumsAudioProcessor::setStyleIndex (int style)
{
    if (! ad::gate::style (style, unlocked.load())) return false;
    setParam ("style", (float) style);
    {
        const juce::ScopedLock lock (engineLock);
        styles::applySwing (engine, style, keepMask);
    }
    applyCurrentStylePattern();
    return true;
}

df::Features AutoDrumsAudioProcessor::laneFeatures (DrumLane lane) const
{
    std::vector<float> mono; double rate = 44100.0;
    {
        const juce::ScopedLock lock (engineLock);
        if (! engine.getSampleMono (lane, mono, rate)) return {};
    }
    const int n = (int) std::min (mono.size(), (size_t) (rate * df::maxOneShotSeconds));
    return df::analyse (mono.data(), n, rate, (double) mono.size() / rate);
}

int AutoDrumsAudioProcessor::randomSounds (juce::Random& rng, const std::function<bool (int)>& scope)
{
    if (! ad::gate::randomSounds (unlocked.load()) || ! ad::gate::drumFinder (unlocked.load())) return 0;
    library->start();
    auto snap = library->snapshot();
    checkpoint();
    int changed = 0;
    for (auto lane : displayLanes())
    {
        if (isLaneKept ((int) lane) || laneLocked (lane) || ! engine.laneHasActiveSteps (lane)) continue;
        auto rows = library->list (*snap, laneCategory (lane), true, {}, df::DrumLibrary::all);
        if (scope) rows.erase (std::remove_if (rows.begin(), rows.end(), [&] (int i) { return ! scope (i); }), rows.end());
        if (rows.empty()) continue;
        const auto& e = snap->entries[(size_t) rows[(size_t) rng.nextInt ((int) rows.size())]];
        if (loadSample (lane, juce::File (e.path))) { library->addRecent (e.path); ++changed; }
    }
    if (changed > 0) pushHistory ("RANDOM SOUNDS");
    return changed;
}

// ── History ──────────────────────────────────────────────────────────────────
AutoDrumsAudioProcessor::PatternSnap AutoDrumsAudioProcessor::capturePattern (const juce::String& label) const
{
    PatternSnap s;
    s.label = label;
    s.bars = (int) std::lround (apvts.getRawParameterValue ("bars")->load());
    s.style = currentStyleIndex();
    const juce::ScopedLock lock (engineLock);
    s.steps.reserve ((size_t) DrumEngine::laneCount * DrumEngine::maxSteps);
    for (int l = 0; l < DrumEngine::laneCount; ++l)
        for (int i = 0; i < DrumEngine::maxSteps; ++i) s.steps.push_back (engine.getStep ((DrumLane) l, i));
    for (int l = 0; l < DrumEngine::laneCount; ++l) s.kit.push_back (engine.getSlot ((DrumLane) l));
    s.name = patternName;
    return s;
}

bool AutoDrumsAudioProcessor::matchesLatest() const
{
    if (history.empty()) return false;
    const auto now = capturePattern ("Your edits");
    const auto& last = history[(size_t) historyPos];
    bool same = now.bars == last.bars && now.steps.size() == last.steps.size() && now.kit.size() == last.kit.size();
    for (size_t i = 0; same && i < now.steps.size(); ++i)
    {
        const auto &a = now.steps[i], &b = last.steps[i];
        same = a.active == b.active && (! a.active || (std::abs (a.velocity - b.velocity) < 0.001f && a.userVel == b.userVel));
    }
    for (size_t i = 0; same && i < now.kit.size(); ++i) same = now.kit[i].data == last.kit[i].data;
    return same;
}

void AutoDrumsAudioProcessor::checkpoint()
{
    if (history.empty()) { pushHistory ("Start"); return; }
    if (! matchesLatest()) pushHistory ("Your edits");
}

bool AutoDrumsAudioProcessor::loadSampleUndoable (DrumLane lane, const juce::File& file)
{
    const auto tag = "SOUND " + laneTitle (lane);
    // Still clicking through sounds on this lane (nothing else changed): one step, so UNDO goes back to the sound you started with
    const bool merge = historyPos > 0 && historyPos + 1 == (int) history.size()
                       && history.back().label.startsWith (tag + ":") && matchesLatest();
    if (! merge) checkpoint();   // keep the sound you had (and any hand edits) as the step UNDO goes back to
    if (! loadSample (lane, file)) return false;
    const auto label = tag + ": " + file.getFileNameWithoutExtension();
    if (merge) history.back() = capturePattern (label);
    else pushHistory (label);
    return true;
}

void AutoDrumsAudioProcessor::restorePattern (const PatternSnap& s)
{
    if (s.steps.size() != (size_t) DrumEngine::laneCount * DrumEngine::maxSteps) return;
    setParam ("bars", (float) s.bars);
    const juce::ScopedLock lock (engineLock);
    setPatternBarsFromChoice (s.bars);
    for (int l = 0; l < DrumEngine::laneCount; ++l)
        for (int i = 0; i < DrumEngine::maxSteps; ++i)
        {
            const auto& st = s.steps[(size_t) (l * DrumEngine::maxSteps + i)];
            engine.setStep ((DrumLane) l, i, st.active, st.velocity);
            if (st.active && st.userVel) engine.setStepVelocity ((DrumLane) l, i, st.velocity);
        }
    patternName = s.name;
    if (s.kit.size() == (size_t) DrumEngine::laneCount)
        for (int l = 0; l < DrumEngine::laneCount; ++l)
            if (s.kit[(size_t) l].data != nullptr && s.kit[(size_t) l].data != engine.getSlot ((DrumLane) l).data)
                retire (engine.installSlot ((DrumLane) l, DrumEngine::SampleSlot (s.kit[(size_t) l])));
}

void AutoDrumsAudioProcessor::pushHistory (const juce::String& label)
{
    if (historyPos + 1 < (int) history.size()) history.erase (history.begin() + historyPos + 1, history.end());
    history.push_back (capturePattern (label));
    while ((int) history.size() > historyMax) history.erase (history.begin());
    historyPos = (int) history.size() - 1;
}

bool AutoDrumsAudioProcessor::undo()
{
    checkpoint();   // keep what you have now (REDO brings it back)
    if (! canUndo()) return false;
    restorePattern (history[(size_t) --historyPos]);
    return true;
}

bool AutoDrumsAudioProcessor::redo()
{
    if (! canRedo()) return false;
    restorePattern (history[(size_t) ++historyPos]);
    return true;
}

void AutoDrumsAudioProcessor::restoreHistory (int i)
{
    if (i < 0 || i >= (int) history.size()) return;
    historyPos = i;
    restorePattern (history[(size_t) i]);
}

static juce::File favouritesFile() { return df::DrumLibrary::dataDir().getChildFile ("favourite_patterns.xml"); }

void AutoDrumsAudioProcessor::saveFavourite()
{
    auto xml = juce::XmlDocument::parse (favouritesFile());
    if (xml == nullptr) xml = std::make_unique<juce::XmlElement> ("AutoDrumsFavourites");
    const auto s = capturePattern (styles::get (currentStyleIndex()).name + " " + juce::Time::getCurrentTime().formatted ("%d %b %H:%M"));
    auto* e = xml->createNewChildElement ("pattern");
    e->setAttribute ("label", s.label);
    e->setAttribute ("bars", s.bars);
    e->setAttribute ("style", s.style);
    juce::String bits, vel;
    for (auto& st : s.steps) { bits << (st.active ? "1" : "0"); vel << juce::String (juce::roundToInt (st.velocity * 99.0f)).paddedLeft ('0', 2); }
    e->setAttribute ("steps", bits);
    e->setAttribute ("vel", vel);
    while (xml->getNumChildElements() > 50) xml->removeChildElement (xml->getChildElement (0), true);
    favouritesFile().getParentDirectory().createDirectory();
    xml->writeTo (favouritesFile());
}

std::vector<AutoDrumsAudioProcessor::PatternSnap> AutoDrumsAudioProcessor::loadFavourites() const
{
    std::vector<PatternSnap> out;
    auto xml = juce::XmlDocument::parse (favouritesFile());
    if (xml == nullptr) return out;
    const int n = DrumEngine::laneCount * DrumEngine::maxSteps;
    for (auto* e : xml->getChildIterator())
    {
        PatternSnap s;
        s.label = e->getStringAttribute ("label");
        s.bars = e->getIntAttribute ("bars", 3);
        s.style = e->getIntAttribute ("style");
        const auto bits = e->getStringAttribute ("steps"), vel = e->getStringAttribute ("vel");
        if (bits.length() != n) continue;
        for (int i = 0; i < n; ++i)
            s.steps.push_back ({ bits[i] == '1', vel.substring (i * 2, i * 2 + 2).getIntValue() / 99.0f });
        out.push_back (std::move (s));
    }
    return out;
}

// ── Presets ──────────────────────────────────────────────────────────────────
bool AutoDrumsAudioProcessor::presetAllowed (int i) const
{
    const auto& pr = styles::preset (i);
    return unlocked.load() || (ad::gate::style (pr.style, false) && styles::presetIndexInStyle (i) < ad::gate::freePresetsPerStyle);
}

bool AutoDrumsAudioProcessor::applyPreset (int i)
{
    if (! presetAllowed (i)) return false;
    const auto& pr = styles::preset (i);
    static constexpr int barsChoice[] { 0, 0, 1, 1, 2, 2, 2, 2, 3 };
    setParam ("style", (float) pr.style);
    setParam ("bars", (float) barsChoice[juce::jlimit (1, 8, pr.bars)]);
    setParam ("density", pr.density);
    setParam ("amount", pr.amount);
    setParam ("variation", pr.variation);
    setParam ("fills", (float) pr.fills);
    checkpoint();
    patternName.clear();
    {
        const juce::ScopedLock lock (engineLock);
        setPatternBarsFromChoice (barsChoice[juce::jlimit (1, 8, pr.bars)]);
        auto p = patternParams();
        p.seed = pr.seed;
        styles::generate (engine, p);
        patternSeed = p.seed;
        if (i == 0) { writeClassicHouseLocked(); addFillsLocked (styles::fillsOff, pr.fills, pr.seed); }   // Classic 4x4: the exact groove + fills
        styles::applySwing (engine, pr.style, keepMask);
    }
    if (pr.kit > 0)
    {
        const juce::ScopedLock lock (engineLock);
        struct K { DrumLane lane; const void* data; int size; const char* name; };
        const std::vector<K> house {
            { DrumLane::kick, BinaryData::kick_909_a_wav, BinaryData::kick_909_a_wavSize, "Kick - 909 - A" },
            { DrumLane::clap, BinaryData::clap_909_f_wav, BinaryData::clap_909_f_wavSize, "Clap - 909 - F" },
            { DrumLane::snare, BinaryData::snare_garagey_ds_wav, BinaryData::snare_garagey_ds_wavSize, "Snare - Garagey - D#" },
            { DrumLane::openHat, BinaryData::open_hat_909_a_wav, BinaryData::open_hat_909_a_wavSize, "Open Hat - 909 - A" },
            { DrumLane::closedHat, BinaryData::closed_hat_crispy_808_b_wav, BinaryData::closed_hat_crispy_808_b_wavSize, "Closed Hat - Crispy 808 - B" },
            { DrumLane::crash, BinaryData::crash_909_long_b_wav, BinaryData::crash_909_long_b_wavSize, "Crash - 909 Long - B" } };
        // Sam's own Video Game Jungle Drum Kit one-shots (built in)
        const std::vector<K> jungle {
            { DrumLane::kick, pr.style == 8 ? BinaryData::jungle_kick_big_beat_wav : BinaryData::jungle_kick_short_punch_wav,
                              pr.style == 8 ? BinaryData::jungle_kick_big_beat_wavSize : BinaryData::jungle_kick_short_punch_wavSize,
                              pr.style == 8 ? "Night Racer Kick 01 - Big Beat" : "Classic Kick 01 - Short Punch" },
            { DrumLane::snare, BinaryData::jungle_snare_pitched_crack_wav, BinaryData::jungle_snare_pitched_crack_wavSize, "Classic Snare 01 - Pitched Crack" },
            { DrumLane::clap, BinaryData::jungle_snare_tight_wav, BinaryData::jungle_snare_tight_wavSize, "Night Racer Snare 01 - Tight" },
            { DrumLane::closedHat, BinaryData::jungle_hat_closed_tick_wav, BinaryData::jungle_hat_closed_tick_wavSize, "Classic Hat 01 - Closed Tick" },
            { DrumLane::openHat, BinaryData::jungle_hat_open_short_wav, BinaryData::jungle_hat_open_short_wavSize, "Classic Hat 07 - Open Short" },
            { DrumLane::crash, BinaryData::jungle_ride_tip_wav, BinaryData::jungle_ride_tip_wavSize, "Classic Ride 01 - Tip" } };
        // Sam's own: House Drums Vol 1 kick / clap / open hat, and the "Plucky" bass from the hard house pack as the donk
        const std::vector<K> hard {
            { DrumLane::kick, BinaryData::hard_kick_hdv1_1_wav, BinaryData::hard_kick_hdv1_1_wavSize, "Kick 1 (House Drums Vol 1)" },
            { DrumLane::clap, BinaryData::hard_clap_hdv1_2_wav, BinaryData::hard_clap_hdv1_2_wavSize, "Clap 2 (House Drums Vol 1)" },
            { DrumLane::openHat, BinaryData::hard_open_hat_hdv1_1_wav, BinaryData::hard_open_hat_hdv1_1_wavSize, "Open Hat 1 (House Drums Vol 1)" },
            { DrumLane::closedHat, BinaryData::closed_hat_crispy_808_b_wav, BinaryData::closed_hat_crispy_808_b_wavSize, "Closed Hat - Crispy 808 - B" },
            { DrumLane::snare, BinaryData::snare_garagey_ds_wav, BinaryData::snare_garagey_ds_wavSize, "Snare - Garagey - D#" },
            { DrumLane::crash, BinaryData::crash_909_long_b_wav, BinaryData::crash_909_long_b_wavSize, "Crash - 909 Long - B" },
            { DrumLane::tom, pr.style == 14 ? BinaryData::hard_donk_plucky_c3_wav : BinaryData::tom_99hz_low_wav,
                             pr.style == 14 ? BinaryData::hard_donk_plucky_c3_wavSize : BinaryData::tom_99hz_low_wavSize,
                             pr.style == 14 ? "Donk - Plucky - C3 (Hard House pack)" : "Tom - 99Hertz Low Echo" } };
        for (auto& k : pr.kit == 3 ? hard : pr.kit == 2 ? jungle : house)
            if (! isLaneKept ((int) k.lane))
                engine.loadSampleFromMemory (k.lane, k.data, (size_t) k.size, k.name);
    }

    // a matching kit from DRUM FINDER (upgrade): the preset's search per main lane, then the dice vary it
    if (juce::String (pr.kitSearch).isNotEmpty() && ad::gate::drumFinder (unlocked.load()))
    {
        library->start();
        auto snap = library->snapshot();
        juce::Random rng ((juce::int64) pr.seed);
        for (auto lane : { DrumLane::kick, DrumLane::clap, DrumLane::snare, DrumLane::closedHat, DrumLane::openHat, DrumLane::rim, DrumLane::shaker, DrumLane::percussion })
        {
            if (isLaneKept ((int) lane) || laneLocked (lane)) continue;
            auto rows = library->list (*snap, laneCategory (lane), true, pr.kitSearch, df::DrumLibrary::all);
            if (rows.empty()) continue;
            loadSample (lane, juce::File (snap->entries[(size_t) rows[(size_t) rng.nextInt ((int) rows.size())]].path));
        }
    }
    lastPreset = i;
    pushHistory (juce::String ("PRESET ") + pr.name);
    return true;
}

juce::File AutoDrumsAudioProcessor::userPresetDir()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("99Hertz/AutoDrums/Presets");
}

juce::Array<juce::File> AutoDrumsAudioProcessor::userPresets() const
{
    auto a = userPresetDir().findChildFiles (juce::File::findFiles, false, "*.autodrums");
    a.sort();
    return a;
}

bool AutoDrumsAudioProcessor::saveUserPreset (const juce::String& name)
{
    if (! ad::gate::userPresets (unlocked.load()) || name.trim().isEmpty()) return false;
    userPresetDir().createDirectory();
    patternName = name.trim();   // your preset's name on the screen (and inside the file)
    return exportTemplatePackage (userPresetDir().getChildFile (juce::File::createLegalFileName (name.trim()) + ".autodrums"));
}

bool AutoDrumsAudioProcessor::loadUserPreset (const juce::File& f)
{
    if (! ad::gate::userPresets (unlocked.load())) return false;
    checkpoint();
    const bool ok = importTemplatePackage (f);
    if (ok) { patternName = f.getFileNameWithoutExtension(); pushHistory ("PRESET " + f.getFileNameWithoutExtension()); }
    return ok;
}

void AutoDrumsAudioProcessor::setPatternBarsFromChoice (int choiceIndex)
{
    static constexpr int barsByChoice[] { 1, 2, 4, 8 };
    engine.setPatternBars (barsByChoice[juce::jlimit (0, 3, choiceIndex)]);
}

void AutoDrumsAudioProcessor::syncEngineSettingsForRenderLocked()
{
    engine.setStyle (currentStyle());
    setPatternBarsFromChoice ((int) apvts.getRawParameterValue ("bars")->load());
    engine.setDensity (apvts.getRawParameterValue ("density")->load());
    engine.setVariation (apvts.getRawParameterValue ("variation")->load());
    engine.setSoloMask (soloMask);
    engine.setMuteMask (muteMask);
    std::bitset<DrumEngine::laneCount> locked;
    if (! ad::gate::newLanes (unlocked.load()))
        for (auto l : { DrumLane::rim, DrumLane::shaker, DrumLane::tom }) locked.set ((size_t) l);
    engine.setLockedMask (locked);
    engine.setExportGainDb (apvts.getRawParameterValue ("output")->load());
}

juce::String AutoDrumsAudioProcessor::getSoloLabel() const
{
    if (soloMask.none())
        return "Full";

    juce::StringArray names;
    for (int lane = 0; lane < DrumEngine::laneCount; ++lane)
        if (soloMask.test ((size_t) lane))
            names.add (laneDisplayName ((DrumLane) lane).retainCharacters ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789"));

    return names.joinIntoString ("-");
}

void AutoDrumsAudioProcessor::loadDefaultSamples()
{
    const juce::ScopedLock lock (engineLock);
    for (auto lane = 0; lane < DrumEngine::laneCount; ++lane)
        loadFactorySampleForLane (engine, (DrumLane) lane);


}

void AutoDrumsAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    const juce::ScopedLock lock (engineLock);
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());

    for (const auto* tag : { "samples", "pattern", "embeddedSamples" })
        while (auto* child = xml->getChildByName (tag))
            xml->removeChildElement (child, true);

    auto* samples = xml->createNewChildElement ("samples");
    juce::XmlElement* embeddedSamples = nullptr;
    auto* pattern = xml->createNewChildElement ("pattern");
    xml->setAttribute ("autoDrumsStateVersion", 7);

    for (auto lane = 0; lane < DrumEngine::laneCount; ++lane)
    {
        const auto drumLane = (DrumLane) lane;
        const auto samplePath = engine.getSamplePath (drumLane);

        if (samplePath.isNotEmpty() && ! samplePath.startsWith ("factory:"))
        {
            juce::MemoryBlock sampleData;
            if (engine.writeSampleAsWav (drumLane, sampleData) && sampleData.getSize() > 0)
            {
                const auto id = juce::String (laneId (drumLane));
                if (embeddedSamples == nullptr)
                    embeddedSamples = xml->createNewChildElement ("embeddedSamples");

                auto safeName = engine.getSampleName (drumLane);
                if (safeName.isEmpty())
                    safeName = laneDisplayName (drumLane);

                auto* sampleXml = embeddedSamples->createNewChildElement ("sample");
                sampleXml->setAttribute ("id", id);
                sampleXml->setAttribute ("lane", id);
                sampleXml->setAttribute ("name", safeName);
                sampleXml->setAttribute ("fileName", safeName.retainCharacters ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_ ").trim() + ".wav");
                sampleXml->setAttribute ("encoding", "base64");
                sampleXml->addTextElement (sampleData.toBase64Encoding());

                samples->setAttribute (laneId (drumLane), "embedded:" + id);
            }
            else
            {
                samples->setAttribute (laneId (drumLane), samplePath);
            }
        }
        else
        {
            samples->setAttribute (laneId (drumLane), samplePath);
        }

        juce::String bits, userBits;
        juce::String velocities;
        for (auto step = 0; step < DrumEngine::maxSteps; ++step)
        {
            const auto s = engine.getStep (drumLane, step);
            bits << (s.active ? "1" : "0");
            userBits << (s.active && s.userVel ? "1" : "0");
            velocities << juce::String (s.velocity, 3);
            if (step != DrumEngine::maxSteps - 1)
                velocities << ",";
        }

        auto* laneXml = pattern->createNewChildElement ("lane");
        laneXml->setAttribute ("id", laneId (drumLane));
        laneXml->setAttribute ("steps", bits);
        laneXml->setAttribute ("velocities", velocities);
        if (userBits.containsChar ('1')) laneXml->setAttribute ("userVel", userBits);
        if (customLaneNames[(size_t) drumLane].isNotEmpty()) laneXml->setAttribute ("name", customLaneNames[(size_t) drumLane]);
        laneXml->setAttribute ("pitch", engine.getLanePitchSemitones (drumLane));
        laneXml->setAttribute ("level", engine.getLaneLevelDb (drumLane));
        laneXml->setAttribute ("swing", engine.getLaneSwing (drumLane));
        laneXml->setAttribute ("attack", engine.getLaneAttackMs (drumLane));
        laneXml->setAttribute ("decay", engine.getLaneDecayMs (drumLane));
        laneXml->setAttribute ("release", engine.getLaneReleaseMs (drumLane));
    }

    juce::String soloBits;
    juce::String muteBits;
    juce::String keepBits;
    for (int lane = 0; lane < DrumEngine::laneCount; ++lane)
    {
        soloBits << (soloMask.test ((size_t) lane) ? "1" : "0");
        muteBits << (muteMask.test ((size_t) lane) ? "1" : "0");
        keepBits << (keepMask.test ((size_t) lane) ? "1" : "0");
    }
    xml->setAttribute ("keepMask", keepBits);
    {
        juce::String hid;
        for (int lane = 0; lane < DrumEngine::laneCount; ++lane) hid << (hiddenMask.test ((size_t) lane) ? "1" : "0");
        xml->setAttribute ("hiddenLanes", hid);
    }
    xml->setAttribute ("finderHidden", finderHidden);
    xml->setAttribute ("midiIn", midiInMode.load());
    xml->setAttribute ("patternName", patternName);

    xml->setAttribute ("soloMask", soloBits);
    xml->setAttribute ("soloLane", firstSoloLane (soloMask));
    xml->setAttribute ("muteMask", muteBits);

    copyXmlToBinary (*xml, destData);
}

void AutoDrumsAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const juce::ScopedLock lock (engineLock);
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName (apvts.state.getType()))
    {
        auto parameterXml = std::make_unique<juce::XmlElement> (*xml);
        for (const auto* tag : { "samples", "pattern", "embeddedSamples" })
            while (auto* child = parameterXml->getChildByName (tag))
                parameterXml->removeChildElement (child, true);

        apvts.replaceState (juce::ValueTree::fromXml (*parameterXml));
        const auto stateVersion = xml->getIntAttribute ("autoDrumsStateVersion", 0);
        const auto shouldMigrateLengthDefault = stateVersion < 5;
        const auto bongoPercPath = juce::String ("factory:Perc - Baker Bongo - C");
        auto* embeddedSamples = xml->getChildByName ("embeddedSamples");

        auto loadEmbeddedSample = [this, embeddedSamples] (DrumLane drumLane, const juce::String& path)
        {
            if (embeddedSamples == nullptr)
                return false;

            const auto requestedId = path.fromFirstOccurrenceOf ("embedded:", false, false);
            for (auto* sampleXml : embeddedSamples->getChildIterator())
            {
                if (! sampleXml->hasTagName ("sample"))
                    continue;

                const auto id = sampleXml->getStringAttribute ("id");
                const auto lane = sampleXml->getStringAttribute ("lane");
                if (id != requestedId && lane != requestedId)
                    continue;

                const auto encoded = sampleXml->getAllSubText()
                                            .removeCharacters (" \t\r\n");
                juce::MemoryBlock sampleData;
                sampleData.fromBase64Encoding (encoded);
                if (sampleData.getSize() == 0)
                    return false;

                auto name = sampleXml->getStringAttribute ("name");
                if (name.isEmpty())
                    name = sampleXml->getStringAttribute ("fileName").upToLastOccurrenceOf (".", false, false);
                if (name.isEmpty())
                    name = laneDisplayName (drumLane);

                return engine.loadSampleFromMemory (drumLane, sampleData.getData(), sampleData.getSize(), name, "embedded:" + requestedId);
            }

            return false;
        };

        soloMask.reset();
        const auto soloBits = xml->getStringAttribute ("soloMask");
        if (soloBits.isNotEmpty())
        {
            for (int lane = 0; lane < DrumEngine::laneCount && lane < soloBits.length(); ++lane)
                soloMask.set ((size_t) lane, soloBits[(int) lane] == '1');
        }
        else
        {
            const auto loadedSoloLane = xml->getIntAttribute ("soloLane", -1);
            if (loadedSoloLane >= 0 && loadedSoloLane < DrumEngine::laneCount)
                soloMask.set ((size_t) loadedSoloLane);
        }

        engine.setSoloMask (soloMask);

        muteMask.reset();
        const auto muteBits = xml->getStringAttribute ("muteMask");
        for (int lane = 0; lane < DrumEngine::laneCount && lane < muteBits.length(); ++lane)
            muteMask.set ((size_t) lane, muteBits[(int) lane] == '1');

        engine.setMuteMask (muteMask);

        keepMask.reset();
        finderHidden = xml->getBoolAttribute ("finderHidden", false);
        midiInMode.store (xml->getBoolAttribute ("midiIn", false));
        patternName = xml->getStringAttribute ("patternName");
        const auto keepBits = xml->getStringAttribute ("keepMask");
        for (int lane = 0; lane < DrumEngine::laneCount && lane < keepBits.length(); ++lane)
            keepMask.set ((size_t) lane, keepBits[(int) lane] == '1');
        hiddenMask.reset();
        const auto hid = xml->getStringAttribute ("hiddenLanes");
        for (int lane = 0; lane < DrumEngine::laneCount && lane < hid.length(); ++lane)
            hiddenMask.set ((size_t) lane, hid[lane] == '1');

        if (auto* samples = xml->getChildByName ("samples"))
        {
            for (auto lane = 0; lane < DrumEngine::laneCount; ++lane)
            {
                const auto drumLane = (DrumLane) lane;
                auto path = samples->getStringAttribute (laneId (drumLane));
                if (stateVersion < 5
                    && drumLane == DrumLane::percussion
                    && (path.isEmpty() || path.containsIgnoreCase ("Tamborine")))
                {
                    path = bongoPercPath;
                }

                if (path.startsWith ("factory:"))
                    loadFactorySampleForLane (engine, drumLane);
                else if (path.startsWith ("embedded:"))
                    loadEmbeddedSample (drumLane, path);
                else if (path.isNotEmpty())
                    engine.loadSample (drumLane, juce::File (path));
            }
        }

        bool allLoadedLengthsAtMinimum = true;

        if (auto* pattern = xml->getChildByName ("pattern"))
        {
            for (auto* laneXml : pattern->getChildIterator())
            {
                const auto id = laneXml->getStringAttribute ("id");
                auto lane = DrumLane::kick;
                bool known = true;

                if (id == laneId (DrumLane::kick)) lane = DrumLane::kick;
                else if (id == laneId (DrumLane::clap)) lane = DrumLane::clap;
                else if (id == laneId (DrumLane::snare)) lane = DrumLane::snare;
                else if (id == laneId (DrumLane::openHat)) lane = DrumLane::openHat;
                else if (id == laneId (DrumLane::closedHat)) lane = DrumLane::closedHat;
                else if (id == laneId (DrumLane::crash)) lane = DrumLane::crash;
                else if (id == laneId (DrumLane::percussion)) lane = DrumLane::percussion;
                else if (id == laneId (DrumLane::extra1)) lane = DrumLane::extra1;
                else if (id == laneId (DrumLane::extra2)) lane = DrumLane::extra2;
                else if (id == laneId (DrumLane::extra3)) lane = DrumLane::extra3;
                else if (id == laneId (DrumLane::extra4)) lane = DrumLane::extra4;
                else if (id == laneId (DrumLane::rim)) lane = DrumLane::rim;
                else if (id == laneId (DrumLane::shaker)) lane = DrumLane::shaker;
                else if (id == laneId (DrumLane::tom)) lane = DrumLane::tom;
                else known = false;

                if (! known)
                    continue;

                const auto bits = laneXml->getStringAttribute ("steps");
                const auto userBits = laneXml->getStringAttribute ("userVel");
                juce::StringArray velocities;
                velocities.addTokens (laneXml->getStringAttribute ("velocities"), ",", "");

                for (auto step = 0; step < DrumEngine::maxSteps; ++step)
                {
                    const auto active = step < bits.length() && bits[(int) step] == '1';
                    const auto velocity = step < velocities.size() ? (float) velocities[step].getDoubleValue() : 0.75f;
                    engine.setStep (lane, step, active, velocity);
                    if (active && step < userBits.length() && userBits[(int) step] == '1') engine.setStepVelocity (lane, step, velocity);
                }
                customLaneNames[(size_t) lane] = laneXml->getStringAttribute ("name");

                engine.setLanePitchSemitones (lane, (float) laneXml->getDoubleAttribute ("pitch", 0.0));
                engine.setLaneLevelDb (lane, (float) laneXml->getDoubleAttribute ("level", 0.0));
                engine.setLaneSwing (lane, (float) laneXml->getDoubleAttribute ("swing", 0.18));
                engine.setLaneAttackMs (lane, (float) laneXml->getDoubleAttribute ("attack", 0.0));
                auto decay = (float) laneXml->getDoubleAttribute ("decay", 100.0);
                if (shouldMigrateLengthDefault && decay <= 5.0f)
                    decay = 100.0f;

                if (decay > 5.0f)
                    allLoadedLengthsAtMinimum = false;

                engine.setLaneDecayMs (lane, decay);
                engine.setLaneReleaseMs (lane, (float) laneXml->getDoubleAttribute ("release", 12.0));
            }

            if (allLoadedLengthsAtMinimum)
            {
                for (auto lane = 0; lane < DrumEngine::laneCount; ++lane)
                    engine.setLaneDecayMs ((DrumLane) lane, 100.0f);
            }
        }
        // Sessions from 1.x had no RIM / SHAKER / TOM lanes: open them empty so the beat sounds exactly as saved.
        if (stateVersion < 7)
            for (auto l : { DrumLane::rim, DrumLane::shaker, DrumLane::tom })
                for (int step = 0; step < DrumEngine::maxSteps; ++step)
                    engine.setStep (l, step, false, 0.0f);
    }
    {   // which saved settings a host handed us (Sam saw 8 bars on what he thought was a new instance): one line per restore
        auto log = df::DrumLibrary::dataDir().getChildFile ("host-state.log");
        if (log.getSize() > 20000) log.deleteFile();
        int hits = 0;
        for (int l = 0; l < DrumEngine::laneCount; ++l) for (int i = 0; i < DrumEngine::maxSteps; ++i) hits += engine.getStep ((DrumLane) l, i).active ? 1 : 0;
        log.appendText (juce::Time::getCurrentTime().toString (true, true) + "  " + juce::PluginHostType().getHostDescription()
                        + "  restored saved settings: " + juce::String (currentBars()) + " bars, " + juce::String (hits) + " hits, "
                        + juce::String (sizeInBytes) + " bytes\n");
    }
}

const char* AutoDrumsAudioProcessor::laneId (DrumLane lane)
{
    switch (lane)
    {
        case DrumLane::kick:         return "kick";
        case DrumLane::clap:         return "clap";
        case DrumLane::snare:        return "snare";
        case DrumLane::openHat:      return "open_hat";
        case DrumLane::closedHat:    return "closed_hat";
        case DrumLane::crash:        return "crash";
        case DrumLane::percussion:   return "percussion";
        case DrumLane::extra1:       return "extra_1";
        case DrumLane::extra2:       return "extra_2";
        case DrumLane::extra3:       return "extra_3";
        case DrumLane::extra4:       return "extra_4";
        case DrumLane::rim:          return "rim";
        case DrumLane::shaker:       return "shaker";
        case DrumLane::tom:          return "tom";
        case DrumLane::count:        break;
    }

    return "kick";
}

juce::AudioProcessorValueTreeState::ParameterLayout AutoDrumsAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "generator", 1 }, "Generator", true));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "bars", 1 }, "Bars", juce::StringArray { "1", "2", "4", "8" }, 0));   // a new instance opens on 1 bar (Sam, 1 Dec)

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "swing", 1 }, "Swing", juce::NormalisableRange<float> (0.0f, 0.65f, 0.01f), 0.18f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "density", 1 }, "Density", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.52f));   // = Classic 4x4 (Sam, 30 Nov: a new instance was far too busy)

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "variation", 1 }, "Variation", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.05f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "output", 1 }, "Output", juce::NormalisableRange<float> (-24.0f, 6.0f, 0.1f), -6.0f));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "style", 2 }, "Style", juce::StringArray { "House", "Speed Garage", "UK Garage 2-Step", "Tech House", "Deep / Minimal",
                                                                     "Breaks", "Jungle Rollers", "Jungle Choppy Break", "Jungle Steppers",
                                                                     "Hard House", "Afro House", "Disco / R&B", "Jungle Rollers Classic", "UK Garage 4x4",
                                                                     "Hard Bounce", "Hard Dance / Trance" }, 0));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "amount", 2 }, "Random Amount", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.10f));
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "fills", 2 }, "Fills", juce::StringArray { "Off", "Every 4", "Every 8", "Auto" }, 0));   // fills off until you ask for them (Sam, 1 Dec)

    return { params.begin(), params.end() };
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AutoDrumsAudioProcessor();
}
