# style_rules.json - how to use it

Made from ~3,000 drum loops in Sam's sample library (third-party packs, Splice and 99Hertz packs). It holds **statistics only**:
no loop's pattern and no audio are stored. Scripts and working files are in `~/99hertz/midi-drafts/drum-loop-analysis/`.
The findings, written up for reading, are in `~/99hertz/research_notes/Drum sequencer features producers want/loop_pattern_stats.md`.

## Conventions
- 16 steps per bar. **Every step index in this file is 0-based**: 0 = beat 1, 4 = beat 2, 8 = beat 3, 12 = beat 4, 15 = the last 16th.
  (The .md write-up uses 1-16 the way musicians count.)
- Velocities are linear amplitude relative to the loudest hit of that lane in the loop (1.0 = loudest). This matches the engine's `velocity` gain.
- `lane_map` maps analysis lanes to `DrumLane` names. `ride` maps to `crash` because the engine has no ride lane. Load a ride sample there,
  or put it on an extra lane.

## Top level
| key | meaning |
|---|---|
| `grid` | step conventions |
| `lane_map` | analysis lane -> plugin lane |
| `detection_quality` | cross-validated accuracy of the audio transcription (see "How far to trust it") |
| `styles` | one entry per style: `tech_house`, `deep_minimal`, `house`, `garage_house`, `ukg_2step`, `ukg_4x4`, `speed_garage`, `hard_house`, `breaks_jungle` (and `afro` if there were enough loops) |

## Per style
- `bpm`: p10 / median / p90 of the source loops.
- `body.<lane>`: what happens in normal bars (all bars except the phrase-end bars 4 and 8).
  - `prob[16]`: chance of a hit on each step.
  - `vel[16]`: mean velocity when a hit is there (`null` = too few hits).
  - `presence`: share of loops that use the lane at all. Roll this first, then roll the steps.
  - `anchors`: steps with prob >= 0.85. Keep them fixed and only randomise the rest.
- `motifs.<lane>`: the most common whole-bar patterns for a lane, as `{steps, share}`. Kept only when they appear in 3+ loops from 2+ different packs,
  so they are shared genre conventions. Sample a motif by `share` and add per-step noise from `body.prob`. This sounds more musical
  than rolling 16 independent coins.
- `swing`: measured on the hat / shaker / perc / rim lanes (kick and clap are always straight).
  - `delay_steps`: how late the off-16ths land, as a fraction of a 16th (p10 to p90).
  - `mpc_percent`: the same number as MPC swing (50 = straight, 66.7 = triplet).
  - `plugin_swing_param`: converted for `DrumEngine::setSwing()`, which delays odd steps by `swing * 0.45` of a step and clamps at 0.65.
  - `random_range_plugin_param`: [p25, p75]. RANDOM should pick a swing value from this range.
  - `share_straight`: share of loops with no measurable swing.
- `velocity.accent_by_16th_in_beat.<lane>`: mean velocity for the 4 positions inside a beat (on-beat, "e", "and", "a").
- `velocity.ghost.<lane>`: `rate` = share of hits below 0.45 velocity, `per_bar` = ghosts per bar, `top_steps` = 1-based steps where ghosts sit.
- `notes`: tells you where a style borrowed data from a pooled style (`house_family` = tech + deep/minimal + house,
  `all_4x4` = every 4x4 style). Borrowed blocks also carry `from_style`.
- **Variation is always measured against bar 1**, the way a producer copies bar 1 and then edits later bars:
  `bar2` = bar 2 (the response bar), `control_bar3` = bar 3 (an ordinary repeat), `phrase_end_4` = the last bar of a 4-bar loop,
  `bar4_of_8` / `bar8_of_8` = bars 4 and 8 of an 8-bar loop. The control is the noise floor: natural variation plus transcription noise.
  **The fill effect = phrase-end rate minus control rate.**
- `fills.feature_rates.<feature>`: `{control_bar3, bar2, phrase_end_4, bar4_of_8, bar8_of_8, net:{...}}`. A value is `null` when fewer than 20 bars were measured.
  Features: `clapsnare_added_last_beat`, `clapsnare_on_15_or_16`, `clapsnare_roll`, `clapsnare_roll_long`, `snare_pickup_16`, `kick_removed_beat4`,
  `kick_removed_2nd_half`, `kick_added_last_beat`, `openhat_added`, `openhat_added_last_beat`, `hat_roll`, `perc_roll`, `gap_last_beat`, `any_change_last_beat`.
  The feature names count steps 1-16, as musicians do: "15_or_16" means 0-based steps 14 and 15.
- `fills.step_boost.<where>.<lane>`: `add[16]` and `remove[16]` hold the extra probability, net of control, that a step gains or loses a hit
  in that bar. `add_vel[16]` is the typical velocity of an added hit. This is the most general way to drive RANDOM fills:
  for each lane and step, roll `add[s]` (clamp at 0) and roll `remove[s]`.
- `fills.templates[]`: concrete moves, kept only when seen in 3+ bars from 2+ packs.
  - `applies_at`: `bar2`, `phrase_end_4`, `bar4_of_8` or `bar8_of_8`.
  - `action`: `add` (put hits on `steps` of `lane` with `vel`) or `remove` (clear those steps, e.g. drop the kick on beat 4).
  - `prob` = observed_rate - control_rate. **Use `prob` for the RANDOM roll.**
  - `fills.bar8_templates` (only on some styles) = bar-4-of-8 and bar-8-of-8 templates borrowed from the pooled style, used when the style has few 8-bar loops.
- `call_response.changes[]`: bar-2 moves (`steps` 0-based, `prob` net of control). `call_response.step_boost` is the bar-2 step_boost.

## Suggested RANDOM algorithm
1. Pick a style. Pick swing uniformly in `swing.random_range_plugin_param`.
2. For each lane: keep it with probability `presence`. Choose a `motifs` pattern weighted by `share` (or fall back to `body.prob`),
   then flip each non-anchor step with a small probability toward `body.prob` (that is the VARIATION knob).
3. Velocities: start from `body.vel[step]`, multiply by `accent_by_16th_in_beat`, and add ghosts at `ghost.rate`.
4. Copy bar 1 to every bar. For 2-bar or longer patterns, vary bar 2 (and bar 6) with `call_response` (`prob` each).
5. Fills: use `feature_rates.*.net` to decide which kind of fill a bar gets, then place it with `step_boost` or a template.
   On bar 4 use `phrase_end_4` (4-bar patterns) or `bar4_of_8`. On bar 8 use `bar8_of_8`, falling back to `phrase_end_4`.
   Apply at most 1-2 moves per bar and never two `add` moves on the same lane. Bar 8 should be the bigger change.
   Scale every probability by the VARIATION knob: 0 = no fills, 0.5 = the measured rates, 1 = about double.
6. Optional: crash on bar 1 after an 8-bar fill. The `crash` body prob on step 0 shows how common that is.

## How far to trust it
- Transcription is done per 16th step by a gradient-boosted classifier on band-onset features. It was trained on labelled
  one-shots mixed into random patterns plus real kits with stems, and tested on 59 Production Hut UKG kits whose separate stems give exact labels.
- Main hits (louder than -9 dB), checked against stems: kick precision 0.92 and recall 0.81. Most misses are second hits of double kicks, smeared by the first kick's tail.
  Clap/snare: precision 0.80, recall 0.89. A hand check of 20 loops had the kick right in 19 and the backbeat right in about 15.
  Hats, shakers and open hats together score F1 0.85, but telling a closed hat from a shaker is only about 60% right.
  Perc and rim are weak (F1 about 0.4). Ride and crash cannot be detected in full mixes; their numbers come from stems only.
- Ghost notes below -18 dB are mostly missed, so ghost rates are **lower bounds**. The UKG numbers that come from stems are the most reliable.
- Downbeat: loops are assumed to start on bar 1 (sample-pack convention), with a small latency correction.
- **Swing range**: garage and speed garage medians are 0.29-0.33 of a 16th (MPC 64-67%), and the top quarter reach 0.35-0.42.
  `DrumEngine` caps the delay at 0.65 x 0.45 = 0.29 of a 16th, so the heaviest garage swing cannot be reproduced. Consider raising the
  cap to about 0.9 (0.40 of a 16th).
- Tech house: most of its loops were top/perc loops, so its kick/clap/snare body comes from `house_family`. Its fill rates come from
  49 of its own 4-bar loops.
