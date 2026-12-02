// AutoDrums 2.0 offline tests.
//   AutoDrumsTest <outdir> [train] [accuracy] [similar] [stress] [engine] [licence] [ui] [demo] [video] [page]
// No section names = all except train / demo. Env: AUTODRUMS_DATA_DIR is set per section (temp library dirs).
//   AUTODRUMS_KEY_TRIAL / AUTODRUMS_KEY_OTHER / AUTODRUMS_KEY_ALL: keys minted by ~/tools/99hertz-toolkit/licence.php
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "UI/Look.h"
#include "Finder/DrumAnalysis.h"
#include "Finder/DrumLibrary.h"
#include "Styles.h"
#include <thread>
#include <unistd.h>
#include <map>

static int fails = 0, passes = 0;
static juce::String report;   // accuracy.md
static void check (bool ok, const juce::String& what)
{
    (ok ? passes : fails)++;
    std::printf ("%s %s\n", ok ? "  ok  " : "  FAIL", what.toRawUTF8());
}
static void line (const juce::String& s) { std::printf ("%s\n", s.toRawUTF8()); report << s << "\n"; }

static const juce::File products = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Desktop/Business/Products");
static const juce::File repo = juce::File (__FILE__).getParentDirectory().getParentDirectory();

// ── Labelled data ────────────────────────────────────────────────────────────
// Truth for Sam's kits = the folder Sam filed the sound in, with the file name deciding open / closed hats,
// shakers filed under hats, and toms filed under percussion.
static int truthFor (const juce::File& f)
{
    const auto p = f.getFullPathName();
    const auto n = f.getFileNameWithoutExtension().toLowerCase();
    const auto folder = f.getParentDirectory().getFileName().toLowerCase();
    if (p.contains ("/Breaks/") || p.contains ("/Loops/") || n.contains ("demo")) return df::loop;
    auto hat = [&] { return (n.contains ("open") || n.contains ("_oh_")) ? df::openHat : n.contains ("shaker") ? df::shaker : df::closedHat; };
    if (folder == "kick" || folder == "kicks") return df::kick;
    if (folder == "snare" || folder == "snares") return df::snare;
    if (folder == "clap" || folder == "claps") return df::clap;
    if (folder == "closed hat") return df::closedHat;
    if (folder == "open hat") return df::openHat;
    if (folder == "hats" || folder == "hi-hats") return hat();
    if (folder == "rim shots") return df::rim;
    if (folder == "shakers") return df::shaker;
    if (folder == "bongos" || folder == "congas" || folder == "woodblocks" || folder == "metal") return df::perc;
    if (folder == "percussion") return n.contains ("tom") ? df::tom : df::perc;
    if (folder == "fx") return df::fx;
    if (folder == "rides & crashes" || folder == "cymbals") return df::cymbal;
    return -1;
}

struct Item { juce::File file; int truth; juce::String kit; df::Features feat; double seconds = 0; };

static std::vector<Item> loadKits()
{
    std::vector<Item> out;
    const std::pair<const char*, const char*> kits[] = {
        { "House Drums Volume 1", "House Drums Vol 1" },
        { "Video Game Jungle Drum Kit", "Video Game Jungle" },
        { "Tech House Pack/Drums", "Tech House Pack" } };
    for (auto& [dir, name] : kits)
        for (auto& f : products.getChildFile (dir).findChildFiles (juce::File::findFiles, true, "*.wav;*.aif;*.aiff"))
            if (const int t = truthFor (f); t >= 0) out.push_back ({ f, t, name, {}, 0 });
    // the factory sounds that ship inside AutoDrums
    const std::pair<const char*, int> factory[] = { { "kick_909_a", df::kick }, { "clap_909_f", df::clap }, { "snare_garagey_ds", df::snare },
        { "open_hat_909_a", df::openHat }, { "closed_hat_crispy_808_b", df::closedHat }, { "crash_909_long_b", df::cymbal }, { "perc_baker_bongo_c", df::perc } };
    for (auto& [n, t] : factory) out.push_back ({ repo.getChildFile ("Resources/DefaultSamples").getChildFile (juce::String (n) + ".wav"), t, "AutoDrums factory", {}, 0 });
    return out;
}

// Splice: labelled by its own (very consistent) file + folder names. Only used to train / test the SOUND classifier.
static std::vector<Item> loadSplice()
{
    std::vector<Item> out;
    const auto root = df::DrumLibrary::spliceFolder();
    if (! root.isDirectory()) return out;
    for (auto& f : root.findChildFiles (juce::File::findFiles, true, "*.wav;*.aif;*.aiff"))
    {
        const auto h = df::classifyName (f.getFullPathName());
        if (h.cat < 0 || h.loopWord || h.genericHat || h.level > 1) continue;
        out.push_back ({ f, h.cat, "Splice", {}, 0 });
    }
    return out;
}

static void analyseAll (std::vector<Item>& items)
{
    std::atomic<size_t> next { 0 };
    std::vector<std::thread> pool;
    for (int w = 0; w < 10; ++w)
        pool.emplace_back ([&]
        {
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            for (size_t k; (k = next.fetch_add (1)) < items.size();)
                df::analyseFile (fm, items[k].file, items[k].feat, items[k].seconds);
        });
    for (auto& t : pool) t.join();
}

static std::vector<std::pair<int, df::Features>> trainingSet (const std::vector<Item>& a, const juce::String& excludeKit = {})
{
    std::vector<std::pair<int, df::Features>> d;
    for (auto& i : a)
        if (i.feat.valid && i.truth >= 0 && i.truth < df::numAudioCats && i.kit != excludeKit && i.seconds <= df::maxOneShotSeconds)
            d.push_back ({ i.truth, i.feat });
    return d;
}

static void writeCentroids (const df::Model& m)
{
    juce::String s;
    s << "// GENERATED by `AutoDrumsTest <out> train` (Test/Main.cpp) on " << juce::Time::getCurrentTime().toString (true, false) << ". Do not edit by hand.\n"
      << "// Learned from labelled one-shots: Sam's kits (House Drums Vol 1, Video Game Jungle, Tech House Pack, the factory sounds)\n"
      << "// + the Splice folder labelled by its file names. Per category: the average (z-scored) feature vector and its spread.\n"
      << "// Included inside namespace df by DrumAnalysis.cpp.\nnamespace centroids\n{\n";
    auto row = [] (const float* v, int n) { juce::String r ("{ "); for (int i = 0; i < n; ++i) r << juce::String (v[i], 5) << "f" << (i + 1 < n ? ", " : " }"); return r; };
    s << "inline constexpr float globalMean[numFeat] " << row (m.globalMean, df::numFeat) << ";\n";
    s << "inline constexpr float globalSd[numFeat] " << row (m.globalSd, df::numFeat) << ";\n";
    s << "inline constexpr int count[numAudioCats] { ";
    for (int c = 0; c < df::numAudioCats; ++c) s << m.count[c] << (c + 1 < df::numAudioCats ? ", " : " };\n");
    s << "inline constexpr float mean[numAudioCats][numFeat] {\n";
    for (int c = 0; c < df::numAudioCats; ++c) s << "    " << row (m.mean[c], df::numFeat) << ",   // " << df::catLabel (c) << "\n";
    s << "};\ninline constexpr float sd[numAudioCats][numFeat] {\n";
    for (int c = 0; c < df::numAudioCats; ++c) s << "    " << row (m.sd[c], df::numFeat) << ",\n";
    s << "};\n}\n";
    repo.getChildFile ("Source/Finder/Centroids.h").replaceWithText (s);
}

static void train()
{
    std::printf ("\n== train ==\n");
    auto kits = loadKits(), splice = loadSplice();
    analyseAll (kits); analyseAll (splice);
    auto all = kits; all.insert (all.end(), splice.begin(), splice.end());
    df::Model m;
    df::trainModel (m, trainingSet (all));
    writeCentroids (m);
    std::printf ("trained on %d one-shots (%d Sam, %d Splice). Rebuild to use.\n", (int) trainingSet (all).size(), (int) trainingSet (kits).size(), (int) trainingSet (splice).size());
}

// ── Accuracy ─────────────────────────────────────────────────────────────────
struct Tally
{
    int n[df::numCats] {}, ok[df::numCats] {};
    int conf[df::numCats][df::numCats] {};
    void add (int truth, int got) { ++n[truth]; if (truth == got) ++ok[truth]; ++conf[truth][juce::jlimit (0, df::numCats - 1, got)]; }
    int total() const { int t = 0; for (auto v : n) t += v; return t; }
    int right() const { int t = 0; for (auto v : ok) t += v; return t; }
    void print (const juce::String& title) const
    {
        line ("\n### " + title);
        line (juce::String ("Overall: ") + juce::String (right()) + " / " + juce::String (total()) + " = " + juce::String (100.0 * right() / juce::jmax (1, total()), 1) + " %\n");
        line ("| Category | Sounds | Right | Accuracy | Most often confused with |");
        line ("|---|---:|---:|---:|---|");
        for (int c = 0; c < df::numCats; ++c)
        {
            if (n[c] == 0) continue;
            int worst = -1, wc = 0;
            for (int d = 0; d < df::numCats; ++d) if (d != c && conf[c][d] > wc) { wc = conf[c][d]; worst = d; }
            line ("| " + juce::String (df::catLabel (c)) + " | " + juce::String (n[c]) + " | " + juce::String (ok[c]) + " | "
                  + juce::String (juce::roundToInt (100.0 * ok[c] / n[c])) + " % | " + (worst >= 0 ? juce::String (df::catLabel (worst)) + " (" + juce::String (wc) + ")" : juce::String ("-")) + " |");
        }
    }
};

static void accuracy()
{
    std::printf ("\n== classifier accuracy ==\n");
    auto kits = loadKits(), splice = loadSplice();
    analyseAll (kits); analyseAll (splice);
    line ("# DRUM FINDER classifier accuracy (" + juce::Time::getCurrentTime().toString (true, false) + ")");
    line ("\nTest set: Sam's own kits, labelled by the folder each sound is filed in: " + juce::String ((int) kits.size()) + " sounds "
          "(House Drums Vol 1, Video Game Jungle Drum Kit, Tech House Pack, the 7 factory sounds). Breaks / loops / demos count as Loops.");

    // A. the real thing: name + sound
    Tally full;
    for (auto& i : kits) full.add (i.truth, df::classify (i.file.getFullPathName(), i.feat, i.seconds).cat);
    full.print ("A. As shipped (file names + sound), Sam's kits");
    check (100.0 * full.right() / full.total() >= 90.0, "name + sound accuracy on Sam's kits >= 90 % (" + juce::String (100.0 * full.right() / full.total(), 1) + " %)");

    // B. sound only, honest: leave each kit out of training
    Tally sound;
    std::map<juce::String, bool> kitNames;
    for (auto& i : kits) kitNames[i.kit] = true;
    auto all = kits; all.insert (all.end(), splice.begin(), splice.end());
    for (auto& [kit, _] : kitNames)
    {
        df::Model m;
        df::trainModel (m, trainingSet (all, kit));
        for (auto& i : kits)
            if (i.kit == kit && i.truth < df::numAudioCats && i.feat.valid)
                sound.add (i.truth, df::classifyAudio (i.feat, m));
    }
    sound.print ("B. Sound only (names hidden), each kit left out of training, one-shots only");
    check (100.0 * sound.right() / juce::jmax (1, sound.total()) >= 50.0, "sound-only accuracy (kit held out) >= 50 % (" + juce::String (100.0 * sound.right() / juce::jmax (1, sound.total()), 1) + " %)");

    // C. sound only on Splice, 5-fold
    if (! splice.empty())
    {
        Tally sp;
        for (int fold = 0; fold < 5; ++fold)
        {
            std::vector<std::pair<int, df::Features>> tr;
            for (size_t k = 0; k < splice.size(); ++k)
                if ((int) (k % 5) != fold && splice[k].feat.valid && splice[k].seconds <= 4.0) tr.push_back ({ splice[k].truth, splice[k].feat });
            for (auto& i : kits) if (i.feat.valid && i.truth < df::numAudioCats) tr.push_back ({ i.truth, i.feat });
            df::Model m; df::trainModel (m, tr);
            for (size_t k = 0; k < splice.size(); ++k)
                if ((int) (k % 5) == fold && splice[k].feat.valid && splice[k].seconds <= 4.0 && splice[k].truth < df::numAudioCats)
                    sp.add (splice[k].truth, df::classifyAudio (splice[k].feat, m));
        }
        sp.print ("C. Sound only on the Splice folder (" + juce::String ((int) splice.size()) + " files its names label), 5-fold");
    }

    // D. hats with a plain "hat" name: does the sound pick closed vs open right?
    int hn = 0, hok = 0;
    for (auto& i : kits)
        if ((i.truth == df::closedHat || i.truth == df::openHat) && df::classifyName (i.file.getFullPathName()).genericHat)
        { ++hn; if (df::classify (i.file.getFullPathName(), i.feat, i.seconds).cat == i.truth) ++hok; }
    line ("\n### D. Hats named only \"hat\": closed / open picked by the sound: " + juce::String (hok) + " / " + juce::String (hn));

    // name rules on tricky real names
    const std::pair<const char*, int> names[] = {
        { "/x/DBM_CK_KICK_13.wav", df::kick }, { "/x/Hats/Classic Hat 09 - Open 11k.wav", df::openHat },
        { "/x/Hi-Hats/th_oh_short.wav", df::openHat }, { "/x/Rim Shots/th_crossstick.wav", df::rim },
        { "/x/Shakers/th_tambourine.wav", df::shaker }, { "/x/SFX/OS_SFX_Rise_Cymbal.wav", df::fx },
        { "/x/Bass_Shot/TSP_PPSG_bass_synth_starter_womp_Fmin.wav", df::other }, { "/x/Percussion/Cartridge Tom 01 - Low Echo.wav", df::tom },
        { "/x/vocals/oh_yeah_vocal.wav", df::other }, { "/x/One Shots/Kick/Kick 1.wav", df::kick },
        { "/x/Drums/Claps/th_clap_snappy.wav", df::clap }, { "/x/Kit_5_126_BPM_Cmaj/23_Downlift.wav", df::fx },
        { "/x/909/BD909_Long.wav", df::kick }, { "/x/samples/SnareRoll_01.wav", df::snare }, { "/x/Cymbals/RideBell.wav", df::cymbal } };
    for (auto& [p, want] : names)
        check (df::classifyName (p).cat == want, juce::String ("name rule: ") + juce::File (p).getFileName() + " -> " + df::catLabel (want)
               + " (got " + (df::classifyName (p).cat >= 0 ? df::catLabel (df::classifyName (p).cat) : "nothing") + ")");
    check (df::classifyName ("/x/Loops/Full Loop 1.wav").loopWord, "\"Full Loop 1\" is a loop word");
}

// ── SIMILAR ──────────────────────────────────────────────────────────────────
static juce::AudioBuffer<float> readMono (const juce::File& f, double& sr)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    juce::AudioBuffer<float> b (1, r != nullptr ? (int) r->lengthInSamples : 0);
    if (r == nullptr) return b;
    juce::AudioBuffer<float> t ((int) r->numChannels, (int) r->lengthInSamples);
    r->read (&t, 0, t.getNumSamples(), 0, true, true);
    b.clear();
    for (int c = 0; c < t.getNumChannels(); ++c) b.addFrom (0, 0, t, c, 0, t.getNumSamples(), 1.0f / t.getNumChannels());
    sr = r->sampleRate;
    return b;
}
static juce::AudioBuffer<float> resample (const juce::AudioBuffer<float>& in, double ratio)
{
    const int n = (int) (in.getNumSamples() / ratio);
    juce::AudioBuffer<float> o (1, juce::jmax (1, n));
    for (int i = 0; i < n; ++i)
    {
        const double p = i * ratio; const int a = (int) p; const float fr = (float) (p - a);
        const float x0 = in.getSample (0, juce::jmin (a, in.getNumSamples() - 1)), x1 = in.getSample (0, juce::jmin (a + 1, in.getNumSamples() - 1));
        o.setSample (0, i, x0 + (x1 - x0) * fr);
    }
    return o;
}

static void similarTests()
{
    std::printf ("\n== SIMILAR ==\n");
    auto kits = loadKits(), splice = loadSplice();
    analyseAll (kits); analyseAll (splice);
    std::vector<Item> pool;
    for (auto& v : { &kits, &splice }) for (auto& i : *v) if (i.feat.valid && i.seconds <= 4.0) pool.push_back (i);
    line ("\n# SIMILAR ranking\n\nPool: " + juce::String ((int) pool.size()) + " one-shots (Sam's kits + Splice).");

    // 1. a processed copy (-6 dB, +0.5 semitone, 3 ms of silence in front, faint noise) finds its original first
    int top1 = 0, top5 = 0, tested = 0;
    juce::Random rng (7);
    for (auto& seed : kits)
    {
        if (! seed.feat.valid || seed.truth == df::loop || seed.truth == df::fx || seed.seconds > 4.0) continue;
        double sr = 44100; auto b = readMono (seed.file, sr);
        if (b.getNumSamples() < 512) continue;
        auto v = resample (b, std::pow (2.0, 0.5 / 12.0));
        const int lead = (int) (0.003 * sr);
        juce::AudioBuffer<float> w (1, v.getNumSamples() + lead); w.clear();
        w.copyFrom (0, lead, v, 0, 0, v.getNumSamples());
        w.applyGain (0.5f);
        for (int i = 0; i < w.getNumSamples(); ++i) w.addSample (0, i, (rng.nextFloat() * 2.0f - 1.0f) * 0.005f);
        const auto vf = df::analyse (w.getReadPointer (0), w.getNumSamples(), sr, w.getNumSamples() / sr);
        std::vector<std::pair<float, juce::String>> d;
        for (auto& p : pool) d.push_back ({ df::distance (vf, p.feat), p.file.getFullPathName() });
        std::partial_sort (d.begin(), d.begin() + 5, d.end());
        ++tested;
        if (d[0].second == seed.file.getFullPathName()) ++top1;
        for (int k = 0; k < 5; ++k) if (d[(size_t) k].second == seed.file.getFullPathName()) { ++top5; break; }
    }
    line ("\n- A processed copy of each of Sam's one-shots (-6 dB, +0.5 semitone, 3 ms later, faint noise) finds its original: first "
          + juce::String (top1) + " / " + juce::String (tested) + ", in the top 5 " + juce::String (top5) + " / " + juce::String (tested));
    check (tested > 0 && top5 >= tested * 0.8, "processed copy: original in the top 5 for >= 80 % (" + juce::String (top5) + " / " + juce::String (tested) + ")");

    // 2. neighbours share the category (raw feature space, no category filter)
    int same = 0, all = 0;
    for (auto& seed : kits)
    {
        if (! seed.feat.valid || seed.truth >= df::numAudioCats) continue;
        std::vector<std::pair<float, int>> d;
        for (auto& p : kits) if (&p != &seed && p.feat.valid && p.truth < df::numAudioCats) d.push_back ({ df::distance (seed.feat, p.feat), p.truth });
        const int k = juce::jmin (10, (int) d.size());
        std::partial_sort (d.begin(), d.begin() + k, d.end());
        for (int i = 0; i < k; ++i) { ++all; if (d[(size_t) i].second == seed.truth) ++same; }
    }
    line ("- Of the 10 nearest sounds to each of Sam's one-shots (no category filter at all), " + juce::String (juce::roundToInt (100.0 * same / juce::jmax (1, all)))
          + " % are the same kind of drum. (In the plugin SIMILAR also keeps to the same category first.)");
    check (same > all * 0.5, "nearest neighbours mostly the same category (" + juce::String (juce::roundToInt (100.0 * same / juce::jmax (1, all))) + " %)");

    // 3. pitch order: +1, +3, +7 semitones move steadily further away
    int mono = 0, triples = 0;
    for (auto& seed : kits)
    {
        if (! seed.feat.valid || (seed.truth != df::kick && seed.truth != df::tom && seed.truth != df::perc)) continue;
        double sr = 44100; auto b = readMono (seed.file, sr);
        float dist[3]; int k = 0;
        for (double st : { 1.0, 3.0, 7.0 })
        {
            auto v = resample (b, std::pow (2.0, st / 12.0));
            dist[k++] = df::distance (seed.feat, df::analyse (v.getReadPointer (0), v.getNumSamples(), sr, v.getNumSamples() / sr));
        }
        ++triples;
        if (dist[0] < dist[1] && dist[1] < dist[2]) ++mono;
    }
    line ("- Kicks / toms / percussion pitched up 1, 3 and 7 semitones get steadily further away: " + juce::String (mono) + " / " + juce::String (triples));
    check (triples > 0 && mono >= triples * 0.7, "pitch distance grows with the interval for >= 70 % (" + juce::String (mono) + " / " + juce::String (triples) + ")");

    // 4. the library's own SIMILAR (same category first, no duplicates, sorted)
    auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("AutoDrumsTest-similar");
    tmp.deleteRecursively();
    setenv ("AUTODRUMS_DATA_DIR", tmp.getFullPathName().toRawUTF8(), 1);
    {
        df::DrumLibrary lib;
        lib.addFolder (products.getChildFile ("House Drums Volume 1"));
        lib.waitUntilIdle (60000);
        auto s = lib.snapshot();
        const int kick = s->byCat[df::kick].empty() ? -1 : s->byCat[df::kick][0];
        auto r = lib.similar (*s, kick, 20, true);
        bool sorted = true, sameCat = true;
        for (size_t i = 0; i < r.size(); ++i)
        {
            if (i > 0 && r[i].second < r[i - 1].second) sorted = false;
            if (i < 8 && s->entries[(size_t) r[i].first].cat != df::kick) sameCat = false;
        }
        check (r.size() == 20 && sorted, "library SIMILAR returns 20, nearest first");
        check (sameCat, "  the kicks come first for a kick (" + juce::String ((int) s->byCat[df::kick].size()) + " kicks in the folder)");
    }
}

// ── Indexer stress ───────────────────────────────────────────────────────────
static void stress (const juce::File& outDir)
{
    std::printf ("\n== indexer stress ==\n");
    juce::ignoreUnused (outDir);
    auto base = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("AutoDrumsTest-stress");
    auto big = base.getChildFile ("library");
    auto data = base.getChildFile ("data");
    data.deleteRecursively();
    setenv ("AUTODRUMS_DATA_DIR", data.getFullPathName().toRawUTF8(), 1);

    // 50,000 files = hard links to Sam's one-shots (and Splice's), 100 per folder: real audio, no extra disk space
    std::vector<juce::File> sources;
    for (auto& i : loadKits()) if (i.truth != df::loop) sources.push_back (i.file);
    if (auto sp = df::DrumLibrary::spliceFolder(); sp.isDirectory())
        for (auto& f : sp.findChildFiles (juce::File::findFiles, true, "*.wav")) if (f.getSize() < 400000) sources.push_back (f);
    const int target = 50000;
    if (big.findChildFiles (juce::File::findFiles, true, "*.wav").size() != target)
    {
        big.deleteRecursively();
        for (int i = 0; i < target; ++i)
        {
            const auto& src = sources[(size_t) (i % (int) sources.size())];
            auto dir = big.getChildFile ("Pack " + juce::String (i / 2000).paddedLeft ('0', 2)).getChildFile ("Folder " + juce::String ((i / 100) % 20).paddedLeft ('0', 2));
            dir.createDirectory();
            auto dst = dir.getChildFile (src.getFileNameWithoutExtension() + " " + juce::String (i).paddedLeft ('0', 5) + ".wav");
            if (::link (src.getFullPathName().toRawUTF8(), dst.getFullPathName().toRawUTF8()) != 0) src.copyFileTo (dst);
        }
    }
    line ("\n# Indexer stress test\n\nFolder: " + juce::String (target) + " WAVs in 500 folders (hard links to " + juce::String ((int) sources.size())
          + " real one-shots from Sam's kits + Splice).");
    {
        df::DrumLibrary lib;
        lib.waitUntilIdle (10000);
        // cancel part-way, then carry on
        lib.addFolder (big);
        juce::Thread::sleep (2500);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        lib.cancelScan();
        lib.waitUntilIdle (20000);
        const double stopMs = juce::Time::getMillisecondCounterHiRes() - t0;
        const int partial = lib.snapshot()->entries.size() > 0 ? (int) lib.snapshot()->entries.size() : 0;
        check (stopMs < 1000.0, "cancel stops the scan in " + juce::String (stopMs, 0) + " ms (kept " + juce::String (partial) + " sounds)");

        lib.rescan();
        lib.waitUntilIdle (600000);
        const auto st = lib.status();
        line ("- First full index (cold, every file decoded except the " + juce::String (partial) + " done before the cancel): "
              + juce::String (st.lastScanSeconds, 1) + " s for " + juce::String (st.toAnalyse) + " files, "
              + juce::String (st.toAnalyse / juce::jmax (0.01, st.lastScanSeconds), 0) + " files / s");
        check (st.sounds == target, "all " + juce::String (target) + " files indexed (" + juce::String (st.sounds) + ")");
        check (st.toAnalyse <= target - partial + 50, "  the files done before the cancel were not decoded again (" + juce::String (st.toAnalyse) + " decoded)");
    }
    {
        df::DrumLibrary lib;   // a new session: everything from the cache
        juce::Thread::sleep (300);
        // A host that only validates the plugin (Logic's hidden AU check) must never make it read sample folders.
        check (! lib.status().scanning && lib.status().sounds == 0, "a new DRUM FINDER reads no folders until it is opened");
        lib.start();           // what opening the plugin window does
        lib.waitUntilIdle (120000);
        const auto st = lib.status();
        line ("- Re-open with nothing changed: " + juce::String (st.lastScanSeconds, 2) + " s (walk + cache, " + juce::String (st.toAnalyse) + " decoded)");
        check (st.toAnalyse == 0 && st.sounds == target, "warm rescan decodes nothing");
        check (st.lastScanSeconds < 15.0, "  warm rescan of 50k files under 15 s");
        // incremental: 100 new files
        auto extra = big.getChildFile ("New Pack");
        extra.createDirectory();
        for (int i = 0; i < 100; ++i) sources[(size_t) i].copyFileTo (extra.getChildFile ("new " + juce::String (i) + ".wav"));
        lib.rescan();
        lib.waitUntilIdle (120000);
        const auto s2 = lib.status();
        line ("- 100 files added: " + juce::String (s2.lastScanSeconds, 2) + " s, " + juce::String (s2.toAnalyse) + " decoded");
        check (s2.toAnalyse == 100 && s2.sounds == target + 100, "incremental: only the 100 new files decoded");
        extra.deleteRecursively();
        lib.rescan();
        lib.waitUntilIdle (120000);
        check (lib.status().sounds == target, "deleted files drop out of the library");
        // queries stay fast on a big library
        auto s = lib.snapshot();
        const auto q0 = juce::Time::getMillisecondCounterHiRes();
        auto rows = lib.list (*s, df::kick, true, "", df::DrumLibrary::all);
        const auto q1 = juce::Time::getMillisecondCounterHiRes();
        auto sim = lib.similar (*s, rows.empty() ? 0 : rows[0], 20, true);
        const auto q2 = juce::Time::getMillisecondCounterHiRes();
        line ("- Kick list " + juce::String ((int) rows.size()) + " rows in " + juce::String (q1 - q0, 1) + " ms; SIMILAR over 50k in " + juce::String (q2 - q1, 1) + " ms");
        check (q2 - q1 < 200.0, "SIMILAR over 50k sounds under 200 ms");
        const auto cacheFile = data.getChildFile ("index.bin");
        line ("- Cache file: " + juce::String (cacheFile.getSize() / (1024.0 * 1024.0), 1) + " MB");
    }
    // the real Splice folder
    if (auto sp = df::DrumLibrary::spliceFolder(); sp.isDirectory())
    {
        data.deleteRecursively();
        df::DrumLibrary lib;
        lib.waitUntilIdle (10000);
        lib.addFolder (sp);
        lib.waitUntilIdle (600000);
        auto s = lib.snapshot();
        juce::String counts;
        for (int c = 0; c < df::numCats; ++c) counts << df::catLabel (c) << " " << (int) s->byCat[(size_t) c].size() << (c + 1 < df::numCats ? ", " : "");
        line ("- Sam's real Splice folder (" + sp.getFullPathName() + "): " + juce::String ((int) s->entries.size()) + " sounds in "
              + juce::String (lib.status().lastScanSeconds, 1) + " s cold. " + counts);
    }
    unsetenv ("AUTODRUMS_DATA_DIR");
}

// ── Engine / processor ───────────────────────────────────────────────────────
struct FakeHead : juce::AudioPlayHead
{
    double bpm = 124.0, ppq = 0.0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (playing);
        p.setTimeSignature (TimeSignature { 4, 4 });
        return p;
    }
};

static juce::AudioBuffer<float> render (AutoDrumsAudioProcessor& p, FakeHead& head, double seconds, double sr = 44100.0, int block = 512)
{
    const int n = (int) (seconds * sr);
    juce::AudioBuffer<float> out (2, n), buf (2, block);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < n; pos += block)
    {
        const int len = juce::jmin (block, n - pos);
        buf.setSize (2, len, false, false, true);
        p.processBlock (buf, midi);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, buf, c, 0, len);
        if (head.playing) head.ppq += len / sr * head.bpm / 60.0;
    }
    return out;
}
static float peakOf (const juce::AudioBuffer<float>& b) { return b.getMagnitude (0, b.getNumSamples()); }
static bool finite (const juce::AudioBuffer<float>& b)
{
    for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i))) return false;
    return true;
}
static void setUnlocked (AutoDrumsAudioProcessor& p, bool u)
{
    hz::LicenceInfo li;
    li.kind = u ? hz::LicenceInfo::pro : hz::LicenceInfo::none;
    li.email = u ? "you@example.com" : "";
    li.product = "autodrums";
    p.setLicenceInfo (li);
}

static void engineTests()
{
    std::printf ("\n== engine ==\n");
    auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("AutoDrumsTest-engine");
    tmp.deleteRecursively();
    setenv ("AUTODRUMS_DATA_DIR", tmp.getFullPathName().toRawUTF8(), 1);
    FakeHead head;
    AutoDrumsAudioProcessor p;
    p.setPlayHead (&head);
    p.prepareToPlay (44100.0, 512);
    setUnlocked (p, false);
    p.applyCurrentStylePattern();   // (a new instance opens blank: give it the style's groove)
    auto out = render (p, head, 4.0);
    check (finite (out) && peakOf (out) > 0.05f && peakOf (out) < 4.0f, "2 bars render, finite, audible (peak " + juce::String (peakOf (out), 2) + ")");

    // free: RIM / SHAKER / TOM silent; upgrade: they play
    for (auto l : { DrumLane::rim, DrumLane::shaker, DrumLane::tom })
    {
        p.toggleSoloLane ((int) l);
        p.setStep (l, 8, true);
        head.ppq = 0.0; setUnlocked (p, false);
        const float lockedPeak = peakOf (render (p, head, 4.0));
        head.ppq = 0.0; setUnlocked (p, true);
        const float openPeak = peakOf (render (p, head, 4.0));
        p.toggleSoloLane ((int) l);
        check (lockedPeak == 0.0f && openPeak > 0.01f, AutoDrumsAudioProcessor::laneName (l) + ": silent in the free version, plays with the upgrade ("
               + juce::String (openPeak, 3) + ")");
    }
    setUnlocked (p, false);
    check (! ad::gate::newLanes (false) && ad::gate::newLanes (true), "gate: new lanes need the upgrade");
    check (! ad::gate::drumFinder (false) && ad::gate::drumFinder (true) && ad::gate::folderLimit (false) == 0 && ad::gate::folderLimit (true) > 1000, "gate: DRUM FINDER is upgrade-only (0 folders free, unlimited with the upgrade)");
    check (! ad::gate::similar (false) && ! ad::gate::shuffleKit (false) && ! ad::gate::diskScan (false) && ! ad::gate::kitDrag (false), "gate: SIMILAR, SHUFFLE KIT, disk scan, KIT drag need the upgrade");
    check (ad::gate::loopDrag (false), "gate: 1.0's MIDI / AUDIO / STEMS drag-out stays free");
    check (p.shuffleKit (*new juce::Random (1)) == 0, "free: SHUFFLE KIT does nothing");
    check (p.exportKit (tmp.getChildFile ("kit-free")).isEmpty(), "free: KIT export does nothing");

    // live swap from another thread while the audio thread renders
    {
        auto kicks = products.getChildFile ("House Drums Volume 1/One Shots/Kick").findChildFiles (juce::File::findFiles, false, "*.wav");
        std::atomic<bool> run { true };
        std::thread audio ([&]
        {
            juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer m;
            while (run) { p.processBlock (b, m); head.ppq += 256 / 44100.0 * head.bpm / 60.0; }
        });
        int ok = 0;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        for (int i = 0; i < 300; ++i) ok += p.loadSample (DrumLane::kick, kicks[i % kicks.size()]) ? 1 : 0;
        const double ms = (juce::Time::getMillisecondCounterHiRes() - t0) / 300.0;
        run = false; audio.join();
        check (ok == 300, "300 live kick swaps while the audio thread plays (" + juce::String (ms, 2) + " ms each, decode outside the lock)");
        head.ppq = 0.0;
        check (finite (render (p, head, 2.0)), "  still finite afterwards");
    }

    // audition while stopped
    {
        head.playing = false;
        render (p, head, 0.2);
        p.previewFile (products.getChildFile ("House Drums Volume 1/One Shots/Snare/Snare 1.wav"));
        const float pk = peakOf (render (p, head, 0.5));
        check (pk > 0.05f, "audition plays with the transport stopped (peak " + juce::String (pk, 2) + ")");
        check (peakOf (render (p, head, 1.0)) == 0.0f, "  and then stops");
        head.playing = true;
    }

    // state: save -> load, plus a 1.0.2 session
    {
        p.loadSample (DrumLane::clap, products.getChildFile ("House Drums Volume 1/One Shots/Clap/Clap 3.wav"));
        p.toggleKeepLane ((int) DrumLane::snare);
        juce::MemoryBlock mb; p.getStateInformation (mb);
        AutoDrumsAudioProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
        bool same = true;
        for (auto l : AutoDrumsAudioProcessor::displayLanes())
            for (int s = 0; s < DrumEngine::maxSteps; ++s)
                if (q.getStep (l, s).active != p.getStep (l, s).active) same = false;
        check (same && q.getLoadedSampleName (DrumLane::clap) == "Clap 3" && q.isLaneKept ((int) DrumLane::snare), "save -> load: steps, samples, SHUFFLE KIT locks");

        auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
        xml->setAttribute ("autoDrumsStateVersion", 6);
        if (auto* pat = xml->getChildByName ("pattern"))
        {
            juce::Array<juce::XmlElement*> gone;
            for (auto* l : pat->getChildIterator())
                if (l->getStringAttribute ("id") == "rim" || l->getStringAttribute ("id") == "shaker" || l->getStringAttribute ("id") == "tom") gone.add (l);
            for (auto* l : gone) pat->removeChildElement (l, true);
        }
        xml->removeAttribute ("keepMask");
        juce::MemoryBlock old; juce::AudioProcessor::copyXmlToBinary (*xml, old);
        AutoDrumsAudioProcessor r; r.setStateInformation (old.getData(), (int) old.getSize());
        check (! r.getEngine().laneHasActiveSteps (DrumLane::rim) && ! r.getEngine().laneHasActiveSteps (DrumLane::shaker) && ! r.getEngine().laneHasActiveSteps (DrumLane::tom),
               "a 1.0 session opens with RIM / SHAKER / TOM empty (sounds as saved)");
        check (r.getLoadedSampleName (DrumLane::clap) == "Clap 3", "  and its samples");
    }

    // speed garage style differs from house
    {
        if (p.isLaneKept ((int) DrumLane::snare)) p.toggleKeepLane ((int) DrumLane::snare);
        p.applyCurrentStylePattern();
        int houseSn = 0; for (int s = 0; s < 16; ++s) houseSn += p.getStep (DrumLane::snare, s).active ? 1 : 0;
        setUnlocked (p, true);
        p.setStyleIndex (1);
        int gSn = 0; for (int s = 0; s < 16; ++s) gSn += p.getStep (DrumLane::snare, s).active ? 1 : 0;
        auto bb = [&] (int st) { return p.getStep (DrumLane::snare, st).active || p.getStep (DrumLane::clap, st).active; };
        check (bb (4) && bb (12), "speed garage: snare on 2 + 4 with ghosts (" + juce::String (houseSn) + " vs " + juce::String (gSn) + " hits, style " + juce::String (p.currentStyleIndex()) + ", density " + juce::String (p.getApvts().getRawParameterValue ("density")->load()) + ")");
        p.randomizeMovementPattern();
        check (p.getEngine().laneHasActiveSteps (DrumLane::rim) && p.getEngine().laneHasActiveSteps (DrumLane::shaker), "RANDOM writes rim + shaker patterns too");
        p.setStyleIndex (0);
        setUnlocked (p, false);
    }

    // styles, fills, RANDOM, locks, history, presets
    {
        auto barHits = [&] (DrumLane l, int bar) { int n = 0; for (int s2 = 0; s2 < 16; ++s2) n += p.getStep (l, bar * 16 + s2).active ? 1 : 0; return n; };
        auto laneBits = [&] (DrumLane l) { juce::String b; for (int s2 = 0; s2 < DrumEngine::maxSteps; ++s2) b << (p.getStep (l, s2).active ? "1" : "0"); return b; };
        setUnlocked (p, true);
        p.getApvts().getParameter ("bars")->setValueNotifyingHost (1.0f);   // 8 bars
        for (auto [id, v] : { std::pair<const char*, float> { "variation", 0.25f }, { "density", 0.72f }, { "fills", (float) styles::fillsAuto } })   // (these tests were written for the old, busier defaults)
            p.getApvts().getParameter (id)->setValueNotifyingHost (p.getApvts().getParameter (id)->convertTo0to1 (v));
        int stylesOk = 0;
        for (int st = 0; st < styles::numStyles(); ++st)
        {
            p.setStyleIndex (st);
            bool ok = p.getStep (DrumLane::kick, 0).active;   // every style starts on the 1
            int fillDiff = 0;
            for (auto l : { DrumLane::snare, DrumLane::clap, DrumLane::percussion, DrumLane::tom, DrumLane::kick, DrumLane::openHat })
                for (int s2 = 0; s2 < 16; ++s2) fillDiff += p.getStep (l, 7 * 16 + s2).active != p.getStep (l, 1 * 16 + s2).active ? 1 : 0;
            ok = ok && fillDiff > 0;
            stylesOk += ok ? 1 : 0;
            if (! ok) std::printf ("    style %s: kick on 1 %d, bar 8 differs from bar 2 by %d steps\n", styles::get (st).name.toRawUTF8(), (int) p.getStep (DrumLane::kick, 0).active, fillDiff);
        }
        // (Jungle Rollers Classic is the winning video's exact bar, no fills by design)
        check (stylesOk >= styles::numStyles() - 1, juce::String (stylesOk) + " / " + juce::String (styles::numStyles()) + " styles: kick on the 1, and bar 8 has a fill (differs from bar 2)");
        p.setStyleIndex (0);
        int anchors = 0;
        for (int bar = 0; bar < 8; ++bar) for (int b2 : { 0, 4, 8 }) anchors += p.getStep (DrumLane::kick, bar * 16 + b2).active ? 1 : 0;
        check (anchors == 24, "House: the 4x4 kick anchors are there in all 8 bars (bar 8 may drop the last one)");
        check (p.getEngine().getStep (DrumLane::crash, 0).active, "House: crash on bar 1 after the bar-8 fill");

        // RANDOM keeps locked lanes and the kit
        const auto keepBits = laneBits (DrumLane::clap);
        const auto kitBefore = p.getLoadedSampleName (DrumLane::kick);
        if (! p.isLaneKept ((int) DrumLane::clap)) p.toggleKeepLane ((int) DrumLane::clap);
        const auto hatBefore = laneBits (DrumLane::closedHat) + laneBits (DrumLane::shaker) + laneBits (DrumLane::rim);
        p.randomizeMovementPattern();
        check (laneBits (DrumLane::clap) == keepBits && p.getLoadedSampleName (DrumLane::kick) == kitBefore, "RANDOM: the locked clap lane and the sounds stay");
        check (laneBits (DrumLane::closedHat) + laneBits (DrumLane::shaker) + laneBits (DrumLane::rim) != hatBefore, "RANDOM: the unlocked lanes change");
        p.toggleKeepLane ((int) DrumLane::clap);

        // AMOUNT: subtle vs wild
        auto spread = [&] (float amount)
        {
            p.getApvts().getParameter ("amount")->setValueNotifyingHost (amount);
            int diffs = 0;
            for (int k = 0; k < 10; ++k)
            {
                p.randomizeMovementPattern();
                const auto a2 = laneBits (DrumLane::closedHat) + laneBits (DrumLane::snare) + laneBits (DrumLane::percussion);
                p.randomizeMovementPattern();
                const auto b3 = laneBits (DrumLane::closedHat) + laneBits (DrumLane::snare) + laneBits (DrumLane::percussion);
                for (int i = 0; i < a2.length(); ++i) diffs += a2[i] != b3[i] ? 1 : 0;
            }
            return diffs;
        };
        const int subtle = spread (0.1f), wild = spread (0.9f);
        check (wild > subtle * 2, "AMOUNT: wild rolls differ much more than subtle ones (" + juce::String (subtle) + " vs " + juce::String (wild) + " changed steps)");
        p.getApvts().getParameter ("amount")->setValueNotifyingHost (0.35f);

        // per-lane dice
        const auto otherBits = laneBits (DrumLane::kick) + laneBits (DrumLane::clap);
        const auto hb = laneBits (DrumLane::closedHat);
        for (int k = 0; k < 5 && laneBits (DrumLane::closedHat) == hb; ++k) p.rollLane (DrumLane::closedHat);
        check (laneBits (DrumLane::kick) + laneBits (DrumLane::clap) == otherBits && laneBits (DrumLane::closedHat) != hb, "lane dice: only that lane changes");

        // MUTATE: small, never the anchors
        const auto before = laneBits (DrumLane::kick) + laneBits (DrumLane::closedHat) + laneBits (DrumLane::snare) + laneBits (DrumLane::percussion) + laneBits (DrumLane::rim) + laneBits (DrumLane::shaker) + laneBits (DrumLane::openHat);
        p.mutatePattern();
        const auto after = laneBits (DrumLane::kick) + laneBits (DrumLane::closedHat) + laneBits (DrumLane::snare) + laneBits (DrumLane::percussion) + laneBits (DrumLane::rim) + laneBits (DrumLane::shaker) + laneBits (DrumLane::openHat);
        int d = 0; for (int i = 0; i < before.length(); ++i) d += before[i] != after[i] ? 1 : 0;
        bool anch = true; for (int bar = 0; bar < 8; ++bar) for (int b2 : { 0, 4, 8 }) anch = anch && p.getStep (DrumLane::kick, bar * 16 + b2).active;
        check (d >= 3 && d <= 80 && anch, "MUTATE: " + juce::String (d) + " steps changed (a few edits, each in every bar), kick anchors untouched");

        // UNDO / REDO / HISTORY
        const auto now = laneBits (DrumLane::closedHat);
        p.randomizeMovementPattern();
        const auto rolled = laneBits (DrumLane::closedHat);
        p.undo();
        const bool back = laneBits (DrumLane::closedHat) == now;
        p.redo();
        check (back && laneBits (DrumLane::closedHat) == rolled, "UNDO brings the last pattern back, REDO the roll");
        for (int k = 0; k < 30; ++k) p.randomizeMovementPattern();
        check ((int) p.getHistory().size() == AutoDrumsAudioProcessor::historyMax, "HISTORY keeps the last " + juce::String (AutoDrumsAudioProcessor::historyMax) + " patterns");
        p.restoreHistory (3);
        check (laneBits (DrumLane::closedHat) == [&] { juce::String b; for (auto& x : std::vector<SequencerStep> (p.getHistory()[3].steps.begin() + (int) DrumLane::closedHat * DrumEngine::maxSteps, p.getHistory()[3].steps.begin() + ((int) DrumLane::closedHat + 1) * DrumEngine::maxSteps)) b << (x.active ? "1" : "0"); return b; }(),
               "  stepping back to an older roll restores it exactly");
        const auto favCount = p.loadFavourites().size();
        p.saveFavourite();
        check (p.loadFavourites().size() == favCount + 1, "KEEP saves the pattern for later sessions");

        // presets
        int freeOk = 0, total = styles::numPresets();
        for (int i = 0; i < total; ++i) { setUnlocked (p, false); freeOk += p.presetAllowed (i) ? 1 : 0; }
        int expectFree = 0;
        for (int st = 0; st < styles::numStyles(); ++st)
            if (ad::gate::style (st, false)) { int n = 0; for (int i = 0; i < total; ++i) n += styles::preset (i).style == st ? 1 : 0; expectFree += juce::jmin (n, ad::gate::freePresetsPerStyle); }
        check (freeOk == expectFree, "free: " + juce::String (freeOk) + " of " + juce::String (total) + " factory presets (first 2 of each free style)");
        setUnlocked (p, false);
        check (! p.setStyleIndex (5) && p.setStyleIndex (3) && p.setStyleIndex (6), "free: upgrade styles refused, free styles (incl. Jungle Rollers) fine");
        check (! p.saveUserPreset ("x"), "free: saving your own preset needs the upgrade");
        setUnlocked (p, true);
        check (p.applyPreset (13) && p.currentStyleIndex() == styles::preset (13).style, juce::String ("preset ") + styles::preset (13).name + " applies its style");
        check (p.saveUserPreset ("AutoDrums Test Preset") && p.loadUserPreset (AutoDrumsAudioProcessor::userPresetDir().getChildFile ("AutoDrums Test Preset.autodrums")), "save + load your own preset");
        AutoDrumsAudioProcessor::userPresetDir().getChildFile ("AutoDrums Test Preset.autodrums").deleteFile();

        // MIDI drag-out is tidy
        auto mid = tmp.getChildFile ("pattern.mid");
        p.exportMidiPattern (mid);
        juce::MidiFile mf; juce::FileInputStream in (mid); mf.readFrom (in);
        std::map<int, int> notes; juce::String tname;
        for (int t = 0; t < mf.getNumTracks(); ++t)
            for (auto* ev : *mf.getTrack (t))
            {
                if (ev->message.isNoteOn()) ++notes[ev->message.getNoteNumber()];
                if (ev->message.isTextMetaEvent() && ev->message.getMetaEventType() == 3) tname = ev->message.getTextFromTextMetaEvent();
            }
        int expected = 0;
        for (auto l : AutoDrumsAudioProcessor::displayLanes()) if (p.getEngine().laneHasActiveSteps (l)) ++expected;
        check (tname.startsWith ("AutoDrums - ") && (int) notes.size() == expected && mf.getNumTracks() == 1,
               "MIDI: one named track (" + tname + "), one note per lane (" + juce::String ((int) notes.size()) + " notes for " + juce::String (expected) + " lanes)");

        // jungle family
        {
            setUnlocked (p, true);
            for (auto [id, v] : { std::pair<const char*, float> { "density", 0.75f }, { "amount", 0.35f } })   // (the knobs, not the last preset's)
                p.getApvts().getParameter (id)->setValueNotifyingHost (p.getApvts().getParameter (id)->convertTo0to1 (v));
            p.setStyleIndex (6);
            const bool rollers = p.getStep (DrumLane::snare, 4).active && p.getStep (DrumLane::snare, 12).active && p.getStep (DrumLane::kick, 0).active;
            int ghosts = 0; float ghostVel = 0;
            for (int s2 = 0; s2 < 16 * 3; ++s2) if (s2 % 16 != 4 && s2 % 16 != 12 && p.getStep (DrumLane::snare, s2).active) { ++ghosts; ghostVel += p.getStep (DrumLane::snare, s2).velocity; }
            check (rollers && ghosts >= 4 && ghostVel / juce::jmax (1, ghosts) < 0.6f, "Jungle Rollers: kick on 1, snare on 2 + 4, " + juce::String (ghosts) + " quiet ghost snares in bars 1-3 (avg velocity " + juce::String (ghostVel / juce::jmax (1, ghosts), 2) + ")");
            p.setStyleIndex (7);
            int rush = 0; for (int s2 = 7 * 16 + 8; s2 < 8 * 16; ++s2) rush += p.getStep (DrumLane::snare, s2).active ? 1 : 0;
            check (rush >= 5, "Jungle Choppy Break: a snare rush in bar 8 (" + juce::String (rush) + " hits in the last half bar)");
            p.setStyleIndex (8);
            check (p.getStep (DrumLane::snare, 8).active && ! p.getStep (DrumLane::snare, 4).active && ! p.getStep (DrumLane::snare, 12).active, "Jungle Steppers: half-time, the snare on 3");
            int jp = -1; for (int i = 0; i < styles::numPresets(); ++i) if (styles::preset (i).kit == 2) { jp = i; break; }
            check (jp >= 0 && p.applyPreset (jp) && p.getLoadedSampleName (DrumLane::snare).startsWith ("Classic Snare"), juce::String ("jungle preset loads Sam's Video Game Jungle kit (") + p.getLoadedSampleName (DrumLane::snare) + ")");
        }

        // AUDIO drag-out: exact length, seamless, at odd tempos
        for (double bpm : { 170.0, 124.0, 97.3 })
        {
            head.bpm = bpm; head.ppq = 0.0; head.playing = true;
            render (p, head, 0.2);
            auto f = tmp.getChildFile ("loop " + juce::String (bpm) + ".wav");
            p.exportAudioLoop (f);
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
            const auto want = (juce::int64) std::llround (60.0 / bpm * 4.0 * 44100.0 * p.currentBars());
            juce::AudioBuffer<float> b (2, r != nullptr ? (int) r->lengthInSamples : 0);
            if (r != nullptr) r->read (&b, 0, b.getNumSamples(), 0, true, true);
            const float jump = b.getNumSamples() > 2 ? std::abs (b.getSample (0, 0) - b.getSample (0, b.getNumSamples() - 1)) : 1.0f;
            check (r != nullptr && r->lengthInSamples == want && finite (b) && peakOf (b) < 1.0f && jump < 0.2f,
                   "AUDIO loop at " + juce::String (bpm, 1) + " BPM: exactly " + juce::String (want) + " samples (" + juce::String (r != nullptr ? r->lengthInSamples : 0) + "), peak " + juce::String (peakOf (b), 2) + ", seam jump " + juce::String (jump, 3));
        }
        head.bpm = 124.0;

        // learned rules file
        auto rules = tmp.getChildFile ("style_rules.json");
        rules.replaceWithText (R"({"styles": {"Deep / Minimal": {"swing_pct": 57, "lanes": {"rim": {"body": [0,0,0,1,0,0,0,0,0,0,0,1,0,0,0,0]}}}}})");
        check (styles::loadRules (rules) && std::abs (styles::get (4).swingPct - 57.0f) < 0.01f, "style_rules.json loads (swing + weights)");
        auto rules2 = tmp.getChildFile ("style_rules_analysis.json");
        rules2.replaceWithText (R"({"grid": {"steps": 16}, "lane_map": {"kick": "kick", "snare_clap": "snare"},
            "styles": {"breaks_jungle": {"swing": {"mpc_percent": [52, 55, 58]},
              "body": {"kick": {"prob": [0.95,0,0,0,0,0,0,0,0,0,0.6,0,0,0,0,0]}, "snare_clap": {"prob": [0,0,0,0,0.9,0,0,0.2,0,0,0,0,0.9,0,0,0.3]}},
              "fills": {"templates": [{"applies_at": "bar8_of_8", "lane": "snare_clap", "action": "add", "steps": [13,14,15], "prob": 0.4},
                                      {"applies_at": "bar8_of_8", "lane": "kick", "action": "remove", "steps": [10], "prob": 0.3}]}}}})");
        const bool ok2 = styles::loadRules (rules2);
        const auto& jr = styles::get (6);
        check (ok2 && std::abs (jr.swingPct - 55.0f) < 0.01f && jr.learned.on && std::abs (jr.learned.lanes[(size_t) DrumLane::kick].prob[10] - 0.6f / 0.95f) < 0.001f
               && jr.learned.lanes[(size_t) DrumLane::kick].anchor[0] && styles::learnedFrom() == rules2.getFullPathName(),
               "loop-analysis format (README_style_rules.md) loads: swing 55 %, kick probabilities + anchors");
        setUnlocked (p, false);
        p.getApvts().getParameter ("bars")->setValueNotifyingHost (0.0f);
    }

    // library gate: free sees the first folder only; SHUFFLE KIT with the upgrade
    {
        auto& lib = *p.library;
        lib.addFolder (products.getChildFile ("House Drums Volume 1"));
        lib.addFolder (products.getChildFile ("Tech House Pack"));
        lib.waitUntilIdle (60000);
        auto s = lib.snapshot();
        const auto freeKicks = lib.list (*s, df::kick, false, "", df::DrumLibrary::all).size();
        const auto allKicks = lib.list (*s, df::kick, true, "", df::DrumLibrary::all).size();
        check (freeKicks == 0 && allKicks == 15, "free: DRUM FINDER lists nothing (upgrade: " + juce::String ((int) allKicks) + " kicks from 2 folders)");
        check (lib.similar (*s, s->byCat[df::kick].empty() ? -1 : s->byCat[df::kick][0], 20, false).empty(), "free: SIMILAR returns nothing");
        setUnlocked (p, true);
        juce::Random rng (3);
        if (! p.isLaneKept ((int) DrumLane::snare)) p.toggleKeepLane ((int) DrumLane::snare);
        const auto before = p.getLoadedSampleName (DrumLane::snare);
        const int changed = p.shuffleKit (rng);
        check (changed >= 3 && p.getLoadedSampleName (DrumLane::snare) == before, "SHUFFLE KIT changes the kit (" + juce::String (changed) + " lanes) and keeps the locked snare");
        auto kit = p.exportKit (tmp.getChildFile ("kit"));
        check (kit.size() >= 5, "KIT export writes the one-shots + loop (" + juce::String (kit.size()) + " files)");
        setUnlocked (p, false);
        lib.removeFolder (products.getChildFile ("House Drums Volume 1").getFullPathName());
        lib.removeFolder (products.getChildFile ("Tech House Pack").getFullPathName());
        lib.waitUntilIdle (60000);
    }

    // CPU
    {
        head.ppq = 0.0;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        render (p, head, 30.0);
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        check (ms / 30000.0 * 100.0 < 5.0, "30 s rendered at " + juce::String (ms / 300.0, 2) + " % of one core");
    }
    p.setPlayHead (nullptr);
    unsetenv ("AUTODRUMS_DATA_DIR");
}

static void licenceTests()
{
    std::printf ("\n== licence ==\n");
    check (juce::String (ad::licenceId) == "autodrums", "licence id = autodrums");
    {
        const auto mine = hz::Licence (ad::licenceId).check();
        static const char* kinds[] { "none", "trial", "pro", "trialExpired", "invalid", "saveFailed", "needsActivation" };
        std::printf ("  (this Mac's saved autodrums licence: %s, unlocked %d, product %s)\n", kinds[(int) mine.kind], (int) mine.unlocked(), mine.product.toRawUTF8());
    }
    auto env = [] (const char* n) { auto* v = std::getenv (n); return juce::String (v != nullptr ? v : ""); };
    if (env ("AUTODRUMS_KEY_TRIAL").isEmpty()) { std::printf ("  (no test keys in the env: skipped)\n"); return; }
    check (hz::Licence::verify (env ("AUTODRUMS_KEY_TRIAL"), "autodrums").kind == hz::LicenceInfo::trial, "a 7-day autodrums trial key unlocks");
    check (! hz::Licence::verify (env ("AUTODRUMS_KEY_OTHER"), "autodrums").unlocked(), "a key for another plugin does not");
    check (hz::Licence::verify (env ("AUTODRUMS_KEY_ALL"), "autodrums").kind == hz::LicenceInfo::pro, "an \"all\" (bundle) key is a pro key for autodrums");
    check (! hz::Licence::verify (env ("AUTODRUMS_KEY_TRIAL").dropLastCharacters (3) + "AAA", "autodrums").unlocked(), "a tampered key does not");
}

// ── UI snapshots + demo ──────────────────────────────────────────────────────
static juce::Array<juce::File> ownKits()
{
    return { products.getChildFile ("House Drums Volume 1"), products.getChildFile ("Video Game Jungle Drum Kit"),
             products.getChildFile ("Tech House Pack"), products.getChildFile ("Products/Sample Packs/UK Deep Minimal Tech House Sample Pack") };
}

static void save (juce::Component& c, const juce::File& f, juce::Rectangle<int> area = {})
{
    if (area.isEmpty()) area = c.getLocalBounds();
    auto img = c.createComponentSnapshot (area, true, 2.0f);
    f.deleteFile();
    juce::FileOutputStream fo (f);
    juce::PNGImageFormat().writeImageToStream (img, fo);
}
static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }


// 30 Nov: Sam hears a harsh noise when pressing FILLS; SHUFFLE KIT must not change the pattern
static void diagTests (const juce::File& outDir)
{
    std::printf ("\n== FILLS noise / SHUFFLE KIT pattern ==\n");
    auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("AutoDrumsTest-diag");
    tmp.deleteRecursively();
    setenv ("AUTODRUMS_DATA_DIR", tmp.getFullPathName().toRawUTF8(), 1);
    FakeHead head;
    AutoDrumsAudioProcessor p;
    p.setPlayHead (&head);
    p.prepareToPlay (44100.0, 512);
    setUnlocked (p, true);
    for (auto d : ownKits()) p.library->addFolder (d);
    p.library->waitUntilIdle (300000);

    auto steps = [&] { juce::String s; for (int l = 0; l < DrumEngine::laneCount; ++l) for (int i = 0; i < 128; ++i) { auto st = p.getStep ((DrumLane) l, i); s << (st.active ? juce::String (juce::roundToInt (st.velocity * 99)) : juce::String ("-")) << ","; } return s; };
    juce::Random rng (3);
    p.randomizeMovementPattern();
    const auto before = steps();
    p.shuffleKit (rng);
    const auto after = steps();
    int diff = 0; { juce::StringArray a, b; a.addTokens (before, ",", ""); b.addTokens (after, ",", ""); for (int i = 0; i < a.size(); ++i) if (a[i] != b[i]) ++diff; }
    {   // a new instance opens blank on 1 bar, no preset (Sam, 1 Dec)
        AutoDrumsAudioProcessor fresh;
        fresh.prepareToPlay (44100.0, 512);
        int kicks = 0, claps = 0, lateKick = 0;
        for (int s2 = 0; s2 < 16; ++s2) { kicks += fresh.getStep (DrumLane::kick, s2).active; claps += fresh.getStep (DrumLane::clap, s2).active; }
        for (int s2 = 16; s2 < 128; ++s2) lateKick += fresh.getStep (DrumLane::kick, s2).active;
        int all = 0; for (int l = 0; l < DrumEngine::laneCount; ++l) for (int s2 = 0; s2 < 128; ++s2) all += fresh.getStep ((DrumLane) l, s2).active;
        std::printf ("  new instance: %d bar(s), %d hits (%d kicks, %d claps, %d later)\n", fresh.currentBars(), all, kicks, claps, lateKick);
        check (fresh.currentBars() == 1 && all == 0 && fresh.patternName.isEmpty(), "a new instance opens blank on 1 bar, no preset");
    }
    {   // the lane lock (was KEEP, Sam 1 Dec): every button leaves a locked lane alone
        auto lane = [&] (DrumLane l) { juce::String b; for (int i = 0; i < 128; ++i) { auto st = p.getStep (l, i); b << (st.active ? juce::String (juce::roundToInt (st.velocity * 99)) : juce::String ("-")) << ","; } return b; };
        if (! p.isLaneKept ((int) DrumLane::kick)) p.toggleKeepLane ((int) DrumLane::kick);
        const auto k0 = lane (DrumLane::kick);
        const auto kickSound = p.getLoadedSampleName (DrumLane::kick);
        p.randomizeMovementPattern();  const bool r1 = lane (DrumLane::kick) == k0;
        p.mutatePattern();             const bool r2 = lane (DrumLane::kick) == k0;
        p.applyFills ((int) std::lround (p.getApvts().getRawParameterValue ("fills")->load()), true);
                                       const bool r3 = lane (DrumLane::kick) == k0;
        juce::Random rr (9); p.shuffleKit (rr);
        const bool r4 = lane (DrumLane::kick) == k0 && p.getLoadedSampleName (DrumLane::kick) == kickSound;
        std::printf ("  lock: random %d mutate %d fills %d shuffle %d\n", r1, r2, r3, r4);
        check (r1 && r2 && r3 && r4, "a locked lane survives RANDOM, MUTATE, FILLS and SHUFFLE KIT (hits and sound)");
        p.toggleKeepLane ((int) DrumLane::kick);
    }
    check (diff == 0, "SHUFFLE KIT leaves the pattern alone (" + juce::String (diff) + " steps changed)");

    // FILLS: adds a fill / a new fill; bars without a fill keep your pattern exactly
    {
        auto barSteps = [&] (int bar) { juce::String s; for (int l = 0; l < DrumEngine::laneCount; ++l) for (int i = bar * 16; i < bar * 16 + 16; ++i) { auto st = p.getStep ((DrumLane) l, i); if ((DrumLane) l == DrumLane::crash && i % 16 == 0) continue; s << (st.active ? "x" : "."); } return s; };   // (the crash after a fill belongs to the fill)
        p.getApvts().getParameter ("bars")->setValueNotifyingHost (p.getApvts().getParameter ("bars")->convertTo0to1 (3));   // 8 bars
        p.getApvts().getParameter ("fills")->setValueNotifyingHost (p.getApvts().getParameter ("fills")->convertTo0to1 (0));
        p.randomizeMovementPattern();
        p.setStep (DrumLane::percussion, 18, ! p.getStep (DrumLane::percussion, 18).active);   // a hand edit in bar 2
        juce::StringArray before; for (int b = 0; b < 8; ++b) before.add (barSteps (b));
        p.getApvts().getParameter ("fills")->setValueNotifyingHost (p.getApvts().getParameter ("fills")->convertTo0to1 (styles::fillsAuto));
        p.applyFills (styles::fillsOff, true);
        juce::StringArray f1; for (int b = 0; b < 8; ++b) f1.add (barSteps (b));
        bool keptOthers = true; for (int b : { 0, 1, 2, 4, 5, 6 }) keptOthers = keptOthers && f1[b] == before[b];
        check (keptOthers, "FILLS keeps every bar that isn't a fill (and your hand edit)");
        check (f1[7] != before[7], "FILLS adds a fill in bar 8");
        p.applyFills (styles::fillsAuto, true);
        juce::StringArray f2; for (int b = 0; b < 8; ++b) f2.add (barSteps (b));
        check (f2[7] != f1[7] || f2[3] != f1[3], "pressing FILLS again gives a different fill");
        keptOthers = true; for (int b : { 0, 1, 2, 4, 5, 6 }) keptOthers = keptOthers && f2[b] == before[b];
        check (keptOthers, "...and still keeps the rest");
    }
    {   // every FILLS press changes the pattern, on 1, 2, 4 and 8 bars (Sam, 30 Nov: "fill button doesn't work")
        bool allChange = true;
        for (int bc : { 0, 1, 2, 3 })
        {
            AutoDrumsAudioProcessor f2;
            f2.prepareToPlay (44100.0, 512);
            f2.getApvts().getParameter ("bars")->setValueNotifyingHost (f2.getApvts().getParameter ("bars")->convertTo0to1 ((float) bc));
            f2.applyCurrentStylePattern();
            auto all = [&] { juce::String s2; for (int l = 0; l < DrumEngine::laneCount; ++l) for (int i = 0; i < 128; ++i) s2 << (f2.getStep ((DrumLane) l, i).active ? "x" : "."); return s2; };
            for (int k = 0; k < 4; ++k)
            {
                const auto b0 = all();
                f2.applyFills ((int) std::lround (f2.getApvts().getRawParameterValue ("fills")->load()), true);
                if (all() == b0) allChange = false;
            }
            if (bc == 0)
            {
                juce::String row; for (int l : { 0, 1, 2, 4 }) { for (int i = 0; i < 16; ++i) row << (f2.getStep ((DrumLane) l, i).active ? "X" : "."); row << " "; }
                std::printf ("  info  1-bar loop after FILLS (kick clap snare c-hat): %s\n", row.toRawUTF8());
            }
        }
        check (allChange, "every FILLS press gives a new fill (1, 2, 4 and 8 bars)");
    }
    {   // the lane dice: a new pattern for that lane only, same sound
        AutoDrumsAudioProcessor f3;
        f3.prepareToPlay (44100.0, 512);
        setUnlocked (f3, true);
        auto lane = [&] (DrumLane l) { juce::String s2; for (int i = 0; i < 128; ++i) s2 << (f3.getStep (l, i).active ? "x" : "."); return s2; };
        int newPatterns = 0; bool soundSame = true, othersSame = true;
        for (int k = 0; k < 6; ++k)
        {
            const auto sh = lane (DrumLane::shaker), kk = lane (DrumLane::kick), snd = f3.getSamplePath (DrumLane::shaker);
            f3.rollLane (DrumLane::shaker);
            newPatterns += lane (DrumLane::shaker) != sh ? 1 : 0;
            soundSame = soundSame && f3.getSamplePath (DrumLane::shaker) == snd;
            othersSame = othersSame && lane (DrumLane::kick) == kk;
            std::printf ("  info  shaker dice %d: %s\n", k, lane (DrumLane::shaker).substring (0, 32).toRawUTF8());
        }
        check (newPatterns >= 5 && soundSame && othersSame, "shaker dice: new shaker pattern each roll (" + juce::String (newPatterns) + "/6), same sound, other lanes untouched");
    }
    {   // BARS keeps your pattern: 1 bar -> 2 bars repeats it
        AutoDrumsAudioProcessor f4;
        f4.prepareToPlay (44100.0, 512);
        auto* prm = f4.getApvts().getParameter ("bars");
        prm->setValueNotifyingHost (prm->convertTo0to1 (0.0f));
        f4.resizePattern (8);
        f4.setStep (DrumLane::percussion, 5, true);   // a hand-made hit
        auto bar = [&] (int b) { juce::String s2; for (int l = 0; l < DrumEngine::laneCount; ++l) for (int i = 0; i < 16; ++i) s2 << (f4.getStep ((DrumLane) l, b * 16 + i).active ? "x" : "."); return s2; };
        const auto one = bar (0);
        const int old = f4.currentBars();
        prm->setValueNotifyingHost (prm->convertTo0to1 (1.0f));
        f4.resizePattern (old);
        check (f4.currentBars() == 2 && bar (0) == one && bar (1) == one, "BARS 1 -> 2 keeps your bar and repeats it");
        check (f4.undo() && f4.currentBars() >= 1 && bar (0) == one, "...and UNDO goes back");
    }
    {   // the name: CUSTOM after a hand edit, your preset's name after saving, the style's after RANDOM
        AutoDrumsAudioProcessor f5;
        f5.prepareToPlay (44100.0, 512);
        setUnlocked (f5, true);
        check (f5.patternName.isEmpty(), "a new instance shows the style's name");
        f5.setStep (DrumLane::percussion, 3, true);
        check (f5.patternName == "Custom", "a hand edit -> CUSTOM");
        check (f5.saveUserPreset ("My Test Groove") && f5.patternName == "My Test Groove", "saving your preset -> its name");
        juce::MemoryBlock mb; f5.getStateInformation (mb);
        AutoDrumsAudioProcessor f6; f6.setStateInformation (mb.getData(), (int) mb.getSize());
        check (f6.patternName == "My Test Groove", "...saved with the song");
        f5.randomizeMovementPattern();
        check (f5.patternName.isEmpty(), "RANDOM -> the style's name again");
        AutoDrumsAudioProcessor::userPresetDir().getChildFile ("My Test Groove.autodrums").deleteFile();
    }
    // FILLS while playing: look for clicks (sample jumps) and peaks vs the same audio without the press
    auto stats = [] (const juce::AudioBuffer<float>& b, int from, int to, float& peak, float& jump)
    {
        peak = 0; jump = 0;
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = juce::jmax (1, from); i < juce::jmin (to, b.getNumSamples()); ++i)
            {
                const float v = b.getSample (c, i);
                if (! std::isfinite (v)) { peak = 999; return; }
                peak = juce::jmax (peak, std::abs (v));
                jump = juce::jmax (jump, std::abs (v - b.getSample (c, i - 1)));
            }
    };
    auto base = render (p, head, 3.0);
    float bp, bj; stats (base, 0, base.getNumSamples(), bp, bj);
    juce::AudioBuffer<float> all (2, 44100 * 12); all.clear(); int pos = 0;
    auto add = [&] (const juce::AudioBuffer<float>& b) { for (int c = 0; c < 2; ++c) all.copyFrom (c, pos, b, c, 0, juce::jmin (b.getNumSamples(), all.getNumSamples() - pos)); pos += b.getNumSamples(); };
    add (base);
    float worstP = 0, worstJ = 0;
    for (int k = 0; k < 4; ++k)
    {
        auto* prm = p.getApvts().getParameter ("fills");
        const int f = ((int) std::lround (p.getApvts().getRawParameterValue ("fills")->load()) + 1) % styles::numFillModes;
        const int oldF = (int) std::lround (p.getApvts().getRawParameterValue ("fills")->load());
        prm->setValueNotifyingHost (prm->convertTo0to1 ((float) f));
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        p.applyFills (oldF, true);
        std::printf ("  info  FILLS press %d: pattern rebuilt in %.2f ms (one 512 block = 11.6 ms)\n", k, juce::Time::getMillisecondCounterHiRes() - t0);
        auto b = render (p, head, 0.7 + 0.13 * k);
        float pk, jp; stats (b, 0, 4410, pk, jp);   // the first 100 ms after the press
        worstP = juce::jmax (worstP, pk); worstJ = juce::jmax (worstJ, jp);
        add (b);
    }
    {
        for (auto l : { DrumLane::kick, DrumLane::snare, DrumLane::clap, DrumLane::closedHat, DrumLane::openHat })
            check (! p.getSamplePath (l).startsWith ("factory:"), "lane uses a DRUM FINDER sound (embedded on save)");
        juce::MemoryBlock mb;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        p.getStateInformation (mb);
        const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
        std::printf ("  info  getStateInformation: %.1f ms, %d KB\n", ms, (int) (mb.getSize() / 1024));
        // what the audio thread waits for while a host saves: how long the engine lock is held
        std::atomic<bool> go { false }; double worst = 0;
        std::thread saver ([&] { while (! go) {} juce::MemoryBlock m2; p.getStateInformation (m2); });
        go = true;
        for (int i = 0; i < 200; ++i)
        {
            const auto a0 = juce::Time::getMillisecondCounterHiRes();
            juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer mid;
            p.processBlock (b, mid);
            worst = juce::jmax (worst, juce::Time::getMillisecondCounterHiRes() - a0);
        }
        saver.join();
        std::printf ("  info  slowest audio block while the host saves: %.2f ms (must stay well under 11.6)\n", worst);
        check (worst < 5.0, "saving the song doesn't stall the audio");
    }
    std::printf ("  info  normal: peak %.3f jump %.3f | right after FILLS: peak %.3f jump %.3f\n", bp, bj, worstP, worstJ);
    check (worstP <= juce::jmax (1.0f, bp * 1.3f) && worstJ <= juce::jmax (0.5f, bj * 1.5f), "no harsh noise when pressing FILLS");
    juce::WavAudioFormat wav;
    auto f = outDir.getChildFile ("fills-press.wav"); f.deleteFile();
    if (auto os = f.createOutputStream())
        if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (os.get(), 44100, 2, 24, {}, 0))) { os.release(); w->writeFromAudioSampleBuffer (all, 0, pos); }
}


static void presetDump()
{
    for (int barsChoice : { 0, 1, 2, 3 })
    {
        AutoDrumsAudioProcessor f2;
        f2.prepareToPlay (44100.0, 512);
        f2.getApvts().getParameter ("bars")->setValueNotifyingHost (f2.getApvts().getParameter ("bars")->convertTo0to1 ((float) barsChoice));
        f2.applyCurrentStylePattern();
        auto all = [&] { juce::String s2; for (int l = 0; l < DrumEngine::laneCount; ++l) for (int i = 0; i < 128; ++i) s2 << (f2.getStep ((DrumLane) l, i).active ? "x" : "."); return s2; };
        int changed[3] {};
        for (int k = 0; k < 3; ++k)
        {
            const auto before = all();
            f2.applyFills ((int) std::lround (f2.getApvts().getRawParameterValue ("fills")->load()), true);
            const auto after = all();
            for (int i = 0; i < before.length(); ++i) changed[k] += before[i] != after[i];
        }
        std::printf ("  FILLS on a fresh instance, bars choice %d: steps changed per press %d %d %d\n", barsChoice, changed[0], changed[1], changed[2]);
    }
    {
        AutoDrumsAudioProcessor fresh;
        fresh.prepareToPlay (44100.0, 512);
        std::printf ("\n== a new instance (bars 1-2, 4, 8) ==\n");
        const char* nm[] = { "kick","clap","snare","ohat","chat","crash","perc","x1","x2","x3","x4","rim","shkr","tom" };
        for (int l = 0; l < DrumEngine::laneCount; ++l)
        {
            juce::String row; int n = 0;
            for (int b : { 0, 1, 3, 7 }) { for (int s = 0; s < 16; ++s) { auto st = fresh.getStep ((DrumLane) l, b * 16 + s); row << (st.active ? "X" : "."); n += st.active; } row << " "; }
            if (n > 0) std::printf ("  %-5s %s\n", nm[l], row.toRawUTF8());
        }
    }
    AutoDrumsAudioProcessor p;
    p.prepareToPlay (44100.0, 512);
    setUnlocked (p, true);
    const char* names[] = { "kick","clap","snare","ohat","chat","crash","perc","x1","x2","x3","x4","rim","shkr","tom" };
    for (int i = 0; i < styles::numPresets(); ++i)
    {
        const auto& pr = styles::preset (i);
        if (pr.style == 0) continue;
        p.applyPreset (i);
        std::printf ("\n== %s (dens %.2f amt %.2f var %.2f) bars 1-2, 4, 8 ==\n", pr.name, pr.density, pr.amount, pr.variation);
        for (int l = 0; l < DrumEngine::laneCount; ++l)
        {
            juce::String row; int n = 0;
            for (int b : { 0, 1 }) { for (int s = 0; s < 16; ++s) { auto st = p.getStep ((DrumLane) l, b * 16 + s); row << (st.active ? (st.velocity > 0.6f ? "X" : "x") : "."); n += st.active; } row << " "; }
            if (n > 0) std::printf ("  %-5s %s\n", names[l], row.toRawUTF8());
        }
    }
}

static void snapshots (const juce::File& outDir)
{
    std::printf ("\n== UI snapshots ==\n");
    auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("AutoDrumsTest-ui");
    tmp.deleteRecursively();
    setenv ("AUTODRUMS_DATA_DIR", tmp.getFullPathName().toRawUTF8(), 1);
    FakeHead head;
    AutoDrumsAudioProcessor p;
    p.setPlayHead (&head);
    p.prepareToPlay (44100.0, 512);
    setUnlocked (p, false);
    for (auto d : ownKits()) p.library->addFolder (d);   // Sam's own packs only (never Splice or third-party names in pictures)
    p.library->waitUntilIdle (300000);
    {
        std::unique_ptr<AutoDrumsAudioProcessorEditor> ed (dynamic_cast<AutoDrumsAudioProcessorEditor*> (p.createEditor()));
        pump (300);
        ed->selectLane (DrumLane::kick);
        ed->finder.showAll();
        ed->finder.selectRow (2);
        render (p, head, 1.3);
        pump (200);
        save (*ed, outDir.getChildFile ("1 main view (free).png"));
        save (*ed, outDir.getChildFile ("2 DRUM FINDER (free).png"), ed->finder.getBounds().expanded (8));
        ed->openPro ("SIMILAR IS AN UPGRADE FEATURE");
        pump (100);
        save (*ed, outDir.getChildFile ("5 upgrade panel.png"));
    }
    setUnlocked (p, true);
    {
        std::unique_ptr<AutoDrumsAudioProcessorEditor> ed (dynamic_cast<AutoDrumsAudioProcessorEditor*> (p.createEditor()));
        pump (300);
        p.toggleKeepLane ((int) DrumLane::kick);
        juce::Random rng (11);
        p.shuffleKit (rng);
        ed->laneChanged();
        ed->selectLane (DrumLane::rim);
        ed->finder.showAll();
        ed->finder.selectRow (1);
        render (p, head, 0.7);
        pump (200);
        save (*ed, outDir.getChildFile ("3 main view (licensed).png"));
        {   // DRUM FINDER is one-shots only (Sam, 1 Dec): no loop is listed under any type, folder or search
            auto snap = p.library->snapshot();
            int loopsInLib = 0, loopsShown = 0;
            for (int i = 0; i < (int) snap->entries.size(); ++i) if (snap->entries[(size_t) i].cat == df::loop) ++loopsInLib;
            for (auto i : p.library->list (*snap, -1, true, {}, df::DrumLibrary::all)) if (snap->entries[(size_t) i].cat == df::loop) ++loopsShown;
            std::printf ("  loops in your folders: %d, shown in DRUM FINDER: %d\n", loopsInLib, loopsShown);
            check (loopsInLib > 0 && loopsShown == 0, "DRUM FINDER hides loops (one-shots only)");
        }
        {   // the menus wear the plugin look (Sam, 1 Dec): a mock HISTORY menu drawn with the editor's look-and-feel
            auto& lf = ed->getLookAndFeel();
            const int W2 = 300, rowH2 = 28;
            struct It { const char* t; int kind; bool tick, sub, active; };   // kind 0 item, 1 header, 2 separator
            const It items[] = { { "Last patterns (newest first)", 1, false, false, true }, { "5.  DICE SHAKER", 0, false, false, true },
                                 { "4.  MUTATE", 0, true, false, true }, { "3.  FILLS AUTO", 0, false, false, true }, { "2.  RANDOM", 0, false, false, true },
                                 { "1.  Start", 0, false, false, true }, { "", 2, false, false, true }, { "KEPT (3)", 0, false, true, true }, { "Nothing yet", 0, false, false, false } };
            const int H2 = 12 + 8 * rowH2 + 9;
            juce::Image img (juce::Image::ARGB, W2 * 2, H2 * 2, true);
            { juce::Graphics g (img); g.addTransform (juce::AffineTransform::scale (2.0f));
              lf.drawPopupMenuBackground (g, W2, H2);
              int y = 6;
              for (auto& it : items)
              {
                  const int h = it.kind == 2 ? 9 : rowH2;
                  const juce::Rectangle<int> r (6, y, W2 - 12, h);
                  if (it.kind == 1) lf.drawPopupMenuSectionHeader (g, r, it.t);
                  else lf.drawPopupMenuItem (g, r, it.kind == 2, it.active, std::string (it.t) == "3.  FILLS AUTO", it.tick, it.sub, it.t, {}, nullptr, nullptr);
                  y += h;
              } }
            auto f = outDir.getChildFile ("3c history menu.png"); f.deleteFile();
            juce::FileOutputStream fo (f); juce::PNGImageFormat().writeImageToStream (img, fo);
        }
        {   // a blank AutoDrums says NO PRESET (not the style name, which read as a loaded preset)
            AutoDrumsAudioProcessor fresh;
            fresh.prepareToPlay (44100.0, 512);
            std::unique_ptr<AutoDrumsAudioProcessorEditor> fe (dynamic_cast<AutoDrumsAudioProcessorEditor*> (fresh.createEditor()));
            pump (200);
            save (*fe, outDir.getChildFile ("0 new instance.png"));
            fresh.toggleStep (DrumLane::kick, 0);
            pump (200);
            check (fe->styleScreenName() != "NO PRESET", "a step in: the screen leaves NO PRESET");
            fresh.toggleStep (DrumLane::kick, 0);
            pump (200);
            check (fe->styleScreenName() == "NO PRESET", "a new instance shows NO PRESET");
            fresh.applyCurrentStylePattern();
            check ((int) std::lround (fresh.getApvts().getRawParameterValue ("fills")->load()) == 0, "a new instance has FILLS off");
            {   // the toolbar, in Sam's order, fits and every button gets its own clicks (1 Dec: CLEAR was under the grid)
                const auto tb = fe->toolbar();
                bool order = true, top = true, fits = true;
                for (size_t i = 0; i < tb.size(); ++i)
                {
                    const auto c = tb[i]->getBounds().getCentre();
                    juce::Component* hit = nullptr;   // topmost child that takes clicks at the button's centre
                    for (int k = fe->getNumChildComponents(); --k >= 0;)
                    {
                        auto* ch = fe->getChildComponent (k);
                        bool self = false, kids = false; ch->getInterceptsMouseClicks (self, kids);
                        if (ch->isVisible() && (self || kids) && ch->getBounds().contains (c)) { hit = ch; break; }
                    }
                    top &= hit == tb[i];
                    if (hit != tb[i]) std::printf ("  blocked: %s by %s\n", tb[i]->getButtonText().toRawUTF8(), hit ? typeid (*hit).name() : "null");
                    fits &= tb[i]->getRight() <= 800 && tb[i]->getWidth() >= 50;
                    if (i > 0) order &= tb[i]->getX() >= tb[i - 1]->getRight();
                }
                check (order && fits, "toolbar: MUTATE UNDO REDO HISTORY CLEAR FILLS RANDOM SOUNDS + LANE FULL VIEW, no overlap, fits");
                check (top, "every toolbar button is clickable (nothing on top of it)");
                save (*fe, outDir.getChildFile ("0c toolbar.png"), { 30, 110, 800, 60 });
            }
            if (! fresh.isLaneKept ((int) DrumLane::kick)) fresh.toggleKeepLane ((int) DrumLane::kick);
            const int kicksBefore = [&] { int n = 0; for (int i = 0; i < 16; ++i) n += fresh.getStep (DrumLane::kick, i).active; return n; }();
            fe->toolbar()[4]->triggerClick();   // the real CLEAR button
            pump (100);
            int kicks = 0, others = 0;
            for (int i = 0; i < 128; ++i) { kicks += fresh.getStep (DrumLane::kick, i).active; others += fresh.getStep (DrumLane::closedHat, i).active + fresh.getStep (DrumLane::clap, i).active; }
            check (kicksBefore > 0 && kicks >= kicksBefore && others == 0, "CLEAR empties the grid but keeps a locked lane");
            fresh.toggleKeepLane ((int) DrumLane::kick);
            fresh.clearPattern();
            pump (200);
            check (fe->styleScreenName() == "NO PRESET", "CLEAR with nothing locked: back to NO PRESET");
            fresh.undo();
            int back = 0; for (int i = 0; i < 16; ++i) back += fresh.getStep (DrumLane::kick, i).active;
            check (back > 0, "UNDO after CLEAR brings the hits back");
            save (*fe, outDir.getChildFile ("0b clear button.png"), { 0, 150, 900, 120 });
            fresh.editorBeingDeleted (fe.get());
        }
        {   // an added lane shows a × that removes it (Sam, 1 Dec)
            p.getEngine().setStep (DrumLane::extra1, 0, true, 0.8f);
            ed->laneChanged();
            pump (100);
            auto& lg = ed->laneGrid();
            int row = -1;
            for (int r = 0; r < (int) lg.lanes.size(); ++r) if (lg.lanes[(size_t) r] == DrumLane::extra1) row = r;
            save (*ed, outDir.getChildFile ("3d added lane.png"), lg.getBounds().expanded (4));
            if (row >= 0)
            {
                const int y = LaneGrid::headerH + row * lg.rowH + lg.rowH / 2, x = LaneGrid::nameW - 6 - 13;
                juce::MouseEvent me (juce::Desktop::getInstance().getMainMouseSource(), { (float) x, (float) y }, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                     &lg, &lg, juce::Time::getCurrentTime(), { (float) x, (float) y }, juce::Time::getCurrentTime(), 1, false);
                lg.mouseDown (me);
                pump (50);
            }
            bool still = false;
            for (auto l : lg.lanes) still |= l == DrumLane::extra1;
            check (row >= 0 && ! still && ! p.getEngine().laneHasActiveSteps (DrumLane::extra1), "the × on an added lane removes it");
            {   // and on a built-in lane: hidden (saved with the song), + LANE brings it back
                int tr = -1;
                for (int r = 0; r < (int) lg.lanes.size(); ++r) if (lg.lanes[(size_t) r] == DrumLane::tom) tr = r;
                if (tr >= 0)
                {
                    const int y = LaneGrid::headerH + tr * lg.rowH + lg.rowH / 2, x = LaneGrid::nameW - 6 - 13;
                    juce::MouseEvent me (juce::Desktop::getInstance().getMainMouseSource(), { (float) x, (float) y }, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                         &lg, &lg, juce::Time::getCurrentTime(), { (float) x, (float) y }, juce::Time::getCurrentTime(), 1, false);
                    lg.mouseDown (me);
                    pump (50);
                }
                bool tomShown = false;
                for (auto l : lg.lanes) tomShown |= l == DrumLane::tom;
                juce::MemoryBlock mb; p.getStateInformation (mb);
                AutoDrumsAudioProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
                check (tr >= 0 && ! tomShown && p.isLaneHidden ((int) DrumLane::tom) && q.isLaneHidden ((int) DrumLane::tom), "the × on TOM hides it, saved with the song");
                save (*ed, outDir.getChildFile ("3e lane removed.png"), lg.getBounds().expanded (4));
                p.setLaneHidden ((int) DrumLane::clap, true);
                ed->resetLanes();
                pump (50);
                bool tomBack = false, clapBack = false;
                for (auto l : lg.lanes) { tomBack |= l == DrumLane::tom; clapBack |= l == DrumLane::clap; }
                check (tomBack && clapBack && ! p.isLaneHidden ((int) DrumLane::tom), "+ LANE → RESET LANES brings every standard lane back");
            }
        }
        {   // the lane lock (was KEEP): padlock + message
            if (p.isLaneKept ((int) DrumLane::kick)) p.toggleKeepLane ((int) DrumLane::kick);
            ed->laneGrid().toggleLaneLock (DrumLane::kick);
            pump (100);
            save (*ed, outDir.getChildFile ("3b lane locked.png"), ed->laneGrid().getBounds().expanded (4));
            check (p.isLaneKept ((int) DrumLane::kick), "padlock click locks the lane");
            ed->laneGrid().toggleLaneLock (DrumLane::kick);
        }
        ed->selectLane (DrumLane::kick);
        ed->finder.showSimilar (p.getSamplePath (DrumLane::kick));
        pump (200);
        save (*ed, outDir.getChildFile ("4 SIMILAR results.png"), ed->finder.getBounds().expanded (8));
        save (*ed, outDir.getChildFile ("4b SIMILAR in the full view.png"));
        // 30 Nov: folder view (opens blank, tabs, CLEAR), quiet hits only faded when you turn them down, renamed lanes
        {
            ed->finder.similarTo_clearForTests();
            ed->finder.clearView();
            check (ed->finder.numRows() == 0, "DRUM FINDER opens blank");
            ed->finder.showAll();
            const int all = ed->finder.numRows();
            check (all > 0, "ALL shows sounds");
            const auto folders = p.library->folders();
            if (folders.size() > 0)
            {
                ed->finder.setViewForTests ({ folders[0] });
                check (ed->finder.numRows() > 0 && ed->finder.numRows() <= all, "one folder shows only its sounds");
            }
            pump (100);
            save (*ed, outDir.getChildFile ("7 DRUM FINDER one folder.png"), ed->finder.getBounds().expanded (8));
            ed->finder.clearView();
            pump (50);
            save (*ed, outDir.getChildFile ("7b DRUM FINDER blank.png"), ed->finder.getBounds().expanded (8));
            ed->finder.showAll();

            if (! p.getStep (DrumLane::kick, 0).active) p.toggleStep (DrumLane::kick, 0);   // (a new instance opens blank)
            int hit = -1;
            for (int s = 0; s < 16; ++s) if (p.getStep (DrumLane::kick, s).active) { hit = s; break; }
            check (hit >= 0, "kick has a hit to turn down");
            p.setStepVelocity (DrumLane::kick, hit, 0.3f);
            p.setLaneTitle (DrumLane::kick, "808 Kick");
            ed->laneChanged();
            pump (100);
            save (*ed, outDir.getChildFile ("8 renamed lane + quiet hit.png"));
            ed->setFinderHidden (true);
            pump (100);
            check (! ed->finder.isVisible() && ed->gridWidth() > 1000, "DRUM FINDER hides and the grid takes the room");
            save (*ed, outDir.getChildFile ("9 DRUM FINDER hidden.png"));
            ed->setFinderHidden (false);
            check (ed->finder.isVisible(), "...and comes back");
            juce::MemoryBlock mb;
            p.getStateInformation (mb);
            AutoDrumsAudioProcessor q;
            q.setStateInformation (mb.getData(), (int) mb.getSize());
            check (q.laneTitle (DrumLane::kick) == "808 Kick", "lane name saved with the song");
            check (q.getStep (DrumLane::kick, hit).userVel && std::abs (q.getStep (DrumLane::kick, hit).velocity - 0.3f) < 0.01f, "turned-down hit saved with the song");
            check (! q.getStep (DrumLane::snare, 4).userVel, "generated hits not marked");
            p.setLaneTitle (DrumLane::kick, "");
            check (p.laneTitle (DrumLane::kick) == AutoDrumsAudioProcessor::laneName (DrumLane::kick), "empty name = default");

            // SHUFFLE KIT, then UNDO = the kit you had (with your hand-picked sound), REDO = the shuffled one
            juce::Random r2 (5);
            const auto snaps = p.library->snapshot();
            const auto sn = p.library->list (*snaps, df::snare, true, "", df::DrumLibrary::all);
            if (sn.size() > 2) p.loadSample (DrumLane::snare, juce::File (snaps->entries[(size_t) sn[2]].path));   // picked by hand, no history
            const auto mine = p.getSamplePath (DrumLane::snare), myHat = p.getSamplePath (DrumLane::closedHat);
            p.shuffleKit (r2);
            const auto shuffled = p.getSamplePath (DrumLane::snare);
            check (shuffled != mine || p.getSamplePath (DrumLane::closedHat) != myHat, "SHUFFLE KIT changed the kit");
            check (p.undo() && p.getSamplePath (DrumLane::snare) == mine && p.getSamplePath (DrumLane::closedHat) == myHat, "UNDO after SHUFFLE KIT brings the kit back");
            check (p.redo() && p.getSamplePath (DrumLane::snare) == shuffled, "REDO brings the shuffled kit back");
        }
        int jp = -1; for (int i = 0; i < styles::numPresets(); ++i) if (styles::preset (i).kit == 2) { jp = i; break; }
        p.applyPreset (jp);
        ed->laneChanged();
        ed->openPresets();
        pump (100);
        save (*ed, outDir.getChildFile ("6 presets.png"));
        ed->setVisible (true);
        for (auto* c : ed->getChildren()) if (dynamic_cast<PresetPanel*> (c) != nullptr) c->setVisible (false);
        ed->setBigView (true);
        head.bpm = 170.0; head.ppq = 0.0;
        render (p, head, 1.05);
        ed->repaint();
        pump (200);
        save (*ed, outDir.getChildFile ("7 FULL VIEW (jungle, for videos).png"));
        ed->setBigView (false);
        head.bpm = 124.0;
    }
    check (outDir.getChildFile ("1 main view (free).png").existsAsFile(), "snapshots written to " + outDir.getFullPathName());
    p.setPlayHead (nullptr);
    unsetenv ("AUTODRUMS_DATA_DIR");
}

// 60 s demo: the beat plays while DRUM FINDER swaps sounds in, one every 2 bars, like a screen capture.
static void demo (const juce::File& outDir)
{
    std::printf ("\n== demo ==\n");
    auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("AutoDrumsTest-demo");
    tmp.deleteRecursively();
    setenv ("AUTODRUMS_DATA_DIR", tmp.getFullPathName().toRawUTF8(), 1);
    auto frames = outDir.getChildFile ("demo-frames");
    frames.deleteRecursively(); frames.createDirectory();
    FakeHead head; head.bpm = 126.0;
    AutoDrumsAudioProcessor p;
    p.setPlayHead (&head);
    const double sr = 44100.0;
    p.prepareToPlay (sr, 512);
    setUnlocked (p, true);
    p.getApvts().getParameter ("bars")->setValueNotifyingHost (p.getApvts().getParameter ("bars")->convertTo0to1 (1));
    p.getApvts().getParameter ("output")->setValueNotifyingHost (p.getApvts().getParameter ("output")->convertTo0to1 (-8.0f));
    p.applyCurrentStylePattern();
    for (auto d : ownKits()) p.library->addFolder (d);
    p.library->waitUntilIdle (300000);
    std::unique_ptr<AutoDrumsAudioProcessorEditor> ed (dynamic_cast<AutoDrumsAudioProcessorEditor*> (p.createEditor()));
    pump (300);
    ed->finder.showAll();

    const double barSec = 4.0 * 60.0 / head.bpm;
    const int totalBars = (int) std::ceil (60.0 / barSec);
    juce::AudioBuffer<float> all (2, (int) (totalBars * barSec * sr));
    all.clear();
    juce::String concat, log;
    int frameNo = 0, written = 0;
    auto snap = p.library->snapshot();
    auto pickList = [&] (DrumLane l) { return p.library->list (*snap, AutoDrumsAudioProcessor::laneCategory (l), true, "", df::DrumLibrary::all); };
    struct Step { DrumLane lane; int pick; const char* what; };
    // what happens at each 2-bar mark
    std::vector<std::function<juce::String()>> actions;
    auto swap = [&] (DrumLane l, int k) { return [&, l, k]
    {
        auto rows = pickList (l);
        if (rows.empty()) return juce::String ("-");
        ed->selectLane (l);
        ed->finder.selectRow (k % (int) rows.size());   // LIVE: selecting = swapping in, in time
        return AutoDrumsAudioProcessor::laneName (l) + " -> " + p.getLoadedSampleName (l);
    }; };
    actions.push_back ([&] { ed->selectLane (DrumLane::kick); return juce::String ("the beat"); });
    for (int k : { 1, 4, 7 }) actions.push_back (swap (DrumLane::kick, k));
    for (int k : { 2, 5 }) actions.push_back (swap (DrumLane::clap, k));
    for (int k : { 3, 8 }) actions.push_back (swap (DrumLane::closedHat, k));
    actions.push_back (swap (DrumLane::openHat, 4));
    actions.push_back ([&] { ed->finder.showSimilar (p.getSamplePath (DrumLane::closedHat)); ed->finder.selectRow (2); return juce::String ("SIMILAR hat -> ") + p.getLoadedSampleName (DrumLane::closedHat); });
    actions.push_back ([&] { juce::Random r (5); p.shuffleKit (r); ed->laneChanged(); return juce::String ("SHUFFLE KIT -> ") + p.getLoadedSampleName (DrumLane::kick) + " / " + p.getLoadedSampleName (DrumLane::clap); });
    actions.push_back ([&] { juce::Random r (9); p.shuffleKit (r); ed->laneChanged(); return juce::String ("SHUFFLE KIT -> ") + p.getLoadedSampleName (DrumLane::kick) + " / " + p.getLoadedSampleName (DrumLane::clap); });
    actions.push_back (swap (DrumLane::rim, 2));
    actions.push_back (swap (DrumLane::shaker, 1));
    actions.push_back ([&] { p.randomizeMovementPattern(); ed->laneChanged(); return juce::String ("RANDOM pattern"); });

    for (int bar = 0; bar < totalBars; bar += 2)
    {
        const int a = bar / 2;
        const auto what = a < (int) actions.size() ? actions[(size_t) a]() : juce::String ("(plays)");
        log << juce::String (bar * barSec, 1) << " s  " << what << "\n";
        pump (30);
        // two frames per 2 bars: the action, then a moment later with the playhead moved on
        for (int half = 0; half < 2; ++half)
        {
            auto seg = render (p, head, barSec);
            for (int c = 0; c < 2; ++c) if (written + seg.getNumSamples() <= all.getNumSamples()) all.copyFrom (c, written, seg, c, 0, seg.getNumSamples());
            written += seg.getNumSamples();
            ed->finder.repaint();
            pump (20);
            // one frame per beat inside the bar for a moving playhead
            const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            auto f = frames.getChildFile ("f" + juce::String (frameNo++).paddedLeft ('0', 4) + ".png");
            juce::FileOutputStream fo (f); juce::PNGImageFormat().writeImageToStream (img, fo); fo.flush();
            concat << "file '" << f.getFullPathName() << "'\nduration " << juce::String (barSec, 4) << "\n";
        }
    }
    all.setSize (2, written, true);
    auto wav = outDir.getChildFile ("AutoDrums 2.0 demo audio.wav");
    wav.deleteFile();
    {
        juce::WavAudioFormat fmt;
        std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (new juce::FileOutputStream (wav), sr, 2, 24, {}, 0));
        w->writeFromAudioSampleBuffer (all, 0, all.getNumSamples());
    }
    outDir.getChildFile ("demo-frames.txt").replaceWithText (concat);
    outDir.getChildFile ("demo timeline.txt").replaceWithText (log);
    check (wav.getSize() > 1000000, "demo audio written (" + juce::String (written / sr, 1) + " s)");
    std::printf ("%s", log.toRawUTF8());
    p.setPlayHead (nullptr);
    unsetenv ("AUTODRUMS_DATA_DIR");
}


// ── Learned style rules (tools/style_rules.json, built in) ──────────────────
static void rulesTests()
{
    std::printf ("\n== learned style rules ==\n");
    auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("AutoDrumsTest-rules");
    tmp.deleteRecursively();
    setenv ("AUTODRUMS_DATA_DIR", tmp.getFullPathName().toRawUTF8(), 1);
    AutoDrumsAudioProcessor p;
    check (styles::learnedFrom() == "built in", "style_rules.json is built into the plugin (" + styles::learnedFrom() + ")");
    auto idx = [] (const char* n) { for (int i = 0; i < styles::numStyles(); ++i) if (styles::get (i).name == n) return i; return -1; };
    struct Sw { const char* name; float pct; };
    for (auto [n, pct] : { Sw { "Tech House", 56.6f }, Sw { "Deep / Minimal", 52.9f }, Sw { "House", 59.4f }, Sw { "UK Garage 2-Step", 61.1f },
                          Sw { "UK Garage 4x4", 66.6f }, Sw { "Speed Garage", 64.3f }, Sw { "Hard House", 54.9f }, Sw { "Jungle Rollers", 52.5f } })
    {
        const auto& d = styles::get (idx (n));
        check (std::abs (d.swingPct - pct) < 0.6f && d.learned.on, juce::String (n) + ": learned, swing " + juce::String (d.swingPct, 1) + " % (median of its loops)");
    }
    {
        const auto& ukg4 = styles::get (idx ("UK Garage 4x4"));
        DrumEngine e; e.prepare (44100.0, 512);
        styles::applySwing (e, idx ("UK Garage 4x4"), {});
        const float sw = e.getLaneSwing (DrumLane::closedHat);
        check (sw > 0.65f && sw <= DrumEngine::maxSwing && e.getLaneSwing (DrumLane::kick) == 0.0f && e.getLaneSwing (DrumLane::clap) == 0.0f,
               "UK Garage 4x4 hats swing " + juce::String (sw, 2) + " (past the old 0.65 cap), kick + clap straight (" + juce::String (ukg4.swingPct, 1) + " %)");
        e.setLaneSwing (DrumLane::rim, 0.5f);
        check (e.getLaneSwing (DrumLane::rim) == 0.5f, "a 1.x swing value (0.5) stays exactly what it was");
    }
    check (! styles::get (idx ("Afro House")).learned.on && ! styles::get (idx ("Jungle Rollers Classic")).learned.on && ! styles::get (idx ("Jungle Steppers")).learned.on,
           "Afro House, Jungle Rollers Classic and Jungle Steppers keep their built-in rules");

    // the fill behaviours, measured over 400 rolls each (8 bars, FILLS auto, VARIATION 0.5 = the measured rates)
    auto rate = [&] (int style, std::function<bool (DrumEngine&, int bar)> test, int bar)
    {
        DrumEngine e; e.prepare (44100.0, 512); e.setPatternBars (8);
        int n = 0;
        for (int k = 0; k < 400; ++k)
        {
            styles::Params pp; pp.style = style; pp.bars = 8; pp.fills = styles::fillsAuto; pp.variation = 0.5f; pp.seed = (juce::uint32) (1000 + k * 7);
            styles::generate (e, pp);
            n += test (e, bar) ? 1 : 0;
        }
        return n / 400.0;
    };
    auto clapSnare1516 = [] (DrumEngine& e, int bar) { for (int s : { 14, 15 }) if (e.getStep (DrumLane::clap, bar * 16 + s).active || e.getStep (DrumLane::snare, bar * 16 + s).active) return true; return false; };
    auto dropOut = [] (DrumEngine& e, int bar)
    {
        for (int l = 0; l < DrumEngine::laneCount; ++l) if ((DrumLane) l != DrumLane::crash) for (int s = 12; s < 16; ++s) if (e.getStep ((DrumLane) l, bar * 16 + s).active) return false;
        return true;
    };
    auto lateKickGone = [] (DrumEngine& e, int bar) { for (int s = 8; s < 16; ++s) if (e.getStep (DrumLane::kick, bar * 16 + s).active) return false; return true; };
    auto kickPickup = [] (DrumEngine& e, int bar) { for (int s = 13; s < 16; ++s) if (e.getStep (DrumLane::kick, bar * 16 + s).active) return true; return false; };
    auto barDiff = [] (DrumEngine& e, int bar) { for (auto l : { DrumLane::kick, DrumLane::clap, DrumLane::snare }) for (int s = 0; s < 16; ++s) if (e.getStep (l, bar * 16 + s).active != e.getStep (l, s).active) return true; return false; };
    const int th = idx ("Tech House"), u2 = idx ("UK Garage 2-Step"), sg = idx ("Speed Garage");
    const double th3 = rate (th, clapSnare1516, 2), th4 = rate (th, clapSnare1516, 3), th8gap = rate (th, dropOut, 7), th3gap = rate (th, dropOut, 2);
    line ("\n# Learned fills (400 rolls each, 8 bars, FILLS auto, VARIATION 0.5)\n");
    line ("- Tech House: clap / snare on 15-16 in bar 3 " + juce::String (th3 * 100, 0) + " %, bar 4 " + juce::String (th4 * 100, 0) + " %; last-beat drop-out bar 8 " + juce::String (th8gap * 100, 0) + " % (bar 3 " + juce::String (th3gap * 100, 0) + " %)");
    check (th4 > th3 + 0.08 && th8gap > th3gap + 0.1, "Tech House: clap / snare on 15-16 more often in bar 4, and a bar-8 drop-out");
    const double u2b2 = rate (u2, barDiff, 1), u2b3 = rate (u2, barDiff, 2), u2k3 = rate (u2, lateKickGone, 2), u2k4 = rate (u2, lateKickGone, 3), u2k8 = rate (u2, lateKickGone, 7);
    line ("- UK Garage 2-Step: bar 2 kick / clap / snare differ from bar 1 in " + juce::String (u2b2 * 100, 0) + " % (bar 3: " + juce::String (u2b3 * 100, 0) + " %); late kick gone bar 3 " + juce::String (u2k3 * 100, 0)
          + " %, bar 4 " + juce::String (u2k4 * 100, 0) + " %, bar 8 " + juce::String (u2k8 * 100, 0) + " %");
    check (u2b2 > u2b3 && u2k4 > u2k3 + 0.1 && u2k8 > u2k3 + 0.05, "UK Garage 2-Step: bar 2 answers bar 1, bars 4 / 8 drop the late kick (bar 8 also often adds a pickup kick instead)");
    const double sg3 = rate (sg, kickPickup, 2), sg4 = rate (sg, kickPickup, 3);
    line ("- Speed Garage: pickup kick on 14-16 in bar 3 " + juce::String (sg3 * 100, 0) + " %, bar 4 " + juce::String (sg4 * 100, 0) + " %");
    check (sg4 > sg3 + 0.08, "Speed Garage: a pickup kick on 14-16 at bar 4");
    unsetenv ("AUTODRUMS_DATA_DIR");
}

// ── Vertical video capture (for the drum videos) ─────────────────────────────
// 1080x1920 @ 30 fps of the real UI in FULL VIEW playing a JUNGLE ROLLERS preset at 170 BPM on Sam's own
// Video Game Jungle kit. raw/ gets: the silent MP4, the dry drum WAV, per-lane stems (take 1), and take 2 where
// RANDOM is pressed just before bar 5 (~5.6 s) and the new pattern lands on the bar line.
static void videoCapture (const juce::File& outDir, bool pressRandom, bool stems)
{
    const juce::String take = pressRandom ? "take 2 - RANDOM at 5.6s" : "take 1 - Jungle Rollers";
    std::printf ("\n== video: %s ==\n", take.toRawUTF8());
    auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("AutoDrumsTest-video");
    tmp.deleteRecursively();
    setenv ("AUTODRUMS_DATA_DIR", tmp.getFullPathName().toRawUTF8(), 1);
    constexpr int VW = 1080, VH = 1920, fps = 30;
    constexpr double sr = 48000.0, seconds = 12.0;
    FakeHead head; head.bpm = 170.0;
    AutoDrumsAudioProcessor p;
    p.setPlayHead (&head);
    p.prepareToPlay (sr, 1600);
    hz::LicenceInfo li; li.kind = hz::LicenceInfo::pro; li.product = "autodrums"; p.setLicenceInfo (li);   // full version, no email on screen
    int preset = -1;
    for (int i = 0; i < styles::numPresets(); ++i) if (juce::String (styles::preset (i).name) == "Video Game Roller") preset = i;
    p.applyPreset (preset);
    std::unique_ptr<AutoDrumsAudioProcessorEditor> ed (dynamic_cast<AutoDrumsAudioProcessorEditor*> (p.createEditor()));
    ed->setBigView (true);
    ed->laneChanged();
    pump (200);

    auto mp4 = outDir.getChildFile ("AutoDrums 2 - " + take + " (1080x1920, silent).mp4");
    mp4.deleteFile();
    const juce::String cmd = "/opt/homebrew/bin/ffmpeg -loglevel error -y -f rawvideo -pix_fmt bgra -s 1080x1920 -r 30 -i - -c:v libx264 -crf 14 -preset slow -pix_fmt yuv420p \""
                             + mp4.getFullPathName() + "\"";
    FILE* pipe = popen (cmd.toRawUTF8(), "w");
    const int spf = (int) (sr / fps);
    const int frames = (int) (seconds * fps);
    juce::AudioBuffer<float> all (2, frames * spf);
    const double barSec = 4.0 * 60.0 / head.bpm;
    const double pressAt = 4.0 * barSec;   // bar 5 starts here
    bool pressed = false;
    // the two crops of the 1240x800 UI: header + RANDOM strip, then the grid, both at 1080 wide
    const juce::Rectangle<int> topArea (30, 8, 1180, 156), gridArea (30, 164, 1180, 572);
    const float sc = (float) VW / 1180.0f;
    juce::Image frame (juce::Image::ARGB, VW, VH, true);
    for (int f = 0; f < frames; ++f)
    {
        const double t = (double) f / fps;
        if (pressRandom)
        {
            ed->pressRandomKey (t > pressAt - 0.25 && t < pressAt + 0.15);
            if (! pressed && t + 1.0 / fps > pressAt)
            {
                // render up to the bar line, then roll: the new pattern starts exactly on bar 5
                const int pre = (int) std::llround ((pressAt - t) * sr);
                juce::AudioBuffer<float> b1 (2, juce::jmax (1, pre));
                if (pre > 0) { juce::MidiBuffer m; p.processBlock (b1, m); head.ppq += pre / sr * head.bpm / 60.0; for (int c = 0; c < 2; ++c) all.copyFrom (c, f * spf, b1, c, 0, pre); }
                p.randomizeMovementPattern();
                ed->laneChanged();
                pressed = true;
                juce::AudioBuffer<float> b2 (2, spf - pre);
                juce::MidiBuffer m; p.processBlock (b2, m); head.ppq += (spf - pre) / sr * head.bpm / 60.0;
                for (int c = 0; c < 2; ++c) all.copyFrom (c, f * spf + pre, b2, c, 0, spf - pre);
            }
            else
            {
                juce::AudioBuffer<float> b (2, spf); juce::MidiBuffer m; p.processBlock (b, m); head.ppq += spf / sr * head.bpm / 60.0;
                for (int c = 0; c < 2; ++c) all.copyFrom (c, f * spf, b, c, 0, spf);
            }
        }
        else
        {
            juce::AudioBuffer<float> b (2, spf); juce::MidiBuffer m; p.processBlock (b, m); head.ppq += spf / sr * head.bpm / 60.0;
            for (int c = 0; c < 2; ++c) all.copyFrom (c, f * spf, b, c, 0, spf);
        }
        ed->tick();
        {
            juce::Graphics g (frame);
            g.fillAll (juce::Colour (0xff141517));
            auto top = ed->createComponentSnapshot (topArea, true, sc);
            auto grid = ed->createComponentSnapshot (gridArea, true, sc);
            const int y0 = (VH - top.getHeight() - grid.getHeight()) / 2;
            g.drawImageAt (top, 0, y0);
            g.drawImageAt (grid, 0, y0 + top.getHeight());
        }
        juce::Image::BitmapData bd (frame, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < VH; ++y) fwrite (bd.getLinePointer (y), 4, (size_t) VW, pipe);
    }
    pclose (pipe);
    auto writeWav = [&] (const juce::AudioBuffer<float>& b, const juce::File& f)
    {
        f.deleteFile();
        juce::WavAudioFormat fmt;
        std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (new juce::FileOutputStream (f), sr, 2, 24, {}, 0));
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    };
    writeWav (all, outDir.getChildFile ("AutoDrums 2 - " + take + " (dry drums, 48k).wav"));
    check (mp4.getSize() > 100000 && peakOf (all) > 0.05f && peakOf (all) < 1.0f, take + ": video + audio written (peak " + juce::String (peakOf (all), 2) + ")");

    if (stems)
    {
        auto dir = outDir.getChildFile ("stems - take 1");
        dir.createDirectory();
        for (auto lane : AutoDrumsAudioProcessor::displayLanes())
        {
            if (! p.getEngine().laneHasActiveSteps (lane)) continue;
            p.toggleSoloLane ((int) lane);
            head.ppq = 0.0;
            p.releaseResources(); p.prepareToPlay (sr, 1600);
            juce::AudioBuffer<float> st (2, frames * spf);
            for (int f = 0; f < frames; ++f)
            {
                juce::AudioBuffer<float> b (2, spf); juce::MidiBuffer m; p.processBlock (b, m); head.ppq += spf / sr * head.bpm / 60.0;
                for (int c = 0; c < 2; ++c) st.copyFrom (c, f * spf, b, c, 0, spf);
            }
            p.toggleSoloLane ((int) lane);
            writeWav (st, dir.getChildFile (AutoDrumsAudioProcessor::laneName (lane) + " - " + p.getLoadedSampleName (lane) + ".wav"));
        }
    }
    ed = nullptr;
    p.setPlayHead (nullptr);
    unsetenv ("AUTODRUMS_DATA_DIR");
}

// Take 3 (Sam 28 Nov 2026: "copy the winning drum rollers video into AutoDrums"): the "How to make Jungle Rollers" video
// rebuilt in the real plugin. Preset "Jungle Rollers (Classic)" at 174 BPM; one row joins per bar like the original
// (kick, snare, ghost snares, hats, ride on the open-hat lane), then the full groove for 2 bars. Rows join exactly on the
// bar line (the block is split there). Writes a silent 1080x1920 mp4 + the dry 48k drums, ready to dress in Remotion.
static void videoRollersBuild (const juce::File& outDir)
{
    const juce::String take = "take 3 - Jungle Rollers build";
    std::printf ("\n== video: %s ==\n", take.toRawUTF8());
    auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("AutoDrumsTest-video3");
    tmp.deleteRecursively();
    setenv ("AUTODRUMS_DATA_DIR", tmp.getFullPathName().toRawUTF8(), 1);
    constexpr int VW = 1080, VH = 1920, fps = 30;
    constexpr double sr = 48000.0;
    FakeHead head; head.bpm = 174.0;
    AutoDrumsAudioProcessor p;
    p.setPlayHead (&head);
    p.prepareToPlay (sr, 1600);
    hz::LicenceInfo li; li.kind = hz::LicenceInfo::pro; li.product = "autodrums"; p.setLicenceInfo (li);
    int preset = -1;
    for (int i = 0; i < styles::numPresets(); ++i) if (juce::String (styles::preset (i).name) == "Jungle Rollers (Classic)") preset = i;
    check (preset >= 0, "rollers: preset found");
    if (preset < 0) return;
    p.applyPreset (preset);
    auto& e = p.getEngine();

    // the full pattern, then the five build stages (ghost snares = the quiet snare hits)
    using D = DrumLane;
    struct Hit { D lane; int step; float vel; };
    std::vector<Hit> all;
    for (auto lane : { D::kick, D::snare, D::closedHat, D::openHat, D::percussion, D::clap, D::rim, D::shaker, D::tom, D::crash })
        for (int s = 0; s < DrumEngine::maxSteps; ++s)
            if (auto st = e.getStep (lane, s); st.active) all.push_back ({ lane, s, st.velocity });
    auto stageOf = [] (const Hit& h)
    {
        if (h.lane == D::kick) return 0;
        if (h.lane == D::snare) return h.vel < 0.5f ? 2 : 1;
        if (h.lane == D::closedHat) return 3;
        if (h.lane == D::openHat) return 4;
        return 99;   // anything else stays out
    };
    auto showStages = [&] (int upTo)
    {
        for (auto lane : { D::kick, D::snare, D::closedHat, D::openHat, D::percussion, D::clap, D::rim, D::shaker, D::tom, D::crash }) e.clearLaneSteps (lane);
        for (auto& h : all) if (stageOf (h) <= upTo) e.setStep (h.lane, h.step, true, h.vel);
    };
    showStages (0);
    std::unique_ptr<AutoDrumsAudioProcessorEditor> ed (dynamic_cast<AutoDrumsAudioProcessorEditor*> (p.createEditor()));
    ed->setBigView (true);
    ed->laneChanged();
    pump (200);

    const double barSec = 4.0 * 60.0 / head.bpm;
    const int stages = 5, totalBars = stages + 2;
    const int frames = (int) std::ceil (totalBars * barSec * fps);
    const int spf = (int) (sr / fps);
    auto mp4 = outDir.getChildFile ("AutoDrums 2 - " + take + " (1080x1920, silent).mp4");
    mp4.deleteFile();
    const juce::String cmd = "/opt/homebrew/bin/ffmpeg -loglevel error -y -f rawvideo -pix_fmt bgra -s 1080x1920 -r 30 -i - -c:v libx264 -crf 14 -preset slow -pix_fmt yuv420p \""
                             + mp4.getFullPathName() + "\"";
    FILE* pipe = popen (cmd.toRawUTF8(), "w");
    juce::AudioBuffer<float> out (2, frames * spf);
    const juce::Rectangle<int> topArea (30, 8, 1180, 156), gridArea (30, 164, 1180, 572);
    const float sc = (float) VW / 1180.0f;
    juce::Image frame (juce::Image::ARGB, VW, VH, true);
    int shown = 0;
    auto render = [&] (int dst, int n)
    {
        if (n <= 0) return;
        juce::AudioBuffer<float> b (2, n); juce::MidiBuffer m; p.processBlock (b, m); head.ppq += n / sr * head.bpm / 60.0;
        for (int c = 0; c < 2; ++c) out.copyFrom (c, dst, b, c, 0, n);
    };
    for (int f = 0; f < frames; ++f)
    {
        const double t0 = (double) f / fps, t1 = (double) (f + 1) / fps;
        const int nextStage = shown + 1;
        const double at = nextStage * barSec;
        if (nextStage < stages && at >= t0 && at < t1)
        {
            const int pre = (int) std::llround ((at - t0) * sr);
            render (f * spf, pre);
            showStages (nextStage); shown = nextStage; ed->laneChanged();
            render (f * spf + pre, spf - pre);
        }
        else
            render (f * spf, spf);
        ed->tick();
        juce::Graphics g (frame);
        g.fillAll (juce::Colour (0xff141517));
        auto top = ed->createComponentSnapshot (topArea, true, sc);
        auto grid = ed->createComponentSnapshot (gridArea, true, sc);
        const int y0 = (VH - top.getHeight() - grid.getHeight()) / 2;
        g.drawImageAt (top, 0, y0);
        g.drawImageAt (grid, 0, y0 + top.getHeight());
        juce::Image::BitmapData bd (frame, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < VH; ++y) fwrite (bd.getLinePointer (y), 4, (size_t) VW, pipe);
    }
    pclose (pipe);
    auto wav = outDir.getChildFile ("AutoDrums 2 - " + take + " (dry drums, 48k).wav");
    wav.deleteFile();
    {
        juce::WavAudioFormat fmt;
        std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (new juce::FileOutputStream (wav), sr, 2, 24, {}, 0));
        w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
    }
    // the pattern, printed so it can be checked against the video's grid
    juce::String grid;
    for (auto lane : { D::kick, D::snare, D::closedHat, D::openHat })
    {
        juce::String row;
        for (int s = 0; s < 16; ++s) { auto st = e.getStep (lane, s); row << (st.active ? (st.velocity < 0.5f ? "g" : "X") : "."); }
        grid << AutoDrumsAudioProcessor::laneName (lane) << " " << row << "\n";
    }
    std::printf ("%s", grid.toRawUTF8());
    outDir.getChildFile ("AutoDrums 2 - " + take + " (pattern).txt").replaceWithText (grid);
    check (mp4.getSize() > 100000 && peakOf (out) > 0.05f && peakOf (out) < 1.0f, take + ": video + audio written (peak " + juce::String (peakOf (out), 2) + ")");
    ed = nullptr;
    p.setPlayHead (nullptr);
    unsetenv ("AUTODRUMS_DATA_DIR");
}

// From the 99hertz video session (28 Nov 2026): take 3 generalised to any preset / BPM. Test-only, writes to outDir.
static void videoGenreBuild (const juce::File& outDir)
{
    const juce::String presetName = juce::SystemStats::getEnvironmentVariable ("AD_PRESET", "Sunday 2-Step");
    const double bpm = juce::SystemStats::getEnvironmentVariable ("AD_BPM", "130").getDoubleValue();
    const juce::String tag = juce::SystemStats::getEnvironmentVariable ("AD_TAG", "genre");
    std::printf ("\n== video: %s (%s, %.0f BPM) ==\n", tag.toRawUTF8(), presetName.toRawUTF8(), bpm);
    auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("AutoDrumsTest-genre");
    tmp.deleteRecursively();
    setenv ("AUTODRUMS_DATA_DIR", tmp.getFullPathName().toRawUTF8(), 1);
    constexpr int VW = 1080, VH = 1920, fps = 30;
    constexpr double sr = 48000.0;
    FakeHead head; head.bpm = bpm;
    AutoDrumsAudioProcessor p;
    p.setPlayHead (&head);
    p.prepareToPlay (sr, 1600);
    hz::LicenceInfo li; li.kind = hz::LicenceInfo::pro; li.product = "autodrums"; p.setLicenceInfo (li);
    int preset = -1;
    for (int i = 0; i < styles::numPresets(); ++i) if (presetName == styles::preset (i).name) preset = i;
    check (preset >= 0, tag + ": preset '" + presetName + "' found");
    if (preset < 0) { unsetenv ("AUTODRUMS_DATA_DIR"); return; }
    p.applyPreset (preset);
    auto& e = p.getEngine();

    using D = DrumLane;
    const D order[] { D::kick, D::clap, D::snare, D::closedHat, D::openHat, D::rim, D::shaker, D::percussion, D::tom, D::crash };
    // Optional kit: AD_KIT="kick=/path.wav;snare=/path.wav;closedHat=...;openHat=..." and AD_LEVELS="kick=0;closedHat=-8"
    // (dB per lane). Used to rebuild a video with its original samples (Sam 28 Nov: the Jungle Rollers one-shots).
    auto laneByName = [&] (const juce::String& n) -> int
    {
        const char* names[] { "kick", "clap", "snare", "closedHat", "openHat", "rim", "shaker", "percussion", "tom", "crash" };
        for (int i = 0; i < 10; ++i) if (n.trim().equalsIgnoreCase (names[i])) return (int) order[i];
        return -1;
    };
    for (auto& kv : juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("AD_KIT", {}), ";", ""))
        if (const int l = laneByName (kv.upToFirstOccurrenceOf ("=", false, false)); l >= 0)
            check (p.loadSample ((DrumLane) l, juce::File (kv.fromFirstOccurrenceOf ("=", false, false).trim())), tag + ": kit " + kv);
    for (auto& kv : juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("AD_LEVELS", {}), ";", ""))
        if (const int l = laneByName (kv.upToFirstOccurrenceOf ("=", false, false)); l >= 0)
            p.setLaneLevel ((DrumLane) l, kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
    struct Hit { D lane; int step; float vel; };
    std::vector<Hit> all;
    for (auto lane : order)
        for (int s = 0; s < DrumEngine::maxSteps; ++s)
            if (auto st = e.getStep (lane, s); st.active) all.push_back ({ lane, s, st.velocity });
    // stages: each lane that plays in bar 1, in this order; snare splits into main hits and ghosts (< 0.5)
    struct Stage { D lane; int ghost; juce::String name; };   // ghost: -1 any, 0 loud, 1 ghost, 2 = the percussion group
    std::vector<Stage> stages;
    auto isGroup = [] (D l) { return l == D::rim || l == D::shaker || l == D::percussion || l == D::tom; };
    auto playsInBar1 = [&] (D lane, int ghost)
    {
        for (auto& h : all) if (h.lane == lane && h.step < 16 && (ghost < 0 || (h.vel < 0.5f) == (ghost == 1))) return true;
        return false;
    };
    for (auto lane : order)
    {
        if (lane == D::crash) continue;
        if (lane == D::snare)
        {
            if (playsInBar1 (lane, 0)) stages.push_back ({ lane, 0, "Snare" });
            if (playsInBar1 (lane, 1)) stages.push_back ({ lane, 1, "Ghost snare" });
        }
        else if (isGroup (lane)) continue;      // rim / shaker / perc / tom join together below (shorter videos)
        else if (playsInBar1 (lane, -1)) stages.push_back ({ lane, -1, AutoDrumsAudioProcessor::laneName (lane) });
    }
    {
        juce::StringArray members;
        for (auto lane : { D::rim, D::shaker, D::percussion, D::tom }) if (playsInBar1 (lane, -1)) members.add (AutoDrumsAudioProcessor::laneName (lane));
        if (! members.isEmpty()) stages.push_back ({ D::percussion, 2, members.joinIntoString (" + ") });   // ghost 2 = the group
    }
    auto stageOf = [&] (const Hit& h)
    {
        for (int i = 0; i < (int) stages.size(); ++i)
        {
            const auto& st = stages[(size_t) i];
            if (st.ghost == 2) { if (isGroup (h.lane)) return i; continue; }
            if (st.lane == h.lane && (st.ghost < 0 || (h.vel < 0.5f) == (st.ghost == 1))) return i;
        }
        return 999;
    };
    auto showStages = [&] (int upTo)
    {
        for (auto lane : order) e.clearLaneSteps (lane);
        for (auto& h : all) if (stageOf (h) <= upTo) e.setStep (h.lane, h.step, true, h.vel);
    };
    showStages (0);
    std::unique_ptr<AutoDrumsAudioProcessorEditor> ed (dynamic_cast<AutoDrumsAudioProcessorEditor*> (p.createEditor()));
    ed->setBigView (true);
    ed->laneChanged();
    pump (200);

    const double barSec = 4.0 * 60.0 / head.bpm;
    const int nStages = (int) stages.size(), totalBars = nStages + 2;
    const int frames = (int) std::ceil (totalBars * barSec * fps);
    const int spf = (int) (sr / fps);
    auto mp4 = outDir.getChildFile (tag + " (1080x1920, silent).mp4");
    mp4.deleteFile();
    const juce::String cmd = "/opt/homebrew/bin/ffmpeg -loglevel error -y -f rawvideo -pix_fmt bgra -s 1080x1920 -r 30 -i - -c:v libx264 -crf 14 -preset slow -pix_fmt yuv420p \""
                             + mp4.getFullPathName() + "\"";
    FILE* pipe = popen (cmd.toRawUTF8(), "w");
    juce::AudioBuffer<float> out (2, frames * spf);
    const juce::Rectangle<int> topArea (30, 8, 1180, 156), gridArea (30, 164, 1180, 572);
    const float sc = (float) VW / 1180.0f;
    juce::Image frame (juce::Image::ARGB, VW, VH, true);
    int shown = 0;
    auto render = [&] (int dst, int n)
    {
        if (n <= 0) return;
        juce::AudioBuffer<float> b (2, n); juce::MidiBuffer m; p.processBlock (b, m); head.ppq += n / sr * head.bpm / 60.0;
        for (int c = 0; c < 2; ++c) out.copyFrom (c, dst, b, c, 0, n);
    };
    for (int f = 0; f < frames; ++f)
    {
        const double t0 = (double) f / fps, t1 = (double) (f + 1) / fps;
        const int next = shown + 1;
        const double at = next * barSec;
        if (next < nStages && at >= t0 && at < t1)
        {
            const int pre = (int) std::llround ((at - t0) * sr);
            render (f * spf, pre);
            showStages (next); shown = next; ed->laneChanged();
            render (f * spf + pre, spf - pre);
        }
        else
            render (f * spf, spf);
        ed->tick();
        juce::Graphics g (frame);
        g.fillAll (juce::Colour (0xff141517));
        auto top = ed->createComponentSnapshot (topArea, true, sc);
        auto grid = ed->createComponentSnapshot (gridArea, true, sc);
        const int y0 = (VH - top.getHeight() - grid.getHeight()) / 2;
        g.drawImageAt (top, 0, y0);
        g.drawImageAt (grid, 0, y0 + top.getHeight());
        juce::Image::BitmapData bd (frame, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < VH; ++y) fwrite (bd.getLinePointer (y), 4, (size_t) VW, pipe);
    }
    pclose (pipe);
    auto wav = outDir.getChildFile (tag + " (dry drums, 48k).wav");
    wav.deleteFile();
    {
        juce::WavAudioFormat fmt;
        std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (new juce::FileOutputStream (wav), sr, 2, 24, {}, 0));
        w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
    }
    // pattern json for the captions
    juce::String js;
    js << "{\"preset\":\"" << presetName << "\",\"bpm\":" << bpm << ",\"bar\":" << barSec << ",\"totalBars\":" << totalBars << ",\"stages\":[";
    for (int i = 0; i < nStages; ++i)
    {
        juce::String steps;
        for (auto& h : all) if (h.step < 16 && stageOf (h) == i) steps << (steps.isEmpty() ? "" : ",") << h.step;
        js << (i ? "," : "") << "{\"name\":\"" << stages[(size_t) i].name << "\",\"steps\":[" << steps << "]}";
        std::printf ("  %-12s %s\n", stages[(size_t) i].name.toRawUTF8(), steps.toRawUTF8());
    }
    js << "]}";
    outDir.getChildFile (tag + " (pattern).json").replaceWithText (js);
    check (mp4.getSize() > 100000 && peakOf (out) > 0.05f && peakOf (out) < 1.0f, tag + ": video + audio written (peak " + juce::String (peakOf (out), 2) + ")");
    ed = nullptr;
    p.setPlayHead (nullptr);
    unsetenv ("AUTODRUMS_DATA_DIR");
}

// ── Sales-page video (Sam, 2 Dec 2026): 1920x1080, the AutoDrums Pro UI full frame + one caption line ─────────────
// Sam's storyboard: blank 1 bar -> draw a house beat -> scan folders -> swap sounds -> SIMILAR -> preset -> solo -> lock
// -> KIT drag-out -> RANDOM. One continuous take at 124 BPM (no dead time, so no cuts): every step is a real click on the
// real editor (offscreen), the audio is the processor's own output for the same frames, split at each event so a change
// lands on the sample it happens at. Only the cursor is quick. Sam's own kits only (folder names, never paths).
// The KIT drag is an OS drag (can't run offscreen): the files it really writes (exportKit) are listed as they land.
// Writes <outDir>/page video/: frames.mp4 (silent), audio.wav, timeline.txt.
namespace pagevid
{
    struct Ev
    {
        double t;
        std::function<void()> act;
        std::function<juce::Point<int>()> at;   // where the cursor clicks (editor coords), or null
        juce::Button* press = nullptr;          // drawn held down around t
        juce::String caption;
    };
    static juce::Path arrow()
    {
        juce::Path p;
        p.startNewSubPath (0, 0); p.lineTo (0, 21); p.lineTo (5, 16); p.lineTo (9, 25); p.lineTo (12.5f, 23.5f);
        p.lineTo (8.5f, 15); p.lineTo (15, 15); p.closeSubPath();
        return p;
    }
    static void drawCursor (juce::Graphics& g, juce::Point<float> pos, float pressAmt, juce::Colour accent, float ring)
    {
        if (ring >= 0.0f && ring < 1.0f)
        {
            const float r = 10.0f + 22.0f * ring;
            g.setColour (accent.withAlpha (0.75f * (1.0f - ring)));
            g.drawEllipse (pos.x - r, pos.y - r, r * 2, r * 2, 3.0f);
        }
        auto p = arrow();
        p.applyTransform (juce::AffineTransform::scale (1.45f * (1.0f - 0.12f * pressAmt)).translated (pos));
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillPath (p, juce::AffineTransform::translation (2, 3));
        g.setColour (juce::Colours::white);
        g.fillPath (p);
        g.setColour (juce::Colours::black);
        g.strokePath (p, juce::PathStrokeType (1.6f));
    }
    static float ease (float x) { x = juce::jlimit (0.0f, 1.0f, x); return x * x * (3.0f - 2.0f * x); }
    static juce::MouseEvent mouseAt (juce::Component& c, juce::Point<int> pos)
    {
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), pos.toFloat(), {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                 &c, &c, juce::Time::getCurrentTime(), pos.toFloat(), juce::Time::getCurrentTime(), 1, false);
    }
}

static void pageVideo (const juce::File& outDir)
{
    using namespace pagevid;
    std::printf ("\n== page video (1920x1080) ==\n");
    auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("AutoDrumsTest-page");
    tmp.deleteRecursively();
    setenv ("AUTODRUMS_DATA_DIR", tmp.getFullPathName().toRawUTF8(), 1);
    auto dir = outDir.getChildFile ("page video");
    dir.createDirectory();
    constexpr int VW = 1920, VH = 1080, fps = 30;
    constexpr double sr = 48000.0;
    const int spf = (int) (sr / fps);
    FakeHead head; head.bpm = 124.0; head.ppq = 0.0;
    AutoDrumsAudioProcessor p;
    p.setPlayHead (&head);
    p.prepareToPlay (sr, spf);
    hz::LicenceInfo li; li.kind = hz::LicenceInfo::pro; li.product = "autodrums"; p.setLicenceInfo (li);   // full version, no email on screen
    std::unique_ptr<AutoDrumsAudioProcessorEditor> ed (dynamic_cast<AutoDrumsAudioProcessorEditor*> (p.createEditor()));
    pump (300);
    check (ed->styleScreenName() == "NO PRESET" && p.currentBars() == 1, "page video: starts blank on 1 bar (NO PRESET)");

    PresetPanel* panel = nullptr;
    StyleScreen* screen = nullptr;
    for (auto* c : ed->getChildren())
    {
        if (auto* pp = dynamic_cast<PresetPanel*> (c)) panel = pp;
        if (auto* s = dynamic_cast<StyleScreen*> (c)) if (screen == nullptr || s->getWidth() > screen->getWidth()) screen = s;
    }
    juce::ListBox* finderList = nullptr;
    for (auto* c : ed->finder.getChildren()) if (auto* lb = dynamic_cast<juce::ListBox*> (c)) finderList = lb;
    juce::TextButton *random = nullptr, *similar = nullptr, *kit = nullptr;
    for (auto* c : ed->getChildren()) if (auto* b = dynamic_cast<juce::TextButton*> (c)) { if (b->getButtonText() == "RANDOM") random = b; if (b->getButtonText() == "KIT") kit = b; }
    for (auto* c : ed->finder.getChildren()) if (auto* b = dynamic_cast<juce::TextButton*> (c)) if (b->getButtonText() == "SIMILAR") similar = b;
    check (panel && screen && finderList && random && similar && kit, "page video: found the preset panel, screen, finder list, RANDOM, SIMILAR, KIT");

    auto& lg = ed->laneGrid();
    auto centreOf = [&ed] (juce::Component& c) { return ed->getLocalArea (c.getParentComponent(), c.getBounds()).getCentre(); };
    auto rowOf = [&lg] (DrumLane l) { for (int r = 0; r < (int) lg.lanes.size(); ++r) if (lg.lanes[(size_t) r] == l) return r; return 0; };
    auto inGrid = [&] (juce::Point<int> pt) { return ed->getLocalPoint (&lg, pt); };
    auto cellPt = [&] (DrumLane l, int step) { return juce::Point<int> (LaneGrid::nameW + (int) ((step + 0.5f) * lg.cellW) - lg.scrollX, LaneGrid::headerH + rowOf (l) * lg.rowH + lg.rowH / 2); };
    auto namePt = [&] (DrumLane l) { return juce::Point<int> (70, LaneGrid::headerH + rowOf (l) * lg.rowH + lg.rowH / 2); };
    auto soloPt = [&] (DrumLane l) { return juce::Point<int> (LaneGrid::nameW - 6 - 59, LaneGrid::headerH + rowOf (l) * lg.rowH + lg.rowH / 2); };
    auto lockPt = [&] (DrumLane l) { return juce::Point<int> (13, LaneGrid::headerH + rowOf (l) * lg.rowH + lg.rowH / 2); };
    auto gridClick = [&] (juce::Point<int> pt) { auto e = mouseAt (lg, pt); lg.mouseDown (e); lg.mouseUp (e); ed->laneChanged(); };
    // DRUM FINDER folder column (FinderPanel::layoutFolderRows: 22 px rows, an 8 px gap after Recent), left of the list
    auto folderPt = [&] (int rowIndex)   // 0 Favourites, 1 Recent, 2 All folders, 3.. folders, then + Add folder
    {
        const auto lb = ed->getLocalArea (finderList->getParentComponent(), finderList->getBounds());
        const int y0 = lb.getY() - 34 + 4;
        return juce::Point<int> (lb.getX() - 162 + 50, y0 + rowIndex * 22 + (rowIndex >= 2 ? 8 : 0) + 11);
    };
    auto finderRow = [&] (int r)
    {
        auto b = ed->getLocalArea (finderList->getParentComponent(), finderList->getBounds());
        return juce::Point<int> (b.getX() + b.getWidth() / 3, b.getY() + 24 * r + 12 - finderList->getVerticalPosition() * 0);
    };
    juce::String houseFolder;
    for (auto d : ownKits()) if (d.getFileName() == "House Drums Volume 1") houseFolder = d.getFullPathName();

    const auto card = [&] { return panel->getLocalBounds().withSizeKeepingCentre (760, 620); };
    const auto presetItem = [&] (int i) { auto c = card(); return juce::Rectangle<int> (c.getX() + 252, c.getY() + 74 + i * 44, c.getWidth() - 276, 40); };
    const juce::String presetName = "Late Night Shuffle";
    int preset = -1, presetRow = 0;
    for (int i = 0; i < styles::numPresets(); ++i) if (juce::String (styles::preset (i).name) == presetName) preset = i;
    for (int i = 0, k = 0; i < styles::numPresets(); ++i) if (styles::preset (i).style == styles::preset (preset).style) { if (i == preset) presetRow = k; ++k; }

    const double bar = 4.0 * 60.0 / head.bpm;
    auto B = [bar] (double b) { return b * bar; };
    const int totalBars = 21;
    const double seconds = totalBars * bar;
    std::vector<Ev> ev;
    juce::String log;
    juce::StringArray kitFiles;
    double kitAt = B (15.0), kitBack = B (17.2);
    auto u8 = [] (const char* s) { return juce::String::fromUTF8 (s); };
    auto pick = [&] (int row) { return [&, row] { ed->finder.selectRow (row); log << "  " << p.getLoadedSampleName (ed->getSelectedLane()) << "\n"; }; };

    // 1 + 2. blank on 1 bar, then draw a house beat (the loop plays as it builds)
    ev.push_back ({ 0.0, nullptr, nullptr, nullptr, "Start empty. Draw a beat." });
    const struct { DrumLane l; int step; double at; } draw[] = {
        { DrumLane::kick, 0, 0.18 }, { DrumLane::kick, 4, 0.32 }, { DrumLane::kick, 8, 0.46 }, { DrumLane::kick, 12, 0.60 },
        { DrumLane::clap, 4, 0.86 }, { DrumLane::clap, 12, 1.0 },
        { DrumLane::closedHat, 2, 1.26 }, { DrumLane::closedHat, 6, 1.40 }, { DrumLane::closedHat, 10, 1.54 }, { DrumLane::closedHat, 14, 1.68 },
        { DrumLane::openHat, 14, 1.94 } };
    for (auto d : draw)
        ev.push_back ({ B (d.at), [&, d] { gridClick (cellPt (d.l, d.step)); }, [&, d] { return inGrid (cellPt (d.l, d.step)); }, nullptr, {} });
    // 3. scan your folders
    ev.push_back ({ B (2.9), [&] { for (auto d : ownKits()) p.library->addFolder (d); }, [&] { return folderPt (3); }, nullptr, "Scan your sample folders." });
    ev.push_back ({ B (4.35), [&] { gridClick (namePt (DrumLane::kick)); }, [&] { return inGrid (namePt (DrumLane::kick)); }, nullptr, {} });
    ev.push_back ({ B (4.65), [&] { ed->finder.selectFolder (houseFolder); }, [&] { return folderPt (3); }, nullptr, {} });
    // 4. swap the sounds while it plays (each heard for a bar)
    ev.push_back ({ B (5.0) - 0.02, pick (1), [&] { return finderRow (1); }, nullptr, "Swap the sounds." });
    ev.push_back ({ B (5.7), [&] { gridClick (namePt (DrumLane::clap)); }, [&] { return inGrid (namePt (DrumLane::clap)); }, nullptr, {} });
    ev.push_back ({ B (6.0) - 0.02, pick (2), [&] { return finderRow (2); }, nullptr, {} });
    ev.push_back ({ B (6.7), [&] { gridClick (namePt (DrumLane::closedHat)); }, [&] { return inGrid (namePt (DrumLane::closedHat)); }, nullptr, {} });
    ev.push_back ({ B (7.0) - 0.02, pick (3), [&] { return finderRow (3); }, nullptr, {} });
    // 5. SIMILAR: kicks closest to this one, three tried, the last kept
    ev.push_back ({ B (7.6), [&] { gridClick (namePt (DrumLane::kick)); }, [&] { return inGrid (namePt (DrumLane::kick)); }, nullptr, {} });
    ev.push_back ({ B (7.85), [&] { similar->onClick(); log << "SIMILAR to " << p.getLoadedSampleName (DrumLane::kick) << ":\n"; }, [&] { return centreOf (*similar); }, similar, "Find similar sounds." });
    for (int k = 0; k < 3; ++k) ev.push_back ({ B (8.0 + k) - 0.02, pick (1 + k), [&, k] { return finderRow (1 + k); }, nullptr, {} });
    // 6. a preset
    ev.push_back ({ B (10.6), [&] { ed->openPresets(); }, [&] { return centreOf (*screen); }, nullptr, "Pick a preset." });
    ev.push_back ({ B (10.85), [&] { auto e = mouseAt (*panel, presetItem (presetRow).getCentre()); panel->mouseMove (e); }, [&] { return ed->getLocalArea (panel, presetItem (presetRow)).getCentre().translated (-120, 0); }, nullptr, {} });
    ev.push_back ({ B (11.0) - 0.02, [&] { auto e = mouseAt (*panel, presetItem (presetRow).getCentre()); panel->mouseUp (e); log << "preset " << presetName << "\n"; }, [&] { return ed->getLocalArea (panel, presetItem (presetRow)).getCentre().translated (-120, 0); }, nullptr, {} });
    ev.push_back ({ B (11.55), [&] { panel->setVisible (false); }, [&] { auto c = card(); return ed->getLocalArea (panel, juce::Rectangle<int> (c.getRight() - 100, c.getBottom() - 68, 76, 48)).getCentre(); }, nullptr, {} });
    // 7. solo a lane, then back
    ev.push_back ({ B (13.0) - 0.02, [&] { gridClick (soloPt (DrumLane::closedHat)); }, [&] { return inGrid (soloPt (DrumLane::closedHat)); }, nullptr, "Solo a lane." });
    ev.push_back ({ B (14.0) - 0.02, [&] { gridClick (soloPt (DrumLane::closedHat)); }, [&] { return inGrid (soloPt (DrumLane::closedHat)); }, nullptr, {} });
    // 8. lock it
    ev.push_back ({ B (14.35), [&] { gridClick (lockPt (DrumLane::closedHat)); }, [&] { return inGrid (lockPt (DrumLane::closedHat)); }, nullptr, "Lock a lane." });
    // 9. KIT drag-out
    ev.push_back ({ kitAt, [&] { kitFiles = p.exportKit (dir.getChildFile ("kit drag-out")); }, [&] { return centreOf (*kit); }, nullptr, "Drag out the whole kit." });
    // 10. RANDOM: a new beat, the locked hats stay (logged: how many steps each lane changed, so we know it's obvious)
    auto randomDiff = [&]
    {
        std::vector<std::vector<bool>> before;
        for (auto l : AutoDrumsAudioProcessor::displayLanes()) { before.emplace_back(); for (int i = 0; i < 128; ++i) before.back().push_back (p.getStep (l, i).active); }
        p.randomizeMovementPattern(); ed->laneChanged();
        log << "RANDOM changed (steps of 8 bars):";
        size_t k = 0;
        for (auto l : AutoDrumsAudioProcessor::displayLanes())
        {
            int n = 0; for (int i = 0; i < 128; ++i) n += before[k][(size_t) i] != p.getStep (l, i).active;
            if (n > 0 || l == DrumLane::closedHat) log << " " << AutoDrumsAudioProcessor::laneName (l) << " " << n;
            ++k;
        }
        log << "\n";
    };
    ev.push_back ({ B (18.0) - 0.02, [&] { randomDiff(); }, [&] { return centreOf (*random); }, random, "RANDOM writes a new beat. The locked lane stays." });
    ev.push_back ({ B (19.0) - 0.02, [&] { randomDiff(); }, [&] { return centreOf (*random); }, random, {} });
    std::sort (ev.begin(), ev.end(), [] (const Ev& a, const Ev& b) { return a.t < b.t; });

    auto mp4 = dir.getChildFile ("frames.mp4");
    mp4.deleteFile();
    const juce::String cmd = "/opt/homebrew/bin/ffmpeg -loglevel error -y -f rawvideo -pix_fmt bgra -s 1920x1080 -r 30 -i - -c:v libx264 -crf 12 -preset medium -pix_fmt yuv420p \""
                             + mp4.getFullPathName() + "\"";
    FILE* pipe = popen (cmd.toRawUTF8(), "w");
    const int frames = (int) std::ceil (seconds * fps);
    juce::AudioBuffer<float> all (2, frames * spf);
    all.clear();
    const float sc = 1.28f;
    const int ew = juce::roundToInt (ed->getWidth() * sc), eh = juce::roundToInt (ed->getHeight() * sc);
    const int ex0 = (VW - ew) / 2, ey = 22;
    const float slide = 470.0f;   // KIT: the plugin moves left so the files can land on the right
    auto slideAt = [&] (double t) { return slide * (ease ((float) ((t - kitAt - 0.1) / 0.35)) - ease ((float) ((t - kitBack) / 0.35))); };
    double tNowFrame = 0.0;
    auto toFrame = [&] (juce::Point<int> e) { return juce::Point<float> (ex0 - slideAt (tNowFrame) + e.x * sc, ey + e.y * sc); };
    const juce::Rectangle<float> drop ((float) VW - slide + 10.0f, 150.0f, slide - 40.0f, 560.0f);
    juce::Image frame (juce::Image::ARGB, VW, VH, true);
    size_t next = 0;
    juce::String caption, prevCaption, timeline;
    double captionAt = -10.0;
    juce::String scanLog;
    const float glide = 0.28f;
    juce::Point<float> rest ((float) VW * 0.55f, (float) VH * 0.45f);
    auto cursorAt = [&] (double t, float& pressAmt, float& ring)
    {
        pressAmt = 0.0f; ring = -1.0f;
        if (t > kitAt && t < kitBack)   // press KIT, drag the kit out to the file list
        {
            const auto from = toFrame (centreOf (*kit));
            const juce::Point<float> to (drop.getCentreX() - 40.0f, drop.getY() + 60.0f);
            pressAmt = t < kitAt + 1.1 ? 1.0f : 0.0f;
            return from + (to - from) * ease ((float) ((t - kitAt - 0.15) / 0.8));
        }
        juce::Point<float> from = rest; double fromT = -1.0;
        for (auto& e : ev)
        {
            if (! e.at) continue;
            if (e.t <= t)
            {
                from = toFrame (e.at()); fromT = e.t;
                if (e.t == kitAt) from = { drop.getCentreX() - 40.0f, drop.getY() + 60.0f };
                if (t - e.t < 0.4) ring = (float) ((t - e.t) / 0.4);
                if (t - e.t < 0.1) pressAmt = 1.0f;
                continue;
            }
            if (fromT == kitAt && t < kitBack + 0.2) return from;
            const auto pt = toFrame (e.at());
            const double start = juce::jmax (fromT + 0.08, e.t - glide);
            if (t < start) return from;
            if (e.t - t < 0.05) pressAmt = 1.0f;
            return from + (pt - from) * ease ((float) ((t - start) / juce::jmax (0.01, e.t - 0.04 - start)));
        }
        return from;
    };
    for (int f = 0; f < frames; ++f)
    {
        const double t0 = (double) f / fps, t1 = (double) (f + 1) / fps;
        tNowFrame = t0;
        int done = 0;
        while (done < spf)
        {
            const double tNow = t0 + done / sr;
            if (next < ev.size() && ev[next].t <= tNow + 1e-9)
            {
                auto& e = ev[next++];
                if (e.act) e.act();
                if (e.caption.isNotEmpty()) { prevCaption = caption; caption = e.caption; captionAt = e.t; }
                timeline << juce::String (e.t, 2) << " s  " << (e.caption.isNotEmpty() ? e.caption : juce::String ("  (click)")) << "\n";
                continue;
            }
            int n = spf - done;
            if (next < ev.size() && ev[next].t < t1) n = juce::jlimit (1, spf - done, (int) std::ceil ((ev[next].t - tNow) * sr));
            juce::AudioBuffer<float> b (2, n); b.clear();
            juce::MidiBuffer m;
            p.processBlock (b, m);
            head.ppq += n / sr * head.bpm / 60.0;
            for (int c = 0; c < 2; ++c) all.copyFrom (c, f * spf + done, b, c, 0, n);
            done += n;
        }
        for (auto& e : ev) if (e.press != nullptr)
        {
            if (t0 > e.t - 0.07 && t0 < e.t + 0.12) e.press->setState (juce::Button::buttonDown);
            else if (t0 >= e.t + 0.12 && t0 < e.t + 0.2) e.press->setState (juce::Button::buttonNormal);
        }
        kit->setState (t0 > kitAt - 0.05 && t0 < kitAt + 1.1 ? juce::Button::buttonDown : juce::Button::buttonNormal);
        ed->tick();
        ((juce::Timer&) ed->finder).timerCallback();   // the DRUM FINDER status (its timer doesn't run offscreen; C-style cast = its private base)
        if (p.library->status().scanning) scanLog << juce::String (t0, 2) << " s " << ed->finder.statusText() << "\n";
        pump (1);
        {
            juce::Graphics g (frame);
            g.fillAll (juce::Colour (0xff0e0f11));
            const float ex = ex0 - slideAt (t0);
            g.drawImageAt (ed->createComponentSnapshot (ed->getLocalBounds(), true, sc), juce::roundToInt (ex), ey);
            if (t0 > kitAt)
            {   // the files KIT writes, landing in a plain file list on the right
                const float k = ease ((float) ((t0 - kitAt - 0.1) / 0.35)) - ease ((float) ((t0 - kitBack) / 0.35));
                if (k > 0.0f)
                {
                    g.setOpacity (1.0f);
                    auto d = drop.translated ((1.0f - k) * slide, 0.0f);
                    g.setColour (juce::Colour (0xff1b1c1f)); g.fillRoundedRectangle (d, 10.0f);
                    g.setColour (juce::Colours::white.withAlpha (0.12f)); g.drawRoundedRectangle (d.reduced (0.5f), 10.0f, 1.0f);
                    g.setFont (Fonts::silkBold (20.0f, 0.18f)); g.setColour (Pal::silkLo);
                    g.drawText ("YOUR DAW", d.reduced (22.0f, 0).removeFromTop (54.0f), juce::Justification::centredLeft);
                    const float landed = (float) (t0 - kitAt - 1.05);
                    g.setFont (Fonts::silkMed (19.0f, 0.02f));
                    for (int i = 0; i < kitFiles.size(); ++i)
                    {
                        const float a = juce::jlimit (0.0f, 1.0f, (landed - i * 0.07f) / 0.15f);
                        if (a <= 0.0f) continue;
                        auto row = juce::Rectangle<float> (d.getX() + 14.0f, d.getY() + 58.0f + i * 40.0f, d.getWidth() - 28.0f, 34.0f);
                        g.setColour (juce::Colour (0xff26272b).withAlpha (a)); g.fillRoundedRectangle (row, 5.0f);
                        const bool loop = juce::File (kitFiles[i]).getFileName().contains ("Loop");
                        g.setColour ((loop ? Pal::accent : Pal::silkMid).withAlpha (a));
                        g.fillRoundedRectangle (row.withWidth (4.0f), 2.0f);
                        g.setColour (Pal::silk.withAlpha (a));
                        g.drawFittedText (juce::File (kitFiles[i]).getFileNameWithoutExtension().replace ("AutoDrums Kit - ", "") + ".wav",
                                          row.reduced (16.0f, 0).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
                    }
                }
            }
            const juce::Rectangle<int> capArea (0, ey + eh + 8, VW, VH - (ey + eh + 8) - 6);
            const float k = juce::jlimit (0.0f, 1.0f, (float) ((t0 - captionAt) / 0.2));
            g.setFont (Fonts::silkMed (36.0f, 0.04f));
            if (k < 1.0f && prevCaption.isNotEmpty()) { g.setColour (Pal::silk.withAlpha (1.0f - k)); g.drawText (prevCaption, capArea, juce::Justification::centred); }
            g.setColour (Pal::silk.withAlpha (k));
            g.drawText (caption, capArea, juce::Justification::centred);
            float pressAmt, ring;
            const auto cp = cursorAt (t0, pressAmt, ring);
            if (t0 > kitAt + 0.15 && t0 < kitAt + 1.0)
            {   // what's being dragged: the kit
                auto chip = juce::Rectangle<float> (cp.x + 18.0f, cp.y + 20.0f, 190.0f, 38.0f);
                g.setColour (juce::Colour (0xf02a2b30)); g.fillRoundedRectangle (chip, 7.0f);
                g.setColour (Pal::accent); g.drawRoundedRectangle (chip.reduced (0.5f), 7.0f, 1.2f);
                g.setFont (Fonts::silkSemi (19.0f, 0.06f)); g.setColour (Pal::silk);
                g.drawText (juce::String (kitFiles.size()) + " FILES", chip, juce::Justification::centred);
            }
            drawCursor (g, cp, pressAmt, Pal::accent, ring);
        }
        juce::Image::BitmapData bd (frame, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < VH; ++y) fwrite (bd.getLinePointer (y), 4, (size_t) VW, pipe);
    }
    pclose (pipe);
    auto wav = dir.getChildFile ("audio.wav");
    wav.deleteFile();
    {
        juce::WavAudioFormat fmt;   // 32-bit float: the finish script sets the level
        std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (new juce::FileOutputStream (wav), sr, 2, 32, {}, 0));
        w->writeFromAudioSampleBuffer (all, 0, all.getNumSamples());
    }
    timeline << "scan on screen:\n" << scanLog << "sounds picked:\n" << log << "kit files: " << kitFiles.size() << "\n";
    dir.getChildFile ("timeline.txt").replaceWithText (timeline);
    std::printf ("%s", timeline.toRawUTF8());
    check (mp4.getSize() > 100000 && peakOf (all) > 0.05f && finite (all), "page video: frames + audio written (peak " + juce::String (peakOf (all), 2) + ", " + juce::String (seconds, 1) + " s)");
    ed = nullptr;
    p.setPlayHead (nullptr);
    unsetenv ("AUTODRUMS_DATA_DIR");
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File outDir (argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]) : juce::File::getCurrentWorkingDirectory().getChildFile ("out"));
    outDir.createDirectory();
    juce::StringArray only;
    for (int i = 2; i < argc; ++i) only.add (argv[i]);
    auto want = [&] (const char* s) { return only.isEmpty() ? (juce::String (s) != "train" && juce::String (s) != "demo") : only.contains (s); };

    if (want ("train")) train();
    if (want ("accuracy")) accuracy();
    if (want ("similar")) similarTests();
    if (want ("stress")) stress (outDir);
    if (want ("rules")) rulesTests();
    if (want ("engine")) engineTests();
    if (want ("licence")) licenceTests();
    if (want ("ui")) snapshots (outDir);
    if (only.contains ("diag")) diagTests (outDir);
    if (only.contains ("presets")) presetDump();
    if (want ("demo")) demo (outDir);
    if (only.contains ("genre")) videoGenreBuild (outDir);
    if (only.contains ("video")) { videoCapture (outDir, false, true); videoCapture (outDir, true, false); }
    if (only.contains ("rollers")) videoRollersBuild (outDir);
    if (only.contains ("page")) pageVideo (outDir);   // the 1920x1080 sales-page video
    if (report.isNotEmpty()) outDir.getChildFile ("results.md").replaceWithText (report);
    std::printf ("\n%d passed, %d failed\n", passes, fails);
    return fails == 0 ? 0 : 1;
}
