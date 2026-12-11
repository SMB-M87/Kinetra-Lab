# i4sim tests

The suites that pin i4sim's behavior, the demonstrations that double as fixtures, the motion benchmark and i4sim's experiments for `kinetra_bench`. The module itself is explained in the [i4sim guide](../README.md); measurements from earlier dates are in the [benchmark baselines](https://github.com/SMB-M87/Kinetra-Lab/wiki/i4sim-motion-benchmark-baselines).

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

[Parent guide](../README.md) · [Project overview](../../../README.md) · [Documentation index](../../../docs/README.md)

## Suites

The C++ programs are doctest suites: each `TEST_CASE` is one behavior, named after its expected outcome, and CTest registers it as `<suite>:<case>` ([writing a suite](../../../external/Kinetra/docs/testing.md#writing-a-doctest-suite)).

```mermaid
flowchart TD
    Logic["kinetra_i4sim_logic<br/>simulation, loaders, controller"] --> Sim["kinetra_i4sim"]
    Logic --> Golden["kinetra_i4sim_golden<br/>kinetra_i4sim_pressure<br/>kinetra_i4sim_metamorphic"]
    Logic --> Contact["kinetra_i4sim_contact"]
    Logic --> Controller["kinetra_i4sim_controller"]
    Logic --> Bench["kinetra_i4sim_bench_adapter<br/>kinetra_bench"]
    Logic --> Presentation["kinetra_i4sim_presentation"]
    Presentation --> Graphics["kinetra_i4sim_graphics"]
```

*Takeaway:* everything except the session's composition and drawing is tested without a window, also with `KINETRA_LAB_BUILD_RUNTIME=OFF`.

| Source | CTest suite | Purpose |
| --- | --- | --- |
| `simulation_tests.cpp` | `kinetra_i4sim` | The loaders and the simulation's rules ([coverage](#what-the-simulation-suite-covers)) |
| `golden_tests.cpp`, `pressure_tests.cpp` | `kinetra_i4sim_golden`, `kinetra_i4sim_pressure` | Whole seeded runs pinned to one line each, the safety net of every refactor ([lines](#golden-and-pressure-lines)) |
| `metamorphic_tests.cpp` | `kinetra_i4sim_metamorphic` | The pressure scenarios turned, moved and relabeled give the same plans and arrivals; the relations that fail are `finding:` cases marked `should_fail`; a floor scaled by a power of two runs bit for bit scaled ([relations](#metamorphic-relations)) |
| `contact_tests.cpp` | `kinetra_i4sim_contact` (label `soak`) | 100,000-tick runs without a contact on every bundled factory, under the fullest policy set and under each profile's defaults; products complete, SAFETY STOP stays rare, no mover stays stranded after MAKE WAY; plus the `test-environment` seeds that once locked |
| `controller_tests.cpp` | `kinetra_i4sim_controller` | The session's rules without a window ([suite](#controller-suite)) |
| `explain_tests.cpp` | `kinetra_i4sim_explain` | The explain cards without a window: the blueprint screen and a running blueprint with every layer, section and policy on show nothing without a card; the tour starts once the first blueprint runs; every debug row has a card ([On screen](../README.md#on-screen)); the touch controls have cards, keep clear of the HUD's text and the hint strip, and pan, pause and restart; a tap on the debug menu or the inspector selects nothing, and one beside them does |
| `presentation_tests.cpp` | `kinetra_i4sim_graphics` (label `graphics`) | The session with OpenGL ([suite](#graphics-suite)) |
| `bench_adapter_tests.cpp` | `kinetra_i4sim_bench_adapter` | The adapter of the [experiments](#experiments): floors and variants, runs on Kinetra's runner that do not depend on the threads, event logs, the summary per variant, the comparison's metrics at each variant's step, the warm-up, and the [invariants](#invariants) with a seeded violation each; the experiment files and `kinetra_bench` itself are tested in [tools/bench](../../../tools/bench/README.md#tests) |
| `blueprint_fuzz.cpp` | `kinetra_i4sim_blueprint_fuzz:smoke` (label `fuzz`, `fuzz` preset only) | libFuzzer on the blueprint loaders: no input crashes them ([fuzzing](#blueprint-fuzzing)) |
| `relocation_tests.cmake` | `kinetra_i4sim_relocation` | The catalog found beside a relocated executable, and a usable message without it |
| `../CMakeLists.txt` | `kinetra_i4sim_arguments:*`, `kinetra_i4sim_inspector_trace`, `kinetra_i4sim_benchmark_*` | Invalid numbers on the command line; the `--inspect` trace; the benchmark's argument checks |

Shared test code is in [include/i4sim/testing/](include/i4sim/testing/) (target `kinetra_i4sim_testing`): `recorder.h` (the fingerprints of the golden and pressure lines), `event_counts.h`, `motion_run.h` (one headless run, shared by the benchmark and the experiments), `invariants.h` (the [invariants](#invariants) per tick), `bench_adapter.h` (the adapter, target `kinetra_i4sim_bench_adapter`), `transform.h` (a blueprint turned, moved or relabeled, for the [metamorphic relations](#metamorphic-relations); in the adapter's target), `pressure.h` (the pressure scenarios, shared by the pressure and metamorphic suites) and `showcase.h` (paths of the catalog and of the fixtures here). The `pressure-*.json` files are the pressure suite's fixtures. `test-environment.json` is the reference's `MAS-demonstrator`, unchanged apart from its file name, `name` and cap; it left the catalog, but most suites and the benchmark run it. `touching-start.json` is `test-environment` with its second mover moved onto the first, the seeded violation of `kinetra_bench`'s end-to-end test.

## Running

```sh
cmake --preset release
cmake --build --preset release --target kinetra_i4sim_tests kinetra_i4sim_golden_tests kinetra_i4sim_pressure_tests kinetra_i4sim_metamorphic_tests kinetra_i4sim_contact_tests kinetra_i4sim_controller_tests kinetra_i4sim kinetra_i4sim_motion_benchmark kinetra_i4sim_bench_adapter_tests kinetra_bench
ctest --preset release -R '^kinetra_i4sim' --output-on-failure
cmake --workflow --preset graphics   # adds kinetra_i4sim_graphics
```

Run one case with `ctest -R 'kinetra_i4sim:a T-junction'` or `./build-release/kinetra_i4sim_tests --test-case='a T-junction*'`. The large-factory cases dominate: in a Debug build they take minutes, and the contact suite takes about 30 seconds in Release (label `soak`, which the `dev-fast` test preset skips). The benchmark's CTest entries run its program, so build it too. Renaming the catalog case that `relocation_tests.cmake` runs needs the same change in the script.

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

A metamorphic relation transforms a floor and states what the run must then give, without knowing the right answer ([design, D13](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#metamorphic-tests); #243, step 11). `transform.h` turns a blueprint by quarter turns clockwise as drawn, moves it by whole cells, or puts its movers in another order:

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

**Power-of-two scaling** is exact (#243, step 10, [D13](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#d13-which-metamorphic-relations-are-exact-gates)): a floor with every length multiplied by 2^k, its `Blueprint::length_scale` with them, and the motion settings' speed and acceleration, the goals and `FlowLimits` multiplied alike, gives every position and velocity times 2^k and every event and count unchanged, bit for bit, by Kinetra's [relation](../../../external/Kinetra/src/simulation/README.md#power-of-two-scaling). `length_scale` multiplies every length and speed of the simulation itself: the mover footprints of `mover_spec`, `simulation_constants.h`, the components' own gaps, margins and tolerances, and the world-unit parameters i4sim passes to Kinetra (`ContactSettings`, the avoidance tolerances, `Steering`'s radii and floors, `PrioritySteering`'s push range and normal distance, `TangentSteering`, the `Navigation` radius). The suite runs every pressure scenario under every profile, and `3840x2400` with its workload and every traffic and relief policy for 120 s, at 2^-2, 2^3 and 2^10, and finds no constant that does not scale. The rounding guards are not scaled (#244, step 4): Kinetra derives its own from the magnitudes they compare, SAFETY STOP's flush among them, and the distance within which two places are the same is a `rounding_guard` of their coordinates. The exact relaxation (step 7) divides a gap by a time that depends on times alone, so it scales too; velocities are compared barring components whose square is subnormal (below 2^-63), where scaling is not exact: a gap that the exact relaxation lets decay by e^-1 per step reaches that range; positions and events are compared in full. Kinetra's `box_pair_time_of_impact` (step 8) scales by a power of two exactly, also behind a receding mover's end. SAFETY STOP's 0.001 mm border gap, sized as a rounding guard, acts as a model threshold and stays scaled: derived from the coordinates it cost Improved 4 % of its products on `4320x2400`. Both runs take their factor through a volatile, as Kinetra's suites do.

**Long runs.** In an experiment a variant may carry a `transform` object beside its motion settings: `rotate` (0, 90, 180 or 270), `translate` (`{"x": mm, "y": mm}`, whole cells of every floor) and `relabel` (`"reverse"`, or `"shuffle"`, an order drawn from the run's seed). [metamorphic.json](../experiments/metamorphic.json) compares, against the floor itself under the default profile on 30 seeds of 600 s after 60 s of warm-up, the floor turned by a half, moved by 960 mm on each axis, moved by 1,049,280 mm along x, and with its movers shuffled; [metamorphic-quarter.json](../experiments/metamorphic-quarter.json) turns `test-environment` and `1680x960+`, whose movers are square, by a quarter and three quarters.

**The gate.** Settled with the user on 2026-12-03: a relation on long runs holds when throughput is *equivalent* within 1 %. Both files say so with `"gates": [{"metric": "products_per_hour", "margin": 0.01}]` ([tool](../../../tools/bench/README.md#the-gate-of-long-metamorphic-runs)): tier 2 alone decides, and only *equivalent* passes (exit 0); tiers 1 and 3, cuts and waiting, are heavy-tailed over seeds and at 30 seeds decide nothing, so they are reported, and one that is *better* or *worse* is a finding, listed in `report.md` with the worst seed per floor and its replay command, never the verdict. Measured on 2026-12-03, pooled over the floors, tier 1 without the negligible cuts:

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

`controller_tests.cpp` drives `FactoryController` with the frames of a `kinetra::SyntheticInput`, in the session's order without panels (`FactoryController::run_frame`: `begin_frame`, `suspend`, `handle_input`), and reads its blueprints from the source tree. It covers loading and failed loads, scene repeat and replay, the keys (through `i4sim::bindings()`, whose keys the case "i4sim's bindings keep today's keys" pins), the RUN button, the pointer, a tap (the case "a tap selects as a left click does and presses the RUN button") and goals, the camera and LOCKED, the modal pause, every debug-menu section and row, and `BlueprintSession`, `ViewControl` and `ControllerMenu` on their own. A failed replay cannot happen with a valid blueprint, so its case plants a goal for a missing mover through `test::SessionAccess`, a friend only this suite defines. Not covered: the session's own guard after a failed replay, which the graphics suite cannot reach.

## Graphics suite

`presentation_tests.cpp` runs the session with software OpenGL: the HUD layout (`hud_lines`), load errors over the blueprint menu, BLUEPRINTS, LAUNCHER and EXIT, the RUN button, the debug menu's rows and swatches, motion edits compared on the rendered statistics, every layer, the junction, corridor, recovery and passing overlays counted by color, the SHOWCASE page with R, which layers draw under and over the movers, the AIDS parts, the touch controls only while touch is the device, and where the HUD lies between them (`hud_place`), a long message included. Every frame comes from a new `kinetra::SyntheticInput` per session, and a click on a panel takes its point from the panel (`row_point`, `screen_point`); debug-menu rows are clicked by label, as the session lists them (`kinetra_lab::debug_row_point`). `I4SIM_CAPTURE=<file.ppm>` saves a frame. Software rendering verifies drawing and input contracts, not desktop feel or performance.

## Demonstrations

The [showcase scenes](../blueprints/README.md#showcase-scenes) are the demonstrations, and the graphics suite builds the same setups through the debug menu. To compare with a policy off, switch it off in DEBUG → TRAFFIC and press R.

A blocked exit shows in [junction-crossing.json](../blueprints/showcase/junction-crossing.json): pause right after it loads, send the north mover to `(900, 700)` and the west mover to `(300, 700)`, and run. Once the north mover stands, send the west mover to `(1100, 700)`: it waits before the junction and `EXIT` rises, until the blocker moves on to `(1250, 700)`. The lime reservation protects enough space to clear the zone, not the whole corridor beyond.

## Motion benchmark

`kinetra_i4sim_motion_benchmark` (built with `BUILD_TESTING=ON`, outside CTest because it is slow) runs `test-environment`, `3840x2400` and `8640x4800` for 1,000,000 ticks each with seeds 42 and 915839214, about five minutes on the [performance](../../../docs/performance.md#i4sim) page's machine, and writes one CSV line per floor and seed:

```sh
./build-release/kinetra_i4sim_motion_benchmark --profile reciprocal --parking-traffic --junction-traffic > /tmp/i4sim.csv
```

Options: `--profile` (`improved`, `original`, `rvo`, `reciprocal`), `--planner` (`heat`, `astar`, `off`), `--ticks`, repeated `--blueprint` and `--seed`, the opt-in policies (`--recovery`, `--parking-traffic`, `--junction-traffic`, `--corridor-traffic`, `--predictive-passing`, `--make-way`, `--departure-check`, `--right-of-way`), and `--no-safety-stop`. `--events DIR` writes each run's event log as CSV; `first` and `second` name the movers (or with `border` 1 the border) of each event. Compare only runs with the same options.

| Column | Meaning |
| --- | --- |
| `completed`, `ticks` | Completed products; ticks run, fewer when the time cap ends the run |
| `contacts`, `contact_ticks`, `contact_episodes` | Contacts that started; pair-ticks in contact; contacts of one pair grouped while less than 500 ticks apart |
| `acceleration_change` | Summed changes in commanded acceleration, a diagnostic of steering activity |
| `waiting_mover_s` | Mover-seconds waiting by displacement: windows of 0.1 s in which a mover with a goal, more than 10 mm from it throughout, moved at most 1 mm ([FlowMetrics](../include/i4sim/simulation/flow_metrics.h)) |
| `stuck_movers`, `stuck_at_end` | Movers that went 10 s without getting 10 mm closer at least once, and at the end |
| `passing_plans`, `passing_cancelled`, `passing_contacts` | Plans formed, ended without completing, and contacts during a plan |
| `safety_stops`, `safety_stop_ticks` | SAFETY STOP's stops, and mover-ticks it cut by more than 2 mm/s (`negligible_cut_mm_s`, 0.01 mm at the default step) |
| `elapsed_ms`, `ticks_per_second` | Wall time and throughput with metrics; machine-dependent |

What the baselines established: predictive passing raises throughput without contact under Reciprocal and stays mixed under Improved; parking traffic is no universal gain; junction and corridor traffic change nothing on these floors, which have no zone the detectors accept, so the fixtures establish them. None of these runs proves freedom from contacts or starvation in general.

## Experiments

`kinetra_bench` ([tool](../../../tools/bench/README.md)) runs every variant × floor × seed of an experiment file in [experiments/](../experiments/), each run its own `Simulation`, on Kinetra's runner (`--jobs`, by default one per hardware thread). i4sim's side is its adapter, `bench_adapter.h`: a scenario is a floor (a catalog name, `test-environment` or a path), a variant a `motion` object in the [scenario format](../blueprints/README.md#scenario-section-format), optionally with a `transform` of the floor ([relations](#metamorphic-relations)), a `numerics` object, the switches of a behavior change under study in `MotionSettings::numerics` (`NumericsSettings`; none is open since #244's last step turned its eight on and removed them, so only an empty object passes), and a `geometry` object, the switches of [#245](https://github.com/SMB-M87/Kinetra-Lab/issues/245)'s plan in `MotionSettings::geometry` (`GeometrySettings`, each a boolean, off by default: `exactPredicates`, step 3; `guaranteedAvoidance`, step 6); and a run `run_motion()` for the experiment's seconds at the variant's own step.

```sh
./build-release/kinetra_bench run labs/i4sim/experiments/standard.json --output /tmp/bench-main
./build-release/kinetra_bench run labs/i4sim/experiments/standard.json --output /tmp/bench-branch --compare /tmp/bench-main
./build-release/kinetra_bench run labs/i4sim/experiments/standard.json --output /tmp/bench-refactor --events --recorded labs/i4sim/experiments/standard.recording.csv
./build-release/kinetra_bench run labs/i4sim/experiments/standard.json --variant rvo --scenario 3840x2400 --seed 7 --output /tmp/one --events
```

`runs.csv` has the benchmark's columns per run under the names of the sweep the harness replaced (`mode` for the variant, `blueprint` for the floor), so the recording stays comparable, and after them i4sim's new metrics and invariant counts (#243, step 7); `summary.csv` per variant and `floors.csv` per variant and floor give simulated seconds, so variants at different steps compare. The options, the other files and the exit codes are the [tool's](../../../tools/bench/README.md#use).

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

**The comparison.** An experiment with a `baseline` compares every other variant with it, and `kinetra_bench compare` or `tools/bench/compare_with_main.sh` compares two builds ([tool](../../../tools/bench/README.md#the-comparison)). i4sim's metrics and objective are `BenchMetrics` in `bench_adapter.h`, read from `runs.csv` at each variant's step, so two outputs compare without running anything. The objective is the [design's](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#i4sim):

| Tier | Metric | Better | Margin |
| --- | --- | --- | --- |
| 1 | `steering_contact_s`: SAFETY STOP's cuts above `negligible_cut_mm_s` (`safety_cuts - negligible_cuts`) plus pair-ticks in contact, in mover- and pair-seconds at the variant's step: the time in which steering would have let movers touch, or let them touch | Lower | None |
| 2 | `products_per_hour`: completed products per simulated hour after the warm-up, pooled over floors by log ratio | Higher | 1 % |
| 3 | `waiting_s_per_goal_h`: mover-seconds waiting by displacement per mover-hour with a goal, after the warm-up | Lower | 5 % of the baseline |

Tier 1 leaves out the negligible cuts, a mover flush with a neighbor or border that rounding puts a hair inside the gap: they made up most cuts (on the standard experiment 69 % under Improved, 95 % under Reciprocal, 99.5 % under Original), so with no margin a variant with fewer flush cuts won tier 1 whatever its throughput. That departs from D6's every cut and was settled with the user on 2026-12-03 ([tool](../../../tools/bench/README.md#the-verdict-rule)). Tier 1 counts in seconds, its ticks divided by the variant's steps per second, since 2026-12-04 (settled with the user): within one step that changes no verdict, the ticks being the seconds times a constant, and across steps only seconds compare, since a cut that lasts as long counts eight times as many ticks at 1600 steps per second as at 200 ([tool](../../../tools/bench/README.md#the-verdict-rule)). Figures of tier 1 in ticks below are as measured then.

Descriptive beside them: waiting by displacement in mover-seconds, invariant violations, contacts, every cut and the negligible ones, SAFETY STOP's stops, mover-seconds in SAFETY STOP, pair-seconds in contact, contact episodes, movers stuck at the end, the change in acceleration and ticks per second, and the causes of tier 1 in seconds at the variant's step: mover-seconds in SAFETY STOP cut by a neighbor (`pair_stop_mover_s`), by a border (`border_stop_mover_s`) and after an infeasible solve (`infeasible_stop_mover_s`), pair-seconds in contact between movers (`pair_contact_s`) and with a border (`border_contact_s`), mover-seconds with an infeasible solve (`infeasible_solve_mover_s`), and mover-seconds with a pair outside the guarantee (`unguarded_solve_mover_s`).

### Invariants

Every run of an experiment checks i4sim's invariants after every tick (`InvariantChecker` in [invariants.h](include/i4sim/testing/invariants.h)), against the settings the run was asked for, not those the simulation reports. A run that violates one fails: `kinetra_bench` names it, its first violation and the command that repeats it, and exits with 2.

| Invariant | Holds when | Counted in |
| --- | --- | --- |
| Overlap | No two movers touch and no mover touches a border while SAFETY STOP is on: the simulation's contact search finds none (with it off, contacts are a metric) | Pair-ticks in contact |
| Motion | Positions, velocities and accelerations finite; centers on the floor; a mover that touched nothing in the tick at most at the top speed and the acceleration limit, with 1e-5 for rounding and, on the speed, the spacing of floats at the floor's far corner for the leftover a cut move takes along. A contact's impulse may exceed them for its tick | Mover-ticks |
| Conservation | Open products have distinct ids; open and completed ones are as many as the highest id opened; a mover and its product name each other; a producer's queue and its product are open products assigned to it, each in one queue | Ticks |

On the standard experiment every count is zero. A mutation that lets every 500th tick's moves skip SAFETY STOP was caught on `8640x4800` under Improved, eight runs of ten, each with its replay command, which repeated the violation alone; the adapter's tests seed one violation per invariant that a run's settings can give: the overlap of a run asked for SAFETY STOP whose simulation left it out, and the motion of a run asked for half the speed.

[standard.recording.csv](../experiments/standard.recording.csv) is the standard experiment recorded on `main` before i4sim's classes were split ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-refactor-program#i4sim)), recorded again when route recovery began to plan in millimeters (2026-12-03; only `reciprocal-relief` changed), and recorded anew with every column of `runs.csv` (2026-12-03, #243, approved by the user), so i4sim's new metrics and invariant counts are compared too; its earlier columns did not change. Every refactor runs the third command above and must end with `Every run equals the recording`; it is no CTest case because it takes about two minutes. A deliberate behavior change copies the new `recording.csv` over it in the same commit and says why.

| Experiment | Runs | Purpose |
| --- | --- | --- |
| [standard.json](../experiments/standard.json) | Four profiles and four policy mixes, five floors, ten seeds, 250 s: 400 runs | The refactor safety net; budget 150 s |
| [smoke.json](../experiments/smoke.json) | Two variants, `test-environment`, two seeds, 10 s | The end-to-end CTest script |
| [comparison-smoke.json](../experiments/comparison-smoke.json) | Original against itself and at half its speed, `test-environment`, ten seeds, 60 s | The end-to-end CTest script's comparison: the copy equivalent, half the speed worse on throughput (its tier 1 is zero in every run, as Original's only cuts, four in two seeds of ten, are negligible, so it is equivalent and passes) |
| [original-reciprocal.json](../experiments/original-reciprocal.json) | Original as the baseline and Reciprocal, five floors, 30 seeds, 600 s with 60 s of warm-up (D5): 300 runs | A known difference: Reciprocal is worse, on every tier |
| [departure-check.json](../experiments/departure-check.json), [departure-check-improved.json](../experiments/departure-check-improved.json) | Reciprocal, and Improved, with DEPARTURE CHECK as the baseline and without, the same floors, seeds and warm-up | What the check still changes: why it stays ([#374](https://github.com/SMB-M87/Kinetra-Lab/issues/374), [figures](../README.md#traffic-policies)) |
| [head-on.json](../experiments/head-on.json) | Reciprocal with every policy, four floors, ten seeds, 1,500 s | The head-on standstills ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-29-i4sim-head-on-standstills)) |
| [make-way.json](../experiments/make-way.json) | The same on `test-environment` at 400 to 1600 steps per second, eight seeds | Movers stranded after making way ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-make-way-standstills)) |
| [metamorphic.json](../experiments/metamorphic.json), [metamorphic-quarter.json](../experiments/metamorphic-quarter.json) | The floor against itself turned, moved and relabeled, 30 seeds, 600 s with 60 s of warm-up: 750 and 180 runs | The [metamorphic relations](#metamorphic-relations) on long runs, gated by throughput within 1 %; budget 600 and 60 s (measured about 400 and 8 s on four threads) |
| [convergence.json](../experiments/convergence.json), [convergence-reciprocal.json](../experiments/convergence-reciprocal.json) | Improved, and Reciprocal, at 400 and 800 steps per second against 1600, five floors, 30 seeds, 600 s with 60 s of warm-up: 450 runs each | The [convergence checks](#convergence-checks), gated by D1 of #244; budget 1,200 and 1,800 s (measured 908 and 1,633 s on four threads) |
| [convergence-200.json](../experiments/convergence-200.json), [convergence-reciprocal-200.json](../experiments/convergence-reciprocal-200.json) | The same at 200 steps per second against 1600, without gates: 300 runs each | A report: the default step's distance to the reference, settled with the user on 2026-12-04 not to gate it |
| [convergence-smoke.json](../experiments/convergence-smoke.json) | Reciprocal at the default step against an equal copy under the convergence gates, `test-environment`, ten seeds, 60 s | The end-to-end CTest script's A/A, which passes every gate, tier 1 *not worse* |
| [guarantee.json](../experiments/guarantee.json), [guarantee-1600.json](../experiments/guarantee-1600.json) | Reciprocal with SAFETY STOP at the default step as the baseline, and with the guarantee, which turns SAFETY STOP off, at 200, 400 and 800 steps per second on 30 seeds, and at 1600 on 60; five floors, 600 s with 60 s of warm-up: 600 runs each | [#245](https://github.com/SMB-M87/Kinetra-Lab/issues/245)'s acceptance, the [guarantee check](#guarantee-check); budgets 2,400 and 3,900 s (about 1,700 and 3,396 s on four threads) |
| [guarantee-mutation.json](../experiments/guarantee-mutation.json), [guarantee-mutation-smoke.json](../experiments/guarantee-mutation-smoke.json) | `guarantee.json` with two faults in the guarantee beside it at each step: 1,500 runs; and its smoke on two floors, two seeds of 120 s | The [mutation check](#mutation-check): the guarantee passes, each fault fails the contact gate; the smoke is `kinetra_bench_guarantee_mutation:i4sim` |
| [convergence-profiles.json](../experiments/convergence-profiles.json) | The other profiles and policies at 200 to 1600 steps per second, three seeds | A report: products per run agree at every step ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-step-independence#verification)) |

### Convergence checks

A step converges when it is *equivalent* to the reference, 1600 steps per second, in everything the objective judges, its cuts *not worse*: settled with the user on 2026-12-03 as D1 of the [numerical foundation](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-numerical-foundation#the-convergence-check-per-lab) (#244). [convergence.json](../experiments/convergence.json) and [convergence-reciprocal.json](../experiments/convergence-reciprocal.json) say so with three [gates](../../../tools/bench/README.md#several-gates-the-convergence-check): tier 1 in mover-seconds, `steering_contact_s`, [not worse](../../../tools/bench/README.md#a-one-sided-gate-not-worse) (`"rule": "not_worse", "floor": 0.05, "relative": 0.1`: the upper end of the interval of the difference below max(0.05 mover-seconds per run, 10 % of the baseline), settled with the user on 2026-12-04; until then without a margin, so any cut failed it, and fewer cuts too); products per hour within 1 %; waiting per mover-hour with a goal within 20 %, which 30 seeds can show on a heavy-tailed metric while a factor of two still fails. Tier 1 is in seconds since its ticks grow with the step; until 2026-12-04 the objective's tier 1 counted ticks, gated here as a fourth metric `steering_contact_s` while tier 1 in ticks was reported beside it, as the tables below show. One file per profile, as an experiment has one baseline. Settled with the user on 2026-12-04: the check starts at 400 steps per second; 200, the default, is reported in [convergence-200.json](../experiments/convergence-200.json) and [convergence-reciprocal-200.json](../experiments/convergence-reciprocal-200.json), not gated. On #244's last step, every switch on and Kinetra at `d03eb7d`, Improved's 400 and 800 are *equivalent* on every gate: tier 1 0.031 and 0.011 against 0.008 mover-seconds per run (upper ends +0.049 and +0.014 against the bound of 0.05), products −0.1 % and +0.1 % of 958.4 per hour, waiting 38.86 and 38.62 against 37.86 s per mover-hour with a goal. Reciprocal's 400 and 800 cut nothing on either side, so tier 1 is *equivalent*; its products (+0.0 % [−2.0, +1.6] and −0.1 % [−1.2, +1.0] of 863.1) and waiting (−10.7 % and −10.5 % of 170.2) are *inconclusive*. The default step, reported at Kinetra `c554fc1`, is *worse* on Improved's tier 1 (0.054 against 0.014). Wall times 1,576 and 1,683 s on four and three threads. Before that step, rerun with tier 1 *not worse* on 2026-12-04, on `main`'s defaults, both files gave the verdicts of the table below on every gate: Reciprocal's 400 and 800 cut nothing on either side and pass tier 1, its 200 is *worse* there (1.06 mover-seconds per run [1.01, 1.12] against a bound of 0.05); Improved's bound is 10 % of 2.67, 0.27 mover-seconds per run, which 200 exceeds wholly (+5.25 [+1.76, +10.10]: *worse*) and 400 and 800 straddle (+0.15 [−1.49, +1.59] and +1.19 [−0.78, +3.72]: *inconclusive*). Wall times 1,560 and 934 s. The pressure suite's step cases are the short-scenario level of the same check.

Measured on 2026-12-03 on `main` (Lab `b84fa27` with this change, Kinetra `5abbcf6`), each step against 1600 steps per second, pooled over the floors; tier 1 in ticks, reported, beside the gates. Both checks fail at the default step, so both files exit 1:

| Profile, step | Tier 4, cuts in mover-seconds (gate) | Tier 2, products per hour (gate) | Tier 3, waiting (gate) | Tier 1, cuts in ticks (reported) | Verdict |
| --- | --- | --- | --- | --- | --- |
| Reciprocal, 200 | 1.06 against 0 per run [+1.01, +1.12], worse | +0.5 % [-0.1, +1.1], inconclusive | -49.1 % [-68.3, -32.7], better | 212 against 0, worse | **worse** |
| Reciprocal, 400 | 0 against 0, equivalent | +0.1 % [-0.6, +0.8], equivalent | +7.6 % [-14.8, +29.1], inconclusive | 0, equivalent | inconclusive |
| Reciprocal, 800 | 0 against 0, equivalent | -0.1 % [-0.8, +0.6], equivalent | -0.3 % [-19.4, +17.3], equivalent | 0, equivalent | **equivalent** |
| Improved, 200 | +196.7 % [+65.7, +378.0], worse | -0.6 % [-1.1, -0.2], worse | +360.1 % [+150.2, +732.4], worse | -62.9 % [-117.2, -19.7], *better* | **worse** |
| Improved, 400 | +5.5 % [-55.9, +59.7], inconclusive | -0.3 % [-0.6, 0.0], equivalent | -40.3 % [-83.4, -7.4], inconclusive | -73.6 % [-122.2, -41.2], *better* | inconclusive |
| Improved, 800 | +44.6 % [-29.3, +139.4], inconclusive | -0.1 % [-0.3, +0.2], equivalent | -31.8 % [-69.9, +1.6], inconclusive | -27.7 % [-76.7, +22.4] | inconclusive |

What it shows: Reciprocal at the default step cuts above the negligible length 1.06 mover-seconds per run where no finer step cuts at all, and waits half as long, the finding of 2026-11-30 decided now by the gates; 400 is still open on waiting and 800 converges. Improved at the default step is decided *worse* on every gate, waiting 4.6 times as long, and its cuts last three times as long in simulated time while their count in ticks is *better*: a cut that lasts as long counts eight times as many ticks at 1600 as at 200, so tier 1 in ticks reverses the verdict between steps. Without a margin, tier 1 in seconds is *equivalent* only when both sides never cut, as Reciprocal's finer steps; Improved, which cuts at every step (2.7 mover-seconds per run at 1600), stays *inconclusive* there however well it converges. The runs took 1,633 s (Reciprocal) and 908 s (Improved) on four threads; the budgets are 1,800 and 1,200 s.

The two paragraphs below were measured with #244's switches before its last step turned them on and removed them.

**With the exact relaxation** (`exactRelaxation`, #244 step 7), every variant of both files switched on, on 2026-12-04 at Lab `636b5c7` with Kinetra's step 6 (SMB-M87/Kinetra#183): Reciprocal at 200 cuts 0.076 mover-seconds per run where 1600 cuts none (on `main` 1.06: 93 % of the gap closed), waits −23.6 % [−62.4, +0.8] against 1600 (on `main` −49.1 %: 60 % of the gap on the log scale), throughput −0.3 % [−1.2, +0.9]; still *worse* on tier 1, which without a margin fails on any cut. 400 is *inconclusive* (waiting −8.0 % [−44.9, +16.3]), 800 *inconclusive* on waiting alone. Improved is not helped: at 200 throughput −2.1 % [−5.1, −0.7] and waiting +298 % [+239, +361], both *worse*, as on `main`; its cuts are *inconclusive* at every step. Both files still exit 1. Wall times 1,587 s and 957 s.

**With the pair time of impact** (`pairTimeOfImpact`, #244 step 8), alone and with the exact relaxation (S1+S3), every variant of both files switched on, on 2026-12-04 with Kinetra `4858d9b` (SMB-M87/Kinetra#184). Each step against 1600 with the same switches:

| Profile, switches, step | Cuts, mover-s per run (gate) | Products per hour (gate) | Waiting (gate) | Verdict |
| --- | --- | --- | --- | --- |
| Reciprocal, S3, 200 | 0.003 against 0 [0.001, 0.005], worse | +0.6 % [−0.3, +1.4], inconclusive | −48.1 % [−69.0, −29.7], better | **worse** |
| Reciprocal, S3, 400 / 800 | 0 against 0 | −0.1 % / +0.4 % | +9.7 % [−13.5, +33.3] / −1.0 % [−21.5, +22.3] | inconclusive |
| Reciprocal, S1+S3, 200 | 0.007 against 0 [0.005, 0.010], worse | 0.0 % [−0.7, +0.7], equivalent | −2.6 % [−17.5, +12.1], equivalent | **worse** (tier 1 alone) |
| Reciprocal, S1+S3, 400 | [0, 0], inconclusive | −0.7 % [−1.6, +0.1], inconclusive | +43.5 % [+16.7, +74.8], worse | **worse** |
| Reciprocal, S1+S3, 800 | 0 against 0 | −1.2 % [−3.0, +0.1], inconclusive | +49.3 % [+16.0, +98.7], worse | **worse** |
| Improved, S3, 200 | −6.6 % [−197.8, +91.6], inconclusive | −0.7 % [−1.2, −0.3], worse | +217 % [+87, +407], worse | **worse** |
| Improved, S3, 400 / 800 | inconclusive | −1.0 % [−2.4, −0.2], worse / +0.1 % | +183 % [−81, +657] / −46.8 % [−112.8, −1.5] | worse / inconclusive |
| Improved, S1+S3, 200 | −59.7 % [−180.8, +8.5], inconclusive | −2.0 % [−5.0, −0.7], worse | +150 % [+85, +201], worse | **worse** |
| Improved, S1+S3, 400 / 800 | inconclusive / −79.4 %, better | +0.3 % / 0.0 % | −37.4 % / −49.7 %, inconclusive | inconclusive / better |

The pair time of impact closes Reciprocal's cut gap at the default step (1.06 mover-seconds per run on `main`, 0.003 with S3: 99.7 %), and with the exact relaxation the waiting gap too (−2.6 %, equivalent, against −49.1 % on `main`); only tier 1, which without a margin fails on any cut, still decides 200 *worse*. With both switches Reciprocal waits less at 1600 (99.7 per goal-hour, against 123.1 with S3 alone), so 400 and 800 are decided *worse* on waiting (143.1 and 148.9); the cause was the exact relaxation of Reciprocal's seek, which pulls the preferred velocity 21 % and 12 % more weakly per second at 400 and 800 than 1 / response time (below). Improved is not helped: its waiting gap at the default step is the avoidance's chatter in Kinetra's `steer()` (below). No run has a contact or an invariant violation. Wall times 1,333, 1,355, 809 and 819 s on four threads.

**With Reciprocal's seek linear under the exact relaxation**, on 2026-12-04 with Kinetra `29b3359`: its overlap escape still relaxes exactly. Tier 1 below in mover-seconds per run, against the user's rule of 2026-12-04, *not worse*: the interval's upper end within max(0.05 mover-seconds per run, 10 % of the baseline).

| Reciprocal, switches, step | Cuts, mover-s per run | Not worse (tier 1) | Products per hour (1 %) | Waiting (20 %) |
| --- | --- | --- | --- | --- |
| S1, 200 | 0.135 against 0 [0.126, 0.145] | no | −0.3 % [−0.9, +0.3], equivalent | −23.2 % [−42.2, −6.8] |
| S1, 400 / 800 | 0 / 0 | yes | −0.4 % / +0.1 % | +1.3 % [−17.3, +20.0] / −1.4 % [−19.7, +18.2], equivalent |
| S1+S3, 200 | 0.007 against 0 [0.005, 0.010] | yes | −0.1 % [−0.6, +0.3], equivalent | −14.4 % [−31.9, +2.8] |
| S1+S3, 400 | 0 | yes | −0.5 % [−1.1, +0.1] | +9.4 % [−7.6, +27.8] |
| S1+S3, 800 | 0 | yes | −0.2 % [−0.8, +0.4], equivalent | +8.5 % [−5.8, +23.7] |

The waiting at 400 and 800 that S1+S3 decided *worse* with exact seek (+43.5 % and +49.3 %) is gone. At 200 the waiting gap is −14.4 % against −2.6 % with exact seek, *inconclusive* on 30 seeds. Wall times 1,465 and 1,663 s.

**Why Improved waits longer at the default step.** Every waiting window (0.1 s, net displacement at most 1 mm, more than 10 mm from the goal) of Improved on `main`, five floors, seeds 1–10, 600 s after 60 s, classified by what the mover's steering did in it: at 200 steps per second 1,364 mover-seconds, of which 827 in windows where the avoidance of `steer()` switched on and off four times or more; at 1600, 603 mover-seconds, 46 of them so. The chatter accounts for more than the whole gap (781 against 761 mover-seconds). The avoidance switches on when a ray along the mover's velocity meets a neighbor's box widened by the 2 mm clearance, and then turns the mover toward an escape velocity at top speed (400 mm/s); the acceleration limit, 24,000 mm/s², changes the velocity by 120 mm/s in a default step, more than the 30 to 60 mm/s of a slow approach beside a neighbor, so the velocity overshoots the ray's edge, the avoidance switches off, seek turns the mover back, and the cycle repeats every two to three steps with no net progress. At 1600 steps per second the change is 15 mm/s a step and the mover slides along the edge. Neither the exact relaxation (the limit binds, not the time constant) nor the pair time of impact touches it: on `4320x2400`, seeds 1–3, the chatter is 194 of 237 mover-seconds of waiting on `main`, 158 of 216 with S1, 81 of 128 with S3 and 118 of 161 with both.

### Guarantee check

[guarantee.json](../experiments/guarantee.json) is [#245](https://github.com/SMB-M87/Kinetra-Lab/issues/245)'s acceptance for i4sim ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-geometry-guarantee)): Reciprocal with guaranteed avoidance, which turns SAFETY STOP off, at 200, 400 and 800 steps per second against Reciprocal with SAFETY STOP at the default step, five floors, 30 seeds of 600 s after 60 s of warm-up, and [guarantee-1600.json](../experiments/guarantee-1600.json) the same at 1600 steps per second on 60 seeds. Two [gates](../../../tools/bench/README.md#several-gates-the-convergence-check): tier 1, `steering_contact_s`, at most 0 in every run (`"rule": "at_most", "limit": 0`), so that one contact or one cut above the negligible length fails it; and products per hour [not worse](../../../tools/bench/README.md#a-one-sided-gate-not-worse) than 1 % (`"floor": 0, "relative": 0.01`), at 1600 2 % (`0.02`, below). Waiting is reported.

Until step 6 the candidates ran without the guarantee, and the check failed by design. The baseline, measured on 2026-12-05 in one build (Kinetra `d03eb7d`), per run pooled over the floors; tier 1 and its causes in mover-seconds (contacts in pair-seconds), at each variant's step:

| Variant | Tier 1 | Cut by a neighbor | by a border | after an infeasible solve | Contacts, mover–mover | mover–border | Infeasible solves |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Reciprocal, SAFETY STOP, 200 (baseline) | 0.0069 | 0.0069 | 0 | 0.0043 | 0 | 0 | 84.2 |
| without SAFETY STOP, 200 | 0.0030 | | | | 0.0015 | 0.0015 | 87.2 |
| without SAFETY STOP, 400 / 800 / 1600 | 0 | | | | 0 | 0 | 85.6 / 76.2 / 91.0 |

Against the baseline, without SAFETY STOP: at 200 tier 1 fails (10 of 150 runs with a contact), products −0.5 % [−3.2, +0.8], *inconclusive*; at 400 tier 1 passes, products −0.4 % [−1.2, +0.3], *inconclusive*; at 800 tier 1 passes, products −1.0 % [−1.8, −0.3], *worse*; at 1600 both gates pass, products 0.0 % [−0.7, +0.8]. Waiting +8.7 %, +20.9 %, +27.5 % and +13.3 % of 94.9 s per mover-hour with a goal, the last three *inconclusive* or *worse* as reported. The file exits 1.

**Exact predicates** (`"geometry": {"exactPredicates": true}`, step 3), Reciprocal with SAFETY STOP at the default step, change nothing on the same 150 runs: every metric equals the baseline's run for run. The filtered predicates decide every sign as the exact ones do on these floors, so step 3 explains none of tier 1.

What it shows: every cut of tier 1 with SAFETY STOP is a neighbor's, 62 % of them in a tick whose reciprocal avoidance was infeasible; no border cut one. Infeasible solves are common, about 85 mover-seconds per run at every step, and let a pair close by the minimax relaxation: SAFETY STOP turns that into a cut, and without it into a contact at the default step. The causes are the columns `border_stop_ticks`, `infeasible_stop_ticks`, `border_contact_ticks` and `infeasible_solves` of `runs.csv`, and the descriptive metrics `pair_stop_mover_s`, `border_stop_mover_s`, `infeasible_stop_mover_s`, `pair_contact_s`, `border_contact_s` and `infeasible_solve_mover_s`.

**With the guarantee** (`"geometry": {"guaranteedAvoidance": true}`, step 6), measured on 2026-12-05 in one build with the baseline (Kinetra `d03eb7d`), the check passes at every step, at 1600 within 2 %:

| Step | Tier 1 `at_most 0` | Products per hour, 893.4 baseline | Waiting per goal-hour, 94.9 baseline | Ticks per second | Unguarded, mover-s per run |
| --- | --- | --- | --- | --- | --- |
| 200 | 0 in every run, passes | +1.2 % [+0.3, +1.9], not worse | +67.0 % [+43.7, +98.9] | −20.0 % | 0.044 |
| 400 | passes | +1.2 % [+0.2, +2.1], not worse | +66.7 % [+41.6, +102.1] | −11.1 % | 0.065 |
| 800 | passes | +1.3 % [+0.6, +2.0], not worse | +48.5 % [+33.9, +62.7] | −11.9 % | 0.049 |
| 1600, 30 seeds | passes | −0.2 % [−3.2, +1.6], inconclusive within 1 % | +87.6 % [+55.5, +136.3] | −10.7 % | 0.028 |
| 1600, 60 seeds (`guarantee-1600.json`) | 0 in all 300 runs, passes | −0.1 % [−1.9, +1.2] of 892.8, not worse within 2 % | +97.4 % [+71.0, +131.3] | | |

No run has a contact, a cut or an invariant violation. At 1600 the interval reaches below the 1 % margin through `8640x4800` alone: −1.2 % [−3.0, +0.6] on 30 seeds and −1.3 % [−2.7, 0.0] on 60 (2,028 against 2,002 products per hour, 35 of 60 seeds lose), where waiting rises by +229 % [+201, +257]; every other floor gains, and `8640x4800` stays within ±1 % at 200, 400 and 800. Sixty seeds left 1 % *inconclusive*, so 1600 is gated at 2 %, decided on 2026-12-05 as for Demo: the guarantee wins at no contact and a limited loss of throughput, and waiting is reported. The waiting in dense traffic on the largest floor goes to [#246](https://github.com/SMB-M87/Kinetra-Lab/issues/246) (planning and assignment) as a measure of its baseline. Waiting rises by half to nine tenths at every step: the hard constraints brake pairs that the ORCA planes alone let close. Infeasible solves of the ORCA planes stay at 72 to 79 mover-seconds per run; under the guarantee they relax the planes only, never a hard constraint. Both files exit 0. The slower avoidance took 3,453 s on four threads for the five variants, so 1600 has its own file and budget.

The first attempt kept a mover within SAFETY STOP's 0.001 mm border gap of a border: each border a box moved beyond it by the clearance less the gap and shortened at its ends. It touched in 37 to 52 of 150 runs per step, every contact a mover's corner coming diagonally at the corner of a block past the shortened ends. Within a clearance above the gap no fixed shape closes such a corner while letting a mover slide along both of its sides within the gap, so a border is now kept the clearance from, as a neighbor is.

### Mutation check

A gate that never fails proves nothing, so step 9 of [#245](https://github.com/SMB-M87/Kinetra-Lab/issues/245)'s [plan](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-geometry-guarantee#plan-in-pull-requests) breaks the guarantee on purpose and requires the [guarantee check](#guarantee-check) to fail. A variant turns a fault on with `"geometry": {"guaranteedAvoidance": true, "guaranteeMutation": "<name>"}` (`GeometrySettings::guarantee_mutation`, `kinetra::GuaranteeMutation`; only with the guarantee, and set by nothing but a bench variant):

- `drop_hard_constraint`: each solve leaves out its tightest hard constraint, the one with the smallest margin; its ORCA plane stays.
- `minimax_relaxation`: the minimax relaxation over the hard and ORCA planes alike, as before the guarantee, without the check against the hard constraints.

[guarantee-mutation.json](../experiments/guarantee-mutation.json) is `guarantee.json` with both faults beside the guarantee at each of its steps: the same floors, seeds, run and gates. The guaranteed variants pass both gates; each mutation makes tier 1 nonzero, fails the contact gate, and the file exits 1. It runs by hand; CTest runs its smoke, [guarantee-mutation-smoke.json](../experiments/guarantee-mutation-smoke.json) (`4320x2400` and `8640x4800`, seeds 1 and 2, 120 s at the default step, about 11 s in Release), as `kinetra_bench_guarantee_mutation:i4sim`, which requires exactly that ([bench](../../../tools/bench/README.md#an-absolute-gate-at-most)). In the smoke, tier 1 per run is 0 under the guarantee, 22.4 and 0.94 mover-seconds on the two floors with the dropped constraint, and 2.16 and 0.62 with the minimax relaxation.

Measured on 2026-12-05 (Kinetra `da55585`, Linux, GCC, Release, 1,500 runs in 62 minutes on four threads), tier 1 in mover-seconds per run, against Reciprocal with SAFETY STOP at the default step (tier 1 0.0069, 893.4 products per hour):

| Variant | Pooled | `test-environment` | `1680x960+` | `3840x2400` | `4320x2400` | `8640x4800` | Runs with contact | Contact gate | Products per hour |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Guaranteed, 200 / 400 / 800 | 0 | 0 | 0 | 0 | 0 | 0 | 0 of 150 each | passes | +1.2 %, +1.2 %, +1.3 %, not worse |
| `drop_hard_constraint`, 200 | 196.8 | 14.2 | 0.03 | 136.7 | 817.8 | 15.4 | 123 | fails | −5.1 % [−8.0, −2.9], worse |
| `drop_hard_constraint`, 400 | 139.4 | 39.8 | 0.07 | 78.6 | 567.5 | 10.9 | 125 | fails | −5.9 % [−10.8, −2.6], worse |
| `drop_hard_constraint`, 800 | 121.3 | 11.7 | 0.02 | 111.2 | 477.3 | 6.3 | 124 | fails | −4.1 % [−5.9, −2.6], worse |
| `minimax_relaxation`, 200 | 24.3 | 0.16 | 0 | 22.0 | 83.2 | 16.4 | 88 | fails | +0.5 % [−0.5, +1.4], not worse |
| `minimax_relaxation`, 400 | 33.7 | 0.11 | 0 | 5.8 | 113.3 | 49.6 | 89 | fails | −3.6 % [−8.0, −0.4], worse |
| `minimax_relaxation`, 800 | 50.4 | 0.30 | 0 | 14.5 | 85.1 | 152.0 | 104 | fails | +0.1 % [−1.2, +1.4], inconclusive |

The file exits 1: every guaranteed variant passes both gates, its figures those of the [guarantee check](#guarantee-check) at each step, so `none` leaves the guarantee as it was; every mutation fails the contact gate at every step. Nearly every contact of a mutation is a mover against a border (mover pairs 0.0007 pair-seconds per run, with the dropped constraint at 200 only): borders are hard-only, without an ORCA plane, so a border's hard constraint is often the tightest one dropped, and the first plane the relaxation gives up, while between movers the ORCA planes still keep most pairs apart.

## Blueprint fuzzing

Blueprints are files a user may write, so `load_blueprint`, `load_scenario` and `parse_motion_settings` are an input boundary: every invalid input must end in a `std::runtime_error`. `blueprint_fuzz.cpp` is a [libFuzzer](https://llvm.org/docs/LibFuzzer.html) target that writes each input to a file and hands it to all three; a crash, a sanitizer report (AddressSanitizer and UndefinedBehaviorSanitizer), any other exception, a hang or a run out of memory is a finding. It only reads: it never builds a `Simulation`.

It builds only with Clang and `KINETRA_LAB_FUZZ=ON`, which the `fuzz` preset sets, headless and in Debug at `-O1`; on Ubuntu, libFuzzer and the sanitizers come with `libclang-rt-18-dev`. The preset's tests are the smoke run alone: 20 seconds from seed 1, starting from the catalog in `blueprints/` with the property names, models and values of [fuzz/blueprint.dict](fuzz/blueprint.dict). New inputs it finds go to `blueprint-fuzz/corpus` in the build tree, so later runs start from them. CI's `fuzz` entry runs the preset on `main` and by hand, so a loader change that crashes on an input the smoke run reaches fails there; run `cmake --workflow --preset fuzz` before pushing one.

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

- The convergence checks fail on `main`: Reciprocal and Improved are *worse* at the default step ([convergence checks](#convergence-checks)); the plan of #244 is to make it pass; its changes are on since its last step. Tier 1 counts in mover-seconds and is gated *not worse* since 2026-12-04, so Improved, which cuts at every step, can pass it.
- Waiting by one step's speed (`waiting_for_progress()`) is gone since #244's last step (#243, D8): the pressure lines, the benchmark's columns and the inspector's wait rows count waiting by displacement, as the objective does. Under Original, whose velocity alternates while a mover stands, the speed missed most of the waiting at the default step (on the standard experiment 206 mover-seconds by speed against 1,231 by displacement). Reciprocal waits half as long at the default step as at finer ones, for a reason only partly known ([convergence checks](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-convergence-checks#design)).
- The invariants are checked in every run of an experiment; `kinetra_bench` has no `--no-invariants` for timing alone (they cost about a tenth of a run). Determinism across threads is checked by the end-to-end test, not per run, and the conservation invariant has no seeded violation, as no setting of a run can break it.
- Metamorphic findings ([relations](#metamorphic-relations)): a head-on pair's passing side depends on the floor's orientation; on long runs, a half turn costs `8640x4800` 1.9 % of its products. On long runs only throughput gates a relation; tiers 1 and 3 are reported, and a difference decided there is a finding (settled with the user on 2026-12-03).
- The golden lines do not reach the heatmap refresh timing or the stalled-pair cancellation of predictive passing; the pressure scenarios do not reach the stall time, a plan's retry and progress distance, the lane check's sample time or traffic's reaction time.
