# i4sim convergence: a longer prediction and a convergence sweep

Status: implemented · Branch: `ccr-9ae033a3-8fxi95` (Lab), `feat/longer-prediction` (Kinetra) · Related: [Kinetra#93](https://github.com/SMB-M87/Kinetra/pull/93), [physical time step](2026-11-29-i4sim-physical-time-step.md), [sweeps](2026-11-29-i4sim-sweeps.md), roadmap *Thorough i4sim tests*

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
- A first exploration, before Lab `main` brought the enclosed parking places (#191), with the limit raised locally to 1024, of 5 floors × 5 seeds × 250 s per step: from 200 to 800 steps per second the mean products stay at 46.6, 47.3 and 46.9 and the safety stops fall from 9,714 to 7,409 and 4,480, which looks like convergence with the step's artifacts going away. At 1600 they break: 30.6 products and 53,268 stops, almost all on `8640x4800`, from 500 products to 101 with 43,121 stops and 31 movers stuck at the end. With 0.04 s of horizon, 64 steps, the collapse is the same (22 products), and without SAFETY STOP the five runs touch 55,183 times; the longer prediction is not the cause, a quantity that still depends on the step is.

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

`labs/i4sim/sweeps/convergence.json` runs four modes, `step-200` to `step-1600`, each `{"stepsPerSecond": n}` with the other defaults, on the five floors of the standard sweep and five seeds for 250 simulated seconds: 100 runs, about 80 s on the cloud machine's four threads.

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
| The convergence sweep is what it says | Every bundled sweep file loads; the convergence sweep's floors are the standard's and its modes differ from the defaults only in their step, 200 to 1600 | New case in `sweep_tests` |
| Defaults unchanged | The standard sweep at the default step against `main` | `--compare` equal in all 400 runs |

Level: Full (a Kinetra public header and the pointer).

## Review

The author's review of the whole diff in both repositories, against `main`:

- The STEP row's old test stopped at 400 steps per second with the default horizon. With the new limit that refusal is out of reach below 3,200, the row's own finest step, so the case now doubles to 3,200, comes back, and provokes the refusal with a horizon of 513 steps at 400. It also checks that UPS stays where it was when the row refuses.
- `simulation_core.h` still described the horizon as "at most 64 ticks", a comment from before the physical time step; it now names `longest_horizon_steps`.
- `contact_seconds` adds up pair-seconds and `waiting_seconds` mover-seconds, like the counters in ticks they come from; the header and the test guide say so, so that nobody reads them as wall time or as seconds of the run.
- `runs.csv` and `--compare` are unchanged, so a sweep of this branch compares with one of `main`, as the standard sweep below did.
- No capture changes: the HORIZON and STEP rows keep their default values, and no clip steps past 400 steps per second or past 0.32 s.

## Verification

| Scenario | Command | Result |
| --- | --- | --- |
| Kinetra, every suite | In `external/Kinetra`: `cmake --preset headless && cmake --build build-headless && ctest --test-dir build-headless -j4` | 344 of 344 pass |
| Kinetra warnings | `kinetra_weighted_navigation_tests` in a build with `-DKINETRA_WARNINGS=ON -DKINETRA_WARNINGS_AS_ERRORS=ON` | No warning |
| Kinetra mutation | The old limit of 64 left in `priority_steering.cpp` | Three cases fail: both "accepts the longest prediction" cases and the brute-force comparison at 256 and 1024 steps |
| Long horizons predict alike | The brute-force comparison | Equal in every scene; 25 of 100 scenes at 256 steps and 31 of 100 at 1024 predict an overlap |
| i4sim, every suite | `cmake --preset dev`, `cmake --build --preset dev --target` the nine i4sim targets of `verify_impact.py`, `ctest --preset dev -R '^kinetra_i4sim' -j4` | Built without a warning (`KINETRA_LAB_WARNINGS` on in `dev`); 236 of 236 CTest entries pass, in 191 s, and on the head with `main` merged 240 of 240, in 183 s |
| Report mutation | `safety_stop_seconds` divided by 200 instead of the mode's step, and the floor filter removed | The seconds case fails, 22 of its assertions |
| Defaults unchanged, every profile and policy | `kinetra_i4sim_sweep labs/i4sim/sweeps/standard.json --events`, built from Lab `main`, then the same built from this branch with `--compare` | "Every run equals the earlier sweep's, but for the times", all 400 runs and their event logs: against `main` `4b30ab5` (Kinetra `f216745`) before the merge of `main`, and again after it, against `7632850`, in 131.5 s of a budget of 150 |
| Convergence sweep | `kinetra_i4sim_sweep labs/i4sim/sweeps/convergence.json --output DIR`, Release, four threads | After the merge of `main` (`7632850`): 100 runs in 81.6 s of a budget of 120; the table below |
| Formatting and docs | `clang-format --dry-run --Werror` on every changed C++ file in both repositories; `python3 external/Kinetra/tools/check_docs.py`; `check_copies.py --base origin/main` with the terms `64 steps`, `at most 64`, `longest_horizon_steps`, `prediction limit`, `400 per second`, `summary.csv`; `git grep --recurse-submodules -n -i` for the old limit | Clean; the copies left name the new limit or the unchanged `summary.csv` |
| Full | The CI of both pull requests | Pending |

The convergence sweep per mode, 25 runs each, and the floor that breaks, on the merged head:

| Mode | Products per run | Safety stops | Seconds in SAFETY STOP | Stuck at the end | `8640x4800` products per run |
| --- | --- | --- | --- | --- | --- |
| `step-200` | 51.2 (16 to 112) | 4,720 | 60.6 | 1 | 110.0 |
| `step-400` | 51.8 (17 to 114) | 2,802 | 17.7 | 1 | 112.4 |
| `step-800` | 51.7 (17 to 114) | 2,432 | 13.0 | 7 | 112.6 |
| `step-1600` | 34.3 (16 to 62) | 8,548 | 8.7 | 5 | 23.8 |

No mode touches, and the time in SAFETY STOP falls at every finer step, as it should when a stop is an artifact of a coarse step. The other four floors keep their products at every step: `test-environment` 16.6 to 17.2 per run, `1680x960+` 17.4, `3840x2400` 59.8 to 61.0, `4320x2400` 50.6 to 52.8. `8640x4800` at 1600 breaks without the signs of a jam: 7.9 mover-seconds in SAFETY STOP, 16.4 waiting and 5 movers stuck at the end over five runs, against 12.4, 12.1 and 6 at 800, yet a fifth of the products. Before the merge of `main` the same sweep gave 46.6, 47.3, 46.9 and 30.6 products per run, and `8640x4800` broke as well (100.0 to 20.2), then with 43,121 stops and 31 movers stuck. In the exploration, a horizon of 0.04 s (64 steps) at 1600 broke `8640x4800` just the same (22 products per run), and at 200 it did not (103.2); without SAFETY STOP the same five runs touched 55,183 times. The cause is the step, not the length of the prediction.

## Pull request

Title: `feat(i4sim): a convergence sweep at 200 to 1600 steps per second, on Kinetra's longer prediction`

Description:

> **Summary.** The first of three steps toward i4sim's convergence tests (roadmap *Thorough i4sim tests*). Kinetra's priority and tangent steering now predict up to 1024 steps ([Kinetra#93](https://github.com/SMB-M87/Kinetra/pull/93)), i4sim's horizon follows, and a convergence sweep runs the defaults at 200, 400, 800 and 1600 steps per second, with the summary in seconds and per floor. From 200 to 800 the products agree, and the time in SAFETY STOP falls at every finer step; at 1600 `8640x4800` breaks, from 112.6 products per run to 23.8, while the other four floors keep theirs. Finding why is the next step.
>
> **Changes.** The pointer to Kinetra `feat/longer-prediction`; `longest_horizon_steps` is `kinetra::longest_prediction_steps` (1024), so `configure_motion`, scenarios, sweep modes and the HORIZON and STEP rows take the default horizon at up to 6,400 steps per second; `sweeps/convergence.json`; `ModeSummary` with `safety_stop_seconds`, `contact_seconds`, `waiting_seconds` and `blueprint`, `summary.csv` with three columns in seconds, a new `floors.csv`, `stop s` in the table; tests and docs for each.
>
> **Design.** `docs/design/2026-11-29-i4sim-convergence.md`; the limit, its i4sim form, the stack and what the checks of step 3 prove were settled with the user.
>
> **Verification.** See the design's *Verification*: Kinetra 344 of 344; i4sim's 240 CTest entries in `dev` on the merged head; the standard sweep equals `main`'s in all 400 runs and their event logs; the convergence sweep's table; mutations of the limit and of the report fail their cases.
>
> **Review notes.** The STEP row's refusal now needs a horizon above 0.32 s, so its case provokes it with 513 steps at 400 per second.
>
> **Dependencies and merge order.** [Kinetra#93](https://github.com/SMB-M87/Kinetra/pull/93) first, with a merge commit; then this one, with its pointer at the Kinetra branch commit it was verified with; then Kinetra's `lab-pointer` workflow opens the pointer-only pull request to the Kinetra merge commit.
>
> **Follow-up.** Step 2: what still depends on the step at 1600 steps per second. Step 3: the pressure scenarios at the four steps, per run.

## Open points

- At 1600 steps per second `8640x4800` falls from 112.6 products per run to 23.8, the only floor that does, and without a jam: little time in SAFETY STOP or waiting, few movers stuck (*Verification*). Before the merge of `main` it broke as well, then with 43,121 short safety stops. Some quantity of i4sim or Kinetra still counts in steps or in units per step; candidates are the border recovery (`border_distance` 2 and `border_strength` 10 of `PrioritySteering`, in millimeters and per step), the thresholds in `motion_step.cpp` (`length(m.forces.border) > 0.00001f`, the safety gaps in millimeters, which a mover crosses in fewer steps at a coarse step), Kinetra's own constants, and what only `8640x4800` has among the five floors. The floor's event log at 800 and 1600 (`--events`) is the first place to look. The second step of the stack, roadmap *Thorough i4sim tests*.
- The STEP row stops at 3,200 steps per second, half of what the default horizon now allows; a finer step is a sweep's business, not a menu's.
