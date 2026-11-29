# i4sim physical time step

Status: implemented · Branch: `ccr-a461d153-ujtyfb` · Related: [roadmap: thorough i4sim tests](../roadmap.md#now), [i4sim sweeps](2026-11-29-i4sim-sweeps.md), [i4sim](../../labs/i4sim/README.md)

The second step of the roadmap item *Thorough i4sim tests: parallel sweeps, a physical time step and convergence*. i4sim's motion settings and rules count in ticks: a speed is millimeters per tick, a stall is 120 ticks. This change gives them physical units, millimeters per second and seconds, and makes the length of one step a setting, `MotionSettings::steps_per_second`, with today's 200 as its default. A smaller step is then a finer simulation of the same factory instead of slower movers under faster rules, which the convergence tests of the item's third step need. At the default step every result stays exactly as it was.

## Table of contents

- [Problem](#problem)
- [Goals and non-goals](#goals-and-non-goals)
- [Decisions](#decisions)
- [Design](#design)
- [Affected areas](#affected-areas)
- [Test plan](#test-plan)
- [Verification](#verification)
- [Review](#review)
- [Pull request](#pull-request)
- [Open points](#open-points)

[Directory guide](README.md) · [Project overview](../../README.md) · [Documentation index](../README.md)

## Problem

`MotionSettings` holds the top speed in millimeters per tick (2), the acceleration in millimeters per tick squared (0.6) and the prediction horizon in ticks (32) ([simulation.h](../../labs/i4sim/include/i4sim/simulation/simulation.h)). Every rule of the simulation counts ticks: progress and stalls (`stall_ticks` 120, `obstruction_ticks` and `replan_ticks` 100, the recovery back-off of 30), DEPARTURE CHECK's wait (1200), the corridor and passing retries (120), a passing plan's timeout (240) and resume (20), a producer interaction (1000), the heatmap period (10), RIGHT OF WAY (480), MAKE WAY's stranded time (240) and timeout (1200), the shuttle pause (400), and the speed below which a mover stands (0.05 mm per tick) ([simulation_constants.h](../../labs/i4sim/include/i4sim/simulation/detail/simulation_constants.h), `motion_step.cpp`, `make_way.cpp`, `predictive_passing.cpp`, `simulation.h`). A blueprint's `tickCap`, a sweep's `ticks` and a scenario's `speed`, `force` and `horizon` are in the same units.

A tick is 5 ms only by convention: `Simulation::updates_per_second` is how many ticks one wall-clock second runs, not the length of a tick. Halving the step is therefore not possible: halving the speed slows the movers down while the stall still fires after 120 ticks, now 0.3 s. A convergence test, the same scenario at 2, 1, 0.5 and 0.25 mm per step, needs every quantity in a unit that does not depend on the step.

## Goals and non-goals

Goals:

- `MotionSettings` in physical units: `speed` in mm/s (default 400), `force` in mm/s² (24,000), `horizon` in seconds (0.16), and `steps_per_second` (200), the length of a step.
- Every rule of the simulation in seconds or mm/s, converted to steps at the current step: the list in the [problem](#problem).
- A change of `steps_per_second` through `configure_motion`, also while running, and a STEP row in the debug menu.
- The data formats in the same units: a scenario's or sweep mode's `speed`, `force`, `horizon` and a new `stepsPerSecond`; a blueprint's `timeCap` in seconds instead of `tickCap`; a sweep's `seconds` instead of `ticks`.
- At the default step, every result unchanged: the standard sweep equal run by run and event by event to `main`'s, and the golden, pressure and simulation suites unchanged.

Non-goals:

- The convergence tests themselves, the item's third step.
- An engine change. Kinetra's steering, stall detector and passing coordinator take world units per step as the caller chooses them, so Lab converts; whether they hold constants of their own that depend on the step is for the convergence tests to find.
- Statistics and counters: ticks run, waiting ticks, contact ticks, safety-stop ticks and the per-mover and per-producer tick counts stay counts of steps. The batch mode's `--ticks` and the motion benchmark's tick budget stay ticks, since they measure the rate of the code.
- `updates_per_second` stays steps per wall-clock second.

## Decisions

| Decision | Choice | Why |
| --- | --- | --- |
| Units of the motion settings | mm/s, mm/s² and seconds; positions stay millimeters | Chosen by the user on 2026-11-29 over m/s and over keeping speed per step with only the rules in seconds. Millimeters are the unit of every position, blueprint and footprint |
| Where the step is chosen | `MotionSettings::steps_per_second`, changeable through `configure_motion`, also while running, and from the debug menu | Chosen by the user over a constructor parameter fixed per run |
| Data formats | All physical: `speed`, `force`, `horizon` and `stepsPerSecond` in scenario and sweep modes; a blueprint's `timeCap` in seconds replaces `tickCap`; a sweep's `seconds` replaces `ticks` | Chosen by the user over keeping `tickCap` and over new field names next to the old ones. A blueprint with `tickCap` is refused with a message that names `timeCap`, so an old file does not run without its cap. This is a contract change of the blueprint format; the bundled blueprints change from 3,600,000 and 10,000 ticks to 18,000 and 50 seconds |
| Units inside the simulation | An internal `detail::StepMotion`, derived from `MotionSettings`, whose `speed`, `force` and `horizon` are per step and which carries every rule in steps; the components take it instead of `MotionSettings` | The engine takes per-step values, so the conversion happens once per settings change, in one function. A separate type keeps a physical `MotionSettings` from reaching a component that expects steps |
| Rounding of a duration | `max(1, round(seconds × steps_per_second))` steps | At 200 steps per second every rule gives today's count exactly; no rule shrinks to zero steps |
| Floating point of the settings | `speed`, `force` and `horizon` are `double`; the step values are computed in `double` and then stored as `float` | A whole number of steps must stay whole: in `float` arithmetic 0.3 s at 50 steps per second is 15.000001 steps, which the prediction rounds up to 16; in `double` it is 15. The defaults convert exactly either way (32, and 400/200 and 24,000/40,000 round to the floats 2 and 0.6) |
| A change of the step during a run | Velocities and accelerations of the movers are converted to the new step; every count of steps that runs across the change (progress, a stall episode, a wait, a retry, an interaction, RIGHT OF WAY) counts its earlier steps at the new length | The motion must stay continuous, or a mover would jump to twice or half its speed. Converting every count would need a hook in each component and in the engine's coordinators; the error is at most the part of one duration that ran before the change |
| Horizon limit | At most 64 steps (`longest_horizon_steps`), the limit of Kinetra's priority and tangent steering; `configure_motion` refuses `horizon × steps_per_second > 64` | The engine's limit is in steps. With the default 0.16 s horizon the finest step is 400 per second; the convergence tests need the engine's limit raised or the horizon shortened (*Open points*) |
| Range of the step | 1 to 100,000 steps per second | Wide enough for any convergence test; a step longer than a second makes no factory |
| The steering's time constants | Also seconds: the recovery steering's response time (0.005 s, one step today) and the border lookahead (0.01 s, two steps); the prediction samples every step | They describe how fast a mover reacts, not how the integration samples. The prediction's sample interval is the integration's own and stays one step |
| What stays a step | The `+1` step in the braking reach of the traffic code, and `avoid_collisions`' `dt` of one step | Both are the integration's latency of one step, not a rule |
| Playback speed | `updates_per_second` stays steps per wall-clock second; the STEP row multiplies UPS by the same factor as the step, so the factory plays at the same speed on screen | The UPS row is Lab's shared policy for all labs; real time is UPS equal to the step rate |
| Simulated time | `Simulation::time()`, in seconds: the steps run at each rate added up; a blueprint's `timeCap` ends the run at the first step whose end reaches it | The cap must hold when the step changes; at a fixed step the finishing tick is `ceil(timeCap × rate)`, the old tick cap for the bundled blueprints |
| Flow metrics | `FlowLimits::waiting_speed` in mm/s (10) and `stuck_seconds` (10) instead of `stuck_ticks` (2000) | They read the same mover speed as the simulation's waiting count, which must not change with the step |

## Design

1. **Public settings.** `MotionSettings` gets `double speed{400}, force{24000}, horizon{0.16}` and `unsigned steps_per_second{200}`. `configure_motion` refuses a speed, force or horizon that is not finite and positive, a step outside 1..100,000 and a horizon of more than 64 steps.
2. **`detail::StepMotion`.** `step_motion(settings)` returns the settings with `speed = speed / rate`, `force = force / rate²` and `horizon = horizon × rate`, each computed in `double`, and the rules as step counts from their durations in `simulation_constants.h`, now in seconds. `SimulationCore` keeps the public settings and their `StepMotion`; `Goals`, `Traffic`, `PredictivePassing`, `MotionStep`, `StallDetector`, `MakeWay`, `Production`, routing and the shuttle read the latter.
3. **A change of step.** `configure_motion` scales each mover's velocity by `old / new` and its acceleration by `(old / new)²` before it limits the velocity to the new top speed; `previous_position` settles, so drawing does not blend across the change. `time()` adds up the steps run at the old rate before it switches.
4. **Time cap.** `Blueprint::time_cap` in seconds, infinite by default. The simulation keeps the time at the last change of step and the ticks since, and finishes after the step whose end reaches the cap.
5. **Formats.** `parse_motion_settings` reads `stepsPerSecond` as a whole number and checks the horizon against the step; the blueprint reader refuses `tickCap`; the sweep reader takes `seconds` and runs each mode for `ceil(seconds × steps_per_second)` ticks.
6. **Views.** The inspector shows speed in MM/S, force in MM/S² and the horizon in S, and the step; the HUD line shows the step; the debug menu's MOTION section has a STEP row that halves or doubles the step and UPS together, and refuses a step at which the horizon would exceed 64 steps. HORIZON moves by one step.

## Affected areas

- `labs/i4sim/include/i4sim/simulation/`: `simulation.h` (settings, `time()`, constants), `flow_metrics.h`, `detail/simulation_constants.h`, `detail/step_motion.h` (new), the detail headers that take the settings.
- `labs/i4sim/src/simulation/`: the components listed above and the inspector.
- `labs/i4sim/include/i4sim/blueprint/`, `src/blueprint/`: `time_cap`, `timeCap`, `stepsPerSecond`, the shuttle restart timer in seconds.
- `labs/i4sim/blueprints/`: every bundled blueprint and showcase scene (`timeCap`; h-crossing's force and horizon).
- `labs/i4sim/src/controller.cpp`, `src/presentation/hud.cpp`: STEP row and units.
- `labs/i4sim/tests/`: sweep reader and files, motion run, the suites that set speeds, forces, horizons or tick caps.
- Docs: i4sim's README, the blueprint README, the test README, the factory architecture page, the roadmap.

## Test plan

| Goal | Scenario | Check |
| --- | --- | --- |
| Defaults unchanged | Every profile, policy and floor of the standard sweep, ten seeds | `kinetra_i4sim_sweep standard.json --events --compare` against `main`'s sweep: every column and event log equal |
| Defaults unchanged | Golden, pressure and simulation suites | `ctest -R '^i4sim'` unchanged, with no recorded value changed |
| Conversion | `step_motion` of the defaults | speed 2, force 0.6f, horizon 32 and every rule's count of today, exactly (new case) |
| Conversion | 400 steps per second | speed 1, force 0.15, horizon 64, stall 240 steps (new case) |
| Same factory at another step | A mover crosses `test-environment` at 400 steps per second | It arrives after about the same simulated time as at 200, and its top speed per step is half (new case) |
| A change while running | Switch 200 → 400 mid-drive | The mover's velocity per step halves, its speed in mm/s is the same, and `time()` adds both parts (new case) |
| Validation | Horizon over 64 steps, step 0 or above 100,000, non-finite values | `configure_motion` throws and keeps the settings (extended case) |
| Time cap | A blueprint with `timeCap` 50 at 200 and at 400 steps per second | Finishes after 10,000 and 20,000 ticks; `tickCap` is refused with a message naming `timeCap` (new cases) |
| Formats | Scenario `stepsPerSecond`, sweep `seconds` | Parsed, and refused when invalid (extended cases) |
| Menu | STEP doubles the step and UPS; refuses a step past the horizon limit | Controller case (new) |

Level: Full (logic, presentation, data files).

## Verification

At pointer `54a9e81` (Kinetra `main`), on the cloud machine (four threads):

| Goal | Command | Result |
| --- | --- | --- |
| Defaults unchanged, every profile, policy and floor | `kinetra_i4sim_sweep labs/i4sim/sweeps/standard.json --events --compare` against the same sweep built from `main` (`ac73918`) | Equal in all 400 runs and their event logs, "but for the times": once with the old `ticks` format right after the conversion, once with the final branch and `"seconds": 250` (104.8 s of a budget of 150 s) |
| Defaults unchanged, pinned runs | `ctest --preset dev -R '(^kinetra_i4sim)\|(^kinetra_capture)'`, the golden, pressure and contact (soak) suites among them | 268 of 268, soak included; no recorded value changed |
| Defaults unchanged, the showcase scenes | `capture_media.sh` for the six showcase clips | Every frame equals the committed clip but for the HUD line, which now shows the units: the scenes, h-crossing's converted force and horizon included, move exactly as before |
| Conversion, a finer step, a change while running, the time cap, validation, formats | The new cases in `simulation_tests.cpp`, `sweep_tests.cpp` and `controller_tests.cpp` | Pass. Mutations: a horizon computed in `float` (`float(horizon) * float(rate)`) fails the finer-step case (15.000001 steps for 0.3 s at 50 per second); a change of step that does not scale the velocity fails the change case (1.72 for 3.45 mm per step). A first version of both cases passed with the mutations: the default horizon converts exactly in `float` too, and a change to a finer step let the new top speed halve a mover at full speed. The cases now test 50 steps per second and a change to a coarser step first |
| Menu, HUD, drawing | `cmake --build --preset graphics` and `ctest --preset graphics -L graphics -R '(kinetra_i4sim_graphics\|kinetra_smoke:i4sim)\|(kinetra_capture_smoke)'` | 15 of 15 |
| Warnings | `dev` with `KINETRA_LAB_WARNINGS` and `-Werror` on i4sim | None |
| Docs | `check_docs.py`; `check_copies.py --base origin/main` with the old terms (`mm/tick`, `per tick`, `tick cap`, `tickCap`, `shuttle_pause_ticks`, `stall_ticks`, `departure_wait_ticks`, `right_of_way_ticks`, `stranded_ticks`, `stuck_ticks`, `longest_motion_horizon`, `horizon in ticks`, `120 ticks`, `480 ticks`, `1,200 ticks`); `git grep --recurse-submodules` for the same | Every hit read: the copies that describe the rules now give seconds, with the tick count at the default step where a measurement is quoted. Kinetra's `navigation.md` keeps "i4sim's 480 ticks", a measurement at the default step |
| Full | The pull request's CI | See the pull request |

Captures: `i4sim`, `i4sim-debug`, `i4sim-clip`, `i4sim-debug-clip` and the six `i4sim-showcase-*-clip` refreshed, since their HUD line names the units; `i4sim-preview` and `launcher` came out byte-identical and stay. `i4sim.png` and `i4sim-clip.gif` also differ on the floor: `i4sim-debug.png`, rendered from the same run, differs only in its HUD line, so the committed normal view was older than its debug twin.

## Review

The author's review of the whole diff against `main`:

- **Precision of the conversion.** `speed`, `force` and `horizon` are `double`, converted in `double` and rounded once to `float`: in `float` arithmetic a whole number of steps can come out a hair above it (15.000001 for 0.3 s at 50 per second), and the prediction would count one step more. A test pins every converted default to the old value exactly, and one the 15 steps.
- **Tests that passed a mutation.** Two of the new cases first passed with the mutation they were written against (*Verification*); both were sharpened and now fail it.
- **Traffic had no settings in its corridor recovery.** Its functions take a tick but no motion, so `Traffic::configure` now takes the `StepMotion` and keeps the stall threshold, the retry and the standing speed; `SimulationCore` calls it once in its constructor, which it did not before, so a corridor recovery has its counts before the first `configure_motion`.
- **The heatmap period.** `ticks % period == 1` never holds for a period of one step (a step of 20 per second or less); it is `(ticks - 1) % period == 0`, the same ticks at the default.
- **`steps_in` past `llround`'s range.** A `FlowLimits::stuck_seconds` of 1e300 would have been undefined; such a duration now counts as the largest number of steps.
- **The STEP row.** It changes UPS with the step, so the factory plays at the same speed on screen; a step the horizon cannot take shows *HORIZON TOO LONG FOR THIS STEP* and changes nothing.
- **What a change of step does not convert.** Counts that run across it (a stall, a wait, an interaction, a right of way) count their earlier steps at the new length. The alternative, a hook in every component and in Kinetra's coordinators, was not worth it for a setting that the convergence tests fix per run; the contract of `configure_motion` says so.
- **Applying a scenario with `stepsPerSecond`** sets the step but not UPS, so such a scene plays slower or faster than real time; no bundled scene sets it (*Open points*).

## Pull request

**feat(i4sim): a physical time step, motion in mm/s and every rule in seconds**, `ccr-a461d153-ujtyfb` → `main`.

### Summary

The second step of the roadmap item *Thorough i4sim tests*. i4sim's motion settings and rules counted ticks; they are now in millimeters per second and seconds, and the length of a step is a setting, `MotionSettings::steps_per_second` (200 by default). A smaller step is then a finer simulation of the same factory instead of slower movers under faster rules, which the convergence tests of the next step need. At the default step every result is unchanged: the standard sweep equals `main`'s in all 400 runs and their event logs. The units, the step, the change of step during a run and the data formats were decided with the user ([decisions](#decisions)).

### Changes

- `MotionSettings`: `speed` 400 mm/s, `force` 24,000 mm/s², `horizon` 0.16 s (`double`), `steps_per_second` 200; `speed_per_step`, `force_per_step`, `horizon_steps`, `steps_in`; `Simulation::time()`; `longest_horizon_steps` (64, Kinetra's limit) replaces `longest_motion_horizon`; `shuttle_pause_seconds` replaces `shuttle_pause_ticks`.
- `detail::StepMotion` and `step_motion()`: the settings per step and every rule of `simulation_constants.h`, now in seconds, as counts of steps; the components take it instead of `MotionSettings`.
- `configure_motion`: a change of step converts the movers' velocities and accelerations, keeps the time and the cap; it refuses a step outside 1..100,000 and a horizon of more than 64 steps.
- Blueprints: `timeCap` in seconds; `tickCap` refused with a message. Every bundled blueprint and test fixture converted (3,600,000 → 18,000 s, 10,000 → 50 s, 100,000 → 500 s); h-crossing's force and horizon converted.
- Scenarios and sweep modes: `speed`, `force`, `horizon` in the new units and `stepsPerSecond`; sweeps: `seconds` instead of `ticks` (`standard.json` 250 s, `smoke.json` 10 s).
- `FlowLimits`: `waiting_speed` 10 mm/s and `stuck_seconds` 10.
- Debug menu: STEP row (with UPS), HORIZON by one step, RESET PARAMETERS resets the step; inspector and HUD show mm/s, mm/s², seconds and the step.
- Tests: seven new simulation cases, one controller case, the sweep, scenario and controller cases in the new units.
- Docs: i4sim's README (units, menu, rules in seconds, open point), its test guide and blueprint guide, the factory architecture page, the roadmap (step 2 done, back to *Next* with the convergence tests), this document; ten i4sim captures refreshed.

### Verification

See [Verification](#verification): the standard sweep equal to `main`'s in every run and event log; the i4sim and capture suites 268 of 268, soak included; graphics 15 of 15; the showcase clips equal frame by frame but for the HUD line; two mutations caught, after two cases were sharpened; docs and copies checks. Full once CI passes.

### Review notes

See [Review](#review): the precision of the conversion, the two sharpened cases, Traffic's settings, the heatmap period, and what a change of step does not convert.

### Dependencies and merge order

None: Lab only, no Kinetra change and no pointer move. The blueprint format changes (`timeCap`): a blueprint with `tickCap` is refused with a message that names the fix.

### Follow-up

The convergence tests, which first need Kinetra's 64-step prediction limit raised ([open points](#open-points), roadmap *Thorough i4sim tests*).

## Open points

- Kinetra's priority and tangent steering accept at most 64 prediction steps, so with the default 0.16 s horizon the finest step is 400 per second. The convergence tests at 800 and 1600 steps per second need that limit raised, in Kinetra, or a horizon sampled every few steps.
- A scenario that sets `stepsPerSecond` does not change UPS, so in a window it plays faster or slower than real time; no bundled scene sets it. The session could scale UPS as the STEP row does.
