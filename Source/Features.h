#pragma once
#include <juce_core/juce_core.h>
// AutoDrums 2.0: THE free / upgrade split.
// Everything about what is free and what needs the upgrade lives in this file. To move a feature, flip its flag:
// the processor (audio), the DRUM FINDER library, the editor (padlocks) and the tests all read it.
//
// Free = everything AutoDrums 1.0 did (patterns, swing, density, variation, every 1.0 lane incl. the extras,
// loading / dropping your own samples per lane, MIDI / AUDIO / STEMS export and drag-out) in the new look.
// Upgrade (licence key or 7-day trial) = the whole DRUM FINDER (Sam, 28 Nov: "drum scan is a premium feature"),
// the new lanes, KIT drag-out and MIDI IN. Locked, DRUM FINDER still shows, with an UPGRADE / try-7-days card on it.

namespace ad
{
inline constexpr const char* licenceId = "autodrums";   // must be in the server's LICENCE_PRODUCTS allowlist before launch

namespace gate
{
    inline constexpr bool upgradeDrumFinder  = true;   // DRUM FINDER: folders, scanning, browsing / auditioning the index
    inline constexpr int  freeFolders        = 0;      // DRUM FINDER folders in the free version (upgrade: unlimited)
    inline constexpr bool upgradeDiskScan    = true;   // SCAN MY DISK (every user folder)
    inline constexpr bool upgradeSimilar     = true;   // SIMILAR: the 20 nearest sounds to the one you picked
    inline constexpr bool upgradeShuffleKit  = true;   // SHUFFLE KIT: new kick, snare, clap and hat that suit each other
    inline constexpr bool upgradeNewLanes    = true;   // the 2.0 lanes: RIM, SHAKER, TOM (with house / garage patterns)
    inline constexpr bool upgradeKitDrag     = true;   // KIT: drag out every lane's one-shot (named) + the rendered loop
    inline constexpr bool upgradeMidiIn      = true;   // 2.2.0 MIDI IN (click the MIDI key): the track's MIDI plays the kit (Sam, 8 Dec: Pro only).
                                                       // Dragging the pattern out as MIDI stays free.
    // 1.0 already had MIDI / AUDIO / STEMS drag-out for free, so they stay free (taking them away would break 1.0 users).
    inline constexpr bool upgradeLoopDrag    = false;

    // Styles (Styles.cpp order): House, Speed Garage, UK Garage 2-Step, Tech House, Jungle Rollers, Jungle Rollers Classic are free; the other 7 need the upgrade.
    // 0 House, 1 Speed Garage, 2 UK Garage 2-Step, 3 Tech House, 4 Deep / Minimal, 5 Breaks, 6 Jungle Rollers,
    // 7 Jungle Choppy Break, 8 Jungle Steppers, 9 Hard House, 10 Afro House, 11 Disco / R&B,
    // 12 Jungle Rollers Classic (the groove from our most-watched video; free so anyone coming from the video can play it),
    // 13 UK Garage 4x4 (upgrade), 14 Hard Bounce, 15 Hard Dance / Trance (upgrade).
    // Hard House (9, the UK classic) is free as a taster: hard house is the fastest-growing pack genre.
    inline constexpr int numStyles = 16;
    inline constexpr bool upgradeStyle[numStyles] = { false, false, false, false, true, true, false, true, true, false, true, true, false, true, true, true };
    inline constexpr int  freePresetsPerStyle = 2;   // factory presets: the first 2 of each free style; the rest need the upgrade
    inline constexpr bool upgradeUserPresets  = true;   // save / load your own presets
    inline constexpr bool upgradeRandomSounds = true;   // RANDOM SOUNDS (draws from DRUM FINDER)
    // Free: RANDOM pattern, AMOUNT, MUTATE, per-lane dice, lane locks, UNDO / REDO, HISTORY, FILLS, 8 bars.

    inline bool style (int s, bool unlocked)      { return unlocked || s < 0 || s >= numStyles || ! upgradeStyle[s]; }
    inline bool userPresets (bool unlocked)      { return unlocked || ! upgradeUserPresets; }
    inline bool randomSounds (bool unlocked)     { return unlocked || ! upgradeRandomSounds; }
    inline bool drumFinder (bool unlocked)       { return unlocked || ! upgradeDrumFinder; }
    inline int  folderLimit (bool unlocked)      { return drumFinder (unlocked) ? 1 << 20 : freeFolders; }
    inline bool diskScan (bool unlocked)         { return unlocked || ! upgradeDiskScan; }
    inline bool similar (bool unlocked)          { return unlocked || ! upgradeSimilar; }
    inline bool shuffleKit (bool unlocked)       { return unlocked || ! upgradeShuffleKit; }
    inline bool newLanes (bool unlocked)         { return unlocked || ! upgradeNewLanes; }
    inline bool kitDrag (bool unlocked)          { return unlocked || ! upgradeKitDrag; }
    inline bool midiIn (bool unlocked)           { return unlocked || ! upgradeMidiIn; }
    inline bool loopDrag (bool unlocked)         { return unlocked || ! upgradeLoopDrag; }
}

// The upgrade panel's list (keep in step with the flags above).
inline const char* const upgradeLines[] = {
    "DRUM FINDER: sorts your folders (Splice too) into kicks, snares, hats...",
    "Click through sounds while the beat plays, star favourites",
    "SIMILAR: the 20 closest sounds. SHUFFLE KIT: a matching new kit",
    "9 more styles, every factory preset, your own presets, RANDOM SOUNDS",
    "3 new lanes: RIM, SHAKER, TOM + KIT drag-out + MIDI IN",
};
inline constexpr int numUpgradeLines = 5;
inline const char* const freeLine = "Free forever: 7 styles, RANDOM + HISTORY, every 1.0 lane, your own samples";
} // namespace ad
