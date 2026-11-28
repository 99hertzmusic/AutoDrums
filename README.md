# AutoDrums 2.0

AutoDrums is a host-synced drum generator + sampler (AU instrument, VST3, standalone) built with JUCE 8, in the 99Hertz family look (accent: signal green `#5CE65C`, no other 99Hertz plugin uses it).

- **Styles** (`Source/Styles.cpp`): House, Speed Garage, UK Garage 2-Step, Tech House, Deep / Minimal, Breaks, Jungle Rollers, Jungle Choppy Break, Jungle Steppers, Hard House, Afro House, Disco / R&B, Jungle Rollers Classic (the winning video's exact bar), UK Garage 4x4. Each style is a per-step weight map per lane (the Mutable Instruments Grids idea) plus a fill map. DENSITY is the threshold, AMOUNT the seeded chaos, VARIATION how often a bar re-rolls. FILLS can be off, every 4, every 8 or auto (bar 4 small, bar 8 big, crash on the next bar 1). Swing is per lane: hats, shaker, rim and perc swing; kick, clap and snare stay straight.
- **RANDOM** (locked lanes and sounds are kept), **MUTATE** (small edits, never the anchors), a per-lane **dice**, **UNDO / REDO**, **HISTORY** (the last 20) and **KEEP** (saved for every session in `favourite_patterns.xml`).
- **PRESETS**: 36 factory starting points. Each sets a style, density / amount / variation, a seed and optionally a kit: the factory house kit, or the built-in jungle kit made of Sam's own Video Game Jungle Drum Kit one-shots. Some also run a DRUM FINDER kit search. Your own presets go to `Documents/99Hertz/AutoDrums/Presets`.
- **Lanes**: kick, clap, snare, closed hat, open hat, **rim, shaker, tom (new in 2.0)**, perc, crash and 4 extras. Drop a WAV / AIFF on any lane.
- **DRUM FINDER** (`Source/Finder/`):
  - Folders: add your own. The Splice folder is found from Splice's own `settings.json` (`splice_folder`, default `~/Splice/sounds`). SCAN MY DISK covers your home folder and skips Library, Applications, bundles and hidden folders.
  - Indexing: a background indexer on worker threads. It is incremental (path + size + date), cancellable and never runs on the audio thread. The cache is `~/Library/Application Support/99Hertz/AutoDrums/index.bin` (`%APPDATA%\99Hertz\AutoDrums` on Windows).
  - Sorting: every sound becomes kick / snare / clap / closed hat / open hat / rim / perc / tom / crash-ride / shaker / FX / other / loops. File and folder names come first. A 21-feature nearest-centroid classifier (`Centroids.h`, learned offline by `AutoDrumsTest train`) then confirms the name or fills the gap.
  - Browsing: click or arrow through the sounds. With LIVE on, each one swaps into the lane in time with the beat. Star favourites (F), see RECENT.
  - **SIMILAR** (S): the 20 nearest sounds by weighted feature distance, same category first.
  - **SHUFFLE KIT**: a kick, snare, clap and hats that match in character and pack. **RANDOM SOUNDS** picks new sounds for every unlocked lane.
- **Drag into your DAW**:
  - MIDI: one named track, GM notes per lane, swing included.
  - AUDIO: a seamless loop at the output level, never over -1 dBFS.
  - STEMS, and KIT (the one-shots plus the loop).
- **FULL VIEW**: the pattern full size, for videos.

## Free / upgrade

The whole split lives in `Source/Features.h` (`ad::gate`).

- **Free:** everything AutoDrums 1.0 did, in the new look:
  - your own samples on every 1.0 lane
  - 6 styles: House, Speed Garage, UK Garage 2-Step, Tech House, Jungle Rollers, Jungle Rollers Classic
  - RANDOM, MUTATE, the dice, UNDO, HISTORY, KEEP and FILLS
  - 10 factory presets (the first 2 of each free style)
  - MIDI / AUDIO / STEMS drag-out
- **Upgrade** (a licence key or the 7-day trial):
  - DRUM FINDER: folders, disk scan, browsing, SIMILAR, SHUFFLE KIT, RANDOM SOUNDS
  - the other 8 styles, every factory preset, your own presets
  - RIM / SHAKER / TOM and KIT drag-out

When locked, DRUM FINDER still shows, with a try-7-days card.

**Before launch, add licence id `autodrums` to the server's `LICENCE_PRODUCTS` allowlist (and to `PRO_PLUGINS` / `plugin_licence_map`).** Until then, trials and activations will be refused.

AU type `aumu`, subtype `Adrg`, manufacturer `ADrm` and bundle id `com.99hertz.autodrums` are unchanged from 1.0, so 1.0 sessions open with their pattern, samples and lanes as saved. The new lanes start empty.

## Learned style rules

`tools/style_rules.json` (aggregate statistics of 3,143 transcribed loops from Sam's library, no patterns, see `tools/README_style_rules.md`) is built into the plugin. It drives House, Speed Garage, UK Garage 2-Step, UK Garage 4x4, Tech House, Deep / Minimal, Hard House, Breaks and (kick, swing and fills only) Jungle Rollers / Choppy Break:

- kick / clap / snare: per-step probabilities and velocities, with lane presence and one lane owning the 2 + 4 backbeat. Hats / shaker / perc / rim keep the built-in maps, because closed hat vs shaker transcription is only ~60 % right.
- bar 2 answers and the bar 4 / 8 fill moves (clap / snare on 15-16, drop-outs, late-kick drops, pickup kicks, rolls) at their measured net rates x VARIATION, plus the per-step boosts.
- per-style swing medians. The swing cap rose from 0.65 to 0.9 so UK Garage 4x4 / Speed Garage reach MPC 64-67 %; 1.x values are unchanged.

Afro, Jungle Steppers, Disco and Jungle Rollers Classic stay built-in. A copy in `~/Library/Application Support/99Hertz/AutoDrums/` overrides it. Both formats load:

- The analysis format: `body.<lane>.prob[16]` becomes the weights (anchors 255), `swing.mpc_percent` the swing, and `fills.templates` the fill maps. `breaks_jungle` feeds Breaks + Jungle Rollers + Choppy Break.
- A simple format: `{ "styles": { "<style name>": { "swing_pct": 58, "lanes": { "kick": { "body": [16], "fill": [16] } } } } }`

## Building

```sh
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release
cmake --build build-release --config Release --target AutoDrums_VST3 AutoDrums_AU
```

The tests cover:

- classifier accuracy per category on Sam's kits and the Splice folder
- SIMILAR ranking
- a 50,000-file indexer stress test
- the engine and styles
- RANDOM, history and presets
- gates and saved state
- MIDI / audio export and the licence
- UI snapshots, the demo and the video

```sh
cmake -S . -B build-2.0 -DCMAKE_BUILD_TYPE=Release -DAUTODRUMS_BUILD_TEST=ON
cmake --build build-2.0 --target AutoDrumsTest
build-2.0/AutoDrumsTest_artefacts/Release/AutoDrumsTest out/              # all tests
build-2.0/AutoDrumsTest_artefacts/Release/AutoDrumsTest out/ train        # re-learn Centroids.h, then rebuild
build-2.0/AutoDrumsTest_artefacts/Release/AutoDrumsTest out/ ui demo video
```

To make the release (a signed + notarised pkg), run `~/tools/99hertz-toolkit/release-mac.sh AutoDrums com.99hertz.autodrums 2.0.0 build-release/AutoDrums_artefacts/Release dist/AutoDrums-2.0.0-macos.pkg`. Every local install must be Developer ID signed.

Copyright (c) 2026 99 Hertz Limited. AGPLv3 (see LICENSE). JUCE 8 (AGPLv3), TweetNaCl (public domain), Barlow Condensed + Share Tech Mono (SIL OFL 1.1, texts in `Resources/Fonts`).
