# Cricket 07 Enhanced Gameplay

**Version 2.4.20** · A 32-bit Windows ASI plugin for EA Sports Cricket 07.

Enhanced Gameplay adds configurable batting outcomes, bowling physics and accuracy fixes, CPU tactics, improved team selection, CPU-vs-CPU matches, limited-overs free hits, and Night Tests. It combines the features of the former Bowling Marker, Bowling Plan, CPU vs CPU, Free Hit, Lineup, Sliders, and Stroke Variation ASIs.

- [Installation and editor](#installation)
- [Features](#features)
- [INI reference and formulas](#ini-reference)
- [Build from source](#build-from-source)
- [Troubleshooting and logs](#troubleshooting-and-logs)
- [Source guide for contributors and AI coding assistants](AGENTS.md)

## Installation

1. Install a **32-bit ASI loader that calls `InitializeASI`**, such as [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader). An existing working loader is sufficient.
2. Close Cricket 07. Back up any existing Enhanced Gameplay ASI and INIs.
3. Extract the latest release into the game directory. Put `Cricket07EnhancedGameplay.asi`, the eight INIs and `EnhancedGameplayEditor.exe` beside `Cricket07.exe`. Keep `misc/textures/ballpink.fsh` in that subfolder. Preserve a backup if you already use a different pink-ball texture.
4. Start the game and check `EnhancedGameplay.log` for `2.4.20 initializing` and `READY. All requested modules applied.`

The seven standalone files to remove are `Cricket07BowlingMarker.asi`, `Cricket07BowlingPlan.asi`, `Cricket07CpuVsCpu.asi`, `Cricket07FreeHit.asi`, `Cricket07Lineup.asi`, `Cricket07Sliders.asi` and `Cricket07StrokeVariation.asi`. Enhanced Gameplay changes the loaded game in memory. The game executable, databases and native XML files on disk stay intact.

The reference `Cricket07.exe` is PE32/x86 and loads at `0x00400000`. Its SHA-256 is `d776dba0cc506b968f7d228e036cf42aeb4abe45a8d1ad0d7226cdebf91553a2`. A different SHA-256 produces a warning. The loaded layout, on-disk routine fingerprints and each module's live hook-site checks determine compatibility. An overlapping ASI can prevent a module from applying.

## Features

### Batting and contact

- **Five-zone shot tuning for human and CPU batters.** Configure yaw, pitch and base power by shot and timing zone. The files cover 68 shot sections, including ordinary and advance shots, Normal and SixHit routes, pace and spin edges, and bat-pad. The game still resolves the eligible stroke, loft mode, and any edge or bat-pad before the plugin chooses the configured row. Reverse sweep uses the SixHit route. The original mirroring for batter hand and bowling end is applied.
- **Varied shot outcomes within each zone.** Ideal pitch and timing-based power move through three anchors. Ideal yaw draws within the early or late half. Mistimed yaw uses its own draw, while mistimed pitch and the timing component of power share a draw or follow timing, depending on the setting.
- **Contact and delivery speed feed shot power.** Ideal uses the impact position along the native bat segment. Mistimed shots use a separate random contact score by default and can use measured contact instead. Edges and bat-pads use zero contact weight. Release speed above or below 32 m/s can add or subtract power. The flat human sweet-spot boost and the native Hard-difficulty mistime penalty are neutralized. The plugin supplies separate Ideal, mistimed, lofted, full-toss and Slogger adjustments, plus global and shot-family launch-speed offsets. It applies the offsets to outgoing velocity while preserving the point of contact.
- **Advance timing and feedback.** Human advances take ball position at input, including before release, with a shifted window. The timing HUD follows that window, preserves the full timing labels, and shows a miss once the ball has passed the playable window. A late-miss swing can animate with contact suppressed. The game can still promote eligible shots through Spin Expert. The Ideal sound gate follows the final timing class used by the plugin. Fixed-mode CPU advances use the native countdown or position class and remap progress to the class actually awarded.
- **Optional release-speed timing for both sides.** The full and Ideal windows scale with the selected delivery speed, and the centre shifts with speed and footwork. Human preselection uses the scaled class and reclassifies the chosen stroke using its actual footwork. The CPU keeps the native timing class it drew and aims at a random point in that class. If the selected stroke changes footwork, the CPU can hold it until the new target arrives. Row interpolation stays within the awarded class when a frame crosses its boundary.
- **Centred timing HUD before and after a shot.** The preview uses the active timing table's full width, including when `BatWindowSize` is changed. After a tracked shot, the HUD uses that shot's saved bounds for the band and marker.
- **Two formerly CPU-only stroke candidates for human players.** The front-foot leg glance (`S` + Right with default controls) can select `LEG_GLANCE_CPU_01` against pace through `[LEG_GLANCE]`. The front-foot on-drive (`S` + Down + Right) can select `ON_DRIVE_PUNCHED_01` against pace or spin through `[ON_DRIVE_PUNCHED]` when native geometry and scoring choose it. `[ON_DRIVE]` applies to the ordinary Shot17a and Shot17b. The selector ranks the extra candidates with the existing shots.
- **Sweep and collision fixes.** Keep sweep, paddle sweep or slog sweep when the native selector would substitute a hook. Independent switches prevent repeated striker body contact after the first collision and prevent the special post-edge overlap path from rewriting outgoing velocity. The first collision and ordinary incoming contact remain available.
- **Shared delivery-length classifier.** Tune the Short, Good, Full and Very Full categories used by human and CPU shot selection. Two additional sliders adjust maximum batter position and ball trajectory correction in the loaded difficulty records.

### Bowling and ball physics

- **Configurable CPU marker lead.** Adjust when the existing delivery marker first becomes visible during the CPU run-up, from zero to two seconds before release. The hook uses the live countdown and the native marker's availability, including after a delay or pause.
- **Editable CPU bowling targets.** Set all 64 delivery rectangles by native lookup record and target slot. Units can be native coordinates or distance from the striker's stumps. The native target sampler, handedness and end transforms, delivery clamps and accuracy scatter still apply.
- **Configurable wide lines and off-side movement allowance.** Set separate off- and leg-side limits for limited overs and Tests, for human and CPU bowling. A lateral off-side wide can be forgiven when a striker moves toward the off side and brings the ball within the adjusted reach line. High-ball rules still use the native judgment.
- **Bowling accuracy scatter fix.** Human and CPU deliveries draw the offset radius from one-quarter to the full marker size. This uses the marker's existing accuracy and fatigue calculation directly. The release log captures the marker size and the sampled displacement with either setting.
- **Work Horse stamina recovery.** Work Horse bowlers recover up to 30, including the +2 recovery between overs. Other bowlers retain the cap of 25. Stamina depletion, speed and fatigue use the original rules.
- **Special-delivery meter arithmetic.** Apply gains and penalties to the decoded 0–100 meter value, clamp, then encode once. This fixes arithmetic on the packed value for both gains and penalties.
- **CPU delivery selection weights.** Correct weighted selection for ordinary and charged deliveries. Sampling at the midpoint of each 16-bit RNG step avoids zero-weight and cumulative-boundary anomalies without an extra draw.
- **CPU over/round-the-wicket policy.** In regular matches, CPU bowlers go over the wicket to a same-handed striker. Six style-specific chances apply against the opposite hand. The decision is made before animation and target preparation, and kept for the over unless bowler or striker hand changes. Manual bowling and Practice Mode keep their own controls.
- **CPU swing template and optional swing landing shift.** Medium, fast-medium and fast CPU bowlers can be forced to use T0 for inswing and outswing. Inswing, outswing and zooter deliveries can also land farther in the late-swing direction. This uses the unshifted flight to measure the lateral change, then solves the shifted delivery while leaving the pre-release marker alone.
- **Pitch, field and ball-flight tuning.** Adjust pitch friction and bounce, outfield friction and bounce, pace speed bounds, pace swing, cutter revolutions, pace bouncer bounce, flighted spin speeds, and spin revolutions. Physics sliders adjust the values loaded by the game.

### CPU bowling and field rotations

The two rotation switches are independent. Both support **5, 10, 20, 40, 45 and 50 overs**. Other match lengths, including Tests, use the game's own rotation and field policy.

**Bowling plans.** B1–B6 are slots in the team's bowling order. The plan covers CPU bowling and simulation through the opening and end-of-over selectors. Middle overs obey the quotas and prevent a bowler taking consecutive team overs. The long formats use same-end two-turn spells in their randomized phase where possible. On a resumed innings, the plugin reconstructs a compatible plan from completed overs and the last bowler. If the pool or history makes that impossible, the native chooser takes over.

| Format | Opening sequence | Middle overs | Death sequence |
|---|---|---|---|
| 5 | B1 B3 B5 B4 B2 | One over each | — |
| 10 | B1 B2 B3 | Overs 4–8. B3 and B6 bowl once each. B4 and B5 get one or two each, totaling three between them. | B2 B1 |
| 20 | B1 B2 B1 B2 B3 B4 | Overs 7–16. B3–B5 each get 2–3, B6 gets 1–2, totaling ten. | B2 B1 B2 B1 |
| 40 | B1 B2 B1 B2 B1 B2 B3 B4 | Overs 9–16 are B3 B4 B5 B3 B5 B4 B5 B4. Overs 17–32 are drawn to reach total quotas 8/8/8/8/5/3. | B3 B1 B3 B2 B1 B2 B1 B2 |
| 45 | B1 B2 B1 B2 B1 B2 B1 B3 B4 | Overs 10–18 are B3 B4 B5 B3 B5 B3 B4 B5 B4. Overs 19–36 are drawn to reach total quotas 9/9/9/9/5/4. | B3 B1 B3 B2 B1 B2 B1 B2 B1 |
| 50 | B1 B2 B1 B2 B1 B2 B1 B2 B3 B4 | Overs 11–20 are B3 B4 B5 B3 B5 B3 B5 B4 B5 B4. Overs 21–40 are drawn to reach total quotas 10/10/10/10/6/4. | B3 B1 B3 B2 B1 B2 B1 B2 B1 B2 |

**Automatic field families and powerplays.** The plugin keeps the native Fast, Medium or Slow ODI field bank and applies these Open, Normal and Defend phases.

| Format | Open powerplay | Normal | Defend |
|---|---|---|---|
| 5 | Over 1 | — | 2–5 |
| 10 | 1–3 | 4–6 while the striker has ≤20 runs | 4–6 if the striker has ≥21 runs, then 7–10 |
| 20 | 1–6 | 7–12 while the striker has ≤30 runs | 7–12 if the striker has ≥31 runs, then 13–20 |
| 40 | 1–8 | 9–32 | 33–40 |
| 45 | 1–9 | 10–36 | 37–45 |
| 50 | 1–10 | 11–40 | 41–50 |

- **Reactive presets.** Each automatic-field innings starts at variant 2. Every newly credited batting four, six or wicket has a 50% chance to change it. On success each of the other nine variants is equally likely, giving any particular alternative a probability of `0.5 / 9` per event. Running fours, strike changes, ordinary runs and family changes by themselves leave the variant alone. Resumed innings use existing counters as their baseline.
- **Outside-circle enforcement.** The 40/45/50-over phases allow at most 2, 4 and 5 fielders outside respectively. During the four-outside phase, editor moves, completed layouts and presets are checked and the warning states the correct limit. Automatic field placement enforces all three caps by pulling the nearest excess outside fielders inside. The distance is measured to the segment joining the pitch ends. A fielder is outside when `x² + (z − clamp(z, −10.06, 10.06))² > 27.432²`. Moved fielders keep their radial direction and land at 26.5 m from that segment.

### Teams, match rules and presentation

- **Automatic XI selection.** Uses the loaded squad and pitch to balance specialist bowlers, allrounders and batting. Limited-overs allrounders are chosen first by Accuracy. Applicable Tests reserve a batting flex spot by Skill before choosing bowlers. Opening bowlers lead the bowling order, with missing roles filled from the remaining eligible pools. Any-role fallbacks complete short pools. Native captain selection and bowling-order completion still run.
- **Keeper and batting order.** Selects the available keeper with the highest batting Skill in the first eligible group, considering keeper roles, primary fielding role, secondary fielding role, the legacy keeper rating and then the remaining squad. The keeper competes with other openers by Skill and has no fixed batting slot or automatic 80-Skill opening promotion. Batting places draw from multiple roles. The chosen openers lead, followed by the rest in Skill order. Tests then swap No. 3 and No. 4. Bench players are ordered by Skill, and the native format-specific exclusions by player ID are removed.
- **Edit both XIs.** Before the match, edit Home and choose **Done** to open Away. **Back** from Away returns to Home. When either side is CPU-controlled, keyboard and controller input can edit both lineups while preserving team control assignments for the match.
- **CPU vs CPU in Play Now and tournament fixtures.** Leave every keyboard/gamepad assignment in the centre and choose **Continue**. In tournaments, keep your tournament team designated Human so you can choose to play the fixture, then leave the match's controls unassigned. **Pause → Control Reassign → Done** also accepts all-neutral assignments. When both teams have no controllers, regular over summaries and the shared Test session-break summaries auto-continue. Innings and match-result screens follow their normal routes. The feature targets normal match paths outside Practice nets and the separate historical Ashes challenge.
- **Free hits in all positive-over formats.** The existing no-ball free-hit rule works in domestic, international, exhibition and custom limited-overs matches. Human and CPU deliveries use the native pending state, subsequent no-ball and wide handling, dismissal restrictions and penalties. Tests and unlimited overs are excluded.
- **Night Tests.** In Play Now, choose **Time → Night** at a ground with a supported night variant. New unlimited-overs tour and tournament fixtures at eligible grounds have a 25% chance of Night on fixture initialization. The selected weather and timing are reapplied on save load. Night Tests use floodlights, a pink ball, and these in-game timings: **15:00–17:00**, tea until **17:20**, **17:20–19:20**, dinner until **20:00**, and **20:00–22:00**. Day Tests retain the day schedule. The pink-ball texture must load from `misc/textures/ballpink.fsh`.

### Configuration editor

Run `EnhancedGameplayEditor.exe` in the game directory. The editor opens on **Sliders** with 40 numeric controls and tracks. **Settings** contains 26 options, including the **Use Contact Parameter For Poor Input Power** checkbox. Hover over the ⓘ icon beside an option to read its INI comment. Edited values are marked and the top bar shows the number of pending changes.

The editor reads `GameplaySettings.ini` and `GameplaySliders.ini` beside itself and creates a missing file from its embedded template. If an existing file is malformed, has a missing required option, or contains an invalid value, the editor reports the problem and exits. **Save** writes both files even if only one tab changed, preserving comments and untouched entries. Closing with unsaved changes prompts you to save, discard or cancel. Edit `BowlingTargets.ini` and the five timing-zone INIs in a text editor. Restart Cricket 07 after saving changes.

To uninstall, close the game and remove the ASI. The INIs, editor and logs can also be removed. Restore the earlier texture if you replaced it.

## INI reference

Copy the eight files together. The release uses the supplied play profile. Tables distinguish its values from fallbacks in the plugin. When a numeric formula uses `x`, it refers to the value of that row's slider.

### GameplaySettings.ini

The switches accept `0` or `1`. A malformed central switch stops initialization. The bowling fixes and swing-landing switch use their own enabled fallbacks. Use the exact spelling `EnableDynamicFieldingRoatitions`.

| Section | Setting | Release / fallback | Effect |
|---|---|---|---|
| Gameplay | `EnableDynamicBowlingRotations` | 1 / 1 | Applies the CPU bowling schedule to the six supported formats. |
| Gameplay | `EnableDynamicFieldingRoatitions` | 1 / 1 | Applies format powerplays, automatic field families and variants, and circle enforcement. |
| Gameplay | `EnableCPUvsCPU` | 1 / 1 | Permits all-neutral controllers and auto-continues the shared over summary when both sides are CPU-controlled. |
| Gameplay | `EnableFreeHit` | 1 / 1 | Uses the native free-hit rule whenever the signed match over limit is greater than zero. |
| Gameplay | `EnableLineupsFix` | 1 / 1 | Installs automatic selection and batting-order rules. |
| Gameplay | `EnableBothTeamLineups` | 1 / 1 | Opens both manual XI editors with independent controller routing. |
| Gameplay | `EnableSpeedScaledTiming` | 1 / 0 | Scales the timing zones with the selected release speed and schedules the CPU swing within the native target class. |
| Gameplay | `UseTimingForPoorInputPower` | 0 / 0 | Uses a common random draw at 0 or timing progress at 1 for mistimed pitch and the power input. Yaw uses its own draw. |
| Gameplay | `UseContactParameterForPoorInputPower` | 0 / 0 | Uses a separate uniform contact score at 0 or the measured contact score at 1 for mistimed power. Ideal uses measured contact in both modes. |
| Gameplay | `DisableSweepToHookSubstitution` | 1 / 1 | Keeps the chosen sweep when the selector would change it to a hook. |
| Gameplay | `EnableSwingLandingShift` | 1 / 1 | Shifts eligible landing targets laterally. Compare swing-on and swing-off copies of the original flight at matched native steps of up to 20 ms before the pitch bounce. Use the largest absolute lateral separation as the shift magnitude, in the direction of late swing. Re-solve velocity at the same speed. If the sample or solve fails, retain the original delivery. |
| Gameplay | `DisableSecondaryBatterBodyCollision` | 1 / 0 | Skips the striker capsule scan after the first recorded contact. |
| Gameplay | `DisablePostEdgeVelocityRewrite` | 1 / 0 | Clears the special overlap flag that can trigger a second velocity rewrite. Useful independently when secondary contact is allowed. |
| Gameplay | `EnableNightTestMatches` | 1 / 0 | Enables Night in eligible Play Now Tests and draws Night with probability 1/4 for eligible new scheduled fixtures. Requires the pink-ball texture. |
| Fixes | `FixBowlingAccuracyScatter` | 1 / 1 | Samples radius `r = R × (0.25 + 0.75u)` with uniform `u ∈ [0, 1]` and `R = marker_size`. The game supplies the random angle. At 0, the game uses its packed-accuracy radius scaling and half-radius lower bound. |
| Fixes | `FixWorkhorseStamina` | 1 / 1 | Work Horse recovery is `min(30, old + gain)`, with `gain = 2` between overs. |
| Fixes | `FixBowlingMeterArithmetic` | 1 / 1 | Stores `encode(clamp(decode(packed) ± amount, 0, 100))` using native meter tables. |
| Fixes | `FixCpuDeliverySelection` | 1 / 1 | Uses `u = (k + 0.5) / 65536` for the native 16-bit draw `k`, then applies the native normalized cumulative weights. |
| Fixes | `ForceCpuSwingT0` | 1 / 1 | Forces target slot T0 for eligible CPU pace inswing and outswing before the native target draw. |
| WideLimits | `LimitedOversOffside` | 0.90 / 0.75 | Off-side line in metres for limited overs. |
| WideLimits | `LimitedOversLegside` | 0.30 / 0.25 | Leg-side line in metres for limited overs. |
| WideLimits | `TestOffside` | 1.10 / 1.10 | Off-side line in metres for unlimited overs. |
| WideLimits | `TestLegside` | 0.80 / 0.80 | Leg-side line in metres for unlimited overs. |

Wide limits must be finite and nonnegative. Lines are measured from the middle-stump centreline using the striker's handedness and batting end. After the native lateral-wide checks, the extra off-side movement exception applies if `strikerOff > 0` and `offLimit < ballOff < offLimit + strikerOff + 0.22`, with distances in metres and positive values toward the striker's off side.

The shared length classifier reads the following entries from `[Gameplay]`. Require `0 ≤ Full < Good < Short ≤ 10.06`. Missing values use the table and an invalid combination restores all three defaults. Convert each distance `d` to a boundary `10.06 − d`. Let `a` be the absolute target Z used by the game's classifier.

| Key | Release and fallback, m | Band at release values |
|---|---:|---|
| `CpuBallLengthShort` | 7.5 | Short if `a ≤ 2.56` |
| `CpuBallLengthGood` | 5.5 | Good if `2.56 < a ≤ 4.56` |
| `CpuBallLengthFull` | 1.0 | Full if `4.56 < a ≤ 9.06`, otherwise Very Full above 9.06 |

### GameplaySliders.ini

All 40 sliders accept finite numbers in `[0, 100]`, including decimals. All 22 `[Physics]` keys are required. Missing optional `[Batting]` and `[BowlingSides]` values use their fallbacks. An unknown key, duplicate key or out-of-range number in these sections causes slider loading to fail. The retired `ContactPowerBoost` entry in `[Batting]` is ignored for older configurations.

#### Batting

| Key | Release / fallback | Formula and application |
|---|---|---|
| `BallMarkerDisplayTime` | 50 / 50 | Marker lead `20x` ms. 0, 50 and 100 give 0, 1,000 and 2,000 ms. |
| `ShotTimingDifficulty` | 50 / 50 | Scale the ordinary Ideal window by `0.5 + 0.01x`. Higher values widen Ideal. |
| `AdvanceShotTimingDifficulty` | 50 / 50 | Scale the advance Ideal window by `0.5 + 0.01x`. |
| `IdealInputPowerBoost` | 50 / 50 | Ideal outgoing speed multiplier `0.75 + 0.005x`. |
| `PoorInputPowerPenalty` | 50 / 50 | Outgoing speed multiplier `1.25 − 0.005x` in the other four contact zones. |
| `LoftedShotPowerBoost` | 50 / 50 | Lofted mode outgoing speed multiplier `0.75 + 0.005x`. |
| `FullTossPowerBoost` | 55 / 55 | If the live ball has bounced zero times at contact, multiply speed by `0.75 + 0.005x`. |
| `SloggerPowerBoost` | 55 / 55 | Multiply shot power by `0.75 + 0.005x` when the native Slogger branch applies. |
| `InputPowerContactInfluence` | 30 / 45 | Contact weight `w = x / 100`. See the power equation below. |
| `InputPowerBallSpeedInfluence` | 25 / 50 | Add `(x / 500) × (actual release speed − 32)` to base power. At 25, releases of 24 and 40 m/s contribute −0.4 and +0.4 m/s respectively. |
| `MaxPositionAdjustment` | 50 / 50 | `MaxPosAdjust = max(0, MaxPosAdjust + 0.004x − 0.2)` in the loaded difficulty records. |
| `MaxTrajectoryAdjustment` | 50 / 50 | `MaxTrajAdjust = max(0, MaxTrajAdjust + 0.005x − 0.25)` in the loaded difficulty records. |

Configured timing width multipliers operate with the game's Skill and shot adjustments. The adjusted Ideal window is capped at 99.9% of the full window where the slider changes the builder argument.

#### Physics

All entries below ship at 50, which gives a zero offset or a multiplier of 1.

| Key | Formula and application |
|---|---|
| `PitchFriction` | Add `0.05x − 2.5` to each delivery's pitch Friction. |
| `PitchBounce` | Add `0.005x − 0.25` to each delivery's pitch Hardness. |
| `FieldFriction` | Add `0.0005x − 0.025` to field VelocityReduce. |
| `FieldBounce` | Add `0.005x − 0.25` to field Hardness. |
| `PaceBowlingSpeedMin`, `PaceBowlingSpeedMax` | Multiply each respective pace release-speed bound by `0.5 + 0.01x`. |
| `PaceBowlingSwing` | Multiply both SideSpin bounds by `0.5 + 0.01x` for pace inswing, outswing and reverse swing. |
| `PaceBowlingRevolutions` | Multiply both SideSpin bounds by `0.5 + 0.01x` for pace leg-cutters and off-cutters. |
| `PaceBowlingBouncerLength` | Add `0.005x − 0.25` to pace bouncer Hardness on top of the pitch bounce adjustment. |
| `SpinBowlingFlight` | Multiply both speed bounds by `1.5 − 0.01x` for `OFFSPIN_FULLFLIGHT` and `LEGSPIN_FULLFLIGHT`. |
| `SpinBowlingRevolutions` | Multiply both SideSpin bounds by `0.5 + 0.01x` for spin delivery IDs 1–11 except zooter (10). |
| `ShotForce` | Add `0.25x − 12.5` m/s to every outgoing shot. |
| `DriveShotForce`, `LoftedDriveShotForce` | Add `0.25x − 12.5` m/s for the corresponding drive group. |
| `CutShotForce`, `LoftedCutShotForce` | Add `0.25x − 12.5` m/s for the corresponding cut group. |
| `GlanceShotForce`, `LoftedGlanceShotForce` | Add `0.25x − 12.5` m/s for the corresponding glance group. |
| `HookPullShotForce`, `LoftedHookPullShotForce` | Add `0.25x − 12.5` m/s for the corresponding hook and pull group. |
| `SweepShotForce`, `LoftedSweepShotForce` | Add `0.25x − 12.5` m/s for the corresponding sweep group. |

The SideSpin changes are rounded and clamped to signed 16-bit values. The mode-specific group is selected from [the shot mapping](src/Sliders/groups.h). A moving shot's launch speed is `max(0, v × timingFactor × loftFactor × fullTossFactor + globalOffset + groupOffset)`. Here `v` is the game's generated speed, including any Slogger adjustment. Unused factors are 1 and an unmatched group has offset zero. The hook scales the velocity vector by the ratio of new to original speed. A stationary ball stays stationary.

#### BowlingSides

Against the opposite hand, `P(round the wicket) = x / 100`. Each new decision rolls only for a chance strictly between 0 and 100. The six defaults equal the release values.

| Key | Value | Opposite-handed striker |
|---|---:|---|
| `RightArmPaceRoundWicketChance` | 50 | Left |
| `LeftArmPaceRoundWicketChance` | 50 | Right |
| `OffSpinRoundWicketChance` | 100 | Left |
| `SlowLeftArmRoundWicketChance` | 100 | Right |
| `LegSpinRoundWicketChance` | 0 | Left |
| `LeftArmChinamanRoundWicketChance` | 0 | Right |

### BowlingTargets.ini

| Section or key | Meaning |
|---|---|
| `[BowlingTargets]` → `Enabled` | `1` applies the rectangles, `0` keeps the native table. Missing file keeps the native table. |
| `[BowlingTargets]` → `ZCoordinates` | `DistanceFromWickets` (release setting) converts each Z independently with `native Z = float32(10.06 − entered Z)`. Positive entered distances are in front of the striker's stumps. `Native` writes the supplied native Z values directly and is the fallback mode. |
| `[Record_XXXX_Tn]` | `XXXX` is the native hex record key, `n` is slot 0–3. See the comments in the supplied file for pace/spin, batter hand, bowling side, and unused placeholders. |
| `X1`, `X2` | Native lateral endpoints in metres, keeping each native sign convention. |
| `Z1`, `Z2` | Length endpoints in the selected Z mode. |

The native sampling model takes a point along each span, `X = X1 + u(X2 − X1)`, `Z = Z1 + v(Z2 − Z1)`, before the game's transforms and delivery adjustments. Reversed endpoint order is valid. Coordinates and spans must be finite. If any endpoint is missing or invalid, the entire rectangle uses its executable values.

### VeryEarly.ini, Early.ini, Ideal.ini, Late.ini and VeryLate.ini

The five files must have the same valid shot sections in the same order as `VeryEarly.ini`, with every key present once per shot. Keys are case-insensitive and take `Key=Value` or `Key:Value`. Use decimal points. Yaw and pitch are degrees, power is in m/s, pitch must lie within `[−90, 90]`, and power must be finite and nonnegative. Unknown sections or invalid data prevent the stroke module from loading. The exact resource and Normal/SixHit routing is in [routes.c](src/StrokeVariation/routes.c). A contact with no applicable row or invalid timing data uses the native row.

| File | Keys |
|---|---|
| `VeryEarly.ini`, `Early.ini`, `Late.ini`, `VeryLate.ini` | `MinYaw`, `MaxYaw`, `MinPitch`, `MaxPitch`, `MinPower`, `MaxPower` |
| `Ideal.ini` | `EarlyYaw`, `IdealYaw`, `LateYaw`, `EarlyPitch`, `IdealPitch`, `LatePitch`, `EarlyPower`, `IdealPower`, `LatePower` |

**Timing boundaries.** The internal axis is normalized so the incoming ball passes from the Very Early side toward the Very Late side. Native contact rows 1 to 5 map to Very Late, Late, Ideal, Early and Very Early. Let `b0…b5` denote the six boundaries in increasing order. The intervals between adjacent boundaries are the five zones.

- With `EnableSpeedScaledTiming=1`, the plugin takes the full and Ideal widths supplied to the game's timing builder after its difficulty, Skill and shot-context calculations. The human advance path carries forward the ordinary selection's context multiplier. `ShotTimingDifficulty` applies to the Ideal width of ordinary shots, and `AdvanceShotTimingDifficulty` applies to advances. Each uses `0.5 + 0.01x` once and leaves the full width at the native builder value.
- Multiply both adjusted widths by `s = abs(selected release speed) / 32` to get `W` and `I`. The centre is `C = O + 10.06(s − 1)`, with `O = 0` for ordinary shots and `O = 0.15 × abs(selected release speed)` for advances. Use speed in m/s. The bounds are `C − W/2`, `C − (W + I)/4`, `C − I/2`, `C + I/2`, `C + (W + I)/4` and `C + W/2`. At 44 m/s with adjusted input widths of 10 m and 2.8 m, `W = 13.75 m` and `I = 3.85 m`. The ordinary centre is 3.7725 m and the advance centre is 10.3725 m.
- Timing uses ball Z and the planned speed before release, then ball Z and the captured selected speed afterward. Missing widths or speed use fixed or native timing. Z above the early end remains Very Early. Z below the late end is a miss. `StrokeVariation.log` records `input_window` and `input_ideal_size` before scaling as well as the scaled widths, centre and six bounds.
- In fixed mode with human advance, `b0 = −2.8`, `b5 = 11.2`, `b2 = 4.2 − I/2` and `b3 = 4.2 + I/2`, where `I` is the adjusted Ideal width before speed scaling. Use `b1 = (b0 + b2)/2` and `b4 = (b3 + b5)/2`. The full span stays 14 m when `BatWindowSize` changes. Ordinary shots use the native spatial timing table. Fixed-mode CPU advance uses the native pre-release classes (Ideal through 100 ms, Early through 200 ms, Very Early through 500 ms), then the native spatial fallback and its class adjustments.
- In the speed-scaled CPU path, the point in the chosen class is `low + (high − low)u`, where `u` is a single interior random fraction per delivery. The actual sampled Z at the swing is clipped to the final class for contact interpolation. The HUD maps the swing to `100 × (b5 − Z)/(b5 − b0)` percent and puts the Ideal band at the similarly mapped Ideal edges.
- Before a shot, the HUD uses the active timing table's full width to draw the Ideal band. After selection, it uses the saved shot's bounds. Both calculations keep the band centred at any valid `BatWindowSize`.

**Pitch and yaw.** Write `lerp(a,b,t) = a + (b − a)t`. In a mistimed zone, pitch is `lerp(MinPitch,MaxPitch,t)`. Here `t` is a uniform draw at setting 0, or timing progress from the outer edge toward Ideal at setting 1. Yaw independently draws between MinYaw and MaxYaw along the shortest wrapped arc. Min and Max describe the endpoints and may be in either numeric order. In Ideal, pitch interpolates from the outer anchor of the selected half to IdealPitch as the ball approaches centre. Yaw independently draws on the shortest arc between the two yaw anchors of that half. Exact centre uses the late half for yaw. An exact 180° arc uses the positive turn.

**Power.** In a mistimed zone, `a = MinPower`, `b = MaxPower`, and the timing or random fraction `t` is shared with pitch. Within Ideal, `a` is the corresponding boundary's EarlyPower or LatePower, `b = IdealPower`, and `t` increases from the boundary to centre. For live contact:

```text
q = max(0, 1 − 3 × abs(contact_parameter − 0.66))
w = InputPowerContactInfluence / 100
p = (1 − w)t + wq
m = InputPowerBallSpeedInfluence / 500
base_power = max(0, a + (b − a)p + m × (actual_release_speed − 32))
```

For mistimed shots with `UseContactParameterForPoorInputPower=0`, draw `q` uniformly from 0 to 1 independently of pitch, yaw and `t`. Set it to `1` for the measured score shown above. Ideal uses the measured score in both modes. Use `w = 0` for edges and bat-pads, or when a measured score is required and the contact sample is unavailable. The speed term is zero when the release sample is unavailable or when the slider is zero. The measured contact score peaks at 0.66 and reaches zero about 0.3333 away from it. The shot log records `contact_score`, `contact_score_source` and `contact_weight`. The native generator then converts the chosen pitch, yaw and power into the shot, with the applicable Slogger, final-speed multipliers and additive force adjustments.

## Build from source

From the repository root on Windows, use **Zig 0.15.2** and PowerShell. If Zig is on PATH, run `.\build.ps1`. To use an explicit compiler path:

```powershell
.\build.ps1 -Zig 'C:\Tools\zig-0.15.2\zig.exe'
```

The build compiles every C file under `src/` as a shared `x86-windows-gnu` C11 library with SSE2, links `advapi32` and `kernel32`, and uses `src/exports.def` for the ASI exports. It writes `dist/Cricket07EnhancedGameplay.asi` and copies the eight `config/` INIs into `dist/`. Building requires no game installation.

For the optional editor, use Windows with the .NET Framework 4.x compiler at `%WINDIR%\Microsoft.NET\Framework\v4.0.30319\csc.exe` and Windows Forms.

```powershell
.\apps\Cricket07EnhancedGameplayEditor\build.ps1
```

That script builds `apps/Cricket07EnhancedGameplayEditor/dist/Cricket07EnhancedGameplayEditor.exe` with embedded INI templates. Copy it into the release under the filename `EnhancedGameplayEditor.exe`. Keep the release INIs from the release profile when staging the editor. The editor templates serve missing-file recovery.

## Troubleshooting and logs

The ASI recreates its eight diagnostic logs beside itself at each start.

| Log | What to check |
|---|---|
| `EnhancedGameplay.log` | Version, executable fingerprint and module startup results. Missing log usually means the ASI was not initialized or the folder is unwritable. `PARTIAL STARTUP` means one or more requested modules failed. |
| `GameplaySettings.log` | Match switches, input and free-hit patches, bowling module status, wide lines, CPU bowling side decisions and Night Test events. `BOWLING SIDE` with `roll=-1` means a decision by hand or a 0%/100% setting. |
| `BowlingRotations.log` | The over-by-over plan, player IDs, opening, changes and fallback reasons. |
| `FieldingRotations.log` | Field family, variant and event counters, circle phases and placement corrections. |
| `Lineups.log` | Generated XI, keeper and lineup-module diagnostics. |
| `GameplaySliders.log` | Parsed slider values and before/after values where the plugin applies tuning. |
| `StrokeVariation.log` | Descriptor, selected resource and section, timing class, bounds, CPU target sample, row fractions, power inputs, Slogger and final launch-speed adjustments. |
| `BowlingDeliveries.log` | Delivery type, final release target line and length, sidespin, topspin, actual release speed, marker size and actual sampled scatter distance. Target and scatter distances are in metres, and release speed is in m/s. |

If a module reports an incompatible site, check for an older standalone ASI or another mod changing the same routine. Free Hit also works alongside a mod that hooks the delivery-manager call at the start of a dismissal free-hit guard, such as Cricket 07 Reborn's DRS LBW hook in `RebornCore.asi`. Free Hit accepts the call when it goes into executable code of another loaded module and the rest of the guard is native. `GameplaySettings.log` then names that module, for example `LBW free-hit guard: call hooked by RebornCore.asi; accepted.` Every other Free Hit site must still match exactly. If the shot data fails validation, restore all five matching timing files from the same release. If only Night Tests fail, check the texture path and the Night Test entry in `GameplaySettings.log`.
