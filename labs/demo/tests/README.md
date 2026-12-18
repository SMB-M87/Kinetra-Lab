# Demo tests

Demo's suites, its metamorphic relations and its experiments: what each checks, how to run it, and the latest result of each experiment. The dated measurements behind those results are in the [measurement history](https://github.com/SMB-M87/Kinetra-Lab/wiki/Demo-measurement-history). Moved out of [Demo's guide](../README.md) by [#842](https://github.com/SMB-M87/Kinetra-Lab/issues/842).

## Table of contents

- [Suites](#suites)
- [Running](#running)
- [Metamorphic relations](#metamorphic-relations)
- [Experiments](#experiments)
  - [Convergence](#convergence)
  - [Paths](#paths)
  - [Flow fields](#flow-fields)
  - [Formation slots](#formation-slots)
  - [The comparison](#the-comparison)
  - [The guarantee](#the-guarantee)
  - [Tuning](#tuning)

[Demo](../README.md) · [Parent guide](../../README.md) · [Benchmark harness](../../../tools/bench/README.md) · [Documentation index](../../../docs/README.md)

## Suites

All suites but the graphics one run without a window and share [demo/testing/scenes.h](include/demo/testing/scenes.h) (target `kinetra_demo_testing`), so a class split changes the helpers, not the cases.

| Source | CTest suite | Coverage |
| --- | --- | --- |
| [crowd_characterization_tests.cpp](crowd_characterization_tests.cpp) | `kinetra_demo_crowd_characterization` | Dense idle and streamed crowds in both wander modes, pinned to recorded lines with crowd invariants every frame |
| [scene_characterization_tests.cpp](scene_characterization_tests.cpp) | `kinetra_demo_characterization` | Every authored scenario, legacy steering with every force and aid, PASSING, and the player's routes, each 2400 frames pinned to a fingerprint of the whole state plus counts of what it exercised; the SYSTEMS rows: each system off alone, every row clicked twice, PASSING off equal to its system off |
| [crowd_stability_tests.cpp](crowd_stability_tests.cpp) | `kinetra_demo_crowd` (label `soak`) | 60-second dense crowds and 100,000-tick runs: finite motion, the swept-event budget, the population kept |
| [terrain_tests.cpp](terrain_tests.cpp) | `kinetra_demo_terrain` | Streaming, population, sleep and wake, holding, both wander modes, home range, commands, detours, arrival, the player's walk, Ghost isolation, the local origin of an arrangement and Terrain's floating origin, replanning off a route |
| [application_tests.cpp](application_tests.cpp), [debug_menu_tests.cpp](debug_menu_tests.cpp), [scenario_tests.cpp](scenario_tests.cpp), [showcase_tests.cpp](showcase_tests.cpp), [world_classes_tests.cpp](world_classes_tests.cpp) | `kinetra_demo` | The frame, pause, one tick, UPS and input; slow motion at ¼ for four times the frames reaching the states of full speed; tuning; forces and aids, also refilled while paused; snapshots and trails; the menu's rows and that every one of them has a card; the scenarios; each showcase script and every showcase for 40 s; each part of the simulation on its own, and the rules in seconds at 60 to 480 ticks per second (passing's sample and progress, the overlap horizon, the wander drift, a follow script's commands) |
| [passing_tests.cpp](passing_tests.cpp) | `kinetra_demo_passing` | Plans ending on a new goal, PASSING off and `place_agents`; four pressure situations under both models, asserting outcomes |
| [snapshot_tests.cpp](snapshot_tests.cpp) | `kinetra_demo_snapshot` | The [snapshot](../../README.md#snapshots): terrain with every aid, the ten built-in scenarios and terrain at three quarters of a tick per frame, stored every 60 of 720 frames and restored beside the run, go on with the same fingerprints and the same whole state; a new simulation restores; the fingerprint follows what decides the run; damaged states and another kind or version are refused |
| [metamorphic_tests.cpp](metamorphic_tests.cpp) | `kinetra_demo_metamorphic` | Metamorphic relations (#243, steps 10 and 11): a scene scaled by a power of two runs bit for bit scaled; arranged scenes (head-on, a column, a crossing, a doorway) turned about the arena's center, moved by whole chunks and with their agents added in reverse order give each agent's arrival within 6 ticks, the same passing plans, no deep overlap and the closest approach within 0.02 units, under both models; with the local origin (#244, step 9) a move by whole chunks, 1,024 and −3,000 included, bit for bit, and a Terrain run 1,024 chunks out that rebased on its way as one that did not; the relations that fail are `finding:` cases marked `should_fail` ([relations](#metamorphic-relations)) |
| [explain_tests.cpp](explain_tests.cpp) | `kinetra_demo_explain` | Every scene, with explain mode on, the debug menu shown, an agent inspected and the settings panel open, shows nothing without a card ([On screen](../README.md#on-screen)); a first start shows neither a tour nor a hint strip, in Gravity or elsewhere (#938); the touch controls have cards and a finger makes the device touch; Space, T and V hold Demo's time in debug mode only, and the toolbar has no time buttons: SETTINGS and `?`, DEBUG beside `?` in debug mode only (#939) |
| [scene_file_tests.cpp](scene_file_tests.cpp) | `kinetra_demo_scene_file` | Every authored scene, GRAVITY to RALLY, written as a scene file and read back gives the same text and runs bit for bit as the code's world for 600 ticks, so the scene's recorded line holds for the file; the [example file](data/two-groups.json) plays within the crowd invariants; [a broken file](data/broken.json) lists all four of its problems; each limit (agents, walls, the field, radius, pause, stops, slots, lures, an unknown script or field) is a problem with its place; a layout whose script does not fit its agents throws before a world is built ([scene files](../README.md#scene-files)) |
| [presentation_tests.cpp](presentation_tests.cpp) | `kinetra_demo_graphics` (label `graphics`) | The inspector, the length and layering of arrows and routes, the aids, play by touch (the controls, the statistics line between them) |
| [bench_adapter_tests.cpp](bench_adapter_tests.cpp) | `kinetra_demo_bench_adapter` | The experiments' adapter: scenarios, variants and their faults, the geometry switches off by default and each on alone, the guarantee experiment's gates, the tick rate and its ticks and seconds, the rules in seconds at 120 ticks per second equal to the rules per tick bit for bit, a run without offsets equal to the `Application`'s, the start offsets, runs equal on one thread and on four, legs and formation, the event log, `runs.csv` and the statistics, the comparison's metrics read from a line of `runs.csv` with the objective's tiers and margins; a variant against itself equivalent on every tier, and legacy steering against reciprocal avoidance decided, through Kinetra's paired statistics ([experiments](#experiments)) |
| [bench_smoke.cmake](bench_smoke.cmake) | `kinetra_demo_bench_smoke` | The smoke experiment through `kinetra_bench` on two threads and on one, equal by runs and event logs; the comparison smoke experiment, the copy *equivalent* and legacy steering *worse* on tier 2, and two outputs of it *equivalent* by `compare`; the convergence smoke experiment, an A/A at 240 ticks per second, *equivalent* on every gate |
| [CMakeLists.txt](../CMakeLists.txt) | `kinetra_demo_arguments`, `kinetra_smoke:demo`, `kinetra_smoke:demo-scene` | Invalid `--frames`; a broken `--scene` file prints every problem and a missing one says so, both exiting with 2 before a window ([scene_exit.cmake](scene_exit.cmake)); a 120-frame start and exit, and one of the [example scene file](data/two-groups.json) |

## Running

```sh
cmake --preset release
cmake --build --preset release --target kinetra_demo_tests kinetra_demo_terrain_tests kinetra_demo_crowd_tests kinetra_demo_crowd_characterization_tests kinetra_demo_characterization_tests kinetra_demo_passing_tests kinetra_demo_metamorphic_tests
ctest --test-dir build-release -R '^kinetra_demo' -LE soak
cmake --workflow --preset graphics   # adds kinetra_demo_graphics
```

The contact response of whole bodies is tested in Kinetra (`kinetra_contact_response_tests`). Desktop feel and performance need manual checks.

## Metamorphic relations

Each lab keeps its own relations and figures here; what a metamorphic relation is and how the harness runs one is in the [benchmark harness](../../../tools/bench/README.md#metamorphic-relations).

A metamorphic relation transforms a scene and states what the run must then give ([design, D13](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#metamorphic-tests)). `metamorphic_tests.cpp` arranges scenes as the passing suite does, in the authored arena with PASSING on, and runs each as authored and transformed: turned by quarter turns about the arena's center (the frame turns with it, 28 units wide and 44 high), moved by one and two chunks (32 units each), or with the agents added in reverse order, which reverses their order in the world.

| Relation | Holds | Fails (a `finding:` case) |
| --- | --- | --- |
| Quarter, half and three quarter turns | Every scene under reciprocal avoidance, and head-on, column and crossing under legacy steering, within 0.003 units of the turned path | The doorway under legacy steering: arrivals up to 425 ticks apart and other passing plans |
| Move by whole chunks: one and two, 1,024 and −3,000 | Every scene bit for bit, the legacy doorway too, as long as the world's floats hold the layout exactly | |
| Reverse order | Every scene but the legacy doorway | The legacy doorway: an arrival 8 ticks off |

**The local origin** (#244's step 9, [#381](https://github.com/SMB-M87/Kinetra-Lab/issues/381)): `arrange()` takes its layout in world coordinates and simulates it relative to `Simulation::origin()`, the corner of the terrain chunk that holds the center of its navigation area. When the world's floats hold a layout moved by whole chunks exactly, subtracting its chunk's corner gives back the unmoved layout's coordinates without rounding, so its run is the unmoved run bit for bit, wherever it lies (the doorway's rows at 1.8 units do not once moved along y, so the suite moves it along x). Before it, scenes 32,768 units out arrived 6 to 112 ticks late, as floats stepped by 1/256 of a unit there, more than the contact slop.

In Terrain a moved run is another run, since its chunks seed its terrain. The suite takes the player 1,024 chunks out at once and by way of two stops where the origin moves (600 units east, then 625 chunks the other way): once there, both runs hold the same terrain and agents in the same simulation coordinates and run bit for bit alike, every coordinate below 512 units.

A turn by quarters only swaps and negates coordinates, which floating point does exactly, and every scene but the legacy doorway keeps to its turned path within 0.003 units; the doorway's six agents jostle under legacy steering, so its run amplifies any change in the order of the world's work. Long runs of the relations, the showcases turned, are not in the harness yet: the adapter would have to rebuild a showcase's script from its stops, and Demo has no metrics type for a verdict.

**Power-of-two scaling** is exact (#243, step 10, [D13](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#d13-which-metamorphic-relations-are-exact-gates)): `Simulation`'s `length_scale` multiplies every length and speed of the simulation itself (the world's cell, contact slop and bounce speed, the navigation's resolution and radius, the arrival distances, the route lookahead, the passing geometry, the steering's slow and stop radii, travel speed, the neighbor range), and an arranged scene with its bodies, goals, area and tuning multiplied by 2^k, the scale with them, gives every position, velocity and acceleration times 2^k and every angle, turn and passing event unchanged, bit for bit. The suite runs every scene under both models, with discs and with discs, boxes and pentagons, and the doorway with route wander, at 2^-2, 2^3 and 2^10, and finds no constant that does not scale. The rounding guards are not scaled: Kinetra derives each from the magnitudes it compares (#244, D7). The authored layouts and the generated terrain are not scaled.

## Experiments

How an experiment, a variant and an adapter work is in the [benchmark harness](../../../tools/bench/README.md#the-labs-adapters); this section is Demo's adapter and experiments.

Seeded runs are experiments of the harness, [kinetra_bench](../../../tools/bench/README.md), through Demo's adapter ([bench_adapter.h](include/demo/testing/bench_adapter.h), target `kinetra_demo_bench_adapter`): Demo's first benchmark. A run is a `Simulation` driven as `Application::advance` drives it without input (the camera follows, the world streams, one tick per frame), with the camera of a new 1280 by 800 session, the default settings but the variant's, and an observer that reads the simulation after every tick; a case checks that it gives the `Application`'s motion bit for bit. It measures [Demo's objective](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#demo), tier by tier: no deep overlap and no exhausted sweep budget, then less contact, then more legs per minute, then less waiting; and in Fleet and Swarm the formation error, which decides nothing ([comparison](#the-comparison)).

| In an experiment | For Demo |
| --- | --- |
| Scenario | A showcase by its `--scenario` name (`maze`, `doorway`, `corridor`, `crossing`, `circle`, `bottleneck`, `chaos`, `fleet`, `swarm`, `rally`), or `terrain-N`: Terrain with N initial agents (0 to 300). Gravity has no agents and is no scenario |
| Variant | The agents' motion: `{}` for the defaults, `"avoidance": "legacy"` for legacy steering instead of reciprocal avoidance, `"passing": true`, `"wander": "route"`; `"ticksPerSecond": N`, the tick rate, a whole number from 60 to 480 (120 by default, Demo's own); `"geometry": {...}`, #245's switches, each `true` or `false` and off by default: `exactPredicates`, `rotationalSweep`, `guaranteedAvoidance` ([a tick](../README.md#a-tick)); `"paths": {...}`, #247's switches, off by default: `pathSmoothing`, a method of `kinetra::PathSmoothing` by name (`"none"`, `"shortcut"`, `"funnel"`, `"catmull_rom"`, `"funnel_catmull_rom"`, `"chaikin"`, `"fillet"`), and `pathFollowing`, `"visible"` or `"pursuit"` ([paths](#paths)); `flowFields`, `true` or `false`, with `flowFieldAgents` (2 or more, 2 by default) and `flowFieldRadius` (units, 4 by default) ([flow fields](#flow-fields)); `slotAssignment`, `true` or `false` ([formation slots](#formation-slots)); `"motion": {...}`, `MotionTuning`'s avoidance values, each at its default unless set: `responseTime`, `lookahead`, `clearance`, `separationRadius`, `separationWeight`, `horizon` and `passingBias` ([tuning](#tuning)) |
| Seed | Chaos's roaming points and Terrain's world and crowd, as in Demo, and each showcase agent's start offset; seed 0 runs the authored scene |
| `seconds` | Simulated time at the variant's ticks per second, rounded up to a whole tick |
| `runs.csv` | `agents` at the end; `awake_agent_s`; `deep_overlaps`, pair-ticks in which two moving bodies (agents, the player, props) overlap by more than 0.01 units, and `deepest_overlap`; `sweep_exhausted`, ticks after which the world's swept-event budget was exhausted; `contact_pair_s`, pair-seconds in which two moving bodies touch (`kinetra::collide()`, through Kinetra's broad phase), and `contact_episodes`, the times a pair of them, by handle, begins to touch, split into `agent_contact_episodes` (two agents), `player_contact_episodes` (the player with any of them) and `prop_contact_episodes` (a prop with an agent or a prop); `legs` that arrived and `legs_timed_out` after their 20 seconds, and `legs_per_min`; `formation_error`, the mean distance of a Fleet or Swarm agent from its slot (zero elsewhere); `waiting_agent_s`, waiting by displacement; `avoidance_limited_agent_s`; `fingerprint`, every moving body's position and velocity after every tick; and how the agents' paths look ([paths](#paths)): `turning_per_unit`, `peak_curvature`, `path_length_ratio` over `measured_legs`, and `smoothing_fallbacks`; `route_plans_per_min`, routes planned per simulated minute by the agents and the player, and `field_builds`, flow fields built ([flow fields](#flow-fields)); `slot_error`, the mean distance of a Fleet or Swarm agent from where its slot is now, without the half second `formation_error`'s point leads by (zero elsewhere, [formation slots](#formation-slots)) |
| Output | The mean of each statistic per variant and scenario over its seeds, one column per scenario; `statistics.csv` with `--output` |
| Event log | `events/VARIANT/SCENARIO-SEED.csv`, a line per counted event: `tick,agent,event,detail`, where `event` is `arrive`, `timeout`, `deep_overlap` (no agent; `detail` the two mover indices and the depth) or `sweep_exhausted` (no agent) |

Waiting is Kinetra's `ProgressWindows` with windows of 0.1 simulated seconds and 0.01 units: an awake agent that does not hold and moves at most 0.01 units in a window waits for it, 2.5 % of its top speed, as i4sim's 10 mm/s is of 400 mm/s. A travelling agent's destination is its goal; a wanderer's is its home, since the point it aims at moves every tick, so a wanderer waits when it stands still.

| Experiment | Runs | What for |
| --- | --- | --- |
| [standard.json](../experiments/standard.json) | Every showcase and `terrain-48` (the default crowd), 30 seeds of 60 s, reciprocal avoidance | Demo's benchmark; [standard.recording.csv](../experiments/standard.recording.csv) is the refactor's check, recorded on Linux with GCC |
| [avoidance.json](../experiments/avoidance.json) | The same, reciprocal avoidance and legacy steering, with reciprocal avoidance as the `baseline` | The two avoidance models compared: legacy steering is *worse*, on tier 2 |
| [smoke.json](../experiments/smoke.json) | Corridor, Chaos, Fleet and `terrain-24`, 2 seeds of 2 s, both models | `kinetra_demo_bench_smoke`: run on two threads and on one, equal |
| [comparison-smoke.json](../experiments/comparison-smoke.json) | Bottleneck, 10 seeds of 10 s: reciprocal avoidance as the `baseline`, a copy of it and legacy steering | `kinetra_demo_bench_smoke`: the copy *equivalent*, legacy steering *worse* on tier 2, and two outputs of it equivalent by `compare` |
| [convergence.json](../experiments/convergence.json) | Every showcase and `terrain-48`, 30 seeds of 60 s, reciprocal avoidance at 60, 120 and 240 ticks per second against 480 as the `baseline`, under three `gates` | Demo's convergence check ([#244](https://github.com/SMB-M87/Kinetra-Lab/issues/244), D9; [convergence](#convergence)) |
| [guarantee-mutation.json](../experiments/guarantee-mutation.json), [guarantee-mutation-smoke.json](../experiments/guarantee-mutation-smoke.json) | Every scenario of `guarantee.json` but Swarm, 30 seeds of 60 s, and Bottleneck with two seeds: reciprocal avoidance as the `baseline`, with the guarantee, and with each of two faults in it, under its contact gate | #245's mutation check ([the guarantee](#the-guarantee)): the guarantee passes, each fault fails; the smoke is `kinetra_bench_guarantee_mutation:demo` |
| [guarantee.json](../experiments/guarantee.json) | Every showcase and `terrain-48`, 30 seeds of 60 s, reciprocal avoidance with the guarantee against without as the `baseline`, under two `gates` | #245's acceptance for Demo ([the guarantee](#the-guarantee)): no contact episode between two agents in any run, legs per minute *not worse* within 1 % |
| [paths.json](../experiments/paths.json) | Every showcase and `terrain-24`, 30 seeds of 60 s, today's routes (`grid`, the `baseline`) against `smoothed`, Demo's choice (`funnel_catmull_rom` with pursuit), under six `gates` | #247's acceptance for Demo ([paths](#paths)) |
| [flow-fields-rally.json](../experiments/flow-fields-rally.json), [flow-fields-bottleneck.json](../experiments/flow-fields-bottleneck.json) | Rally or Bottleneck, 30 seeds of 60 s, each agent's own route (`routes`, the `baseline`) against `fields`, under three `gates` each | #247's acceptance of flow fields ([flow fields](#flow-fields)) |
| [formation-slots.json](../experiments/formation-slots.json) | Fleet and Swarm, 30 seeds of 60 s, each agent's own slot with its legs (`fixed`, the `baseline`) against `assigned`, under three `gates` | #247's acceptance of slot assignment ([formation slots](#formation-slots)) |
| [motion-tuning.json](../experiments/motion-tuning.json), with [tuning/motion.json](../experiments/tuning/motion.json) | Every showcase and `terrain-48` on the held-out seeds 101–130, today's `MotionTuning` (`reciprocal`, the `baseline`) against `tuned`, the values `kinetra_bench tune` found, under three `gates` | #248's tuning acceptance for Demo ([tuning](#tuning)) |
| [paths-methods.json](../experiments/paths-methods.json) | The same scenarios and seeds, today's routes as the `baseline` against every smoothing method, each with Demo's visible route target and with pure pursuit, by Demo's objective | Every method reported ([paths](#paths)) |
| [convergence-smoke.json](../experiments/convergence-smoke.json) | Bottleneck, 10 seeds of 10 s, 240 ticks per second with the rules in seconds against an equal copy | `kinetra_demo_bench_smoke`: an A/A at another tick rate passes every gate |

```sh
cmake --build --preset release --target kinetra_bench
./build-release/kinetra_bench run labs/demo/experiments/standard.json --output /tmp/demo-refactor --events \
    --recorded labs/demo/experiments/standard.recording.csv   # must end with "Every run equals the recording"
```

**Start offsets.** Of the showcases only Chaos draws from the seed (its roaming points); the others hold their agents on arrival from the start and draw nothing, so every seed would run them alike. The adapter therefore moves each showcase agent, before the first tick, from its authored start by at most `start_offset` (0.1 world units) in a direction and by a distance drawn from the seed with Kinetra's random functions; a draw that would make the agent touch a body it did not touch, or overlap one deeper, is drawn again, and after eight draws the agent keeps its start. The benchmark so measures a family of runs near each authored scene, not the scene itself. Seed 0 keeps every authored start, and Terrain, whose world and crowd the seed makes, is never moved.

Not covered: the player's input and clicks, the debug menu's tuning, and a crowd that streams while the player walks.

### Convergence

Demo's convergence check ([#244](https://github.com/SMB-M87/Kinetra-Lab/issues/244), D9; [several gates](../../../tools/bench/README.md#gates)) runs [convergence.json](../experiments/convergence.json): every showcase and `terrain-48`, 30 seeds of 60 s, reciprocal avoidance at 60, 120 and 240 ticks per second against 480. A tick rate converges when every gate is *equivalent*: tier 1, no deep overlap or exhausted sweep, without a margin; contact episodes within 20 %; legs per minute within 1 %. Contact is gated in episodes, not pair-seconds: almost every contact between moving bodies is a touch of one tick at the contact slop's depth (about 0.001 units), and their number is level from 60 to 480 ticks per second, so pair-seconds in contact shrink with the tick by the measure alone (Terrain, 10 seeds: 29 to 33 episodes at every rate, 26 to 32 of them one tick long, 0.14 against 0.013 pair-seconds per run at 60 and 480). For the same reason the objective's tier 2 counts contact episodes since 2026-12-04 ([the comparison](#the-comparison)); pair-seconds in contact stay a descriptive column.

The contact gate stays two-sided, *equivalent* within 20 %, and does not take i4sim's one-sided [*not worse*](../../../tools/bench/README.md#gates) (checked on 2026-12-04 against the user's rule for i4sim's tier 1): it already has a margin, so it passes while both tick rates touch, and fewer episodes at a coarse tick are the touches it steps over, as above, not a gain, which a one-sided gate would pass unseen. Tier 1 is zero at every tick rate, so without a margin it passes as [0, 0].

**Latest result.** Measured on 2026-12-04 after #244's last step, 1,200 runs: *equivalent* at 240 ticks per second, *inconclusive* at 60 and 120 by the contact gate (at 60 also by legs per minute); on 100 other seeds (101–200) 120 is *equivalent* on every gate. The table, and what still differs with its replay, are in the [history](https://github.com/SMB-M87/Kinetra-Lab/wiki/Demo-measurement-history#convergence-after-244-2026-12-04).


### Paths

[#247](https://github.com/SMB-M87/Kinetra-Lab/issues/247) smooths the routes agents follow; its [acceptance](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-paths-smoothing#acceptance) is measured by [paths.json](../experiments/paths.json) with three columns per run, from `kinetra_lab::testing::PathMeasure` in Lab's shared test helpers ([path_measure.h](../../shared/tests/include/kinetra_lab/testing/path_measure.h)), which observes and changes nothing:

- **`turning_per_unit`**: the absolute changes of each agent's velocity heading, summed, over the distance it travels, in radians per world unit, over the agent-ticks of agents that follow a route (their trip had waypoints left before the tick) with the velocity above a tenth of the top speed before and after the tick. A move of the simulation's origin is added back to the displacement. Measured on routes alone, settled with the user on 2026-12-04: an agent that wanders by steering, holds or has no route turns for reasons a path does not change, so Terrain, whose agents wander by steering, has none.
- **`peak_curvature`**: the 95th percentile, by nearest rank, of a tick's heading change over its displacement, over the same ticks.
- **`path_length_ratio`**: the distance travelled on the commanded legs that ended by arrival, over the straight lines from where each began to where it ended (`measured_legs`); zero without one, as in Terrain. A leg that timed out, or whose goal the script replaced before arrival, is not measured.
- **`smoothing_fallbacks`**: spans of a smoothed route that failed the clearance test and fell back to the route's segment (`Simulation::smoothing_fallbacks()`).

Turning and peak curvature pool by log ratio over the scenarios with routes, each weighing the same, with a thousandth of a radian per unit as continuity. The experiment gates them [*better*](../../../tools/bench/README.md#gates): turning beyond 5 %, peak curvature beyond 10 % (settled with the user on 2026-12-04: turning falls only where a route decides it, so the design's 10 % for it is out of reach pooled over the scenarios, as the tables below show); path length and legs per minute *not worse* within 1 %; tier 1 *not worse* within one per run; contact episodes *not worse* within the larger of one per run and 5 %.

**Smoothing (step 5).** A trip's planner, `route_planner()` of a `RoutePlanning` ([route.h](../include/demo/world/route.h)), smooths `Navigation::path()` by `kinetra::smooth_path()` with the variant's method, over the corridor of the navigation's grid points (`TerrainStreamer::corridor_grid()`), samples half a resolution apart, a fillet of the turn radius of the top speed and acceleration, and the navigation's own clearance test. A start inside an obstacle's clearance envelope keeps the outward departure `Navigation::path()` plans, and smoothing starts where it ends: a spline through the departure's kink otherwise bowed a whole leg, and in Corridor held agents against the wall, where they could not give way. Every commanded trip, every route wander leg and the player's walk plan through it. `pathFollowing: "pursuit"` steers by `kinetra::pursuit_target()` with the same look-ahead of 2 units instead of `route_target()`. Demo's choice, settled with the user on 2026-12-04, is `funnel_catmull_rom` with pursuit; the method `none`, the default until step 13, plans as before, bit for bit.

**Latest result.** Measured on 2026-12-04, 30 seeds of 60 s: Demo's choice passes every gate, turning per unit −8.7 % [−9.3, −8.2], peak curvature −12.4 % [−13.1, −11.7], legs per minute +6.5 % [+5.9, +7.0]. The tables per scenario and per method are in the [history](https://github.com/SMB-M87/Kinetra-Lab/wiki/Demo-measurement-history#paths-demos-choice-and-every-method-2026-12-04).


### Flow fields

[#247](https://github.com/SMB-M87/Kinetra-Lab/issues/247)'s step 11 lets a crowd heading for one place share one flow field instead of a route each ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-paths-smoothing#flow-fields-for-crowds)). `FlowFields` ([flow_fields.h](../include/demo/world/flow_fields.h)), behind the variant's `flowFields`, works as follows:

- **The raster.** The fields march over a `kinetra::WeightedGrid` with one cell around each grid point of the navigation. A cell is blocked where the clearance envelope covers its point.
- **The groups.** Destination groups form around anchors, settled with the coordinator and the user on 2026-12-05. The first commanded traveller without a field anchors a group, which takes every later traveller whose goal lies within `flowFieldRadius` of the anchor's goal. A group of at least `flowFieldAgents` gets one `kinetra::DistanceField` that marches from all its goals at once ([several goals](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation#flow-fields-and-slot-tracking)).
- **Steering.** An agent steers along the field's descent with the look-ahead of a route. It plans a route of its own at the edge of the group, `flowFieldRadius` beyond the goal farthest from the anchor, or at once where it reaches a source, so the crowd spreads over the ways in. On the field it steers without a route, so local avoidance meets the terrain.
- **Lifetime.** A field lasts while its crowd arrives, and is built anew when the navigation changes.
- **D7 and the default.** A radius of zero shares a field among equal goals alone, as the design's D7 says. Off, the default until step 13, Demo plays as before, bit for bit.

The planning work is counted, so the comparison stays deterministic: `route_plans_per_min`, the routes planned by the agents and the player, and `field_builds`. Rally is the new showcase for it: forty agents cross between six pillars to a block of slots and back home. Bottleneck's sixteen mirrored homes beyond the exit form one group too.

**The gates.**

- **Bottleneck** keeps the design's acceptance: tier 1 and legs per minute *not worse*, routes planned per minute *better* beyond 10 %.
- **Rally** misses the design's throughput: one field leads its crowd through fewer of the gaps between the pillars than forty routes of their own, and no other source or radius held within 5 % ([attempts](https://github.com/SMB-M87/Kinetra-Lab/wiki/Demo-measurement-history#flow-fields-2026-12-05)). So, settled with the user on 2026-12-05, Rally's gates are tier 1 and contact episodes *not worse* and routes planned per minute *better* beyond 10 %, and its legs per minute are reported.
- **Wall time:** fewer plans do not make the ticks cheaper. A field's march and its bilinear descent per agent and tick cost more than the routes they replace in arenas this small. The wall time is reported, never a gate (D12).

**Latest result.** Measured on 2026-12-05, 30 seeds of 60 s, routes against fields: routes planned per minute −67 % in Rally and −55 % in Bottleneck, contact episodes almost gone in both; Bottleneck's legs per minute +16.0 %, Rally's −14.9 % (reported); the ticks 8 to 13 % slower. The table is in the [history](https://github.com/SMB-M87/Kinetra-Lab/wiki/Demo-measurement-history#flow-fields-2026-12-05).


### Formation slots

[#247](https://github.com/SMB-M87/Kinetra-Lab/issues/247)'s step 12 lets Fleet's and Swarm's agents take the nearest free slot and hold it by the slot's velocity ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-paths-smoothing#fleets-slots)). Off, agent i owns slot i, and every quarter second it gets a leg to its slot half a second ahead of the lure. The variant's `slotAssignment` (`PathSettings::slot_assignment`) changes three things:

- **Assignment.** At each command, `FollowScript` assigns each lure's slots to the agents of that lure by `kinetra::min_cost_assignment()`, at the squared distance from where an agent stands to where a slot is now. A new assignment replaces the old one only when it lowers the lure's total cost by more than 10 % (`reassign_margin`, the design's D8), so agents do not swap for a hair. An agent never changes lures: Fleet's two arrows stay two.
- **Tracking.** With reciprocal avoidance, the script sends no legs. Each agent holds, and `ShowcaseRunner` gives its steering the velocity of `kinetra::track_slot()`: the slot's own velocity plus `tracking_gain` (2 per second) times the offset, capped at the top speed. The slot's velocity is its displacement over a quarter second centered on now, since a lure's loop is a polyline and a rotated slot jumps at its corners. That velocity is the preferred velocity of `kinetra::avoid_collisions()`, in place of seek's, and the agent avoids the terrain itself, as a holding agent does. Its hold point follows the slot (`Agent::hold_at()`), so its goal, the inspector and a switch turned off follow it too.
- **Legacy steering** seeks a point and has no preferred velocity, so its agents keep their legs, to their assigned slots.

An agent the user commands leaves the formation until it holds, as before, and is tracked again from then on. `formation_error` stays as recorded: the distance to the point half a second ahead, the old leg's goal, which a tracking agent does not head for. `slot_error` measures the distance to the slot itself.

**The gate.** The design's gate was the formation error *better* beyond 10 %. `formation_error` cannot judge tracking: in Fleet a tracking agent stands in its slot, 1.25 units (2.5 units per second for half a second) behind the point it measures to. So, settled with the coordinator on 2026-12-05, `formation-slots.json` gates `slot_error` *better* beyond 10 %, with tier 1 and contact episodes *not worse*, and reports `formation_error`. Legs per minute fall because a tracking agent gets no legs: only the first ones, to the slots of the start, are commanded. The ticks cost the tracking velocity and the assignment per command; whether the switch turns on by default is step 13's decision.

**Latest result.** Measured on 2026-12-05, 30 seeds of 60 s, `fixed` against `assigned`: `slot_error` −49.4 % [−52.0, −46.9], *better*; contact episodes −67.1 %, *not worse*; `formation_error` −1.4 % (reported). The table is in the [history](https://github.com/SMB-M87/Kinetra-Lab/wiki/Demo-measurement-history#formation-slots-2026-12-05).


### The comparison

`kinetra_bench` judges a candidate against a baseline by Demo's objective ([the comparison](../../../tools/bench/README.md#the-comparison)), through `BenchMetrics` in [bench_adapter.h](include/demo/testing/bench_adapter.h), which reads every value from `runs.csv`: within one output when the experiment names a `baseline`, as `avoidance.json` does, and across two outputs of the same experiment with `kinetra_bench compare`. The tiers and margins were settled with the user on 2026-12-03 ([#377](https://github.com/SMB-M87/Kinetra-Lab/issues/377)); tier 2 counts contact episodes since 2026-12-04 ([#244](https://github.com/SMB-M87/Kinetra-Lab/issues/244)), as the convergence check does, since an episode counts the same at every tick rate where pair-seconds in contact shrink with the tick ([convergence](#convergence)):

| Tier | Metric | Better | Margin |
| --- | --- | --- | --- |
| 1 | `deep_overlaps_and_exhausted_sweeps`: deep overlaps in pair-ticks plus ticks with the sweep budget exhausted | lower | none |
| 2 | `contact_episodes`: the times a pair of moving bodies starts to touch | lower | 5 % of the baseline |
| 3 | `legs_per_min` | higher | 1 % |
| 4 | `waiting_agent_s`, by displacement | lower | 5 % of the baseline |

The verdict rule is the one every lab shares ([rule](../../../tools/bench/README.md#the-verdict-rule)): a tier is *worse* when its whole interval lies above zero and reaches past the margin, *better* only when it lies wholly past the negative margin, *equivalent* within the margin, and otherwise *inconclusive*, and the next tier decides. The formation error, a measure of Fleet and Swarm alone, is descriptive: the report shows it, per scenario and pooled, and it never decides, so no tier has to leave scenarios out. The other columns are descriptive too, each with its direction; the deep overlaps, exhausted sweeps and timed-out legs are listed with the rule-of-three bound when no run shows one. Legs per minute is a rate pooled by log ratio over the scenarios that have legs, each weighing the same; Terrain commands no legs, so it leaves tier 3 out, and Fleet's and Swarm's thousands of legs per minute do not outweigh the other showcases' tens (settled with the user on 2026-12-03, [rule](../../../tools/bench/README.md#the-verdict-rule)). A seed in which one side completes no leg takes half a leg per run on both sides (`BenchMetrics::continuity`), so that it shows as a loss. An experiment may name `gates` on these tiers; Demo still refuses `warmupSeconds`. Every rate in `runs.csv` is in seconds at the run's own ticks per second; tier 1 counts pair-ticks and ticks, whose goal, zero, is the same at every tick rate.

**Contacts by pair** ([#245](https://github.com/SMB-M87/Kinetra-Lab/issues/245), step 2 of its [design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-geometry-guarantee#plan-in-pull-requests)): the guarantee covers agent pairs, so the contact episodes are split by the bodies they are between. They are descriptive columns. The guarantee's acceptance is zero agent-pair episodes in every run.

**Latest result.** The standard experiment against itself is *equivalent* on every tier; `avoidance.json` finds legacy steering *worse* on tier 2, 2.30 against 10.15 contact episodes per run. On the standard experiment, 2026-12-04, 1.88 of its 2.16 episodes per run are between two agents. The figures are in the [history](https://github.com/SMB-M87/Kinetra-Lab/wiki/Demo-measurement-history#the-comparison-2026-12-03-and-2026-12-04).


### The guarantee

[guarantee.json](../experiments/guarantee.json) is #245's acceptance for Demo ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-geometry-guarantee#acceptance), step 7): reciprocal avoidance with `guaranteedAvoidance` against without, under two gates: no contact episode between two agents in any run, an [absolute gate](../../../tools/bench/README.md#gates) (`"rule": "at_most", "limit": 0`), and legs per minute [*not worse*](../../../tools/bench/README.md#gates) within 1 %. Tier 2, every contact episode, which the acceptance asks *better*, is reported as a finding.

The switch stays off; [Open points](../README.md#open-points) has what remains.

**The mutation check** (#245, step 9): [guarantee-mutation.json](../experiments/guarantee-mutation.json) breaks the guarantee on purpose and requires the contact gate to fail. A variant turns a fault on with `"geometry": {"guaranteedAvoidance": true, "guaranteeMutation": "<name>"}` (`GeometrySettings::guarantee_mutation`, `kinetra::GuaranteeMutation`): `drop_hard_constraint` leaves out each solve's tightest hard constraint, `minimax_relaxation` relaxes the hard and ORCA planes alike, as before the guarantee. It runs `guarantee.json`'s contact gate alone over every scenario but Swarm, 30 seeds of 60 s: Swarm's authored start overlaps, outside the guarantee, and legs per minute fail on `main` already, so a check that needs the guarantee to pass can only use the gate that guards it, where it holds. CTest runs the smoke, [guarantee-mutation-smoke.json](../experiments/guarantee-mutation-smoke.json) (Bottleneck, seeds 24 and 27, where both faults touch; about 2 s in Release), as `kinetra_bench_guarantee_mutation:demo`.

**Latest result.** With Kinetra `d0a82da`, remeasured on 2026-12-04, the guarantee still **fails** both gates: agent-pair episodes 1.88 against 0.28 per run, every one in Swarm's first six ticks from its overlapping start; legs per minute −6.7 % [−7.3, −6.0]. The mutation check (2026-12-05) passes with the guarantee and fails with each fault, and the run exits 1. The switches, why the guarantee fell short, and the tables per scenario are in the [history](https://github.com/SMB-M87/Kinetra-Lab/wiki/Demo-measurement-history#the-guarantee-2026-12-04-and-2026-12-05).


### Tuning

[#248](https://github.com/SMB-M87/Kinetra-Lab/issues/248)'s step 12 tunes `MotionTuning` by `kinetra_bench tune` ([tuning](../../../tools/bench/README.md#tuning); [design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-game-theory-tuning#tuning-by-search)). The values stay a variant, `tuned` in [motion-tuning.json](../experiments/motion-tuning.json), until step 14 makes them the default with one re-recording; the defaults are untouched, so every recording holds.

[tuning/motion.json](../experiments/tuning/motion.json) searches the four values reciprocal avoidance reads, from today's: response time (0.1 to 1 s, logarithmic), horizon (0.5 to 3 s, logarithmic), clearance (0 to 0.25 units) and passing bias (0 to 0.2). Look-ahead and separation are read by legacy steering alone, so they are no direction the search could move in. The tuned metric is contact episodes, tier 2, by the best worst seed, under two constraints: no deep overlap or exhausted sweep in any run, legs per minute *not worse* within 1 %. It trains on every showcase, seeds 1–30; the showcases without contact (Doorway, Corridor, Crossing, Circle, Fleet) are not scored and judge the constraints alone. Terrain is left out: its contact episodes are all of props, which these values do not reach (27 of 30 held-out runs equal in the first tuning), so its worst seed cannot get better.

```sh
cmake --build --preset release --target kinetra_bench
./build-release/kinetra_bench tune labs/demo/experiments/tuning/motion.json --output /tmp/demo-tuning
./build-release/kinetra_bench run labs/demo/experiments/motion-tuning.json --output /tmp/demo-tuned
```

**Latest result.** Measured on 2026-12-05: on the held-out seeds `tuned` passes every gate, contact episodes −58.6 % [−63.3, −53.8] and legs per minute +0.8 % [−0.1, +1.6], with Circle and Fleet losing legs. The values it found:

| Value | Today | `tuned` |
| --- | --- | --- |
| `responseTime` (s) | 0.25 | 0.696 |
| `horizon` (s) | 1.5 | 0.517 |
| `clearance` (units) | 0.05 | 0.194 |
| `passingBias` | 0.05 | 0.059 |

The search, the table per scenario and why every showcase trains are in the [history](https://github.com/SMB-M87/Kinetra-Lab/wiki/Demo-measurement-history#tuning-2026-12-05).
