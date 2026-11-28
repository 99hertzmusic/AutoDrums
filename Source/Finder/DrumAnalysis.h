#pragma once
// DRUM FINDER: what a sound is, and how alike two sounds are.
//
// 1. Name first. The file name, then up to 3 parent folders, are split into words ("Kick 01", "DBM_CK_KICK_13",
//    "Closed Hat", "th_rim_click"...). A drum word names the category (see the word table in DrumAnalysis.cpp).
//    The file name beats its folders; within one name, the more specific word wins (open hat > hat, rim > snare).
// 2. Then the sound. Every file gets a short feature vector from its first <= 4 s (no file is ever played to do this):
//      brightness (spectral centroid, log Hz) and spread, low / mid / high band energy ratios, noisiness (spectral
//      flatness, zero crossings), attack time, decay time (to -30 dB), how tonal it is (autocorrelation peak) and its
//      pitch, how many bursts in the first 50 ms (claps), length, and 8 MFCC-style timbre bands.
//    A nearest-centroid classifier (one average + spread per category, learned from labelled one-shots, see
//    Centroids.h) gives the "sounds like" category. It confirms the name ("name + sound agree"), splits a plain
//    "hat" into closed / open, and names files whose name says nothing.
// 3. Files longer than 4 s are LOOPS (unless the name says crash / ride / FX), and so is anything called loop / break /
//    top / groove over ~1 s.
// SIMILAR = the nearest sounds by weighted distance over the same (normalised) feature vector.
#include <juce_core/juce_core.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <array>

namespace df
{
enum Cat : int { kick = 0, snare, clap, closedHat, openHat, rim, perc, tom, cymbal, shaker, fx, other, loop, numCats };
inline constexpr int numAudioCats = loop;   // the classifier's categories (loops come from length / name only)

const char* catLabel (int c);    // "Kick", "Closed Hat", "Crash / Ride", "Loops" ...
const char* catShort (int c);    // "KICK", "C-HAT", "CRASH" ... (chips)

// ── Features ─────────────────────────────────────────────────────────────────
enum Feat : int
{
    fCentroid = 0,   // log2 Hz of the first ~70 ms
    fSpread,         // log2 Hz
    fLow,            // energy share < 150 Hz
    fMid,            // 150 Hz - 2 kHz
    fHigh,           // > 5 kHz
    fFlatness,       // 0 tonal .. 1 white noise (log-compressed)
    fAttack,         // log10 (1 + ms) to the peak
    fDecay,          // log10 (1 + ms) from the peak to -30 dB
    fZcr,            // log10 zero crossings per second
    fTonal,          // autocorrelation peak 0..1 after the hit
    fPitch,          // log2 Hz of that peak (0 if not tonal)
    fBursts,         // separate bursts in the first 50 ms (claps have 2-4)
    fLength,         // log10 (1 + ms) of the whole file
    fMfcc0,          // 8 MFCC-style bands (DCT of log mel energies, c1..c8)
    numFeat = fMfcc0 + 8
};
const char* featName (int f);

struct Features
{
    std::array<float, numFeat> v {};
    bool valid = false;
};

// mono samples (any level; normalised inside), the rate, and the whole file's length in seconds.
Features analyse (const float* mono, int numSamples, double sampleRate, double fullSeconds);

// Reads at most maxSeconds of the file. False if it can't be read or is silent. `seconds` = the whole length.
// Files longer than maxSeconds are not decoded at all (they're loops): their features stay invalid.
bool analyseFile (juce::AudioFormatManager& fm, const juce::File& f, Features& out, double& seconds, double maxSeconds = 4.0);

// ── Name ─────────────────────────────────────────────────────────────────────
struct NameHint
{
    int cat = -1;           // -1 = the name says nothing
    bool genericHat = false;// "hat" / "hh" without open or closed: the sound picks closed / open
    bool loopWord = false;  // loop, break, top, groove, fill or a BPM tag
    int level = -1;         // 0 = file name, 1 = parent folder ...
};
NameHint classifyName (const juce::String& fullPath, int folderLevels = 3);
void tokenize (const juce::String& text, juce::StringArray& out);   // "DBM_CK_KICK13" -> dbm ck kick 13

// ── Classifier ──────────────────────────────────────────────────────────────
struct Model
{
    float globalMean[numFeat] {}, globalSd[numFeat] {};       // for normalising (SIMILAR + the classifier)
    float mean[numAudioCats][numFeat] {}, sd[numAudioCats][numFeat] {};
    int count[numAudioCats] {};
};
const Model& defaultModel();   // Centroids.h (learned from labelled one-shots by AutoDrumsTest train)
void trainModel (Model& m, const std::vector<std::pair<int, Features>>& labelled);

// The category the sound alone suggests (never loop). scores (optional, numAudioCats) = distance per category.
int classifyAudio (const Features& f, const Model& m = defaultModel(), float* scores = nullptr);

enum Source : int { fromSound = 1, fromName = 2, fromBoth = 3 };
struct Result { int cat = other; int source = fromSound; int audioCat = other; };
inline constexpr double maxOneShotSeconds = 4.0;
Result classify (const juce::String& fullPath, const Features& f, double seconds, const Model& m = defaultModel());

// ── SIMILAR ──────────────────────────────────────────────────────────────────
float distance (const Features& a, const Features& b, const Model& m = defaultModel());
float featureWeight (int f);
} // namespace df
