# i4sim convergence: a longer prediction and a convergence sweep

Status: accepted · Branch: `ccr-9ae033a3-8fxi95` (Lab), `feat/longer-prediction` (Kinetra) · Related: [physical time step](2026-11-29-i4sim-physical-time-step.md), [sweeps](2026-11-29-i4sim-sweeps.md), roadmap *Thorough i4sim tests*

The third step of the roadmap item *Thorough i4sim tests: parallel sweeps, a physical time step and convergence*: run the same factory at 2, 1, 0.5 and 0.25 mm per step (200, 400, 800 and 1600 steps per second) and tell an artifact of the step from real behavior. Kinetra's priority and tangent steering predicted at most 64 steps, so the default 0.16-second horizon stopped at 400 steps per second. This change raises that limit to 1024 steps, lets i4sim follow it, adds a convergence sweep and gives the sweep's summary the times in seconds and a breakdown per floor, so that runs at different steps compare. It is the first of a stack of three; the measurements it makes show what the next two steps fix and check.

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

- `priority_steer()` and `tangent_steer()` refuse a prediction of more than 64 steps (`external/Kinetra/src/simulation/priority_steering.cpp`, the checks `s.prediction_steps > 64` and `horizon > 64`), and i4sim copies the limit as `longest_horizon_steps` ([simulation.h](../../labs/i4sim/include/i4sim/simulation/simulation.h)). A horizon of 0.16 s is `0.16 × steps_per_second` steps, so 800 and 1600 steps per second (128 and 256 steps) were refused, by `configure_motion`, a scenario, a sweep mode and the STEP row. Nothing in Kinetra needs 64: since `priority_steer` searches an interval of steps, the prediction work per neighbor is proportional to the steps only for a neighbor that can meet the agent within the horizon.
- The sweep summary counts the time in SAFETY STOP, in contact and waiting in ticks (`safety_stop_ticks`, `contact_ticks`, `waiting_ticks` in [motion_run.h](../../labs/i4sim/tests/include/i4sim/testing/motion_run.h)), and it summarizes per mode only. Runs at 200 and 1600 steps per second then report the same seconds as counts eight times apart, and a mean over five floors hides a floor that breaks.
- A first exploration, with the limit raised locally to 1024, of 5 floors × 5 seeds × 250 s per step: from 200 to 800 steps per second the mean products stay at 46.6, 47.3 and 46.9 and the safety stops fall from 9,714 to 7,409 and 4,480, which looks like convergence with the step's artifacts going away. At 1600 they break: 30.6 products and 53,268 stops, almost all on `8640x4800`, from 500 products to 101 with 43,121 stops and 31 movers stuck at the end. With 0.04 s of horizon, 64 steps, the collapse is the same (22 products), and without SAFETY STOP the five runs touch 55,183 times; the longer prediction is not the cause, a quantity that still depends on the step is.

## Goals and non-goals

Goals:

- Kinetra's priority and tangent steering accept a prediction of up to 1024 steps, a named public constant, with the same result as before for every shorter one.
- i4sim accepts every horizon of up to 1024 steps wherever it reads one (`configure_motion`, scenarios, sweep modes, the HORIZON and STEP rows), so the default horizon runs at 200 to 6,400 steps per second.
- A convergence sweep, `labs/i4sim/sweeps/convergence.json`: the defaults at 200, 400, 800 and 1600 steps per second on the five floors of the standard sweep.
- The sweep's summary gives, per mode and per mode and floor, the seconds in SAFETY STOP, in contact and waiting, next to the counts it gives now, so two steps compare without a conversion.
- The measurements of the convergence sweep on this branch, recorded here and in i4sim's test guide.

Non-goals:

- Finding and converting what makes `8640x4800` break at 1600 steps per second: the second step of the stack.
- Checks that fail when a step does not converge: the third step, on the short pressure scenarios, per run (*Decisions*).
- Statistical thresholds on the sweep: not chosen; the sweep is a report.

## Decisions

Settled with the user on 2026-11-29, after the exploration sweep of *Problem*.

| Decision | Choice | Why |
| --- | --- | --- |
| How the limit goes | Kinetra raises it to 1024 steps in both functions, as `kinetra::longest_prediction_steps` | Chosen over no limit at all and over a Lab horizon sampled every few steps: sampling would change the prediction itself at a finer step and blur what the convergence sweep measures. 1024 steps of 0.16 s are 6,400 steps per second, twice the STEP row's finest |
| i4sim's limit | `longest_horizon_steps` is Kinetra's limit, in steps | Chosen over a limit in seconds. The HORIZON row and a scenario may then reach 5.12 s at 200 steps per second; no default changes |
| Scope | A stack of three: (1) this branch, the limit, the sweep and the report; (2) the quantities that still depend on the step, until 200 to 1600 converge; (3) the checks | Chosen over one branch and over the limit and measurement alone. The cause of the collapse at 1600 is not known yet, and each step can be reviewed on its own |
| What the checks prove (step 3) | The short pressure scenarios per run, at 200, 400, 800 and 1600 steps per second: no contact, every mover arrives, and arrival times in seconds close to each other | Chosen over thresholds on the sweep's statistics and over a report alone. A run of 250 s is chaotic, so only a short scenario converges run by run |
| Report format | Seconds next to the counts in `summary.csv` and the table; `floors.csv` with the same columns per mode and floor | The counts stay for the comparison with earlier sweeps; a per-floor file shows a floor that breaks without hiding it in a mean |

## Design

### Kinetra: `longest_prediction_steps`

`steering.h` declares `inline constexpr int longest_prediction_steps = 1024;` and documents what it bounds. `priority_steer()` checks `prediction_steps` against it and `tangent_steer()` its horizon; both keep the same exception for a value above it. The prediction itself is unchanged: the interval search over steps works for any count, as the brute-force comparison shows at 256 and 1024 steps.

### i4sim: the horizon follows

`longest_horizon_steps` becomes `kinetra::longest_prediction_steps`. Every reader already checks against it: `configure_motion`, `parse_motion_settings` (scenarios and sweep modes), the HORIZON row (clamped to 1 .. the limit) and the STEP row, whose message names the limit. The STEP row's own range stays 25 to 3,200; the default 0.16 s spans 512 steps at 3,200, so the row now reaches its finest step with the default horizon, and refuses a finer step only for a horizon above 0.32 s.

### Convergence sweep and report

`labs/i4sim/sweeps/convergence.json` runs four modes, `step-200` to `step-1600`, each `{"stepsPerSecond": n}` with the other defaults, on the five floors of the standard sweep and five seeds for 250 simulated seconds: 100 runs, about 70 s on the cloud machine's four threads.

`ModeSummary` gains `blueprint` (empty for all floors), `safety_stop_seconds`, `contact_seconds` and `waiting_seconds`: each run's ticks divided by its mode's `steps_per_second`, added up. `summarize_sweep` takes a flag to summarize per mode and floor. `summary.csv` gets the three columns in seconds; the new `floors.csv` has `blueprint` after `mode` and otherwise the same columns. The table on standard output adds `stop s`, the seconds in SAFETY STOP. `--compare` reads `runs.csv` only, so it is unaffected.

## Affected areas

- Kinetra: `include/kinetra/simulation/steering.h`, `src/simulation/priority_steering.cpp`, `tests/weighted_navigation_tests.cpp`, `docs/engine/navigation.md`.
- Lab: the pointer; `labs/i4sim/include/i4sim/simulation/simulation.h`; the controller, simulation, scenario and sweep tests that pin 64 steps; `labs/i4sim/tests/sweep.cpp`, `include/i4sim/testing/sweep.h`, `sweep_main.cpp`, `sweep_tests.cpp`, `sweep_end_to_end.cmake`; `labs/i4sim/sweeps/convergence.json`.
- Docs: i4sim's README (STEP row, open point), its test guide (sweeps, time step, scenario rows), the blueprint guide (`motion.horizon`), the roadmap, this document and the design index.

## Test plan

| Goal | Scenario | Check |
| --- | --- | --- |
| Kinetra accepts 1024 and refuses more | `priority_steer` with 1024 and 1025 steps and -1; `tangent_steer` with a horizon of 1024 and 1025 | New cases in `kinetra_weighted_navigation_tests`; with the old limit in the source they fail |
| Same prediction at long horizons | Random scenes at i4sim's millimeters with 256 and 1024 steps | The brute-force comparison gains both scales; equal in every scene, with at least 5 predicted overlaps each |
| i4sim follows the limit | A horizon of 1024 steps is accepted, 1025 refused, in `configure_motion`, a scenario and a sweep mode | Updated cases in `simulation_tests`, `sweep_tests` (the messages name 1024) |
| HORIZON row | Raise the horizon past its limit | `controller_tests`: stops at 1024 steps, 5.12 s |
| STEP row | Double from 200 to 3,200 with the default horizon, then refuse 800 for a horizon of 513 steps at 400 | `controller_tests`: reaches 3,200 and stops there; refuses with "HORIZON TOO LONG FOR THIS STEP: AT MOST 1024 STEPS" |
| Report in seconds, per floor | Synthetic results at two steps | `sweep_tests`: the seconds are ticks over each mode's step; the floor summaries split the runs and add up to the mode's |
| Output files | The smoke sweep end to end | `sweep_end_to_end.cmake` also checks `floors.csv` |
| Defaults unchanged | The standard sweep at the default step against `main` | `--compare` equal in all 400 runs |

Level: Full (a Kinetra public header and the pointer).

## Review

## Verification

## Pull request

## Open points
