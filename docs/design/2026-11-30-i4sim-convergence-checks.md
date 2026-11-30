# i4sim convergence checks: the pressure scenarios at four steps, and why waiting grows

Status: implemented · Branch: `ccr-31f00786-lgt6xs` · Related: [step independence](2026-11-30-i4sim-step-independence.md), [convergence sweep](2026-11-29-i4sim-convergence.md), roadmap *Thorough i4sim tests*

The third and last step of the convergence stack of the roadmap item *Thorough i4sim tests: parallel sweeps, a physical time step and convergence*. The first two steps made i4sim the same factory at every step and measured it with two sweeps, which are reports: nothing failed when a step did not converge. This step adds the checks that fail, on the short pressure scenarios, run by run, and finds out why the mover-seconds waiting grow at finer steps under Original and Reciprocal while the products stay level. Under Original it is the measure; under Reciprocal it is the movers, at the default step.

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

**Nothing fails when a step does not converge.** The convergence sweeps compare means over runs of 250 s, which are chaotic: one run at two steps differs after seconds, so only their statistics compare, and no threshold was chosen for those ([decisions of the stack](2026-11-29-i4sim-convergence.md#decisions)). A value that counts in steps again, such as a timeout in ticks, changes no recorded line, since every golden and pressure line runs at the default step, and shows only when someone runs a sweep and reads its table.

**Two measures still move with the step.** The profile sweep of the second step left the mover-seconds waiting growing at finer steps under Original (62, 73, 117 and 315 at 200, 400, 800 and 1600 steps per second) and under Reciprocal (660, 1,216, 1,183 and 1,353), with level products ([open points](2026-11-30-i4sim-step-independence.md#open-points)). Whether that is the measure, whose threshold is a speed, or the movers was not known.

## Goals and non-goals

Goals:

- Each of the five pressure scenarios, under Reciprocal and under Improved, runs at 200, 400, 800 and 1600 steps per second in a case that fails when the steps disagree: at every step the scenario's situation occurs, no mover touches, every mover arrives and none is stuck; between the steps the passing plans are the same, every mover's arrival time in seconds agrees within a tolerance, and so does the closest approach of two movers.
- The cases catch a rule that counts in steps again: shown by mutation, with the rules they do not reach named.
- The recorded lines of the pressure suite do not change.
- For Original and for Reciprocal: whether the growth of the mover-seconds waiting is the measure or the movers, with the measurement that shows it.

Non-goals:

- A waiting measure that holds at every step: the measurements below show what it must not depend on, but replacing it changes the `waiting_ticks` of twenty recorded lines, the benchmark's and the sweep's column and the inspector's wait rows. A roadmap item (*Open points*).
- Making Reciprocal wait as long at the default step as at finer ones, or the reverse: the cause is narrowed down, not found (*Open points*).
- Thresholds on the sweeps' statistics, and convergence cases for Original and RVO: without passing plans the pressure scenarios are symmetric head-on standoffs, which no profile resolves the same way at two steps (*Review*).

## Decisions

The first row was settled with the user on 2026-11-29, with the stack. The others are the author's, made in the session without the user; each is a value or a boundary in one test file and is easy to change.

| Decision | Choice | Why |
| --- | --- | --- |
| What the checks prove | The short pressure scenarios per run, at 200, 400, 800 and 1600 steps per second: no contact, every mover arrives, and arrival times in seconds close to each other | The user's choice over thresholds on the sweep's statistics and over a report alone ([decisions](2026-11-29-i4sim-convergence.md#decisions)) |
| Arrival tolerance | 0.05 s between the earliest and the latest of the four steps, per mover | Ten steps at the default step, 20 mm of travel at the top speed. The scenarios measure at most 0.034 s; nine of fourteen mutations exceed it or change a plan |
| Mover 0 of the lane-stop scenario | 0.5 s | It drives around the stopped mover along the edge of its clearance, where a route decision is taken 0.005 to 0.012 mm from a boundary and falls differently at 1600 steps per second (*Review*). Chosen over leaving the mover out: half a second still fails when it takes another way around or waits |
| Closest approach as well | The smallest distance between the centers of two movers agrees within 2 mm between the steps | "No contact" says nothing about how near a contact was. 2 mm is what a mover covers in one default step; the scenarios measure at most 0.9 mm |
| Same plans | The passing plans formed, crossed and ended per reason are equal at every step | A plan that ends for another reason at a finer step is a different run, whatever its arrival times |
| Where the cases live | In `pressure_tests.cpp`, a second case per scenario and profile | They share the scenarios and their situation checks with the recorded lines, so the situation is checked at every step as well |
| Waiting and Reciprocal | Measured and explained here, changed in items of their own | Each changes recorded results or a rule and needs the user's word; this step is the checks and the explanation |

## Design

### The pressure suite at a given step

`Scenario` holds its simulated seconds instead of ticks, 30 or 25, which are the 6,000 and 5,000 ticks of the recorded lines at the default step. `run()` takes the steps per second, sets `MotionSettings::steps_per_second` and returns an `Outcome`: the recorded line, the line's part on passing plans, each mover's arrival time and the closest approach. A mover has arrived at the simulated second from which it rests on its goal until the end; one that leaves its goal again has not arrived yet.

Each scenario is a function of the profile and the step that runs the fixture and checks its situation (`three_oncoming`, `lane_intrusion`, `lane_stop`, `simultaneous`, `narrow_aisle`). `check_line()` compares its line at the default step with the recorded one, as before. `check_convergence()` runs it at the four steps and compares the outcomes; a failure names the step and shows the arrival times and closest approach of all four. With `KINETRA_PRINT_GOLDEN=1` the cases print that table.

### Why the waiting grows under Original: the measure

A mover waits in a tick when it has an active goal, is more than 10 mm from its destination and moves slower than 10 mm/s (`waiting_for_progress()` in [flow_metrics.h](../../labs/i4sim/include/i4sim/simulation/flow_metrics.h)). The speed is that of one step.

Original moves by priority steering alone, whose acceleration in a standoff is the full force in one direction or the other: 24,000 mm/s². One step of it changes the velocity by 120 mm/s at 200 steps per second and by 7.5 mm/s at 3,200. In the `pressure-simultaneous` fixture without passing plans, two movers stand nose to nose from 1.85 s on. At 200 steps per second the first one's velocity alternates between -80 and 160 mm/s while its position stays within 1 mm for 0.45 s: it stands still and never counts as waiting. At 3,200 its speed is 4.5 mm/s and every tick of the standoff counts.

Measured over 30 runs (`test-environment`, `4320x2400` and `8640x4800`, seeds 1 to 10, 250 s), mover-seconds waiting:

| Steps per second | By speed, as the sweep counts | By displacement | Products per run |
| --- | --- | --- | --- |
| 200 | 173 | 1,189 | 63.3 |
| 800 | 370 | 1,206 | 62.8 |
| 1600 | 983 | 1,417 | 63.0 |

*By displacement* is a prototype, not part of this change: per mover and per window of 0.1 s, a mover that had an active goal, was not held and stood more than 10 mm from its destination during the whole window waited for it when it ends within 1 mm of where it began, which is the same 10 mm/s over the window. By that measure Original waits as long at 800 steps per second as at 200, and a fifth longer at 1600, all of it on `8640x4800` (804, 807 and 1,051). At the default step the sweep's measure misses six sevenths of Original's standing still.

### Why the waiting grows under Reciprocal: the movers, at the default step

Reciprocal's velocity is smooth, and both measures agree on it. The same 30 runs:

| Steps per second | By speed | By displacement | Products per run | Stuck at the end |
| --- | --- | --- | --- | --- |
| 200 | 1,935 | 1,883 | 58.7 | 2 |
| 400 | 3,203 | 3,454 | 57.4 | 8 |
| 800 | 3,719 | 3,952 | 57.6 | 9 |
| 1600 | 3,896 | 3,983 | 56.7 | 13 |

The default step is the one that differs: 400, 800 and 1600 agree with each other, and at 200 the movers wait half as long and complete 2 to 3% more products. They wait less on each of the three floors: a quarter of the finer steps' time on `test-environment`, two thirds on `4320x2400` and under half on `8640x4800`. Three causes were tested, each with the same runs (mover-seconds waiting by displacement):

| Tested | At 200, 400, 800 (and 1600) | Says |
| --- | --- | --- |
| SAFETY STOP off | 1,771, 3,044, 3,501 | Not SAFETY STOP, although the sweep counts its stops only at 200 (17.4 s against none). With every cut counted, also those below 2 mm/s (`negligible_cut_mm_s`), Reciprocal's movers lean on the safety gap equally at every step: 346, 297 and 292 mover-seconds |
| No right-hand bias (`passing_bias` 0) | 2,129, 4,040, 4,066, 3,474 | Not the bias: without it the default step differs as much |
| The bias scaled by the speed one reaction time on, not one step on | 1,883, 2,560, 2,898, 2,596; products 58.7, 57.9, 58.1, 57.5 | The bias is a part of it. The avoidance adds it in proportion to the velocity a mover wants one step on. For a mover at rest that is one step's acceleration, 120 mm/s at 200 steps per second and 15 mm/s at 1600, so a mover in a standoff is nudged to its right eight times more weakly at 1600. The second step converted the bias for a mover at speed, where it now holds at every step |

Over 20 of the runs (`test-environment` and `4320x2400`) the avoidance was limited, by constraints it could not meet, a border or an overlap, for 744, 545 and 494 mover-seconds at 200, 400 and 800 steps per second, and two movers stood within 2 mm of each other, the clearance, for 635, 1,335 and 1,194 pair-seconds, while pairs within 4 mm are level (5,085, 5,178 and 5,317). At the default step a mover covers the clearance in one step; that movers then settle just outside it and part sooner fits these figures, and no measurement here shows it.

So under Reciprocal the growth is real, and it is the default step that is the artifact: the finer steps agree. What the sweep reports at 200 steps per second flatters Reciprocal's waiting by about half.

## Affected areas

- `labs/i4sim/tests/pressure_tests.cpp`: the step as an argument, the outcome, ten new cases.
- Docs: i4sim's test guide (suites, pressure lines, sweeps) and README (suite table, open points), the roadmap, this document and the design index.

No simulation source changes. The prototypes behind the measurements (the displacement measure, the counted cuts, the bias one reaction time on in Kinetra's `avoid_collisions`) were made in the working tree and are not in this change.

## Test plan

| Goal | Scenario | Check |
| --- | --- | --- |
| The scenarios agree between the steps | Five scenarios × Reciprocal and Improved × 200, 400, 800 and 1600 steps per second | Ten new cases in `kinetra_i4sim_pressure`, `… at every step` |
| The situation occurs at every step | The scenario's own check (a plan with the first oncoming mover, the crossing mover near the pair, the stopped mover on the target, two plans at once, both movers in the aisle) | Runs inside each of the four runs of a case; a failure names the step |
| The cases catch a rule that counts in steps | Fourteen mutations of `step_motion()`, one at a time: a setting or rule converted for 200 steps per second whatever the step | The convergence cases that fail per mutation, with every recorded line still passing (*Verification*) |
| The tolerances decide | The arrival tolerance of mover 0 in the lane-stop scenario at 0.05 s; the approach tolerance at 0.5 mm | Both lane-stop cases fail on mover 0; the Reciprocal lane-stop case fails on the approach |
| Recorded lines unchanged | The ten existing cases | Equal lines, unedited |
| Waiting under Original and Reciprocal | The sweeps and traces of *Design* | Measurements, recorded there |

Level: Targeted (test code of one module); the pull request's CI makes it Full.

## Review

- **What the cases do not reach.** Five of the fourteen mutations pass every case: the passing plan's progress distance, the stall time, the wait before a new plan, the sample time of the lane check, and the reaction time. No pressure scenario stalls, retries a plan or uses junction or corridor traffic, so the cases guard the rules their scenarios use. The profile sweep stays the check for the rest.
- **The acceleration is nearly out of reach.** A force converted as a speed (eight times too strong at 1600 steps per second) fails only the two lane-stop cases: a mover reaches its top speed in 0.017 s, so its acceleration moves an arrival by less than the tolerance.
- **Mover 0 of the lane-stop scenario.** Its plan ends as obstructed, and it drives around the stopped mover along the edge of that mover's clearance, at `y = 751` for a mover stopped at `y = 636`. When its route is planned again, at 3.87 s, it stands at `y = 751.012` at 800 steps per second and at `751.005` at 1600: the straight line to its goal is free in the first case and not in the second, which keeps two more waypoints and costs 0.15 s under Improved and 0.3 s under Reciprocal. At 3,200 steps per second (`751.022`) it is free again. The step does not decide this; a hundredth of a millimeter does. Its arrival times are 6.345, 6.295, 6.255 and 6.407 s under Improved and 6.480, 6.395, 6.325 and 6.620 s under Reciprocal.
- **Original and RVO.** The pressure scenarios without passing plans, which Original and RVO do not form, are symmetric standoffs: under Original mover 0 of the three-oncoming scenario arrives after 10.5, 14.3, 10.1 and 10.9 s at the four steps, and plain Reciprocal leaves movers short of their goals at some steps. Which way a standoff breaks is decided by rounding, so no tolerance holds, and the suite keeps to the two profiles it had.
- **Recorded lines.** `outcome()` now writes the plans through `plan_summary()`, which the convergence cases compare; the ten lines are byte for byte the earlier ones.

## Verification

On Lab `216db36` (`main`) with Kinetra `a80d6ed`, the cloud machine's four threads.

| Scenario | Command | Result |
| --- | --- | --- |
| The pressure suite | `cmake --build --preset release --target kinetra_i4sim_pressure_tests`, `./build-release/kinetra_i4sim_pressure_tests` | 20 of 20 cases, 490 assertions; the ten recorded lines are not edited |
| i4sim, every suite, with warnings | `cmake --preset dev`, the build and `ctest --preset dev -R '^kinetra_i4sim' -j4` that `tools/verify/verify_impact.py` prints | Built without a warning, with `KINETRA_LAB_WARNINGS` on and i4sim's warnings as errors; 257 of 257 in 130 s, the soak cases included. Each new case takes under a second in Debug. After the two lane-stop cases were renamed, the pressure suite again: 20 of 20 |
| Mutations of `step_motion()` | Each line below in place of the conversion, one at a time, then the pressure suite; run again on the final test code | The table below. In every mutation the ten recorded lines pass |
| The tolerances decide | `lane_stop_tolerance` with 0.05 s for mover 0; `approach_tolerance_mm` at 0.5 | Both lane-stop cases fail with "Mover 0 arrives at different times"; the Reciprocal lane-stop case fails with "The closest approach differs" |
| Formatting and docs | `clang-format --dry-run --Werror labs/i4sim/tests/pressure_tests.cpp`; `python3 external/Kinetra/tools/check_docs.py`; `check_copies.py --base origin/main` with the terms `nothing fails`, `third step`, `convergence stack`, `ten passing cases`, `kinetra_i4sim_pressure`, `waiting grow`, `still move with the step`; `git grep --recurse-submodules -n -i` for the renamed helpers and the old counts | Clean; every copy left names the new state |
| Full | The pull request's CI | Pending when this was written; the pull request records it |

Arrival time per mover in seconds, and the closest approach in millimeters, as `KINETRA_PRINT_GOLDEN=1` prints them:

| Scenario | Profile | 200 | 400 | 800 | 1600 |
| --- | --- | --- | --- | --- | --- |
| Three oncoming | Reciprocal | 8.485 6.315 7.295, 137.91 | 8.482 6.305 7.293, 137.92 | 8.481 6.304 7.291, 137.93 | 8.481 6.303 7.291, 137.90 |
| Three oncoming | Improved | 8.485 6.310 7.300, 129.00 | 8.480 6.305 7.290, 128.97 | 8.481 6.304 7.291, 128.95 | 8.479 6.303 7.291, 128.94 |
| Lane intrusion | Reciprocal | 5.635 5.635 4.515, 135.73 | 5.630 5.630 4.505, 135.67 | 5.631 5.631 4.501, 135.65 | 5.631 5.632 4.499, 135.63 |
| Lane intrusion | Improved | 5.630 5.630 4.515, 129.00 | 5.628 5.628 4.505, 128.97 | 5.629 5.629 4.500, 128.95 | 5.628 5.629 4.499, 128.94 |
| Lane stop | Reciprocal | 6.480 4.890 2.360, 119.66 | 6.395 4.875 2.355, 120.45 | 6.325 4.867 2.351, 120.38 | 6.620 4.864 2.349, 120.53 |
| Lane stop | Improved | 6.345 4.895 2.360, 114.89 | 6.295 4.875 2.353, 114.94 | 6.255 4.866 2.349, 115.03 | 6.407 4.861 2.347, 115.02 |
| Simultaneous | Reciprocal | 4.815 for all four, 137.91 | 4.805, 137.92 | 4.804, 137.93 | 4.803, 137.90 |
| Simultaneous | Improved | 4.810 for all four, 129.00 | 4.805, 128.97 | 4.804, 128.95 | 4.803, 128.94 |
| Narrow aisle | Reciprocal | 5.445 6.390, 161.46 | 5.440 6.383, 161.48 | 5.440 6.381, 161.46 | 5.439 6.381, 161.44 |
| Narrow aisle | Improved | 5.450 6.395, 150.00 | 5.440 6.383, 149.99 | 5.439 6.380, 149.98 | 5.438 6.379, 149.97 |

The mutations, each a value converted for 200 steps per second whatever the step:

| Mutation | Convergence cases that fail, of ten |
| --- | --- |
| The speed, converted only up to 400 steps per second | 10 |
| The horizon as 32 steps | 6 |
| The response time as one step | 5, the Reciprocal ones |
| Reciprocal's bias as 0.05 per step | 5, the Reciprocal ones |
| A plan's timeout in ticks | 4: lane intrusion and lane stop |
| The force converted as a speed | 2: lane stop |
| The obstruction and replanning times in ticks | 2: lane stop |
| The wait before a waiting participant drives on, in ticks | 2: lane intrusion |
| The travel speed as 0.2 per step | 1: lane stop under Improved |
| A plan's progress distance per step; the stall time, the wait before a new plan and the lane check's sample time in ticks; the reaction time as one step | 0 |

The measurements of *Design* ran `kinetra_i4sim_sweep`, Release, on sweep files of the modes and floors named there, with seeds 1 to 10 for 250 s: 30 runs per step and profile. The displacement measure, the count of every cut, the avoidance's limited time and the pairs inside the clearance were added to the sweep's run in the working tree, and the bias one reaction time on to Kinetra's `avoid_collisions`; none of that is committed. The profile sweep's own three seeds on five floors gave 62, 73, 117 and 315 mover-seconds waiting for Original and 660, 1,216, 1,183 and 1,353 for Reciprocal again.

## Pull request

Title: `test(i4sim): the pressure scenarios agree from 200 to 1600 steps per second`

Description:

> **Summary.** The third and last step of i4sim's convergence stack (roadmap *Thorough i4sim tests*). Until now nothing failed when a step did not converge: the sweeps are reports, and every recorded line runs at the default step. Each pressure scenario now also runs at 200, 400, 800 and 1600 steps per second, under Reciprocal and Improved, in a case that requires the same passing plans, arrival times within 0.05 s and a closest approach within 2 mm. And the open question of the second step is answered: the mover-seconds waiting grow at finer steps under Original because of the measure, and under Reciprocal because the movers wait half as long at the default step.
>
> **Changes.** `labs/i4sim/tests/pressure_tests.cpp`: the scenarios take the step and hold seconds, `run()` returns arrival times and the closest approach, and ten new cases compare the four steps. No simulation source changes, and the ten recorded lines are unedited. Docs: i4sim's test guide and README, the roadmap, the design.
>
> **Design.** `docs/design/2026-11-30-i4sim-convergence-checks.md`. What the checks prove was settled with the user on 2026-11-29; the tolerances, the closest approach and the 0.5 s for one mover are the author's.
>
> **Verification.** See the design's *Verification*: the pressure suite 20 of 20; i4sim's 257 CTest entries in `dev` without a warning; nine of fourteen mutations that make a rule count in steps fail a convergence case while every recorded line passes; tightened tolerances fail.
>
> **Review notes.** Mover 0 of the stopping scenario has 0.5 s: its route is planned again 0.005 to 0.012 mm from the stopped mover's clearance, and the straight line to its goal is free at 800 steps per second and not at 1600. Five rules are out of the scenarios' reach (the stall time, a plan's retry and progress distance, the lane check's sample time, the reaction time). The measurements on waiting came from prototypes that are not in the diff.
>
> **Dependencies and merge order.** None; Lab only, on the pointer `main` records.
>
> **Follow-up.** Two roadmap items under *Later*: *A waiting measure that holds at every step*, and *Reciprocal's waiting at the default step*. *Thorough i4sim tests* leaves the roadmap.

## Open points

- The sweep's waiting measure reads the speed of one step, which under Original alternates far above its threshold while a mover stands still. A measure by displacement over a window holds at every step (*Design*). Roadmap *A waiting measure that holds at every step*.
- Reciprocal waits half as long at the default step as at finer ones, and why is not known: not SAFETY STOP, in part the right-hand bias of a mover at rest, and movers stand inside each other's clearance half as long at 200 steps per second (*Design*). Roadmap *Reciprocal's waiting at the default step*.
- The route decision of the lane-stop scenario is taken a hundredth of a millimeter from a clearance boundary (*Review*); a route refined around a standing mover puts the mover that follows it exactly there.
- Five rules are out of reach of the pressure scenarios (*Review*); a scenario that stalls and one under junction or corridor traffic would reach them.
