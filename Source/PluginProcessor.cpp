#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BinaryData.h"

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
        { DrumLane::percussion, BinaryData::perc_baker_bongo_c_wav, BinaryData::perc_baker_bongo_c_wavSize, "Perc - Baker Bongo - C" }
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
    engine.setDefaultPattern();
    loadDefaultSamples();
}

void AutoDrumsAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const juce::ScopedLock lock (engineLock);
    engine.prepare (sampleRate, samplesPerBlock);
}

void AutoDrumsAudioProcessor::releaseResources()
{
    const juce::ScopedLock lock (engineLock);
    engine.reset();
}

juce::AudioProcessorEditor* AutoDrumsAudioProcessor::createEditor()
{
    return new AutoDrumsAudioProcessorEditor (*this);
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

    engine.setFallbackBpm (lastKnownBpm.load());
    engine.render (buffer, midi, position.hasValue() ? &*position : nullptr, enabled);

    buffer.applyGain (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));
}

bool AutoDrumsAudioProcessor::loadSample (DrumLane lane, const juce::File& file)
{
    const juce::ScopedLock lock (engineLock);
    return engine.loadSample (lane, file);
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

void AutoDrumsAudioProcessor::randomizeMovementPattern()
{
    const juce::ScopedLock lock (engineLock);
    randomSeed = randomSeed * 1664525u + 1013904223u;
    engine.setStyle (GrooveStyle::house);
    setPatternBarsFromChoice ((int) apvts.getRawParameterValue ("bars")->load());
    engine.setDensity (apvts.getRawParameterValue ("density")->load());
    engine.setVariation (apvts.getRawParameterValue ("variation")->load());
    engine.randomizeMovement (randomSeed);
}

void AutoDrumsAudioProcessor::applyCurrentStylePattern()
{
    const juce::ScopedLock lock (engineLock);
    setPatternBarsFromChoice ((int) apvts.getRawParameterValue ("bars")->load());
    engine.applyStylePattern (GrooveStyle::house);
}

void AutoDrumsAudioProcessor::setPatternBarsFromChoice (int choiceIndex)
{
    static constexpr int barsByChoice[] { 1, 2, 4, 8 };
    engine.setPatternBars (barsByChoice[juce::jlimit (0, 3, choiceIndex)]);
}

void AutoDrumsAudioProcessor::syncEngineSettingsForRenderLocked()
{
    engine.setStyle (GrooveStyle::house);
    setPatternBarsFromChoice ((int) apvts.getRawParameterValue ("bars")->load());
    engine.setDensity (apvts.getRawParameterValue ("density")->load());
    engine.setVariation (apvts.getRawParameterValue ("variation")->load());
    engine.setSoloMask (soloMask);
    engine.setMuteMask (muteMask);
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

    defaultsLoaded = true;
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
    xml->setAttribute ("autoDrumsStateVersion", 6);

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

        juce::String bits;
        juce::String velocities;
        for (auto step = 0; step < DrumEngine::maxSteps; ++step)
        {
            const auto s = engine.getStep (drumLane, step);
            bits << (s.active ? "1" : "0");
            velocities << juce::String (s.velocity, 3);
            if (step != DrumEngine::maxSteps - 1)
                velocities << ",";
        }

        auto* laneXml = pattern->createNewChildElement ("lane");
        laneXml->setAttribute ("id", laneId (drumLane));
        laneXml->setAttribute ("steps", bits);
        laneXml->setAttribute ("velocities", velocities);
        laneXml->setAttribute ("pitch", engine.getLanePitchSemitones (drumLane));
        laneXml->setAttribute ("level", engine.getLaneLevelDb (drumLane));
        laneXml->setAttribute ("swing", engine.getLaneSwing (drumLane));
        laneXml->setAttribute ("attack", engine.getLaneAttackMs (drumLane));
        laneXml->setAttribute ("decay", engine.getLaneDecayMs (drumLane));
        laneXml->setAttribute ("release", engine.getLaneReleaseMs (drumLane));
    }

    juce::String soloBits;
    juce::String muteBits;
    for (int lane = 0; lane < DrumEngine::laneCount; ++lane)
    {
        soloBits << (soloMask.test ((size_t) lane) ? "1" : "0");
        muteBits << (muteMask.test ((size_t) lane) ? "1" : "0");
    }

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
                else known = false;

                if (! known)
                    continue;

                const auto bits = laneXml->getStringAttribute ("steps");
                juce::StringArray velocities;
                velocities.addTokens (laneXml->getStringAttribute ("velocities"), ",", "");

                for (auto step = 0; step < DrumEngine::maxSteps; ++step)
                {
                    const auto active = step < bits.length() && bits[(int) step] == '1';
                    const auto velocity = step < velocities.size() ? (float) velocities[step].getDoubleValue() : 0.75f;
                    engine.setStep (lane, step, active, velocity);
                }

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
        juce::ParameterID { "bars", 1 }, "Bars", juce::StringArray { "1", "2", "4", "8" }, 0));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "swing", 1 }, "Swing", juce::NormalisableRange<float> (0.0f, 0.65f, 0.01f), 0.18f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "density", 1 }, "Density", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.72f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "variation", 1 }, "Variation", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.25f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "output", 1 }, "Output", juce::NormalisableRange<float> (-24.0f, 6.0f, 0.1f), -6.0f));

    return { params.begin(), params.end() };
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AutoDrumsAudioProcessor();
}
