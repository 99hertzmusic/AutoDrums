#pragma once
// AutoDrums 2.0 pattern styles + the musical RANDOM.
//
// Every style is a "weight map" (the Mutable Instruments Grids idea): each lane has a weight 0..255 for each of the
// 16 steps of a bar, and a second map for FILL bars. A step plays when its weight is above the DENSITY threshold;
// weight 255 = an anchor that always plays (4x4 kick, the backbeat clap); above 192 = accented; low weights = ghosts.
// AMOUNT is the chaos: a seeded random offset added to every weight before the threshold, so near-threshold notes
// come and go. VARIATION decides how often a bar gets its own offsets (0 = every bar the same, 1 = every bar new).
// FILLS (off / every 4 / every 8 / auto) puts the fill map on bar 4 and / or bar 8 (snare or clap rolls on 13-16,
// a dropped kick, an extra open hat, a perc roll) and a crash on the next bar 1.
// Swing is per lane: hats, shaker, rim, perc swing by the style's amount; kick, clap and snare stay straight.
//
// Learned rules: if <data dir>/style_rules.json exists (see tools/README), its weights / swing replace the built-in
// defaults per style and lane. The built-in maps are drafts from genre practice, not copies of any loop.
#include "DrumEngine.h"
#include <bitset>

namespace styles
{
enum Fills { fillsOff = 0, fills4, fills8, fillsAuto, numFillModes };
const char* fillsName (int f);

struct LaneMap
{
    DrumLane lane;
    std::array<int, 16> body {};     // weights 0..255
    std::array<int, 16> fill {};     // fill bars: weight (>0) to add, -1 = drop the hit
    bool hasFill = false;
};

// Learned from Sam's loop library (style_rules.json): per-step probabilities + velocities for kick / clap / snare
// (the hat / perc transcription is low confidence, so those lanes keep the built-in maps), bar-2 and phrase-end
// step boosts, and the rates of the typical fill moves.
enum Where { wBar2 = 0, wPhrase4, wBar4of8, wBar8of8, numWhere };
enum FillMove { fmClapSnareLastBeat = 0, fmClapSnare15or16, fmClapSnareRoll, fmClapSnareRollLong, fmSnarePickup16,
                fmKickRemovedBeat4, fmKickRemoved2ndHalf, fmKickAddedLastBeat, fmOpenHatAdded, fmOpenHatLastBeat,
                fmHatRoll, fmPercRoll, fmGapLastBeat, numFillMoves };
struct Learned
{
    bool on = false;
    juce::String from;                                     // e.g. "tech_house (kick / clap from house_family)"
    struct Lane { bool on = false; float presence = 1.0f; std::array<float, 16> prob {}, vel {}; std::array<bool, 16> anchor {}; };
    std::array<Lane, DrumEngine::laneCount> lanes;
    struct Boost { std::array<float, 16> add {}, remove {}, addVel {}; bool on = false; };
    std::array<std::array<Boost, DrumEngine::laneCount>, numWhere> boost;
    std::array<std::array<float, numFillMoves>, numWhere> rate {};   // net rate of each fill move (fallbacks resolved)
    float swingRange[2] { 0.0f, 0.0f };                    // plugin swing p25..p75
};

struct StyleDef
{
    juce::String name, line;
    int bpm = 124;
    float swingPct = 54.0f;          // hats / shaker / rim / perc
    bool crashAfterFill = true;
    std::vector<LaneMap> lanes;
    Learned learned;
    bool keepBuiltInFills = false;   // learned lanes still play the built-in fill map (the jungle snare rushes)
};

int numStyles();
const StyleDef& get (int style);
juce::String learnedFrom();          // "" = built-in, else the rules file used

struct Params
{
    int style = 0, bars = 8, fills = fillsAuto;
    float density = 0.72f, amount = 0.35f, variation = 0.25f;
    juce::uint32 seed = 1;
    std::bitset<DrumEngine::laneCount> keep;   // locked lanes: never touched
    int onlyLane = -1;                         // the per-lane dice
};

// Draws the pattern from the style's weights (RANDOM / a new style / a preset).
void generate (DrumEngine& e, const Params& p);
// MUTATE: a few small weighted edits (never anchors, never locked lanes).
void mutate (DrumEngine& e, const Params& p);
// The style's per-lane swing (kept lanes untouched).
void applySwing (DrumEngine& e, int style, const std::bitset<DrumEngine::laneCount>& keep);
bool isFillBar (int bar, int bars, int fills, bool* light = nullptr);

// Loads <dir>/style_rules.json if present (returns true when learned rules are in use).
bool loadRules (const juce::File& json);
bool loadRulesText (const juce::String& json, const juce::String& from);   // the copy built into the plugin

// Factory presets: genre + feel starting points (pattern seed, density / amount / variation, swing, a kit search
// for DRUM FINDER) that the dice then vary. Never a copy of a real loop.
struct Preset
{
    const char* name;
    int style;
    float density, amount, variation;
    juce::uint32 seed;
    int bars, fills;
    const char* kitSearch;    // DRUM FINDER search used to pick a matching kit (upgrade), "" = keep the kit
    const char* line;
    int kit = 0;              // 0 = keep your sounds, 1 = the factory house kit, 2 = the built-in jungle kit (Video Game Jungle one-shots),
                              // 3 = the built-in hard kit (House Drums Vol 1 kick / clap / open hat + the hard house pack's "Plucky" donk on TOM)
};
int numPresets();
const Preset& preset (int i);
int presetIndexInStyle (int i);   // 0 = first preset of its style
} // namespace styles
