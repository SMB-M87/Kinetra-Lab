# i4sim step independence: positions that keep small moves, and the last values that counted in steps

Status: accepted · Branch: `ccr-fa68148f-um2zc1` (Lab), `feat/step-independent-steering` (Kinetra) · Related: [convergence sweep](2026-11-29-i4sim-convergence.md), [physical time step](2026-11-29-i4sim-physical-time-step.md), roadmap *Thorough i4sim tests*

The second step of the convergence stack of the roadmap item *Thorough i4sim tests: parallel sweeps, a physical time step and convergence*. The first step measured that the largest floor, `8640x4800`, loses four fifths of its products at 1600 steps per second. The cause is not a rule that counts in steps: a mover's position is a float, and near its goal a mover moves less in one fine step than a float that large can hold, so it stands still 0.004 mm short of arriving. This change makes a position keep what its moves leave over, converts the values that still counted in steps, under every steering profile and traffic policy, and adds a convergence sweep of the other profiles. From 200 to 1600 steps per second the defaults then complete 52.0, 51.7, 51.6 and 52.2 products per run.

## Table of contents

- [Problem](#problem)
- [Goals and non-goals](#goals-and-non-goals)
- [Decisions](#decisions)
- [Design](#design)
- [Affected areas](#affected-areas)
- [Test plan](#test-plan)
- [Review](#review)
- [Verification](#verification)
- [Pull request](#pull-request)
- [Open points](#open-points)

[Directory guide](README.md) · [Project overview](../../README.md) · [Documentation index](../README.md)

## Problem

**Moves below a position's resolution are lost.** A mover's position is a `kinetra::Vec2` of floats, and `MotionStep::integrate` added the velocity to it once a step ([motion_step.cpp](../../labs/i4sim/src/simulation/motion_step.cpp)). A float between 4096 and 8192 holds steps of 0.00049 mm, and between 8192 and 16384 steps of 0.00098 mm; a move of less than half such a step, added on its own, rounds away. On its final approach the steering slows a mover in proportion to the distance left, to `400 mm/s × distance / 79.5 mm` for the smallest mover, and the mover counts as arrived within 0.1 mm of its goal (`arrival_distance_mm`). At 1600 steps per second, 0.104 mm from its goal, that is 0.00023 mm per step on each axis of a diagonal approach: under half the spacing above 4096 mm. The mover never moves again.

Measured on `main` (`e62943b`, Kinetra `11fb417`) with `8640x4800`, seed 1, the defaults, 250 simulated seconds:

| Steps per second | Products | Moving at the end | Of those slower than 10 mm/s | Carrying a product |
| --- | --- | --- | --- | --- |
| 800 | 114 | 44 | 0 | 57 |
| 1600 | 32 | 41 | 30 | 106 |

At 1600 every one of the 30 slow movers stands 0.10 to 0.14 mm from a goal with `y = 4320` or `4317.5`, at a constant 0.37 mm/s on each axis and zero acceleration, for example mover 0 at `(7839.9263, 4317.4263)` for `(7840, 4317.5)`. Their products never reach a producer, so all 106 open products end up on movers. Only `8640x4800` has many goals above 4096 mm, which is why only that floor broke; `4320x2400` has a strip of 224 mm above it. The same happens at 800 steps per second above 8192 mm, which explains part of the movers that sweep reported stuck there. It is not special to Improved: on `main` every profile loses about a third of its products over the five floors at 1600 (*Verification*).

**Values that still count in steps.** A read of every simulation source of i4sim and of the engine functions it calls found these, none of them a setting ([step_motion.cpp](../../labs/i4sim/src/simulation/step_motion.cpp) converts only what `simulation_constants.h` names):

| Where | Value | Reached by |
| --- | --- | --- |
| `kinetra::steer` | Looks ahead along the agent's velocity above `0.2` units per step: 40 mm/s at the default step, 320 mm/s at 1600, where the top speed is 400 | Improved, Reciprocal |
| `kinetra::priority_steer`, `tangent_steer` | Seek closes the gap to the wanted velocity within one step | Original, RVO |
| `kinetra::priority_steer`, `overlap_recovery` | The predictive force is a mean of unit vectors, and a push out of an overlap at least `1`, used as millimeters per step squared: with the default force of 0.6 at 200 steps per second a weak predictive force stays weak, at 1600 (0.009) every one is the full force | Original; every profile in an overlap |
| `kinetra::avoid_collisions` | An overlapping pair is to come apart within one update | Reciprocal |
| `kinetra::PassingCoordinator` | A plan progresses when its participants come closer by `0.05` of the speed per step: 0.1 mm at 200, 0.0125 mm at 1600 | Predictive passing |
| `motion_step.cpp` | `border_strength = 10` mm per step; a cut by SAFETY STOP of at most `0.01` mm in a step is not counted | Every profile |
| `traffic.cpp` | Stopping distances add one step of coasting: `speed / force + 1` | Junction and corridor traffic |
| `simulation_core.cpp` | The workload opens at most one product per step | The workload |

## Goals and non-goals

Goals:

- A mover's position keeps the part of a move that its float cannot hold and adds it to the next move, so a slow approach arrives at every step and on every floor.
- Every value of the table above is a physical quantity in millimeters and seconds that the step converts, under every profile and policy. At the default step each converted value is the float or the count it was, so that the conversions alone change no result there.
- The engine functions take those values as settings whose defaults give the earlier result bit for bit, so Demo and Dotio do not change.
- The convergence sweep of the defaults agrees from 200 to 1600 steps per second in its products per run, on every floor.
- A convergence sweep of the other profiles and policies, `sweeps/convergence-profiles.json`, with its measurements on `main` and on this branch.
- The recorded lines and incidents that the changed rounding moves are recorded again, each with what changed.

Non-goals:

- Checks that fail when a step does not converge: the third step of the stack, on the short pressure scenarios, per run.
- Positions in `double` in Kinetra (*Decisions*).
- Converting what is a discretization and not a rule: `constrain_borders` brakes for the distance a mover covers in whole steps, which approaches the continuous value as the step shrinks, and its lookahead is at least one step. A convergence sweep is there to show that such terms go away.
- The numerical guards against a division by zero (`1e-6` and `1e-5` units per step in `steer`, `avoid_collisions` and `tangent_steer`): at 1600 steps per second they are 0.002 mm/s and 0.02 mm/s.
- The columns of `runs.csv` that count in ticks or in per-step units (`acceleration_change`): the summary gives the seconds (*Open points*).

## Decisions

Settled with the user on 2026-11-30, after the measurements of *Problem* and prototypes of the first two rows.

| Decision | Choice | Why |
| --- | --- | --- |
| How a slow approach arrives | The position keeps what its moves leave over (compensated summation), per mover | Chosen over an arrival rule (a mover on its final approach whose step no longer moves it arrives within 1 mm), which changed 5 recorded lines instead of 20 and no scenario test, but left slow moves elsewhere lost and tied arrival to the behavior of floats; and over positions in `double` in Kinetra, which touches Demo, Dotio and every engine test and would have made this step wait. The price was accepted: every run changes by a rounding, so 20 golden and pressure lines and the scenario tests that replay a recorded incident are recorded again |
| The travel speed of `steer` | Converted now: `Steering::travel_speed`, 0.2 by default, and i4sim passes 40 mm/s | Chosen over an item of its own. With the position fixed and the threshold left at 0.2 per step the products drift up by 4% from 200 to 1600 (50.7, 51.0, 52.4, 52.8); converted they are level |
| Scope | Every profile and policy, with sweep modes per profile | Chosen over the default profile alone, which is all the first convergence sweep runs. The same factory at a finer step is the goal under every profile |
| Where the mechanisms live | `advance()` and the new settings in Kinetra; the physical values and their conversion in i4sim | [ADR 0019](../../external/Kinetra/docs/decisions/0019-mechanisms-without-game-rules.md): a mechanism without a game rule is an engine topic; the tuning value is the application's |
| One pull request in Lab | The steps are commits on one Lab branch: the conversions, which change no result at the default step, before the carried remainder with its recordings | A cloud session pushes to one Lab branch. The Kinetra changes are one branch too, since each adds a setting with an unchanged default |

## Design

### Kinetra: `advance()` and five settings

`math.h` gains `advance(position, move, carry)`: the move and the carry are added, the sum goes into the position, and what the position's rounding dropped becomes the new carry. The moves then add up to within one float step of their exact sum, whatever their size. It is inline and needs exact float arithmetic: fast-math removes the carry, which its comment says.

Each value that counted in the caller's time unit becomes a setting whose default is the old literal:

| Setting | Default | Replaces |
| --- | --- | --- |
| `Steering::travel_speed` | `0.2` | `length(velocity) > 0.2f` in `steer()` |
| `PrioritySteering::response_time` | `1` | Seek as the whole velocity gap; now the gap over this time |
| `PrioritySteering::push_acceleration`, and the same argument of `overlap_recovery()` | `1` | The unit predictive force and the push out of an overlap; now times this |
| `tangent_steer(..., response_time)` | `1` | The whole velocity gap, as above |
| `AvoidanceSettings::overlap_horizon` | `0`, one update | `dt` as the time for an overlapping pair to come apart |
| `PassingCoordination::progress_distance` | none: required and positive, as every field of that struct | `0.05 × prediction.speed`; Demo and Dotio pass exactly that |

A multiplication or division by 1 changes no bit, so every default returns what it did.

### i4sim: the physical values

`simulation_constants.h` names them and `step_motion()` converts them once per `configure_motion`, each to the value of the factory at 200 steps per second:

| Constant | Value | Per step at 200 |
| --- | --- | --- |
| `reaction_seconds` | 0.005 s | 1 step: the coasting in traffic's stopping distances and Reciprocal's overlap horizon |
| `generation_seconds` | 0.005 s | 1 step between two products of the workload |
| `travel_speed_mm_s` | 40 mm/s | 0.2 mm |
| `push_acceleration_mm_s2` | 40,000 mm/s² | 1 mm |
| `border_strength_mm_s` | 2,000 mm/s | 10 mm |
| `negligible_cut_mm_s` | 2 mm/s | 0.01 mm |
| `passing_progress_seconds` | 0.00025 s of travel at the top speed | 0.1 mm, a distance at every step |

`response_seconds` (0.005 s, one step at 200) was already the response time of the recovery steering; Original and RVO now pass it to their seek. The workload opens a product on the first step of each period of `generation_seconds`, as the heatmap refreshes on the first step of its period.

### i4sim: the carried remainder

`RouteProgress` gains `carry`, and `MotionStep::integrate` moves a mover with `advance()`. SAFETY STOP checks the move that `advance()` will make, the velocity plus the carry, so the place it clears is the place the mover reaches; a cut move is the whole move and clears the carry. A contact that pushes a mover and the snap onto a goal set the position by other means and clear it too.

### i4sim: a waiting mover is not in the pocket

With moves no longer lost, a mover that brakes before a reserved exit pocket comes to rest flush against its stop line, which is the pocket's edge. `Traffic::protect_exits` skipped every mover whose box `overlaps()` the pocket as an occupant that may leave, and `Aabb::overlaps` counts touching: the mover was released and drove through the pocket. Before, the last moves of its approach were lost and left it a hair short, so the rule held by accident. A mover now counts as in a pocket when it reaches more than 0.01 mm into it (`pocket_depth_mm`), in `protect_exits` and in `exit_free`.

### Sweeps

`sweeps/convergence-profiles.json` runs Original, RVO, Reciprocal, Reciprocal with parking, junction and corridor traffic, Improved with predictive passing and Improved without SAFETY STOP, each at 200, 400, 800 and 1600 steps per second, on the standard sweep's five floors and three seeds for 250 simulated seconds: 360 runs.

## Affected areas

- Kinetra: `include/kinetra/simulation/math.h`, `steering.h`, `avoidance.h`, `passing_coordinator.h`; `src/simulation/steering.cpp`, `priority_steering.cpp`, `avoidance.cpp`, `passing_coordinator.cpp`; `tests/simulation_tests.cpp`, `weighted_navigation_tests.cpp`, `avoidance_tests.cpp`, `passing_coordinator_tests.cpp`; `docs/engine/`.
- Lab, i4sim: the pointer; `simulation_constants.h`, `step_motion.h` and `.cpp`, `fleet.h`, `motion_step.cpp`, `traffic.cpp`, `predictive_passing.cpp`, `simulation_core.cpp`; `tests/simulation_tests.cpp`, `golden_tests.cpp`, `pressure_tests.cpp`, `sweep_tests.cpp`; `sweeps/convergence-profiles.json`.
- Lab, Demo and Dotio: `labs/demo/src/world/scene.cpp` and `labs/dotio/src/world.cpp` pass `progress_distance`.
- Docs: i4sim's README and test guide, the architecture page, the roadmap, this document and the design index.

## Test plan

| Goal | Scenario | Check |
| --- | --- | --- |
| A position keeps small moves | 4000 moves of half a float step and less, at 4320 units and at 1024 times that | Kinetra `advance adds up moves that are each too small to change the position`: the plain sum does not move, `advance()` ends within one float step of the exact sum; fails with the carry left out |
| A slow approach arrives at every step | One mover on a floor of 8800 × 4800 mm, to a goal at `(8500, 4500)`, at 200, 800, 1600 and 3200 steps per second | i4sim `a mover reaches a goal far from the origin at every step, in the same time`: arrives on the goal, in the same seconds to within a hundredth; fails with the plain sum |
| Engine settings, each | A scene where the old literal and another value decide differently, and the same scene at a step of an eighth | New cases in `kinetra_behavior`, `kinetra_weighted_navigation`, `kinetra_avoidance` and `kinetra_passing_coordinator`; each fails with the literal back in the source |
| Engine defaults unchanged | Every existing engine case | The engine's 387 CTest entries |
| i4sim's values at the default step | `step_motion(MotionSettings{})` | `the default step converts every setting and rule …`: each new field equals the old literal exactly |
| i4sim's values at a finer step | `step_motion` at 400 steps per second | `a finer step keeps every setting and rule in seconds` |
| The conversions change no result at the default step | Every suite of Lab on the commit before the carried remainder | 469 of 469 CTest entries with no recorded value changed, Demo's and Dotio's fingerprints included |
| The workload's period | `test-environment` at 200 and 1600 steps per second | `the workload opens a product every 0.005 seconds at every step`: 8 products after 0.04 s and 9 after 0.045 s; fails with one product a step |
| A waiting mover is no occupant | The junction fixture with a third mover from the east | `an exit reservation keeps an opposing approach outside its pocket`, which failed with the carried remainder and the old test |
| The sweeps are what they say | Every bundled sweep file | `every bundled sweep file loads, and the convergence sweeps run the standard floors at four steps` |
| Convergence | The two convergence sweeps, on `main` and on this branch | The tables of *Verification* |

Level: Full (Kinetra public headers and the pointer).

## Review

## Verification

## Pull request

## Open points
