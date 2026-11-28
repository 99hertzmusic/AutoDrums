#include "DrumAnalysis.h"
#include <juce_dsp/juce_dsp.h>
#include <cmath>
#include <map>

namespace df
{
const char* catLabel (int c)
{
    static const char* n[] = { "Kick", "Snare", "Clap", "Closed Hat", "Open Hat", "Rim", "Perc", "Tom", "Crash / Ride",
                               "Shaker", "FX", "Other", "Loops" };
    return c >= 0 && c < numCats ? n[c] : "?";
}

const char* catShort (int c)
{
    static const char* n[] = { "KICK", "SNARE", "CLAP", "C-HAT", "O-HAT", "RIM", "PERC", "TOM", "CRASH",
                               "SHAKER", "FX", "OTHER", "LOOPS" };
    return c >= 0 && c < numCats ? n[c] : "?";
}

const char* featName (int f)
{
    static const char* n[] = { "centroid", "spread", "low", "mid", "high", "flatness", "attack", "decay", "zcr",
                               "tonal", "pitch", "bursts", "length", "mfcc1", "mfcc2", "mfcc3", "mfcc4", "mfcc5", "mfcc6",
                               "mfcc7", "mfcc8" };
    return f >= 0 && f < numFeat ? n[f] : "?";
}

// ── Features ─────────────────────────────────────────────────────────────────
namespace
{
struct FftCache
{
    int order = 0;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> window, work;
    juce::dsp::FFT& get (int o)
    {
        if (o != order || fft == nullptr)
        {
            order = o;
            fft = std::make_unique<juce::dsp::FFT> (o);
            const int n = 1 << o;
            window.resize ((size_t) n);
            for (int i = 0; i < n; ++i)
                window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) (n - 1));
            work.assign ((size_t) n * 2, 0.0f);
        }
        return *fft;
    }
};

float melOf (float hz)  { return 2595.0f * std::log10 (1.0f + hz / 700.0f); }
float hzOfMel (float m) { return 700.0f * (std::pow (10.0f, m / 2595.0f) - 1.0f); }
}

Features analyse (const float* x, int n, double sr, double fullSeconds)
{
    Features out;
    if (x == nullptr || n < 32 || sr <= 0.0)
        return out;

    float peak = 0.0f;
    for (int i = 0; i < n; ++i) peak = juce::jmax (peak, std::abs (x[i]));
    if (peak < 1.0e-5f || ! std::isfinite (peak))
        return out;
    const float norm = 1.0f / peak;

    // RMS envelope, 2.5 ms hops
    const int hop = juce::jmax (1, (int) std::lround (sr * 0.0025));
    const int nEnv = juce::jmax (1, (n + hop - 1) / hop);
    std::vector<float> env ((size_t) nEnv, 0.0f);
    float maxEnv = 0.0f;
    int kp = 0;
    for (int k = 0; k < nEnv; ++k)
    {
        const int a = k * hop, b = juce::jmin (n, a + 2 * hop);
        double s = 0.0;
        for (int i = a; i < b; ++i) s += (double) x[i] * x[i];
        env[(size_t) k] = (float) std::sqrt (s / (double) juce::jmax (1, b - a)) * norm;
        if (env[(size_t) k] > maxEnv) { maxEnv = env[(size_t) k]; kp = k; }
    }
    int k0 = 0;
    while (k0 < kp && env[(size_t) k0] < 0.1f * maxEnv) ++k0;
    const double msPerHop = 1000.0 * hop / sr;
    const double attackMs = (kp - k0) * msPerHop + 0.5 * msPerHop;
    int kd = kp;
    while (kd < nEnv && env[(size_t) kd] >= maxEnv * 0.0316f) ++kd;
    const double decayMs = (kd - kp) * msPerHop;
    const int s0 = k0 * hop;

    auto& v = out.v;
    v[fAttack] = (float) std::log10 (1.0 + attackMs);
    v[fDecay]  = (float) std::log10 (1.0 + decayMs);
    v[fLength] = (float) std::log10 (1.0 + 1000.0 * juce::jmax ((double) n / sr, fullSeconds));

    // Spectrum of the first ~90 ms (5 Hann frames, 1/4 overlap)
    thread_local FftCache cache;
    const int order = sr > 70000.0 ? 12 : 11;
    auto& fft = cache.get (order);
    const int N = 1 << order, bins = N / 2;
    std::vector<double> P ((size_t) bins + 1, 0.0);
    for (int fr = 0; fr < 5; ++fr)
    {
        const int start = s0 + fr * (N / 4);
        if (start >= n) break;
        std::fill (cache.work.begin(), cache.work.end(), 0.0f);
        for (int i = 0; i < N && start + i < n; ++i)
            cache.work[(size_t) i] = x[start + i] * norm * cache.window[(size_t) i];
        fft.performFrequencyOnlyForwardTransform (cache.work.data(), true);
        for (int b = 0; b <= bins; ++b) P[(size_t) b] += (double) cache.work[(size_t) b] * cache.work[(size_t) b];
    }
    const double binHz = sr / N;
    double tot = 0.0, cen = 0.0, lo = 0.0, mi = 0.0, hi = 0.0;
    for (int b = 1; b <= bins; ++b)
    {
        const double f = b * binHz, p = P[(size_t) b];
        tot += p; cen += f * p;
        if (f < 150.0) lo += p; else if (f < 2000.0) mi += p;
        if (f > 5000.0) hi += p;
    }
    tot = juce::jmax (tot, 1.0e-20);
    // a floor 60 dB under the loudest bin, so near-empty bands (a kick's top end) don't swing with dither / noise
    {
        double pmax = 0.0;
        for (int b = 1; b <= bins; ++b) pmax = juce::jmax (pmax, P[(size_t) b]);
        for (int b = 1; b <= bins; ++b) P[(size_t) b] += pmax * 1.0e-6;
    }
    cen /= tot;
    double spr = 0.0;
    for (int b = 1; b <= bins; ++b) { const double d = b * binHz - cen; spr += d * d * P[(size_t) b]; }
    spr = std::sqrt (spr / tot);
    v[fCentroid] = (float) std::log2 (juce::jmax (20.0, cen));
    v[fSpread]   = (float) std::log2 (juce::jmax (20.0, spr));
    v[fLow]  = (float) (lo / tot);
    v[fMid]  = (float) (mi / tot);
    v[fHigh] = (float) (hi / tot);
    {
        const int b0 = juce::jmax (1, (int) (100.0 / binHz)), b1 = juce::jmin (bins, (int) (juce::jmin (16000.0, sr * 0.5) / binHz));
        double lg = 0.0, ar = 0.0; int cnt = 0;
        for (int b = b0; b <= b1; ++b) { const double p = P[(size_t) b] + 1.0e-12; lg += std::log (p); ar += p; ++cnt; }
        const double flat = cnt > 0 ? std::exp (lg / cnt) / (ar / cnt) : 0.0;
        v[fFlatness] = (float) std::log10 (flat + 1.0e-4);
    }
    // MFCC-style: 24 mel bands 40 Hz .. 16 kHz -> log -> DCT c1..c8
    {
        static constexpr int M = 24;
        const float mLo = melOf (40.0f), mHi = melOf ((float) juce::jmin (16000.0, sr * 0.5));
        double E[M] {};
        for (int m = 0; m < M; ++m)
        {
            const float fa = hzOfMel (mLo + (mHi - mLo) * (float) m / (M + 1)),
                        fc = hzOfMel (mLo + (mHi - mLo) * (float) (m + 1) / (M + 1)),
                        fb = hzOfMel (mLo + (mHi - mLo) * (float) (m + 2) / (M + 1));
            const int ba = juce::jmax (1, (int) (fa / binHz)), bb = juce::jmin (bins, (int) std::ceil (fb / binHz));
            for (int b = ba; b <= bb; ++b)
            {
                const float f = (float) (b * binHz);
                const float w = f < fc ? (f - fa) / juce::jmax (1.0f, fc - fa) : (fb - f) / juce::jmax (1.0f, fb - fc);
                if (w > 0.0f) E[m] += w * P[(size_t) b];
            }
        }
        double L[M];
        for (int m = 0; m < M; ++m) L[m] = std::log (E[m] / tot + 1.0e-6);
        for (int k = 1; k <= 8; ++k)
        {
            double c = 0.0;
            for (int m = 0; m < M; ++m) c += L[m] * std::cos (juce::MathConstants<double>::pi * k * (m + 0.5) / M);
            v[(size_t) (fMfcc0 + k - 1)] = (float) (c * std::sqrt (2.0 / M) * 0.25);
        }
    }

    // Zero crossings over the first 100 ms
    {
        const int e = juce::jmin (n, s0 + (int) (0.1 * sr));
        int zc = 0;
        for (int i = s0 + 1; i < e; ++i) if ((x[i - 1] < 0.0f) != (x[i] < 0.0f)) ++zc;
        const double secs = juce::jmax (1, e - s0) / sr;
        v[fZcr] = (float) std::log10 (1.0 + zc / secs);
    }

    // Tonality + pitch: normalised autocorrelation of 15..125 ms after the hit, at ~11 kHz
    {
        const int D = juce::jmax (1, (int) std::lround (sr / 11025.0));
        const double fs = sr / D;
        const int a = s0 + (int) (0.015 * sr), b = juce::jmin (n, s0 + (int) (0.125 * sr));
        std::vector<float> y;
        for (int i = a; i + D <= b; i += D)
        {
            float s = 0.0f;
            for (int j = 0; j < D; ++j) s += x[i + j];
            y.push_back (s / D);
        }
        float tonal = 0.0f, pitch = 0.0f;
        const int minLag = juce::jmax (2, (int) (fs / 1000.0)), maxLag = (int) (fs / 30.0);
        if ((int) y.size() > maxLag + 64)
        {
            double mean = 0.0;
            for (auto s : y) mean += s;
            mean /= (double) y.size();
            for (auto& s : y) s -= (float) mean;
            const int L = (int) y.size();
            auto r = [&] (int lag)
            {
                double xy = 0.0, xx = 0.0, yy = 0.0;
                for (int i = 0; i + lag < L; ++i) { xy += y[(size_t) i] * y[(size_t) (i + lag)]; xx += y[(size_t) i] * y[(size_t) i]; yy += y[(size_t) (i + lag)] * y[(size_t) (i + lag)]; }
                return xx > 1.0e-12 && yy > 1.0e-12 ? xy / std::sqrt (xx * yy) : 0.0;
            };
            // skip the first lobe (smooth signals correlate with themselves at tiny lags)
            int lag = minLag;
            while (lag < maxLag && r (lag) > 0.0) lag += juce::jmax (1, lag / 16);
            double best = 0.0; int bestLag = 0;
            for (; lag <= maxLag; ++lag)
            {
                const double rv = r (lag);
                if (rv > best) { best = rv; bestLag = lag; }
            }
            tonal = (float) juce::jlimit (0.0, 1.0, best);
            if (bestLag > 0 && tonal > 0.3f) pitch = (float) std::log2 (fs / bestLag);
        }
        v[fTonal] = tonal;
        v[fPitch] = pitch;
    }

    // Bursts in the first 50 ms (1 ms peaks with a real dip between): claps 2-4, everything else ~1
    {
        const int w = juce::jmax (1, (int) (0.001 * sr));
        std::vector<float> e;
        for (int i = s0; i < juce::jmin (n, s0 + (int) (0.05 * sr)); i += w)
        {
            float m = 0.0f;
            // first difference = a crude high-pass: claps' noise bursts stand out, a kick's low cycles don't
            for (int j = juce::jmax (1, i); j < juce::jmin (n, i + w); ++j) m = juce::jmax (m, std::abs (x[j] - x[j - 1]) * norm);
            e.push_back (m);
        }
        {   // smooth over 3 ms so one burst's own ripple isn't counted twice
            auto raw = e;
            for (size_t i = 0; i < e.size(); ++i)
                e[i] = juce::jmax (raw[i], i > 0 ? raw[i - 1] : 0.0f, i + 1 < raw.size() ? raw[i + 1] : 0.0f);
        }
        float emax = 0.0f;
        for (auto s : e) emax = juce::jmax (emax, s);
        int bursts = 0;
        float lowSince = 1.0e9f, lastPeak = 0.0f;
        for (size_t i = 0; i < e.size(); ++i)
        {
            const float s = e[i];
            const bool isPeak = (i == 0 || s >= e[i - 1]) && (i + 1 == e.size() || s >= e[i + 1]);
            lowSince = juce::jmin (lowSince, s);
            if (isPeak && s > 0.25f * emax && (bursts == 0 || lowSince < 0.6f * juce::jmin (s, lastPeak)))
            {
                ++bursts; lastPeak = s; lowSince = s;
            }
        }
        v[fBursts] = (float) juce::jmin (bursts, 6);
    }

    for (auto& f : v) if (! std::isfinite (f)) f = 0.0f;
    out.valid = true;
    return out;
}

bool analyseFile (juce::AudioFormatManager& fm, const juce::File& f, Features& out, double& seconds, double maxSeconds)
{
    out = {};
    seconds = 0.0;
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
    if (reader == nullptr || reader->sampleRate <= 0.0 || reader->lengthInSamples <= 0)
        return false;
    seconds = (double) reader->lengthInSamples / reader->sampleRate;
    if (seconds > maxSeconds)
        return true;   // a loop / long sound: not decoded

    const int len = (int) reader->lengthInSamples;
    const int ch = juce::jlimit (1, 2, (int) reader->numChannels);
    juce::AudioBuffer<float> buf (ch, len);
    if (! reader->read (&buf, 0, len, 0, true, ch > 1))
        return false;
    if (ch > 1)
    {
        buf.addFrom (0, 0, buf, 1, 0, len);
        buf.applyGain (0, 0, len, 0.5f);
    }
    out = analyse (buf.getReadPointer (0), len, reader->sampleRate, seconds);
    return out.valid;
}

// ── Name ─────────────────────────────────────────────────────────────────────
void tokenize (const juce::String& text, juce::StringArray& out)
{
    juce::String cur;
    auto flush = [&] { if (cur.isNotEmpty()) out.add (cur.toLowerCase()); cur.clear(); };
    juce::juce_wchar prev = 0;
    for (auto p = text.getCharPointer(); ! p.isEmpty(); ++p)
    {
        const auto c = *p;
        if (! juce::CharacterFunctions::isLetterOrDigit (c)) { flush(); prev = 0; continue; }
        const bool boundary = prev != 0
            && ((juce::CharacterFunctions::isLowerCase (prev) && juce::CharacterFunctions::isUpperCase (c))
                || (juce::CharacterFunctions::isDigit (prev) != juce::CharacterFunctions::isDigit (c)));
        if (boundary) flush();
        cur += c;
        prev = c;
    }
    flush();
}

namespace
{
enum Hint { hOpenHat, hClosedHat, hRim, hClap, hSnare, hKick, hTom, hShaker, hFx, hCymbal, hHat, hPerc, hOther, numHints };
int hintCat (int h)
{
    static const int c[] = { openHat, closedHat, rim, clap, snare, kick, tom, shaker, fx, cymbal, closedHat, perc, other };
    return c[h];
}
struct Word { int hint; int strength; };
const std::map<juce::String, Word>& words()
{
    static const std::map<juce::String, Word> w = []
    {
        std::map<juce::String, Word> m;
        auto add = [&m] (int h, int s, std::initializer_list<const char*> list) { for (auto* t : list) m[t] = { h, s }; };
        add (hKick, 2, { "kick", "kicks", "kik", "kck", "kickdrum", "bassdrum", "kicker" });
        add (hKick, 1, { "bd" });
        add (hSnare, 2, { "snare", "snares", "snr", "snre" });
        add (hSnare, 1, { "sd", "sn" });
        add (hClap, 2, { "clap", "claps", "clp", "handclap", "handclaps", "snap", "snaps", "fingersnap" });
        add (hOpenHat, 2, { "openhat", "openhats", "ohat", "ohh", "openhh" });
        add (hOpenHat, 1, { "oh" });
        add (hClosedHat, 2, { "closedhat", "closedhats", "chat", "chh", "closedhh" });
        add (hClosedHat, 1, { "ch" });
        add (hHat, 2, { "hat", "hats", "hihat", "hihats", "hh", "hhat", "hi" });
        add (hRim, 2, { "rim", "rims", "rimshot", "rimshots", "crossstick", "sidestick", "xstick" });
        add (hTom, 2, { "tom", "toms", "floortom", "hitom", "lotom", "midtom" });
        add (hCymbal, 2, { "crash", "crashes", "ride", "rides", "cymbal", "cymbals", "cym", "china", "splash" });
        add (hShaker, 2, { "shaker", "shakers", "tambourine", "tambourines", "tamb", "tambo", "tamborine", "maraca", "maracas", "cabasa", "shkr" });
        add (hPerc, 2, { "perc", "percs", "percussion", "bongo", "bongos", "conga", "congas", "woodblock", "woodblocks", "block", "cowbell",
                         "clave", "claves", "timbale", "timbales", "agogo", "guiro", "triangle", "metal", "tabla", "djembe", "cajon", "cajun",
                         "shekere", "darbuka", "udu", "tick", "knock", "stick" });
        add (hFx, 2, { "fx", "sfx", "riser", "risers", "uplifter", "downlifter", "lifter", "sweep", "sweeps", "impact", "impacts", "whoosh",
                       "reverse", "reversed", "laser", "blip", "glitch", "zap", "swell", "transition", "noise", "rise", "downlift", "uplift",
                       "foley", "siren", "gun", "gunshot", "shotgun", "explosion", "phone", "crowd", "applause", "birds", "rain", "street",
                       "city", "engine", "car", "breath", "roomtone", "ambience", "ambient", "nature", "radio", "scratch", "drop" });
        add (hOther, 2, { "bass", "basses", "sub", "reese", "stab", "stabs", "chord", "chords", "vocal", "vocals", "vox", "voice", "synth",
                          "synths", "pad", "pads", "lead", "leads", "pluck", "plucks", "piano", "keys", "string", "strings", "guitar", "atmos",
                          "atmosphere", "texture", "drone", "melody", "melodic", "arp", "organ", "brass", "horn", "horns", "flute", "choir",
                          "bell", "bells", "rhodes", "acapella", "phrase", "chant", "mallet", "marimba", "kalimba", "harp", "sax" });
        return m;
    }();
    return w;
}
bool isLoopWord (const juce::String& t)
{
    return t == "loop" || t == "loops" || t == "break" || t == "breaks" || t == "breakbeat" || t == "top" || t == "tops"
        || t == "groove" || t == "grooves" || t == "fill" || t == "fills" || t == "beat" || t == "drumloop";
}
struct LevelResult { int hint = -1; int strength = 0; bool genericHat = false; bool open = false, closed = false; bool loopWord = false; };
LevelResult classifyLevel (const juce::String& text, bool fileLevel)
{
    juce::StringArray t;
    tokenize (text, t);
    LevelResult r;
    int best[numHints] {};
    auto hit = [&] (int h, int s) { best[h] = juce::jmax (best[h], s); };
    for (int i = 0; i < t.size(); ++i)
    {
        const auto& w = t[i];
        const auto& next = i + 1 < t.size() ? t[i + 1] : juce::String();
        if (w == "open" || w == "opened" || w == "opn") r.open = true;
        if (w == "closed" || w == "close" || w == "cl") r.closed = true;
        if (w == "bass" && next == "drum") { hit (hKick, 2); ++i; continue; }
        if ((w == "side" || w == "cross") && next == "stick") { hit (hRim, 2); ++i; continue; }
        if (w == "rim" && next == "shot") { hit (hRim, 2); ++i; continue; }
        if ((w == "hand" && next == "clap") || (w == "finger" && next == "snap")) { hit (hClap, 2); ++i; continue; }
        if (w == "hi" && (next == "hat" || next == "hats")) { hit (hHat, 2); ++i; continue; }
        if (w == "hi") continue;   // "hi" alone (bongo hi) is not a hat
        if (fileLevel && w == "bpm") r.loopWord = true;
        if (fileLevel && w.endsWith ("bpm") && w.length() > 3 && w.dropLastCharacters (3).containsOnly ("0123456789")) r.loopWord = true;
        if (isLoopWord (w)) r.loopWord = true;
        auto it = words().find (w);
        if (it != words().end()) hit (it->second.hint, it->second.strength);
    }
    // hats: open / closed words decide, otherwise the sound decides
    if (best[hHat] > 0 || best[hOpenHat] > 0 || best[hClosedHat] > 0)
    {
        const int hs = juce::jmax (best[hHat], best[hOpenHat], best[hClosedHat]);
        best[hHat] = best[hOpenHat] = best[hClosedHat] = 0;
        if (r.open)        best[hOpenHat] = hs;
        else if (r.closed) best[hClosedHat] = hs;
        else
        {
            juce::StringArray t2; tokenize (text, t2);
            const bool saysOh = t2.contains ("oh") || t2.contains ("ohh") || t2.contains ("openhat") || t2.contains ("ohat") || t2.contains ("openhh") || t2.contains ("openhats");
            const bool saysCh = t2.contains ("ch") || t2.contains ("chh") || t2.contains ("closedhat") || t2.contains ("chat") || t2.contains ("closedhh") || t2.contains ("closedhats");
            if (saysOh && ! saysCh) best[hOpenHat] = hs;
            else if (saysCh && ! saysOh) best[hClosedHat] = hs;
            else { best[hHat] = hs; }
        }
    }
    int strongest = 0;
    for (int h = 0; h < numHints; ++h) strongest = juce::jmax (strongest, best[h]);
    if (strongest == 0) return r;
    for (int h = 0; h < numHints; ++h)
        if (best[h] == strongest) { r.hint = h; r.strength = strongest; break; }
    r.genericHat = r.hint == hHat;
    return r;
}
}

NameHint classifyName (const juce::String& fullPath, int folderLevels)
{
    NameHint out;
    juce::File f (fullPath);
    auto dir = f.getParentDirectory();
    const auto fileRes = classifyLevel (f.getFileNameWithoutExtension(), true);
    out.loopWord = fileRes.loopWord;
    if (fileRes.hint >= 0)
    {
        out.cat = hintCat (fileRes.hint); out.genericHat = fileRes.genericHat; out.level = 0;
        // a weak 2-letter word in the file name ("oh", "sd", "bd") loses to a strong word in the folder above
        if (fileRes.strength >= 2) return out;
    }
    for (int lv = 1; lv <= folderLevels && dir.getFullPathName().length() > 1; ++lv, dir = dir.getParentDirectory())
    {
        const auto r = classifyLevel (dir.getFileName(), false);
        if (lv == 1 && r.loopWord) out.loopWord = true;
        if (r.hint < 0) continue;
        if (out.cat >= 0 && r.strength < 2) break;   // keep the file's weak word
        int cat = hintCat (r.hint);
        bool generic = r.genericHat;
        // "Hats/Open 11k.wav": the file's open / closed word decides inside a hats folder
        if (cat == closedHat || cat == openHat)
        {
            if (fileRes.open) { cat = openHat; generic = false; }
            else if (fileRes.closed) { cat = closedHat; generic = false; }
            else if (out.cat == openHat || out.cat == closedHat) { cat = out.cat; generic = false; }   // "oh" / "ch" in the file name
        }
        out.cat = cat; out.genericHat = generic; out.level = lv;
        return out;
    }
    return out;
}

// ── Classifier ──────────────────────────────────────────────────────────────
#include "Centroids.h"

const Model& defaultModel()
{
    static const Model m = []
    {
        Model mm;
        for (int f = 0; f < numFeat; ++f) { mm.globalMean[f] = centroids::globalMean[f]; mm.globalSd[f] = centroids::globalSd[f]; }
        for (int c = 0; c < numAudioCats; ++c)
        {
            mm.count[c] = centroids::count[c];
            for (int f = 0; f < numFeat; ++f) { mm.mean[c][f] = centroids::mean[c][f]; mm.sd[c][f] = centroids::sd[c][f]; }
        }
        return mm;
    }();
    return m;
}

void trainModel (Model& m, const std::vector<std::pair<int, Features>>& data)
{
    m = {};
    if (data.empty()) return;
    double gm[numFeat] {}, gs[numFeat] {};
    for (auto& [c, f] : data) for (int i = 0; i < numFeat; ++i) gm[i] += f.v[(size_t) i];
    for (int i = 0; i < numFeat; ++i) gm[i] /= (double) data.size();
    for (auto& [c, f] : data) for (int i = 0; i < numFeat; ++i) { const double d = f.v[(size_t) i] - gm[i]; gs[i] += d * d; }
    for (int i = 0; i < numFeat; ++i)
    {
        m.globalMean[i] = (float) gm[i];
        m.globalSd[i] = (float) juce::jmax (1.0e-3, std::sqrt ((double) gs[i] / (double) data.size()));
    }
    double cm[numAudioCats][numFeat] {}, cs[numAudioCats][numFeat] {};
    for (auto& [c, f] : data)
    {
        if (c < 0 || c >= numAudioCats) continue;
        ++m.count[c];
        for (int i = 0; i < numFeat; ++i) cm[c][i] += (f.v[(size_t) i] - m.globalMean[i]) / m.globalSd[i];
    }
    for (int c = 0; c < numAudioCats; ++c)
        for (int i = 0; i < numFeat; ++i)
            m.mean[c][i] = m.count[c] > 0 ? (float) (cm[c][i] / m.count[c]) : 0.0f;
    for (auto& [c, f] : data)
    {
        if (c < 0 || c >= numAudioCats) continue;
        for (int i = 0; i < numFeat; ++i) { const double d = (f.v[(size_t) i] - m.globalMean[i]) / m.globalSd[i] - m.mean[c][i]; cs[c][i] += d * d; }
    }
    for (int c = 0; c < numAudioCats; ++c)
        for (int i = 0; i < numFeat; ++i)
            m.sd[c][i] = m.count[c] > 1 ? (float) juce::jmax (0.2, std::sqrt ((double) cs[c][i] / (double) m.count[c])) : 1.0f;
}

namespace
{
// how much each feature counts in the classifier (1 = normal). Length is mostly a property of the file, not the
// drum, so it counts less; the bursts count matters for clap vs snare.
constexpr float classWeight[numFeat] = { 1.0f, 0.8f, 1.2f, 0.8f, 1.0f, 1.0f, 0.8f, 1.2f, 0.8f, 0.8f, 0.6f, 1.0f, 0.5f,
                                         0.6f, 0.6f, 0.5f, 0.5f, 0.4f, 0.4f, 0.3f, 0.3f };
}

int classifyAudio (const Features& f, const Model& m, float* scores)
{
    int best = other; double bestScore = 1.0e30;
    for (int c = 0; c < numAudioCats; ++c)
    {
        double s = 1.0e30;
        if (m.count[c] > 0 && f.valid)
        {
            s = 0.0;
            for (int i = 0; i < numFeat; ++i)
            {
                const double z = (f.v[(size_t) i] - m.globalMean[i]) / juce::jmax (1.0e-3f, m.globalSd[i]);
                const double d = (z - m.mean[c][i]) / m.sd[c][i];
                s += classWeight[i] * (d * d + 2.0 * std::log (m.sd[c][i]));
            }
        }
        if (scores != nullptr) scores[c] = (float) s;
        if (s < bestScore) { bestScore = s; best = c; }
    }
    return best;
}

Result classify (const juce::String& path, const Features& f, double seconds, const Model& m)
{
    Result r;
    const auto h = classifyName (path);
    r.audioCat = f.valid ? classifyAudio (f, m) : (seconds > maxOneShotSeconds ? loop : other);

    if (seconds > maxOneShotSeconds || ! f.valid)
    {
        const bool longOk = (h.cat == cymbal || h.cat == fx || h.cat == other) && seconds <= 12.0;
        if (longOk) { r.cat = h.cat; r.source = fromName; }
        else { r.cat = loop; r.source = h.loopWord ? fromName : fromSound; }
        return r;
    }
    if (h.loopWord && seconds > 0.9) { r.cat = loop; r.source = fromName; return r; }
    if (h.cat >= 0)
    {
        r.cat = h.cat;
        if (h.genericHat)
        {
            if (r.audioCat == openHat || r.audioCat == closedHat) r.cat = r.audioCat;
            else
            {
                const double decayMs = std::pow (10.0, (double) f.v[fDecay]) - 1.0;
                r.cat = decayMs > 250.0 ? openHat : closedHat;
            }
        }
        r.source = r.audioCat == r.cat ? fromBoth : fromName;
        return r;
    }
    r.cat = r.audioCat;
    r.source = fromSound;
    return r;
}

// ── SIMILAR ──────────────────────────────────────────────────────────────────
float featureWeight (int f)
{
    static constexpr float w[numFeat] = { 1.2f, 0.8f, 1.0f, 0.8f, 1.0f, 0.8f, 0.7f, 1.0f, 0.6f, 0.6f, 0.8f, 0.4f, 0.5f,
                                          0.7f, 0.7f, 0.6f, 0.6f, 0.5f, 0.5f, 0.4f, 0.4f };
    return f >= 0 && f < numFeat ? w[f] : 0.0f;
}

float distance (const Features& a, const Features& b, const Model& m)
{
    double d = 0.0;
    for (int i = 0; i < numFeat; ++i)
    {
        const float sd = m.globalSd[i] > 1.0e-3f ? m.globalSd[i] : 1.0f;
        const double z = (a.v[(size_t) i] - b.v[(size_t) i]) / sd;
        d += featureWeight (i) * z * z;
    }
    return (float) std::sqrt (d);
}
} // namespace df
