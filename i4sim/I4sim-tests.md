# i4sim tests

The suites that pin i4sim's behavior, the demonstrations that double as fixtures, the motion benchmark and i4sim's experiments for `kinetra_bench`, each with its latest result. The module itself is explained in the [i4sim guide](I4sim); the dated measurements behind the results are in the [measurement history](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-i4sim-measurements), earlier benchmark figures in the [benchmark baselines](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-i4sim-motion-baselines).

## Table of contents

- [Suites](#suites)
- [Running](#running)
- [What the simulation suite covers](#what-the-simulation-suite-covers)
- [Golden and pressure lines](#golden-and-pressure-lines)
- [Metamorphic relations](#metamorphic-relations)
- [Controller suite](#controller-suite)
- [Graphics suite](#graphics-suite)
- [Demonstrations](#demonstrations)
- [Motion benchmark](#motion-benchmark)
- [Experiments](#experiments)
- [Blueprint fuzzing](#blueprint-fuzzing)
- [Open points](#open-points)

[Parent guide](I4sim) · [Project overview](Project-overview) · [Documentation index](Home)

## Suites

The C++ programs are doctest suites: each `TEST_CASE` is one behavior, named after its expected outcome, and CTest registers it as `<suite>:<case>` ([writing a suite](https://github.com/SMB-M87/Kinetra/wiki/Tools-testing#writing-a-doctest-suite)).

```mermaid
flowchart TD
    Logic["kinetra_i4sim_logic<br/>simulation, loaders, controller"] --> Sim["kinetra_i4sim"]
    Logic --> Golden["kinetra_i4sim_golden<br/>kinetra_i4sim_pressure<br/>kinetra_i4sim_metamorphic"]
    Logic --> Contact["kinetra_i4sim_contact"]
    Logic --> Controller["kinetra_i4sim_controller<br/>kinetra_i4sim_control"]
    Logic --> Bench["kinetra_i4sim_bench_adapter<br/>kinetra_bench"]
    Logic --> Presentation["kinetra_i4sim_presentation"]
    Presentation --> Explain["kinetra_i4sim_explain"]
    Presentation --> Graphics["kinetra_i4sim_graphics"]
```

*Takeaway:* everything except the session's composition and drawing is tested without a window, also with `KINETRA_LAB_BUILD_RUNTIME=OFF`; the explain suite needs the presentation library, not a window.

| Source | CTest suite | Purpose |
| --- | --- | --- |
| `simulation_tests.cpp` | `kinetra_i4sim` | The loaders and the simulation's rules ([coverage](#what-the-simulation-suite-covers)) |
| `snapshot_tests.cpp` | `kinetra_i4sim` | The [snapshot](Shared-diagnostics#snapshots): six scenes, the bundled `1680x960+` factory with producers and every traffic policy among them, stored after every kind of command and restored go on with the same fingerprints and the same whole state, also from a snapshot every 40 ticks; a paused or new simulation restores; a restored run keeps its report (stalls and busiest places); the fingerprint follows what decides the run; damaged states, a blueprint the loader refuses, invalid motion settings and a mover index beyond the fleet are refused. A mover waiting on the departure check restored halfway departs at the same tick (`simulation_tests.cpp`) |
| `disruption_tests.cpp` | `kinetra_i4sim` | The [disruptions](I4sim#disruptions) of the simulation, the closed aisle and the rush order among them ([coverage](#what-the-simulation-suite-covers)) |
| `golden_tests.cpp`, `pressure_tests.cpp` | `kinetra_i4sim_golden`, `kinetra_i4sim_pressure` | Whole seeded runs pinned to one line each, the safety net of every refactor ([lines](#golden-and-pressure-lines)) |
| `metamorphic_tests.cpp` | `kinetra_i4sim_metamorphic` | The pressure scenarios turned, moved and relabeled give the same plans and arrivals; the relations that fail are `finding:` cases marked `should_fail`; a floor scaled by a power of two runs bit for bit scaled ([relations](#metamorphic-relations)) |
| `contact_tests.cpp` | `kinetra_i4sim_contact` (label `soak`) | 100,000-tick runs without a contact on every bundled factory, under the fullest policy set (Reciprocal, plain A*, recovery and every traffic policy) and under each profile's defaults; products complete, SAFETY STOP stays an exception rather than the way movers stop, no mover stays stranded after MAKE WAY; plus the `test-environment` seeds that once locked, and one case at 400 steps per second, where a yielding mover locked on its way home. Before SAFETY STOP, 300,000-tick runs found contacts on `4320x2400` in nine seeds of ten (2026-11-28) |
| `controller_tests.cpp` | `kinetra_i4sim_controller` | The session's rules without a window ([suite](#controller-suite)) |
| `compare_tests.cpp` | `kinetra_i4sim_controller` | [Side by side](I4sim#side-by-side) without a window: two runs of one seed in lockstep equal two separate runs; the lockstep holds through a pause, a rate change, a restart past B's tick, a motion edit, a system switch and the workload; each choice turns exactly its own setting, and the tags name every difference; A's disruptions, a closed aisle and a rush among them, reach B at the same tick, both runs repeat on one seed, and a scheduled one is not applied twice |
| `control_tests.cpp` | `kinetra_i4sim_control` | A scripted session of the [agent channel](Shared-diagnostics#agent-channel) on `ControlledRun`: it pauses, steps, sets a debug row, runs to a tick, inspects a mover by its id and by its index (the same details), sends input, and checks every answer; a step after a run-to runs exactly its ticks |
| `explain_tests.cpp` | `kinetra_i4sim_explain` | The explain cards without a window: the blueprint screen and a running blueprint with every layer, section and policy on show nothing without a card; a first start shows neither a tour nor a hint strip once the blueprint runs (#938); every debug row has a card ([On screen](I4sim#on-screen)); the RESTART FLOOR row has a card and the touch controls hold no button, and the toolbar holds no pause button; the toolbar holds SETTINGS and `?`, DEBUG beside `?` in DEBUG MODE only, and Space, T and V leave a running blueprint running with DEBUG MODE off (#939); a tap on the debug menu or the inspector selects nothing, and one beside them does |
| `presentation_tests.cpp`, `compare_view_tests.cpp` | `kinetra_i4sim_graphics` (label `graphics`) | The session with OpenGL ([suite](#graphics-suite)); the comparison's cell, chooser (keys, click and tap at 1280x800, 844x390 and 390x844), split and measures, and both halves drawing the same picture between ticks at a low rate |
| `bench_adapter_tests.cpp` | `kinetra_i4sim_bench_adapter` | The adapter of the [experiments](#experiments): floors and variants, runs on Kinetra's runner that do not depend on the threads, event logs, the summary per variant, the comparison's metrics at each variant's step, the warm-up, and the [invariants](#invariants) with a seeded violation each; the experiment files and `kinetra_bench` itself are tested in [tools/bench](Tools-bench-change#tests) |
| `blueprint_fuzz.cpp` | `kinetra_i4sim_blueprint_fuzz:smoke` (label `fuzz`, `fuzz` preset only) | libFuzzer on the blueprint loaders: no input crashes them ([fuzzing](#blueprint-fuzzing)) |
| `relocation_tests.cmake` | `kinetra_i4sim_relocation` | The catalog found beside a relocated executable, and a usable message without it |
| `../CMakeLists.txt` | `kinetra_i4sim_arguments:*`, `kinetra_i4sim_control_session`, `kinetra_i4sim_control_record_session` and `:slow-restart`, `kinetra_i4sim_control_replay:1680x960-5`, `kinetra_i4sim_inspector_trace`, `kinetra_i4sim_benchmark_*` | A text that is no number and a number above what its option takes, each with its own words; a blueprint in a folder named outside ASCII runs; `--control-port` without a blueprint or with a window's option, and an unknown `--log-level`, are refused; the executable under `--control-port`, driven over its socket; a run recorded over it and replayed, also one restarted while paused, and the committed [record](Shared-diagnostics#run-records) replayed to tick 200; a missing record, `--replay` with `--ups`, and a relative blueprint replayed from another directory; the `--inspect` trace, by index and by id alike; the benchmark's duplicate seeds and log names |
| `run_log.cmake` | `kinetra_i4sim_arguments:run-log` | A `--ticks` run with `--log DIR` writes one file of JSON lines: `started` with the seed first, the configuration, the events at their ticks, and `ended` with the ticks run; with `i4sim.events=off` no event |

Shared test code is in [include/i4sim/testing/](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/i4sim/tests/include/i4sim/testing) (target `kinetra_i4sim_testing`): `recorder.h` (the fingerprints of the golden and pressure lines), `event_counts.h`, `motion_run.h` (one headless run, shared by the benchmark and the experiments), `invariants.h` (the [invariants](#invariants) per tick), `bench_adapter.h` (the adapter, target `kinetra_i4sim_bench_adapter`), `transform.h` (a blueprint turned, moved or relabeled, for the [metamorphic relations](#metamorphic-relations); in the adapter's target), `pressure.h` (the pressure scenarios, shared by the pressure and metamorphic suites) and `showcase.h` (paths of the catalog and of the fixtures here). The `pressure-*.json` files are the pressure suite's fixtures. `test-environment.json` is the reference's `MAS-demonstrator`, unchanged apart from its file name, `name` and cap; it left the catalog, but most suites and the benchmark run it. `touching-start.json` is `test-environment` with its second mover moved onto the first, the seeded violation of `kinetra_bench`'s end-to-end test.

## Running

```sh
cmake --preset release && cmake --build --preset release
ctest --preset release -R '^kinetra_i4sim' --output-on-failure
cmake --workflow --preset graphics   # adds kinetra_i4sim_graphics and kinetra_smoke:i4sim*
cmake --workflow --preset fuzz       # adds kinetra_i4sim_blueprint_fuzz:smoke
```

The whole build is needed: the CTest entries run the program, the benchmark and `kinetra_bench` as well as the suites.

Run one case with `ctest -R 'kinetra_i4sim:a T-junction'` or `./build-release/kinetra_i4sim_tests --test-case='a T-junction*'`. The large-factory cases dominate: in a Debug build they take minutes, and the contact suite takes about a minute in Release (label `soak`, which the `dev-fast` test preset skips). Renaming the catalog case that `relocation_tests.cmake` runs needs the same change in the script.

## What the simulation suite covers

The case names say what each requires; by area:

| Area | Covered |
| --- | --- |
| Blueprints, scenarios | The five originals load without a scenario; groups expand as in the reference; invalid input names path and cause; deeply nested JSON is an error, never a stack overflow; the six showcase scenes run tick for tick like the same setup built by hand; the H crossing's four movers swap in mirrored pairs and arrive together, out and back |
| Production | Both recipes; bounded queues; a blocked producer pauses and resumes; an interaction takes exactly its time; a product that found every producer blocked is rescheduled in the tick after one opens |
| Time step | The default step converts every rule to exactly the counts of before; a finer step keeps them in seconds; a mover reaches a far goal at every step; a change of step keeps speeds and adds up time; horizons above 1024 steps are refused |
| Goals and parking | Manual goals and their refusal reasons; enclosed parking places and holding places, never in a passage one cell wide (`FloorPlan::passage_cell`); leaving and returning beside walls and neighbors without contact or drift |
| Steering and stalls | Every profile; head-on and crossing encounters; Improved's bounded escape keeps `4320x2400` free of contacts at 200 and 1600 steps per second over 45 s; diagnostics, aids and forces change no run; the stall detector's reasons on recorded stalls |
| Traffic policies | Junction, corridor, exit pockets, corridor recovery and predictive passing in all directions, with replay, holding, switching off and their limits; parking traffic, MAKE WAY, DEPARTURE CHECK and RIGHT OF WAY on the recorded stalls they fix |
| Routes, planner off | Waypoints passed within reach with the leg beyond clear, never the last; with path planning off, the destination alone |
| SAFETY STOP at the pair time of impact | Two movers closing head-on, crossing, obliquely and corner to corner stop at the 0.05 mm gap at 200 and 1600 steps per second and move bit for bit alike listed in reverse; head-on both stop at their time of impact, elsewhere the one closing in; a closing column of five, whose cut takes several rounds, moves bit for bit alike in reverse on a `MotionBench`; a leader that a faster follower closes in on makes its whole move and the follower stops at the gap behind it; a mover the safety gap apart on one axis and a hair inside on the other, moving away on that one and toward the neighbor on this one, is cut and does not end overlapping |
| Motion tick | On a `MotionBench`, the pipeline alone gives the run of `MotionStep`, and SAFETY STOP and RIGHT OF WAY switched off as systems give the run of their setting off; in a `Simulation`, RIGHT OF WAY switched off in a run as its setting turned off then, RESOLVE CONTACTS and PREPARE ROUTES off on their own and on every catalog floor, and the trace naming them only while one is off |
| [Disruptions](I4sim#disruptions) | Applied at the next tick boundary and kept; the right click and the producer toggle recorded; the same disruption at the same tick repeats the fingerprint, and none leaves it unchanged; a failed mover stands and takes no work, and its product finishes after the repair; a scheduled one at the first boundary at or after its time, in order, ties kept; the scenario's `disruptions` parsed and checked; the recovery numbers against a brute-force evaluation of their definition, too early to compare included, and `summary.json` with the same numbers. `snapshot_tests.cpp` keeps both lists through a store and restore, several at one boundary included; `control_tests.cpp` replays `disrupt` to the same fingerprint and rejects bad arguments. `disruption_tests.cpp` adds the aisle and the rush: closing and opening recorded at the next tick, and a closed aisle and a rush on seed 7 twice to the same fingerprint; the aisle's weights and overlapping aisles; a mover inside leaves by the nearer end and no other enters; a goal refused at every closed cell until it opens; make way and corridor recovery take no route through it; a rush at the front of each queue, behind the product in process and earlier rushes, once; both through a snapshot mid-run; the scenario keys by cell and by point, a missing product skipped; the lead time in the recovery and in `summary.json` |
| Event log, metrics, export | Plan, contact and stall events; episodes; flow metrics; `summary.json`; equal runs for equal inputs |
| Large factories | `3840x2400` and `8640x4800` with route recovery, which guards the spatial query limits |

## Golden and pressure lines

`golden_tests.cpp` pins whole runs, so a restructuring cannot change behavior unnoticed. Its seeded scenarios, one case each, cover the default motion and the policies, the profiles and the traffic fixtures, and runs whose events matter (for example without SAFETY STOP, or under the relief policies with and without traffic coordination). Each must reproduce one line: what the run counts (ticks, products, contacts, ...) and a 64-bit fingerprint of every mover's position and velocity after every tick. A scenario about events also fingerprints every event of the log, so a contact, grant or trip that moves a tick or changes its reason changes the line even where the trajectory stays. The cases themselves say which scenarios there are and what each requires before it compares.

- A refactor leaves every line unchanged.
- A deliberate behavior change prints the current lines with `KINETRA_PRINT_GOLDEN=1 ./build-release/kinetra_i4sim_golden_tests` (the pressure suite likewise), updates them and explains why in the commit.
- The fingerprint needs exact floating point: Release and Debug without fast-math reproduce it.

`pressure_tests.cpp` keeps predictive passing safe under pressure, under Reciprocal and Improved, with manual goals and heatmap costs off: one mover against two oncoming, a mover crossing a passing pair, a mover stopping at a participant's exit, two simultaneous pairs, and two movers in a narrow aisle. Each case first checks that its situation occurs, then requires no contact, every mover at its goal, no stuck mover, and its recorded line ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-21-i4sim-passing-under-pressure)).

A second case per scenario runs it at 200, 400, 800 and 1600 steps per second and requires, from 400 on (settled with the user on 2026-12-04, as for the [convergence checks](#convergence-checks): 200 is reported, and its run still requires no contact, every mover at its goal and none stuck), the same plans, arrival times within 0.05 s and a closest approach within 4 mm: what two movers close in one default step at the top speed, since the closest approach is a pair's (until #244's last step 2 mm, one mover's step; Improved's lane stop then measured 2.29 mm). These cases, not the recorded lines (which run at the default step), are what fails when a rule counts in steps again; one mover of the stopping scenario has its own 0.5 s tolerance ([review](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-convergence-checks#review)). Reciprocal's seek relaxes linearly, though its overlap escape relaxes exactly: relaxed exactly, seek pulled the preferred velocity back toward the desired one 37 % more weakly per second at the default step, and the pairs passed up to 6 mm wider there, converging at first order (143.1, 140.3, 139.1 and 138.5 mm at 200 to 1600 steps per second for the three oncoming movers, against 137.9 mm at every step with linear seek).

## Metamorphic relations

What a metamorphic relation is, and how `kinetra_bench` gates one, is in the [tool](Tools-bench#metamorphic-relations) ([design, D13](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#metamorphic-tests); #243, step 11). i4sim's `transform.h` turns a blueprint by quarter turns clockwise as drawn, moves it by whole cells, or puts its movers in another order:

- **Turn.** A point (x, y) of a W by H floor goes to (H - y, x) of an H by W floor; a half turn goes at once, to (W - x, H - y). A mover model's footprint does not turn, so a quarter turn needs square movers: not the APM4230 of `3840x2400`, `4320x2400` and `8640x4800`, nor the APM4350 of the narrow aisle. Turns keep handedness, so a passing side, which a mirror would flip, stays the same.
- **Move.** The floor moves in the world by the offset, a whole number of cells: its origin (`Blueprint::origin`) moves, and its coordinates stay. i4sim simulates in floor coordinates, so a moved floor runs bit for bit as the unmoved one, near or about 2^20 mm away, where floats step by 1/8 mm (#381, design D8 of #244). Until 2026-12-04 a move added the offset to every position and grew the floor, and 2^20 mm away movers arrived up to 88 steps late.
- **Relabel.** The movers in another order: the same factory with other ties and priorities, ids kept.

`metamorphic_tests.cpp` runs each pressure scenario, under Reciprocal and Improved, on its fixture and transformed, at the default step, and requires the pressure suite's outcome and the convergence checks' tolerances between the two: the same passing plans and how they end, each mover's arrival within ten steps (0.05 s), the closest approach within 2 mm, no contact, every mover at its goal and none stuck; for the three quarter turns, the moves and the reverse order also every mover within 1 mm of its transformed path throughout, and a moved floor gives its base run bit for bit. Each report names the tick where the two runs part by more than 1 mm (`KINETRA_PRINT_GOLDEN=1`).

| Relation | Holds | Fails (a `finding:` case) |
| --- | --- | --- |
| Quarter turn | Three oncoming, simultaneous pairs, by plans and arrivals | Lane intrusion and lane stop: the plans end otherwise, arrivals up to 2.2 s apart; and every head-on pair passes on the other side from the second tick, its movers up to 200 mm (the two mirrored lanes) from their turned paths |
| Half turn | Three oncoming, simultaneous pairs, narrow aisle, by plans and arrivals | As the quarter turn |
| Three quarter turns | Every scenario of square movers, to within 0.1 mm of the turned path | |
| Move by 5 and 3 cells | Every scenario, bit for bit | |
| Move by 2^20 mm along x or y | Every scenario, bit for bit | |
| Reverse order | Every scenario, to within 0.001 mm of the path; so too with the pair time of impact (#244, step 8) | |

So which side a head-on pair passes on depends on the floor's orientation: the base and three quarter turns agree, a quarter and a half turn agree with each other. In a symmetric meeting that changes nothing but the side; where a third mover crosses the lanes, it changes the outcome.

**Power-of-two scaling** is exact (#243, step 10, [D13](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#d13-which-metamorphic-relations-are-exact-gates)): a floor with every length multiplied by 2^k, its `Blueprint::length_scale` with them, and the motion settings' speed and acceleration, the goals and `FlowLimits` multiplied alike, gives every position and velocity times 2^k and every event and count unchanged, bit for bit, by Kinetra's [relation](https://github.com/SMB-M87/Kinetra/wiki/Engine-simulation-scaling#the-exact-rule). `length_scale` multiplies every length and speed of the simulation itself: the mover footprints of `mover_spec`, `simulation_constants.h`, the components' own gaps, margins and tolerances, and the world-unit parameters i4sim passes to Kinetra (`ContactSettings`, the avoidance tolerances, `Steering`'s radii and floors, `PrioritySteering`'s push range and normal distance, `TangentSteering`, the `Navigation` radius). The suite runs every pressure scenario under every profile, and `3840x2400` with its workload and every traffic and relief policy for 120 s, at 2^-2, 2^3 and 2^10, and finds no constant that does not scale. The rounding guards are not scaled (#244, step 4): Kinetra derives its own from the magnitudes they compare, SAFETY STOP's flush among them, and the distance within which two places are the same is a `rounding_guard` of their coordinates. The exact relaxation (step 7) divides a gap by a time that depends on times alone, so it scales too; velocities are compared barring components whose square is subnormal (below 2^-63), where scaling is not exact: a gap that the exact relaxation lets decay by e^-1 per step reaches that range; positions and events are compared in full. Kinetra's `box_pair_time_of_impact` (step 8) scales by a power of two exactly, also behind a receding mover's end. SAFETY STOP's 0.001 mm border gap, sized as a rounding guard, acts as a model threshold and stays scaled: derived from the coordinates it cost Improved 4 % of its products on `4320x2400`. Both runs take their factor through a volatile, as Kinetra's suites do.

**Long runs.** In an experiment a variant may carry a `transform` object beside its motion settings: `rotate` (0, 90, 180 or 270), `translate` (`{"x": mm, "y": mm}`, whole cells of every floor) and `relabel` (`"reverse"`, or `"shuffle"`, an order drawn from the run's seed). [metamorphic.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/metamorphic.json) compares, against the floor itself under the default profile on 30 seeds of 600 s after 60 s of warm-up, the floor turned by a half, moved by 960 mm on each axis, moved by 1,049,280 mm along x, and with its movers shuffled; [metamorphic-quarter.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/metamorphic-quarter.json) turns `test-environment` and `1680x960+`, whose movers are square, by a quarter and three quarters.

**The gate.** Settled with the user on 2026-12-03: a relation on long runs holds when throughput is *equivalent* within 1 %. Both files say so with `"gates": [{"metric": "products_per_hour", "margin": 0.01}]` ([tool](Tools-bench#metamorphic-relations)): tier 2 alone decides, and only *equivalent* passes (exit 0); tiers 1 and 3, cuts and waiting, are heavy-tailed over seeds and at 30 seeds decide nothing, so they are reported, and one that is *better* or *worse* is a finding, listed in `report.md` with the worst seed per floor and its replay command, never the verdict. Measured on 2026-12-03, pooled over the floors, tier 1 without the negligible cuts:

| Candidate | Tier 1, cuts (reported) | Tier 2, products per hour (the gate) | Tier 3, waiting (reported) | Verdict |
| --- | --- | --- | --- | --- |
| Half turn | -47.8 % [-100.8, -10.0], better | -0.6 % [-1.0, -0.1], equivalent | -12.8 % [-61.3, +12.3] | equivalent; finding on tier 1 |
| Move by 960 mm | +3.2 % [-65.4, +67.3] | -0.5 % [-1.5, +0.3], inconclusive | +23.9 % [-76.4, +119.3] | inconclusive |
| Move by 2^20 mm | -28.2 % [-80.0, +11.3] | -0.2 % [-0.6, +0.2], equivalent | -29.9 % [-81.2, +2.7] | equivalent |
| Shuffled movers | -32.0 % [-87.7, +8.1] | +0.1 % [-0.3, +0.5], equivalent | -21.7 % [-92.3, +11.9] | equivalent |
| Quarter turn | +85.1 % [-18.8, +357.4] | +0.1 % [-0.4, +0.8], equivalent | +6.0 % [-21.9, +43.6] | equivalent |
| Three quarter turns | +105.0 % [-0.1, +395.8] | -0.2 % [-0.9, +0.6], equivalent | -4.7 % [-29.4, +12.1] | equivalent |

Since the floor keeps its origin, the two moves equal the floor bit for bit in every run, counts and event logs alike (checked on three seeds of 120 s); the rows above are from before. Throughput held within its 1 % margin under every transform but the near move, whose interval reaches past it, so `metamorphic.json` exits 3 and `metamorphic-quarter.json` 0. The half turn's tier 1 is the one finding at the pooled level; its worst seed, `1680x960+` seed 11, replays with `kinetra_bench run labs/i4sim/experiments/metamorphic.json --variant half-turn --scenario 1680x960+ --seed 11`. Cuts and waiting, heavy-tailed over seeds, decide nothing at 30 seeds, but where a floor shows a difference beyond chance it is a finding: turned by a half, `8640x4800` makes 1.9 % fewer products [-2.4, -1.5] (27 losses of 30) with 42 % fewer cuts; moved 2^20 mm, `4320x2400` cuts 57 % less [-63.1, -51.2] (d_z -3.3); moved by 960 mm, `3840x2400` cuts 277 % more [+3.6, +772], and seven runs of 150 end with a stuck mover against three of the floor's (a difference per run of [+0.007, +0.15]). No run of any transform violated an invariant.

## Controller suite

`controller_tests.cpp` drives `FactoryController` with the frames of a `kinetra::SyntheticInput`, in the session's order without panels (`FactoryController::run_frame`: `begin_frame`, `suspend`, `handle_input`), and reads its blueprints from the source tree.

It covers loading and failed loads, scene repeat and replay, the keys (through `i4sim::bindings()`, whose keys the case "i4sim's bindings keep today's keys" pins), the shared time keys (Space, T and V: one tick, a pause that keeps the run's state, slow motion at 1/4 reaching the states of real time in four times the frames; with debug mode off they change nothing, awaiting the start, running or paused, #939), the RUN button, the debug menu's RESTART FLOOR (it shows `R` and restarts paused at tick 0, awaiting its start, with the rate kept, #1231), the pointer, a tap (the case "a tap selects as a left click does and presses the RUN button") and goals, the camera and LOCKED, the left-button drag (the floor under the pointer stays under it, a still click pans nothing, a drag selects nothing, a drag ends LOCKED) and the right button, which pans nothing (#1075), the modal pause, every debug-menu section and row, and `BlueprintSession`, `ViewControl` and `ControllerMenu` on their own.

A failed replay cannot happen with a valid blueprint, so its case plants a goal for a missing mover through `test::SessionAccess`, a friend only this suite defines. Not covered: the session's own guard after a failed replay, which the graphics suite cannot reach.

## Graphics suite

`presentation_tests.cpp` runs the session with software OpenGL: the HUD layout (`hud_lines`), load errors over the blueprint menu, BLUEPRINTS, LAUNCHER and EXIT, the RUN button, the debug menu's rows and swatches, motion edits compared on the rendered statistics, every layer, the junction, corridor, recovery and passing overlays counted by color, the SHOWCASE page with R, which layers draw under and over the movers, the AIDS parts, where the HUD lies (`hud_place`): the full width on touch, with no touch button (#1231), a long message included, and its start held when a statistic changes width (#1156), the status strip (#1236): the selected producer and the description above the strip's lines, the strip wrapping its rows at text scale on a phone, an all-caps message turned into a sentence-case title and detail, the message card under the toolbar and inside the window until it fades, and clear of the recovery panel after a disruption, the UPS meter under the UPS value, between the strip's first two lines on desktop and a 390×844 phone, filled to reached/set and absent with the statistics off (#1233), and the [run report](I4sim#the-run-report): its numbers, P over a paused run, the REPORT button by mouse and touch, and RUN COMPLETE opening by itself once at the time cap, and the [disruption](I4sim#disruptions) chip: a click on it, B and a tap on a 390×844 phone each break the selected mover, the chip at least a finger high, inside the viewport and off the recovery panel; its labels; the recovery panel and the report's DISRUPTIONS section, "back within" and nothing finished before included; a floor tap picks an aisle, its chip closes it and the next floor tap only clears, at 390×844, 844×390 and 1280×800, while with a mover selected a floor tap picks nothing and Shift + click still sends it; the B and U chips stacked at one width, a finger high, on screen; and while comparing, a tap on A picks an aisle with its chip on A, at the same three sizes. `controller_tests.cpp` checks U on a carrying mover rushes once and does nothing alone, and the AISLE CLOSED goal message; `palette_tests.cpp` in `labs/shared` keeps the disruption color apart from the mover and route colors for every color vision.

Every frame comes from a new `kinetra::SyntheticInput` per session, and a click on a panel takes its point from the panel (`row_point`, `screen_point`); debug-menu rows are clicked by label, as the session lists them (`kinetra_lab::debug_row_point`).

`I4SIM_CAPTURE=<file.ppm>` saves a frame. Software rendering verifies drawing and input contracts, not desktop feel or performance.

## Demonstrations

The [showcase scenes](I4sim-blueprints#showcase-scenes) are the demonstrations, and the graphics suite builds the same setups through the debug menu. To compare with a policy off, switch it off in DEBUG → TRAFFIC and press R.

A blocked exit shows in [junction-crossing.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/blueprints/showcase/junction-crossing.json): pause right after it loads, send the north mover to `(900, 700)` and the west mover to `(300, 700)`, and run. Once the north mover stands, send the west mover to `(1100, 700)`: it waits before the junction and `EXIT` rises, until the blocker moves on to `(1250, 700)`. The lime reservation protects enough space to clear the zone, not the whole corridor beyond.

The two-mover showcase scenes before make way are the setups the [graphics suite](#graphics-suite) builds through the debug menu, and a test runs each scene, h-crossing included, tick for tick against that setup built by hand. The golden tests use the same goals and settings, except that their corridor-recovery run switches corridor traffic on only after 1500 ticks; a scenario has no timed steps.

## Motion benchmark

`kinetra_i4sim_motion_benchmark` (built with `BUILD_TESTING=ON`, outside CTest because it is slow) runs `test-environment`, `3840x2400` and `8640x4800` for 1,000,000 ticks each with seeds 42 and 915839214, about five minutes on the [performance](Shared-performance#i4sim) page's machine, and writes one CSV line per floor and seed:

```sh
./build-release/kinetra_i4sim_motion_benchmark --profile reciprocal --parking-traffic --junction-traffic > /tmp/i4sim.csv
```

Options: `--profile` (`improved`, `original`, `rvo`, `reciprocal`), `--planner` (`heat`, `astar`, `off`), `--ticks`, repeated `--blueprint` and `--seed`, the opt-in policies (`--recovery`, `--parking-traffic`, `--junction-traffic`, `--corridor-traffic`, `--predictive-passing`, `--make-way`, `--departure-check`, `--right-of-way`), and `--no-safety-stop`. `--events DIR` writes each run's event log as CSV; `first` and `second` name the movers (or with `border` 1 the border) of each event. Compare only runs with the same options.

| Column | Meaning |
| --- | --- |
| `completed`, `ticks` | Completed products; ticks run, fewer when the time cap ends the run |
| `contacts`, `contact_ticks`, `contact_episodes` | Contacts that started; pair-ticks in contact; contacts of one pair grouped while less than 500 ticks apart |
| `acceleration_change` | Summed changes in commanded acceleration, a diagnostic of steering activity |
| `waiting_mover_s` | Mover-seconds waiting by displacement: windows of 0.1 s in which a mover with a goal, more than 10 mm from it throughout, moved at most 1 mm ([FlowMetrics](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/flow_metrics.h)) |
| `stuck_movers`, `stuck_at_end` | Movers that went 10 s without getting 10 mm closer at least once, and at the end |
| `passing_plans`, `passing_cancelled`, `passing_contacts` | Plans formed, ended without completing, and contacts during a plan |
| `safety_stops`, `safety_stop_ticks` | SAFETY STOP's stops, and mover-ticks it cut by more than 2 mm/s (`negligible_cut_mm_s`, 0.01 mm at the default step) |
| `elapsed_ms`, `ticks_per_second` | Wall time and throughput with metrics; machine-dependent |

What the baselines established: predictive passing raises throughput without contact under Reciprocal and stays mixed under Improved; parking traffic is no universal gain; junction and corridor traffic change nothing on these floors, which have no zone the detectors accept, so the fixtures establish them. None of these runs proves freedom from contacts or starvation in general.

## Experiments

`kinetra_bench` ([tool](Tools-bench)) runs every variant × floor × seed of an experiment file in [experiments/](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/i4sim/experiments), each run its own `Simulation`, on Kinetra's runner (`--jobs`, by default one per hardware thread). i4sim's side is its adapter ([the labs' adapters](Tools-bench#the-labs-adapters)), `bench_adapter.h`: a scenario is a floor (a catalog name, `test-environment` or a path), a variant a `motion` object in the [scenario format](I4sim-blueprints#scenario-section-format), optionally with a `transform` of the floor ([relations](#metamorphic-relations)), a `numerics` object, the switches of a behavior change under study in `MotionSettings::numerics` (`NumericsSettings`; none is open since #244's last step turned its eight on and removed them, so only an empty object passes), and a `geometry` object, the switches of [#245](https://github.com/SMB-M87/Kinetra-Lab/issues/245)'s plan in `MotionSettings::geometry` (`GeometrySettings`, each a boolean, off by default: `exactPredicates`, step 3; `guaranteedAvoidance`, step 6); and a run `run_motion()` for the experiment's seconds at the variant's own step.

```sh
./build-release/kinetra_bench run labs/i4sim/experiments/standard.json --output /tmp/bench-main
./build-release/kinetra_bench run labs/i4sim/experiments/standard.json --output /tmp/bench-branch --compare /tmp/bench-main
./build-release/kinetra_bench run labs/i4sim/experiments/standard.json --output /tmp/bench-refactor --events --recorded labs/i4sim/experiments/standard.recording.csv
./build-release/kinetra_bench run labs/i4sim/experiments/standard.json --variant rvo --scenario 3840x2400 --seed 7 --output /tmp/one --events
```

`runs.csv` has the benchmark's columns per run under the names of the sweep the harness replaced (`mode` for the variant, `blueprint` for the floor), so the recording stays comparable, and after them i4sim's new metrics and invariant counts (#243, step 7); `summary.csv` per variant and `floors.csv` per variant and floor give simulated seconds, so variants at different steps compare. The options, the other files and the exit codes are the [tool's](Tools-bench#use).

| Column | Meaning |
| --- | --- |
| `safety_cuts`, `negligible_cuts` | Every cut of SAFETY STOP, in mover-ticks, and those of at most 2 mm/s, a mover flush with a neighbor or border that rounding puts a hair inside the gap; `safety_cuts - negligible_cuts = safety_stop_ticks` |
| `products_per_hour` | Products completed per simulated hour after the experiment's `warmupSeconds` |
| `waiting_mover_s` | Mover-seconds waiting by displacement after the warm-up: windows of 0.1 s of simulated time in which a mover with a goal, more than 10 mm from it throughout, moved at most 1 mm net (`FlowMetrics::waiting_by_displacement()`, Kinetra's `ProgressWindows`, D7). It holds at every step, where `waiting_ticks` reads one step's speed, which stays beside it until #244 (D8) |
| `active_goal_mover_s` | Mover-seconds with a goal after the warm-up: the time waiting is a share of |
| `overlap_violations`, `motion_violations`, `conservation_violations`, `first_violation_tick` | The [invariants](#invariants)' violations, and the tick of the first one, empty without one |
| `border_stop_ticks`, `infeasible_stop_ticks` | Of `safety_stop_ticks`, the cuts above 2 mm/s that a border made (where the move lost the most to a border; the rest a neighbor made), and those in a tick in which the mover's reciprocal avoidance was infeasible, whatever cut them: the causes of tier 1 ([#245](https://github.com/SMB-M87/Kinetra-Lab/issues/245), step 2) |
| `border_contact_ticks` | Of `contact_ticks`, those of a mover with a border |
| `infeasible_solves` | Mover-ticks in which reciprocal avoidance found no velocity that satisfies every constraint within the limits (`AvoidanceResult::feasible` false), so that its minimax relaxation let a pair close; zero under the other profiles |
| `unguarded_solves` | Mover-ticks in which guaranteed avoidance found a neighbor or border whose pair started outside the guarantee (`AvoidanceResult::unguarded`), so that it only kept the pair from closing further; zero without the guarantee |

**The comparison.** An experiment with a `baseline` compares every other variant with it, and `kinetra_bench compare` or `tools/bench/compare_with_main.sh` compares two builds ([tool](Tools-bench#the-comparison)). i4sim's metrics and objective are `BenchMetrics` in `bench_adapter.h`, read from `runs.csv` at each variant's step, so two outputs compare without running anything. The objective is the [design's](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#i4sim):

| Tier | Metric | Better | Margin |
| --- | --- | --- | --- |
| 1 | `steering_contact_s`: SAFETY STOP's cuts above `negligible_cut_mm_s` (`safety_cuts - negligible_cuts`) plus pair-ticks in contact, in mover- and pair-seconds at the variant's step: the time in which steering would have let movers touch, or let them touch | Lower | None |
| 2 | `products_per_hour`: completed products per simulated hour after the warm-up, pooled over floors by log ratio | Higher | 1 % |
| 3 | `waiting_s_per_goal_h`: mover-seconds waiting by displacement per mover-hour with a goal, after the warm-up | Lower | 5 % of the baseline |

Tier 1 leaves out the negligible cuts, a mover flush with a neighbor or border that rounding puts a hair inside the gap: they made up most cuts (on the standard experiment 69 % under Improved, 95 % under Reciprocal, 99.5 % under Original), so with no margin a variant with fewer flush cuts won tier 1 whatever its throughput. That departs from D6's every cut and was settled with the user on 2026-12-03 ([tool](Tools-bench#the-verdict-rule)). Tier 1 counts in seconds, its ticks divided by the variant's steps per second, since 2026-12-04 (settled with the user): within one step that changes no verdict, the ticks being the seconds times a constant, and across steps only seconds compare, since a cut that lasts as long counts eight times as many ticks at 1600 steps per second as at 200 ([tool](Tools-bench#the-verdict-rule)). Figures of tier 1 in ticks in the [measurement history](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-i4sim-measurements) are as measured then.

Descriptive beside them: waiting by displacement in mover-seconds, invariant violations, contacts, every cut and the negligible ones, SAFETY STOP's stops, mover-seconds in SAFETY STOP, pair-seconds in contact, contact episodes, movers stuck at the end, the change in acceleration and ticks per second, and the causes of tier 1 in seconds at the variant's step: mover-seconds in SAFETY STOP cut by a neighbor (`pair_stop_mover_s`), by a border (`border_stop_mover_s`) and after an infeasible solve (`infeasible_stop_mover_s`), pair-seconds in contact between movers (`pair_contact_s`) and with a border (`border_contact_s`), mover-seconds with an infeasible solve (`infeasible_solve_mover_s`), and mover-seconds with a pair outside the guarantee (`unguarded_solve_mover_s`).

### Invariants

Every run of an experiment checks i4sim's invariants after every tick (`InvariantChecker` in [invariants.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/tests/include/i4sim/testing/invariants.h)), against the settings the run was asked for, not those the simulation reports. A run that violates one fails: `kinetra_bench` names it, its first violation and the command that repeats it, and exits with 2.

| Invariant | Holds when | Counted in |
| --- | --- | --- |
| Overlap | No two movers touch and no mover touches a border while SAFETY STOP is on: the simulation's contact search finds none (with it off, contacts are a metric) | Pair-ticks in contact |
| Motion | Positions, velocities and accelerations finite; centers on the floor; a mover that touched nothing in the tick at most at the top speed and the acceleration limit, with 1e-5 for rounding and, on the speed, the spacing of floats at the floor's far corner for the leftover a cut move takes along. A contact's impulse may exceed them for its tick | Mover-ticks |
| Conservation | Open products have distinct ids; open and completed ones are as many as the highest id opened; a mover and its product name each other; a producer's queue and its product are open products assigned to it, each in one queue | Ticks |

On the standard experiment every count is zero. A mutation that lets every 500th tick's moves skip SAFETY STOP was caught on `8640x4800` under Improved, eight runs of ten, each with its replay command, which repeated the violation alone; the adapter's tests seed one violation per invariant that a run's settings can give: the overlap of a run asked for SAFETY STOP whose simulation left it out, and the motion of a run asked for half the speed.

### Experiment files

[standard.recording.csv](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/standard.recording.csv) is the standard experiment recorded on `main` before i4sim's classes were split ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-refactor-program#i4sim)), recorded again when route recovery began to plan in millimeters (2026-12-03; only `reciprocal-relief` changed), and recorded anew with every column of `runs.csv` (2026-12-03, #243, approved by the user), so i4sim's new metrics and invariant counts are compared too; its earlier columns did not change. Every refactor runs the third command above and must end with `Every run equals the recording`; it is no CTest case because it takes about two minutes. A deliberate behavior change copies the new `recording.csv` over it in the same commit and says why.

| Experiment | Runs | Purpose |
| --- | --- | --- |
| [standard.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/standard.json) | Four profiles and four policy mixes, five floors, ten seeds, 250 s: 400 runs | The refactor safety net; budget 150 s |
| [smoke.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/smoke.json) | Two variants, `test-environment`, two seeds, 10 s | The end-to-end CTest script |
| [comparison-smoke.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/comparison-smoke.json) | Original against itself and at half its speed, `test-environment`, ten seeds, 60 s | The end-to-end CTest script's comparison: the copy equivalent, half the speed worse on throughput (its tier 1 is zero in every run, as Original's only cuts, four in two seeds of ten, are negligible, so it is equivalent and passes) |
| [original-reciprocal.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/original-reciprocal.json) | Original as the baseline and Reciprocal, five floors, 30 seeds, 600 s with 60 s of warm-up (D5): 300 runs | A known difference: Reciprocal is worse, on every tier |
| [departure-check.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/departure-check.json), [departure-check-improved.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/departure-check-improved.json) | Reciprocal, and Improved, with DEPARTURE CHECK as the baseline and without, the same floors, seeds and warm-up | What the check still changes: why it stays ([#374](https://github.com/SMB-M87/Kinetra-Lab/issues/374), [figures](#departure-check)) |
| [head-on.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/head-on.json) | Reciprocal with every policy, four floors, ten seeds, 1,500 s | The head-on standstills ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-29-i4sim-head-on-standstills)) |
| [make-way.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/make-way.json) | The same on `test-environment` at 400 to 1600 steps per second, eight seeds | Movers stranded after making way ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-make-way-standstills)) |
| [metamorphic.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/metamorphic.json), [metamorphic-quarter.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/metamorphic-quarter.json) | The floor against itself turned, moved and relabeled, 30 seeds, 600 s with 60 s of warm-up: 750 and 180 runs | The [metamorphic relations](#metamorphic-relations) on long runs, gated by throughput within 1 %; budget 600 and 60 s (measured about 400 and 8 s on four threads) |
| [convergence.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/convergence.json), [convergence-reciprocal.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/convergence-reciprocal.json) | Improved, and Reciprocal, at 400 and 800 steps per second against 1600, five floors, 30 seeds, 600 s with 60 s of warm-up: 450 runs each | The [convergence checks](#convergence-checks), gated by D1 of #244; budget 1,200 and 1,800 s (measured 908 and 1,633 s on four threads) |
| [convergence-200.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/convergence-200.json), [convergence-reciprocal-200.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/convergence-reciprocal-200.json) | The same at 200 steps per second against 1600, without gates: 300 runs each | A report: the default step's distance to the reference, settled with the user on 2026-12-04 not to gate it |
| [convergence-smoke.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/convergence-smoke.json) | Reciprocal at the default step against an equal copy under the convergence gates, `test-environment`, ten seeds, 60 s | The end-to-end CTest script's A/A, which passes every gate, tier 1 *not worse* |
| [guarantee.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/guarantee.json), [guarantee-1600.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/guarantee-1600.json) | Reciprocal with SAFETY STOP at the default step as the baseline, and with the guarantee, which turns SAFETY STOP off, at 200, 400 and 800 steps per second on 30 seeds, and at 1600 on 60; five floors, 600 s with 60 s of warm-up: 600 runs each | [#245](https://github.com/SMB-M87/Kinetra-Lab/issues/245)'s acceptance, the [guarantee check](#guarantee-check); budgets 2,400 and 3,900 s (about 1,700 and 3,396 s on four threads) |
| [guarantee-mutation.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/guarantee-mutation.json), [guarantee-mutation-smoke.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/guarantee-mutation-smoke.json) | `guarantee.json` with two faults in the guarantee beside it at each step: 1,500 runs; and its smoke on two floors, two seeds of 120 s | The [mutation check](#mutation-check): the guarantee passes, each fault fails the contact gate; the smoke is `kinetra_bench_guarantee_mutation:i4sim` |
| [disruption-smoke.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/disruption-smoke.json) | Original on `test-environment` undisturbed, on `disruption-environment`, the same floor with a mover that fails at 20 s and a producer that stops at 30 s, both repaired, and on `aisle-rush-environment`, with an aisle closed from 20 s to 50 s and a product rushed at 25 s; two seeds, 70 s | A scripted [disruption](I4sim#disruptions) through the bench (`bench_adapter_tests.cpp` checks each is applied and that `summary.json` carries both recoveries) |
| [convergence-profiles.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/convergence-profiles.json) | The other profiles and policies at 200 to 1600 steps per second, three seeds | A report: products per run agree at every step ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-step-independence#verification)) |

### Convergence checks

A step converges when it is *equivalent* to the reference, 1600 steps per second, in everything the objective judges, its cuts *not worse*: settled with the user on 2026-12-03 as D1 of the [numerical foundation](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-numerical-foundation#the-convergence-check-per-lab) (#244). [convergence.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/convergence.json) and [convergence-reciprocal.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/convergence-reciprocal.json) say so with three [gates](Tools-bench#gates): tier 1 in mover-seconds, `steering_contact_s`, [not worse](Tools-bench#gates) (`"rule": "not_worse", "floor": 0.05, "relative": 0.1`: the upper end of the interval of the difference below max(0.05 mover-seconds per run, 10 % of the baseline), settled with the user on 2026-12-04; until then without a margin, so any cut failed it, and fewer cuts too); products per hour within 1 %; waiting per mover-hour with a goal within 20 %, which 30 seeds can show on a heavy-tailed metric while a factor of two still fails. Tier 1 is in seconds since its ticks grow with the step; until 2026-12-04 the objective's tier 1 counted ticks, gated here as a fourth metric `steering_contact_s` while tier 1 in ticks was reported beside it, as the dated tables in the [measurement history](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-i4sim-measurements) show. One file per profile, as an experiment has one baseline. Settled with the user on 2026-12-04: the check starts at 400 steps per second; 200, the default, is reported in [convergence-200.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/convergence-200.json) and [convergence-reciprocal-200.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/convergence-reciprocal-200.json), not gated. The pressure suite's step cases are the short-scenario level of the same check.

**Latest result.** On #244's last step, every switch on and Kinetra at `d03eb7d`, Improved's 400 and 800 are *equivalent* on every gate: tier 1 0.031 and 0.011 against 0.008 mover-seconds per run (upper ends +0.049 and +0.014 against the bound of 0.05), products −0.1 % and +0.1 % of 958.4 per hour, waiting 38.86 and 38.62 against 37.86 s per mover-hour with a goal. Reciprocal's 400 and 800 cut nothing on either side, so tier 1 is *equivalent*; its products (+0.0 % [−2.0, +1.6] and −0.1 % [−1.2, +1.0] of 863.1) and waiting (−10.7 % and −10.5 % of 170.2) are *inconclusive*. The default step, reported at Kinetra `c554fc1`, is *worse* on Improved's tier 1 (0.054 against 0.014). Wall times 1,576 and 1,683 s on four and three threads.

**Improved's chatter.** At the default step Improved's plain escape switched on and off at the edge of its look-ahead and waited about four times as long as at 1600 steps per second; it now avoids with Kinetra's bounded escape (`kinetra::SteerAvoidance::bounded_escape`), with the floor's borders as its walls. The analysis and the figures before #244's last step are in the [measurement history](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-i4sim-measurements).

### Departure check

[departure-check.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/departure-check.json) and [departure-check-improved.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/departure-check-improved.json) measure what DEPARTURE CHECK ([traffic policies](I4sim#traffic-policies)) still changes, each profile without the check against itself with it.

**Latest result.** Measured with `kinetra_bench` on 30 seeds of 600 s with 60 s of warm-up on the five standard floors, each profile without the check against itself with it:

| Without the check, against with it | Tier 1: cuts and contacts, in mover-seconds | Tier 2: products per hour | Tier 3: waiting per goal-hour | Stuck at the end, of 150 runs | Verdict |
| --- | --- | --- | --- | --- | --- |
| Reciprocal ([departure-check.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/departure-check.json)) | +0.7 % [−3.8, +5.8], inconclusive | +0.1 % [−0.3, +0.4], equivalent | −2.9 % [−5.8, 0.0], inconclusive | 13 in 10 runs, against 7 in 7 | inconclusive |
| Improved ([departure-check-improved.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/departure-check-improved.json)) | +43 % [−8, +108], inconclusive | 0.0 % [−0.4, +0.3], equivalent | +58 % [+4, +147], worse | 3, against 2 | **worse** |

No run of either has a contact or an invariant violation. Improved's loss comes from jams the check prevents: on `1680x960+` seeds 11 and 27 wait 114 and 269 mover-seconds without it against 20 and 11 with it, and seed 27 completes 37 products instead of 44.

### Guarantee check

[guarantee.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/guarantee.json) is [#245](https://github.com/SMB-M87/Kinetra-Lab/issues/245)'s acceptance for i4sim ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-geometry-guarantee)): Reciprocal with guaranteed avoidance, which turns SAFETY STOP off, at 200, 400 and 800 steps per second against Reciprocal with SAFETY STOP at the default step, five floors, 30 seeds of 600 s after 60 s of warm-up, and [guarantee-1600.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/guarantee-1600.json) the same at 1600 steps per second on 60 seeds. Two [gates](Tools-bench#gates): tier 1, `steering_contact_s`, at most 0 in every run (`"rule": "at_most", "limit": 0`), so that one contact or one cut above the negligible length fails it; and products per hour [not worse](Tools-bench#gates) than 1 % (`"floor": 0, "relative": 0.01`), at 1600 2 % (`0.02`, see the latest result). Waiting is reported.

**Latest result.** With the guarantee (`"geometry": {"guaranteedAvoidance": true}`, step 6), measured on 2026-12-05 in one build with the baseline (Kinetra `d03eb7d`), the check passes at every step, at 1600 within 2 %: tier 1 is 0 in every run, products per hour +1.2 %, +1.2 % and +1.3 % at 200, 400 and 800 steps per second, *not worse* against the baseline's 893.4, and −0.1 % [−1.9, +1.2] at 1600 on 60 seeds, *not worse* within 2 %. Waiting rises by half to nine tenths at every step (+48.5 % to +97.4 % of 94.9 s per mover-hour with a goal), as the hard constraints brake pairs that the ORCA planes alone let close; it is reported, and the waiting in dense traffic on `8640x4800` goes to [#246](https://github.com/SMB-M87/Kinetra-Lab/issues/246). Both files exit 0. The table per step, the baseline before step 6 and why 1600 is gated at 2 % are in the [measurement history](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-i4sim-measurements).

### Mutation check

A gate that never fails proves nothing, so step 9 of [#245](https://github.com/SMB-M87/Kinetra-Lab/issues/245)'s [plan](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-geometry-guarantee#plan-in-pull-requests) breaks the guarantee on purpose and requires the [guarantee check](#guarantee-check) to fail. A variant turns a fault on with `"geometry": {"guaranteedAvoidance": true, "guaranteeMutation": "<name>"}` (`GeometrySettings::guarantee_mutation`, `kinetra::GuaranteeMutation`; only with the guarantee, and set by nothing but a bench variant):

- `drop_hard_constraint`: each solve leaves out its tightest hard constraint, the one with the smallest margin; its ORCA plane stays.
- `minimax_relaxation`: the minimax relaxation over the hard and ORCA planes alike, as before the guarantee, without the check against the hard constraints.

[guarantee-mutation.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/guarantee-mutation.json) is `guarantee.json` with both faults beside the guarantee at each of its steps: the same floors, seeds, run and gates. The guaranteed variants pass both gates; each mutation makes tier 1 nonzero, fails the contact gate, and the file exits 1. It runs by hand; CTest runs its smoke, [guarantee-mutation-smoke.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/guarantee-mutation-smoke.json) (`4320x2400` and `8640x4800`, seeds 1 and 2, 120 s at the default step, about 11 s in Release), as `kinetra_bench_guarantee_mutation:i4sim`, which requires exactly that ([bench](Tools-bench#gates)). In the smoke, tier 1 per run is 0 under the guarantee, 22.4 and 0.94 mover-seconds on the two floors with the dropped constraint, and 2.16 and 0.62 with the minimax relaxation.

**Latest result.** Measured on 2026-12-05 (Kinetra `da55585`, 1,500 runs): every guaranteed variant passes both gates, and every mutation fails the contact gate at every step, with tier 1 between 24 and 197 mover-seconds per run, nearly all of it movers against borders. The table per floor is in the [measurement history](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-i4sim-measurements).

## Blueprint fuzzing

Blueprints are files a user may write, so `load_blueprint`, `load_scenario` and `parse_motion_settings` are an input boundary: every invalid input must end in a `std::runtime_error`. `blueprint_fuzz.cpp` is a [libFuzzer](https://llvm.org/docs/LibFuzzer.html) target that writes each input to a file and hands it to all three; a crash, a sanitizer report (AddressSanitizer and UndefinedBehaviorSanitizer), any other exception, a hang or a run out of memory is a finding. It only reads: it never builds a `Simulation`.

It builds only with Clang and `KINETRA_LAB_FUZZ=ON`, which the `fuzz` preset sets, headless and in Debug at `-O1`; on Ubuntu, libFuzzer and the sanitizers come with `libclang-rt-18-dev`. The preset's tests are the smoke run alone: 20 seconds from seed 1, starting from the catalog in `blueprints/` with the property names, models and values of [fuzz/blueprint.dict](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/tests/fuzz/blueprint.dict). New inputs it finds go to `blueprint-fuzz/corpus` in the build tree, so later runs start from them. CI's `fuzz` entry runs the preset on `main` and by hand, so a loader change that crashes on an input the smoke run reaches fails there; run `cmake --workflow --preset fuzz` before pushing one.

```sh
cmake --workflow --preset fuzz     # build-fuzz/: the target and its smoke run
mkdir -p fuzz-corpus fuzz-findings
./build-fuzz/kinetra_i4sim_blueprint_fuzz -jobs=4 -workers=4 -max_total_time=1200 -timeout=10 \
    -rss_limit_mb=2048 -max_len=65536 -dict=labs/i4sim/tests/fuzz/blueprint.dict \
    -artifact_prefix=fuzz-findings/ fuzz-corpus labs/i4sim/blueprints
./build-fuzz/kinetra_i4sim_blueprint_fuzz fuzz-findings/crash-<hash>   # replay one finding
```

Each job writes `fuzz-<n>.log` in the working directory; a finding is saved as `crash-`, `timeout-`, `oom-` or `leak-<hash>` under the artifact prefix. Keep the scratch corpus out of the source tree: libFuzzer adds new inputs to the first directory it is given. `-max_len` raises the input size above the largest seed (about 9 KB), up to the loader's 8 MiB.

A finding is a bug in the loaders: fix it there with a case in `simulation_tests.cpp` that writes the input, or generates it when it is large, and requires the error; a fix must not change how a valid blueprint loads. The deeply nested JSON case is such a finding: run through this target, a million nested arrays overflowed the stack, as lowering the property names recursed once per level. The fuzzer itself does not reach it under its default input sizes, so large inputs need a hand-made seed or `-max_len` with `-len_control=0`. After that fix, 3 workers × 15 minutes (2.7 million inputs up to 9 KB) and 3 × 3 minutes of inputs up to 1 MiB found nothing (2026-12-03).

## Open points

- Waiting by one step's speed (`waiting_for_progress()`) is gone since #244's last step (#243, D8): the pressure lines, the benchmark's columns and the inspector's wait rows count waiting by displacement, as the objective does. Under Original, whose velocity alternates while a mover stands, the speed missed most of the waiting at the default step (on the standard experiment 206 mover-seconds by speed against 1,231 by displacement). Reciprocal waits half as long at the default step as at finer ones, for a reason only partly known ([convergence checks](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-convergence-checks#design)).
- The invariants are checked in every run of an experiment; `kinetra_bench` has no `--no-invariants` for timing alone (they cost about a tenth of a run). Determinism across threads is checked by the end-to-end test, not per run, and the conservation invariant has no seeded violation, as no setting of a run can break it.
- Metamorphic findings ([relations](#metamorphic-relations)): a head-on pair's passing side depends on the floor's orientation; on long runs, a half turn costs `8640x4800` 1.9 % of its products. On long runs only throughput gates a relation; tiers 1 and 3 are reported, and a difference decided there is a finding (settled with the user on 2026-12-03).
- The golden lines do not reach the heatmap refresh timing or the stalled-pair cancellation of predictive passing; the pressure scenarios do not reach the stall time, a plan's retry and progress distance, the lane check's sample time or traffic's reaction time.
