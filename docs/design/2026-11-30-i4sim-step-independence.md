# i4sim step independence: positions that keep small moves, and the last values that counted in steps

Status: implemented · Branch: `ccr-fa68148f-um2zc1` (Lab), `feat/step-independent-steering` (Kinetra) · Related: [convergence sweep](2026-11-29-i4sim-convergence.md), [physical time step](2026-11-29-i4sim-physical-time-step.md), roadmap *Thorough i4sim tests*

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

**Moves below a position's resolution are lost.** A mover's position is a `kinetra::Vec2` of floats, and `MotionStep::integrate` added the velocity to it once a step ([motion_step.cpp](../../labs/i4sim/src/simulation/motion_step.cpp)). A float between 4096 and 8192 holds steps of 0.00049 mm, and between 8192 and 16384 steps of 0.00098 mm; a move of less than half such a step, added on its own, rounds away. On its final approach the steering slows a mover in proportion to the distance left, to `400 mm/s × distance / 79.5 mm` for the movers measured below, and the mover counts as arrived within 0.1 mm of its goal (`arrival_distance_mm`). At 1600 steps per second, 0.104 mm from its goal, that is 0.00023 mm per step on each axis of a diagonal approach: under half the spacing above 4096 mm. The mover never moves again.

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
| `motion_step.cpp`, Reciprocal | The avoidance adds its bias to the right, 0.05 of the speed, to the velocity a mover wants one step on. That velocity differs from the current one by a step's acceleration, which shrinks with the step, and the bias did not: at 200 steps per second it is a sixth of the acceleration limit, at 1600 a third more than all of it, so a mover with a neighbor ahead mostly steered sideways | Reciprocal |
| `kinetra::PassingCoordinator` | A plan progresses when its participants come closer by `0.05` of the speed per step: 0.1 mm at 200, 0.0125 mm at 1600 | Predictive passing |
| `motion_step.cpp` | `border_strength = 10` mm per step; a cut by SAFETY STOP of at most `0.01` mm in a step is not counted | Every profile |
| `traffic.cpp` | Stopping distances add one step of coasting: `speed / force + 1` | Junction and corridor traffic |
| `simulation_core.cpp` | The workload opens at most one product per step | The workload |

## Goals and non-goals

Goals:

- A mover's position keeps the part of a move that its float cannot hold and adds it to the next move, so a slow approach arrives at every step and on every floor.
- Every value of the table above is a physical quantity in millimeters and seconds that the step converts, under every profile and policy. At the default step each converted value is the float or the count it was, so that the conversions alone change no result there.
- The engine functions take those values as settings whose defaults give the earlier result bit for bit, so Demo and Dotio do not change.
- The convergence sweep of the defaults agrees from 200 to 1600 steps per second in its products per run, on every floor, and so does the sweep of the other profiles, per mode.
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
| `passing_bias_share` | 0.05 of the speed per `reaction_seconds` | 0.05, Kinetra's default; 0.00625 at 1600 |

`response_seconds` (0.005 s, one step at 200) was already the response time of the recovery steering; Original and RVO now pass it to their seek. Reciprocal's bias needs no engine change: `AvoidanceSettings::passing_bias` is a setting, and i4sim took its default. The workload opens a product on the first step of each period of `generation_seconds`, as the heatmap refreshes on the first step of its period.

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
| Original and RVO use the response time | One mover from rest, with a hundred times the force, at 200 and 1600 steps per second | `Original and RVO close the gap to their wanted speed in 0.005 seconds at every step`: the first step's speed is an eighth of the top speed at 1600; fails with the response time not passed on |
| The workload's period | `test-environment` at 200 and 1600 steps per second | `the workload opens a product every 0.005 seconds at every step`: 8 products after 0.04 s and 9 after 0.045 s; fails with one product a step |
| A waiting mover is no occupant | The junction fixture with a third mover from the east | `an exit reservation keeps an opposing approach outside its pocket`, which failed with the carried remainder and the old test |
| The sweeps are what they say | Every bundled sweep file | `every bundled sweep file loads, and the convergence sweeps run the standard floors at four steps` |
| Convergence | The two convergence sweeps, on `main` and on this branch | The tables of *Verification*. They also stand for the use of the values no case pins at a finer step: Reciprocal's overlap horizon and bias, traffic's coasting, the push and the border strength |
| Recorded results | The golden and pressure lines and the cases that replay a recorded incident | Recorded again, each with what changed (*Review*); the contact suite's eight 100,000-tick runs still never touch |

Level: Full (Kinetra public headers and the pointer).

## Review

The author's review of the whole diff in both repositories, against `main`, and what the work itself turned up:

- **The exit pocket held by accident.** With the carried remainder, `an exit reservation keeps an opposing approach outside its pocket` failed: the third mover braked to its stop line, came to rest flush against the pocket's edge and was then released as an occupant, because `Aabb::overlaps` counts touching. On `main` the last moves of the approach rounded away and left it short of the edge. The rule now takes a depth of 0.01 mm; the case fails again with the touching test back.
- **Reciprocal's bias.** The first run of the profile sweep on this branch left Reciprocal 7% short at 1600 steps per second (50.9, 50.4, 49.5 and 47.0 products per run) and Reciprocal with traffic 6%, on every floor and not only the largest. The bias to the right was the value: added to a velocity one step ahead, it did not shrink with the step. Converted, the four steps give 50.9, 49.9, 49.6 and 49.7. It was not in the read of the sources, which looked for literals; this one is a default of the engine.
- **The consumer of the engine.** `PassingCoordination::progress_distance` is required, and Kinetra's external consumer test built the struct without it; the coordinator then refuses the settings. The test passes it now (exit code 134 without, 0 with).
- **Field order.** `Steering::travel_speed` first stood in the middle of the struct, where it would take the later values of a positional initializer; it goes last, as the other new fields do.
- **Recorded incidents.** The run of every seed changes by a rounding, so the incidents four cases replay were gone. New ones were searched for with the sweep's event logs: the pushed-back stall on `4320x2400` (seed 19, mover 7 pushes mover 17 from tick 7193 for 2,182 ticks), the cleared departure there (seed 61, mover 20 makes way for mover 23 at tick 11916) and, on `test-environment`, the parked product that makes way (seed 4288, the one of 70 make-way trips in seeds 1 to 5999 that meets every requirement of its case). With RIGHT OF WAY on, the run of seed 19 differs from tick 3885, the policy's first grant, so the push by mover 7 does not come back; the case now requires what does happen there: movers 5 and 22 push mover 17, it is granted the right of way against each, and its longest stall stays under one right of way (283 ticks of 480).
- **The head-on corridor standstill.** Nose to nose, the pair now keeps shuffling sideways instead of freezing, since its small moves add up; it stays stuck by the flow metrics. The case required the first mover to be waiting in tick 5000 exactly; it now goes on to a tick in which it waits.
- **Recorded lines.** In the ten golden lines the products, contacts and interactions are as they were; the distances differ by under 0.5%, but for corridor recovery (3,322 to 3,690 mm). In the ten pressure lines only the fingerprints differ.
- **The next roadmap item's seeds.** *Unlock i4sim MAKE WAY and parked standstills* names seeds 20 and 21 of `test-environment` as runs that stop producing. Replayed for seeds 1 to 40 under the head-on sweep's configuration, no run goes its last 50,000 of 300,000 ticks without a product, on `main` (`e62943b`) as on this branch; the item says so now (*Open points*).
- **Captures.** The i4sim captures show a run, and every run changed. `tools/capture/capture_media.sh build-graphics` rendered the eleven i4sim scenes and the launcher again, with `dotio` and `dotio-clip` as a control: the two Dotio files came out byte for byte as committed, so this machine renders as the one that made them, and all eleven i4sim files and the launcher's embedded i4sim still differ. The screenshot's busy stretch now lies at tick 22003 instead of 15203; `launcher.png` did not change. The six showcase clips are among the eleven; the media guide named them only for a change to their blueprints, and now also for a change to how every mover moves.

## Verification

| Scenario | Command | Result |
| --- | --- | --- |
| Kinetra, every suite | In `external/Kinetra`: `cmake --preset headless -DKINETRA_WARNINGS=ON -DKINETRA_WARNINGS_AS_ERRORS=ON`, `cmake --build build-headless`, `ctest --test-dir build-headless -j4` | Built without a warning; 387 of 387 pass, 10 of them new |
| Kinetra mutations | Each new line back to its old form, one at a time: the travel speed as `0.2f`, seek without its response time in `priority_steer` and in `tangent_steer`, the predictive and the collision force without the push acceleration, the overlap horizon ignored, progress as `0.05 × speed`, `advance()` without its carry | Each fails the case written for it, and the two forces and the response time also the case at a step of an eighth |
| Kinetra's external consumer | `cmake -S tests/consumer -B build-consumer -DKINETRA_SOURCE="$PWD"`, build, `./build-consumer/consumer` | Exit code 0; 134 before the progress distance was passed |
| The conversions change nothing at the default step | Commit `fb93c0e`, before the carried remainder: `cmake --build --preset release`, `ctest --test-dir build-release -j3` | 470 of 470, with no recorded value changed: i4sim's golden and pressure lines, Demo's crowd characterization and Dotio's fingerprint |
| Lab, every headless suite, final | The same on the head | 472 of 472 |
| Lab, affected targets with warnings | `cmake --preset dev`, the build and `ctest --preset dev -R …` that `tools/verify/verify_impact.py` prints | Built without a warning, with `KINETRA_LAB_WARNINGS` on and i4sim's warnings as errors; 402 of 402 in 492 s, the soak cases included. That run came before the case for Original and RVO, whose first version had a conversion warning the `dev` build refused; fixed, the targets build clean and the five new and changed cases pass there |
| Lab mutations | The plain sum for `advance()`; one product a step; the touching test for the pocket; the travel speed as `0.2f`; the response time not passed to Original and RVO | Each fails its case: the far goal, the workload's period, the exit reservation, the values at a finer step, the first step's speed at 1600 |
| Convergence, the defaults | `kinetra_i4sim_sweep labs/i4sim/sweeps/convergence.json`, Release, four threads | 100 runs in 71 s of a budget of 120; the first table below |
| Convergence, the other profiles | The same with `convergence-profiles.json`, on `main` (`e62943b`, Kinetra `11fb417`) and on the head | 360 runs in 377 s of a budget of 600 on this branch, 402 s on `main`; the second table |
| The standard sweep | `kinetra_i4sim_sweep labs/i4sim/sweeps/standard.json` | 400 runs in 119 s of a budget of 150, with a build running beside it; no contact in any mode with SAFETY STOP |
| Formatting and docs | `clang-format --dry-run --Werror` on every changed C++ file of both repositories; `check_docs.py` in both; `check_copies.py --base origin/main` with the old figures and wordings as terms; `git grep --recurse-submodules -n -i` for the old incidents and names | Clean; the open point of i4sim's README that quoted 112.6 and 23.8 is rewritten |
| Full | The CI of both pull requests | Pending when this was written; the pull requests record it |

The convergence sweep of the defaults, 25 runs per step:

| Steps per second | Products per run | `8640x4800` | Seconds in SAFETY STOP | Stuck at the end | On `main`: products, `8640x4800` |
| --- | --- | --- | --- | --- | --- |
| 200 | 52.0 (16 to 115) | 112.8 | 37.7 | 0 | 51.2, 110.0 |
| 400 | 51.7 (16 to 116) | 113.2 | 19.1 | 1 | 51.8, 112.4 |
| 800 | 51.6 (17 to 113) | 111.8 | 22.4 | 0 | 51.7, 112.6 |
| 1600 | 52.2 (17 to 116) | 112.2 | 15.4 | 2 | 34.3, 23.8 |

No mode touches. With the conversions alone, on commit `fb93c0e`, `8640x4800` still breaks (34.9 products per run over the five floors at 1600): the carried remainder is what mends it.

The other profiles and policies, 15 runs per step, products per run at 200, 400, 800 and 1600 steps per second:

| Mode | On `main` | On this branch | Also |
| --- | --- | --- | --- |
| Original | 53.8, 53.0, 53.8, 38.3 | 53.7, 52.5, 53.7, 53.9 | Mover-seconds waiting grow with the step: 62, 73, 117, 315 |
| RVO | 39.3, 38.2, 39.0, 33.2 | 38.3, 39.0, 39.2, 40.6 | Seconds in SAFETY STOP fall: 1,486, 654, 177, 151; 38 to 45 movers stuck at the end at every step |
| Reciprocal | 50.1, 50.0, 50.2, 34.3 | 50.9, 49.9, 49.6, 49.7 | SAFETY STOP only at 200 (6.0 s); waiting 660, 1,216, 1,183, 1,353 |
| Reciprocal with traffic | 52.1, 52.1, 52.1, 35.9 | 51.3, 51.8, 50.4, 52.2 | Waiting 632, 821, 1,279, 1,026 |
| Improved with passing | 50.9, 50.8, 50.6, 34.4 | 51.7, 51.3, 51.5, 51.1 | Seconds in SAFETY STOP fall: 10.2, 4.6, 3.8, 2.6 |
| Improved without SAFETY STOP | 51.8, 51.1, 51.9, 33.7 | 51.4, 51.5, 51.5, 51.8 | Contacts 1,299, 8,579, 6,712, 2,513; pair-seconds in contact 7.0, 55.9, 9.9, 1.8 |

On `main` `8640x4800` broke under every one of them at 1600, to between 20 and 57 products per run. Per floor the largest spread left between the four steps is on `8640x4800` under Reciprocal, 110.3 to 103.7.

## Pull request

Title: `fix(i4sim): positions keep small moves, and the last values that counted in steps`

Description:

> **Summary.** The second step of i4sim's convergence stack (roadmap *Thorough i4sim tests*). At 1600 steps per second `8640x4800` lost four fifths of its products because a mover near its goal moved less in a step than a float position above 4096 mm can hold, and stood still 0.004 mm short of arriving. A position now keeps what its moves leave over, and the ten values that still counted in steps are millimeters and seconds, under every profile and policy. From 200 to 1600 steps per second the defaults complete 52.0, 51.7, 51.6 and 52.2 products per run, and Original, RVO, Reciprocal, Reciprocal with traffic, passing and no SAFETY STOP agree as well.
>
> **Changes.** After the design: (1) the conversions, with the pointer to Kinetra `feat/step-independent-steering` ([Kinetra#101](https://github.com/SMB-M87/Kinetra/pull/101)), which change no recorded value at the default step; (2) the carried remainder (`kinetra::advance`), the exit pocket's depth of 0.01 mm that it made necessary, and the 20 golden and pressure lines and four recorded incidents recorded again; (3) the docs and the eleven i4sim captures, which show runs that changed. A second sweep, `sweeps/convergence-profiles.json`.
>
> **Design.** `docs/design/2026-11-30-i4sim-step-independence.md`. Settled with the user: the carried remainder over an arrival rule and over positions in `double`; the steering's travel speed converted now; every profile and policy in scope.
>
> **Verification.** See the design's *Verification*: Kinetra 387 of 387 and its consumer; Lab 470 of 470 before the carried remainder with no recorded value changed, 472 of 472 on the head, and the affected targets in `dev` without a warning; mutations in both repositories fail their cases; the two convergence tables and the standard sweep.
>
> **Review notes.** Every i4sim run changes by a rounding, so compare the recorded lines by what changed in them: only distances and fingerprints. The four cases that replay an incident have new seeds; the right-of-way case asserts the pushes its new run has. Two measures still move with the step (open points).
>
> **Dependencies and merge order.** [Kinetra#101](https://github.com/SMB-M87/Kinetra/pull/101) first, with a merge commit; then this one, with its pointer at the Kinetra branch commit it was verified with; then Kinetra's `lab-pointer` workflow opens the pointer-only pull request.
>
> **Follow-up.** Step 3 of the stack: the pressure scenarios at the four steps, per run. The open points below.

## Open points

- Nothing fails when a step does not converge: the sweeps are reports. The third step of the stack, roadmap *Thorough i4sim tests*.
- The mover-seconds waiting grow at finer steps under Original (62 to 315) and under Reciprocal (660 to 1,353), while the products stay level. Whether that is the measure, whose threshold is a speed, or the movers is not known. For the third step.
- Without SAFETY STOP, Improved's contacts and its time in contact vary several-fold between steps (7.0, 55.9, 9.9 and 1.8 pair-seconds) with level products: jostling beside parked movers is chaotic, and three seeds are few.
- `runs.csv` still gives `acceleration_change` in millimeters per step squared summed over ticks, and the counts in ticks; only the summary's seconds compare across steps.
- `constrain_borders` brakes for whole steps and its lookahead is at least one step; `steer`, `avoid_collisions` and `tangent_steer` guard their divisions with tolerances in units per step. They are discretization and numerics, not rules, and were left (*Goals and non-goals*).
- The next roadmap item, *Unlock i4sim MAKE WAY and parked standstills*, rests on seeds that no longer stop producing, on `main` as here (*Review*). Its first step is to find the standstills again.
