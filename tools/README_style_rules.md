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
- `fills.phrase_feature_rates`: how often each kind of change happens in the phrase-end bars compared with a normal body bar:
  `bar4_of_4` (last bar of 4-bar loops), `bar4_of_8`, `bar8_of_8`, and `control_body_bar`.
  `control_body_bar` is what the same measurement gives on an ordinary bar. It is the noise floor: real variation plus
  transcription noise. **The useful number is the gap between a phrase-end rate and the control rate.**
- `fills.templates[]`: concrete fill moves.
  - `applies_at`: `phrase_end_4` (bar 4 of a 4-bar pattern, and also bar 8), `bar4_of_8`, or `bar8_of_8`.
  - `action`: `add` (add hits on `steps` of `lane` with `vel`) or `remove` (clear those steps, e.g. drop the kick on beat 4).
  - `observed_rate`: how often it was seen in that bar. `body_bar_rate`: how often it was seen in a normal bar.
  - `prob` = observed - body (the excess caused by phrasing). **Use `prob` for the RANDOM roll.**
- `call_response`: for 2-bar loops, `bar2_identical_share` and the most common bar-2 vs bar-1 changes (`step` is 0-based).

## Suggested RANDOM algorithm
1. Pick a style. Pick swing uniformly in `swing.random_range_plugin_param`.
2. For each lane: keep it with probability `presence`. Choose a `motifs` pattern weighted by `share` (or fall back to `body.prob`),
   then flip each non-anchor step with a small probability toward `body.prob` (that is the VARIATION knob).
3. Velocities: start from `body.vel[step]`, multiply by `accent_by_16th_in_beat`, and add ghosts at `ghost.rate`.
4. Copy bar 1 to every bar. For 2-bar or longer patterns, apply 0-1 `call_response.changes` on bar 2 (and bar 6), each with its `rate`.
5. Fills: on bar 4 roll the `phrase_end_4` / `bar4_of_8` templates. On bar 8 roll the `bar8_of_8` templates, or `phrase_end_4` if a style has
   no 8-bar data. Apply at most 1-2 templates per bar and never two `add` templates on the same lane.
   Make bar 8 the bigger change: if bar 4 got a fill, give bar 8 one that is at least as big.
6. Optional: crash on bar 1 after an 8-bar fill. The `crash` body prob on step 0 shows how common that is.

## How far to trust it
- Transcription is done per 16th step by a gradient-boosted classifier on band-onset features. It was trained on labelled
  one-shots mixed into random patterns plus real kits with stems, and tested on 59 Production Hut UKG kits whose separate stems give exact labels.
- Main hits (louder than -9 dB): kick and clap/snare are found about 85% of the time, and about 87-89% of what the classifier calls a kick or clap is real.
  Hats, shakers and open hats together score F1 0.85, but telling a closed hat from a shaker is only about 60% right.
  Perc and rim are weak (F1 about 0.4). Ride and crash cannot be detected in full mixes; their numbers come from stems only.
- Ghost notes below -18 dB are mostly missed, so ghost rates are **lower bounds**. The UKG numbers that come from stems are the most reliable.
- Downbeat: loops are assumed to start on bar 1 (sample-pack convention), with a small latency correction.
