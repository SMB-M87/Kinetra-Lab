# i4sim

A local C++20 factory simulation, ported from the C# Industry 4.0 reference. Movers carry products between producers on a grid floor, and optional traffic policies keep them from blocking each other. It runs as a graphical session, from the bundled launcher or on its own, and as a batch program without a window. People use it to watch and compare motion and traffic policies; the [optimization issues](https://github.com/SMB-M87/Kinetra-Lab/issues?q=is%3Aissue+label%3Aarea%3Ai4sim) build on those results.

## Table of contents

- [Purpose and scope](#purpose-and-scope)
- [Build and run](#build-and-run)
- [Controls](#controls)
- [Concepts](#concepts)
- [Structure](#structure)
- [How it works](#how-it-works)
- [Invariants and contracts](#invariants-and-contracts)
- [Changing this module](#changing-this-module)
- [Tests](#tests)
- [Provenance and differences](#provenance-and-differences)
- [Open points](#open-points)

[Parent guide](../README.md) · [Project overview](../../README.md) · [Documentation index](../../docs/README.md)

## Purpose and scope

i4sim answers one question: how does a fleet of movers behave on a given factory layout under a given steering profile and set of traffic policies? It loads a JSON blueprint, generates a product workload, and reports throughput, contacts and waiting.

The reusable mechanisms (weighted grid, A*, steering, reciprocal avoidance, contacts, the traffic gate, route following, stall detection, the launcher menu and overlays) live in [Kinetra](../../external/Kinetra/README.md); i4sim chooses when and with which values to use them. The exact rules of every policy are in the [factory simulation architecture](../../docs/factory-simulation-architecture.md), the file formats in the [blueprint guide](blueprints/README.md), the suites, benchmark and experiments in the [test guide](tests/README.md).

## Build and run

Every build needs nlohmann JSON (3.11+, `nlohmann-json3-dev` on Debian); the graphical session also SDL2 and OpenGL. From the repository root:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j2
./build/kinetra --variant i4sim
./build/kinetra_i4sim --blueprint labs/i4sim/blueprints/3840x2400.json --run --ups 200
./build/kinetra_i4sim --blueprint labs/i4sim/blueprints/3840x2400.json --ticks 1000000 --seed 42 --output /tmp/i4sim-results
```

The session opens on the **blueprint screen**, the catalog that CMake copies to `i4sim-blueprints/` beside each executable; a blueprint loads paused behind a RUN button. Its SHOWCASE page lists the [showcase scenes](blueprints/README.md#showcase-scenes), small blueprints whose `scenario` section makes them play and repeat as soon as they load. Batch mode needs no window and builds with `KINETRA_LAB_BUILD_RUNTIME=OFF`.

| Option | Effect |
| --- | --- |
| `--blueprint FILE`, `--blueprints DIR` | Load one file (and apply its `scenario`); use another catalog |
| `--ticks N`, `--seed N` | Batch mode: run up to N ticks (at most 100,000,000, or until the time cap) with this workload seed (default 42) |
| `--output DIR`, `--inspect MOVER` | Batch mode: write `summary.json`; write the inspector of one mover as one JSON object per tick |
| `--run`, `--ups N`, `--frames N` | Graphical: start every blueprint running, at N ticks per second (1 to 1,000,000); stop after N frames |

## Controls

Ctrl or SETTINGS opens the modal settings panel, with BLUEPRINTS back to the blueprint screen; Shift+Ctrl or DEBUG the debug menu ([controller_menu.cpp](src/control/controller_menu.cpp)):

| Section | Rows |
| --- | --- |
| SIMULATION | RUNNING, SINGLE TICK, UPS, FPS, WORKLOAD |
| LAYERS | GRID, HEATMAP, PATHS, VELOCITY, FORCES, AIDS, BORDERS, DETECTION, CONTACT SHAPES, each with its parts below it while on; arrows are a share of SPEED or FORCE |
| MOTION | PROFILE, PLANNER (HEAT A*, A*, OFF), RECOVERY, SAFETY STOP, SPEED, FORCE, HORIZON, STEP, RESET PARAMETERS |
| TRAFFIC | CORRIDOR, JUNCTION and PARKING TRAFFIC, PREDICTIVE PASS, MAKE WAY, DEPARTURE CHECK, RIGHT OF WAY |
| SYSTEMS | PREPARE ROUTES, RESOLVE CONTACTS: the [motion systems](#a-motion-tick) that may be switched off, a debug function |

| Input | Action |
| --- | --- |
| Space / P, R, G | Pause or run; restart with the same seed and settings; toggle the workload |
| Q / E | Halve / double the ticks per second |
| 1–6 | Toggle the Grid, Heatmap, Paths, Forces, Borders and Detection layers (Debug Mode) |
| WASD / arrows, wheel, F | Pan, zoom (Debug Mode), fit the floor |
| Left / right click | Inspect a mover or producer / also hold the mover or block the producer; Shift + right click only inspects |
| Shift + left click | Send the selected mover there as a manual goal |
| Escape / M | On the blueprint screen, leave i4sim |

A setting or goal the simulation rejects shows its reason as a red message and changes nothing. The inspector shows the selected mover's state, route, forces, passing plan and stall diagnosis; LOCKED keeps the camera on it. The AIDS layer shows what its steering took into account in the last tick ([`MoverAids`](include/i4sim/simulation/motion_aids.h), [screenshot](../../docs/media/i4sim-aids.png)).

## Concepts

| Term | Meaning |
| --- | --- |
| Blueprint | A JSON layout: floor, grid cell size, movers, producers, forbidden zones. A data format: changing a field is a contract change |
| Factory space | Millimeters from the floor's top-left corner, **Y down**. The camera's world has Y up; Kinetra's `flip_y` converts |
| Tick, step, UPS | A tick runs one step of `MotionSettings::steps_per_second` (200, 5 ms, by default). Rules are in seconds, so a finer step simulates the same factory more finely; UPS, ticks per wall-clock second, only sets the pace |
| Mover, route | A rectangular vehicle with a parking place, at most one goal and one product. `Mover::route` is a Kinetra [`RouteFollower`](../../external/Kinetra/docs/engine/navigation.md#route-following) passing waypoints by i4sim's `PassWithinReach` |
| Producer, product, recipe | A station with a processing place and a bounded queue; a product needs a fixed sequence of interactions and keeps one mover until complete |
| Goal source | Who chose a goal (`Mover::goal_source`): `automatic`, `manual`, `parking_staging` or `making_way` |
| Hold, block | The operator's stop for a mover (`Mover::operator_held`) or a producer |
| Route / corridor recovery | A Navigation route around blocked cells for a mover without progress (`MotionSettings::route_recovery`); backing one of two facing movers out of a corridor (`RETREAT`) |
| Zone, exit pocket | A junction or corridor admitted one mover at a time, and the space behind it reserved with the admission |
| Contact | A mover pair, or mover and wall, that starts touching: counted once, its ticks separately |

## Structure

```mermaid
flowchart TD
    Main["main.cpp<br/>arguments, batch loop"] --> Session["FactorySession<br/>frame order, panels"]
    Main --> Simulation
    Session --> Screen["BlueprintScreen"]
    Session --> Controller["FactoryController<br/>input to commands"]
    Session --> Draw["draw_world, draw_hud"]
    Controller --> Blueprint["BlueprintSession<br/>load, restart, run, message"]
    Controller --> View["ViewControl<br/>layers, selection, camera"]
    Controller --> Menu["ControllerMenu<br/>debug-menu rows"]
    Menu --> Blueprint
    Menu --> View
    Blueprint --> Simulation["Simulation<br/>commands, tick order"]
    View --> Simulation
    Draw --> Simulation
    Simulation --> Core["Components<br/>Fleet, Traffic, Production, MotionStep, ..."]
    subgraph headless ["kinetra_i4sim_logic: no window"]
        Controller
        Blueprint
        View
        Menu
        Simulation
        Core
    end
    subgraph presentation ["kinetra_i4sim_presentation"]
        Session
        Screen
        Draw
    end
```

*Takeaway:* everything that decides is headless and tested without a window; the presentation orders a frame, shows panels and draws, and the drawing only reads the simulation.

By [topic](../../external/Kinetra/docs/conventions.md#directory-layout): `simulation/` holds `Simulation`, its data model and its components in `detail/` (listed in the [simulation structure](../../docs/factory-simulation-architecture.md#simulation-structure)); `blueprint/` the loaders; `controller.h` and `control/` the headless controller; `presentation/` the session behind `create_session`.

## How it works

### A frame of the session

`begin_frame` closes a blueprint after BLUEPRINTS and ages the message; the settings panel and debug menu see the input next (an open panel suspends the simulation and ends the frame); `handle_input` maps what is left to commands and runs the ticks; `render` updates the camera and draws.

- **Why a headless controller.** Keys, clicks, messages and the camera fit are rules, tested from a `kinetra::SyntheticInput` in [controller_tests.cpp](tests/controller_tests.cpp).
- **Three parts.** `BlueprintSession` owns the simulation and its scenario (load, close, restart, replay, RUN, pause, rate, step, message); `ViewControl` the view's choices, reading the simulation without commanding it; `ControllerMenu` the rows over both. A selection indexes its simulation, so it is forgotten whenever `BlueprintSession` replaces or closes it.
- **Rows act where the state lives.** Each row is a `kinetra::DebugEntry`, rebuilt every frame; motion rows hand a changed copy of the settings to `configure_motion`, which may refuse it.
- **Drawing between ticks.** Movers are drawn between their last two positions (`Simulation::interpolation()`), so motion stays even at 60 frames and 200 ticks per second.

### A tick of the simulation

`Simulation::tick` opens a product, refreshes the heatmap, runs the parking interlock, moves, advances production, turns the shuttle, observes stalls, advances MAKE WAY and updates waiting counters ([tick order](../../docs/factory-simulation-architecture.md#simulation-structure)). Two choices explain most of the code:

- **One snapshot per tick.** Every decision reads the same positions, in a stable mover order, so a run is reproducible tick for tick.
- **Policies set targets; steering drives.** A traffic policy puts up a stop line or a temporary target that the existing steering follows; it never moves a body. A stop line only brakes, so it never pushes a mover sideways into a neighbor.

### A motion tick

`MotionStep` ([motion_step.h](include/i4sim/simulation/detail/motion_step.h)) runs two of Kinetra's [pipelines](../../external/Kinetra/include/kinetra/simulation/pipeline.h), whose type lists are the order: six systems once a tick, and inside `MoveMovers` eight steps for every mover that moves.

| System or step | What it does |
| --- | --- |
| `RightOfWayAdapter` | Grants and ends rights of way |
| `PrepareRoutes` | With coordination on, follows every route first |
| `SnapshotBodies` | Copies every body with bounds and a spatial index; held, standing and right-of-way movers are fixed in it |
| `CoordinateTraffic` | Corridor recovery, predictive passing and zone admission against the snapshot |
| `MoveMovers` | For each mover in fleet order: `NeighborQuery`, `ChooseTarget`, `MoverSteering`, `Accelerate`, `SafetyStop`, `Advance`, `TrackProgress`, `Arrive` |
| `ContactResolver` | Counts contacts that started and pushes touching bodies apart |

The contexts in [motion_tick.h](include/i4sim/simulation/detail/motion_tick.h) only carry what one system hands the next; state that outlives a tick is a member of its system, held by value, so a copied simulation carries it. Movers move in turn, each through all its steps: SAFETY STOP keeps a mover clear of its neighbors where they stand *now*, and a replan sees the fleet as it stands then. Passes over the fleet would change both. With `NumericsSettings::pair_time_of_impact` (`pairTimeOfImpact`, off by default, #244 step 8) and SAFETY STOP on, the steps run in such passes instead: every mover up to `Accelerate`, then SAFETY STOP's plan of every move at once, then every mover's cut and `Advance`, then every mover's `TrackProgress` and `Arrive`, so an arrival's snap checks its neighbors where they ended the tick ([safety stop](#safety-stop)).

**Switching a system off** is a debug function of the SYSTEMS section, never a setting ([switching systems off](../../docs/launcher-overlays.md#switching-systems-off)); `detail::motion_systems` lists every system with its label. Two have a row: off, `PrepareRoutes` lets each mover follow its route in its own step, after coordination read the routes as the last tick left them, and `ContactResolver` neither counts nor resolves contacts (no mover shows one). RIGHT OF WAY and SAFETY STOP have none: their settings are their switches and give the same run. The others hand later systems what they read without a guard (the snapshot and its spatial index, a mover's surroundings), or would leave the last tick's stop lines and controls in force. R and a scene's replay keep the switches, as they keep the settings; RESET PARAMETERS switches every system on again (`kinetra_lab::enable_systems`), and a new blueprint starts with every system on. While one is off, the session's summary ends in ` | systems off: …`; the command line cannot switch one, so `--inspect` records never name one.

Diagnostic forces and aids are computed only when shown and never change a run; under `keep_steering()`, which the controller turns on (about 4 % of the ticks per second), a choice made while paused refills them at once ([`RefillDiagnostics`](../../external/Kinetra/src/simulation/README.md#diagnostics-of-a-paused-simulation)).

### Waiting for a producer

A mover that waited for its producer at its own place in a parking block got shut in by neighbors parking around it, and `test-environment` stopped for good ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-29-i4sim-enclosed-parking)). So a mover with no way out past the parked others has an *enclosed* place (`Fleet::enclosed`): allocation counts it one mover length farther, and while its product waits it holds at a free cell near the producer instead. A departing mover takes a route refined around standing movers (`route_around_boxes`) when there is one. The holding place is the free cell nearest the producer, clear of its processing goal and of other movers and their goals. With `NumericsSettings::holding_avoids_passages` (`holdingAvoidsPassages`, off by default) it is also no passage one cell wide (`FloorPlan::passage_cell`, a free cell closed on both sides along one axis), such as the aisle between two producers on `4320x2400`, where a waiting mover closed the way through.

### Steering profiles

Routes come from A* on the weighted grid, where the heatmap makes crowded cells dearer; a mover without progress for 0.5 s replans. With PLANNER → OFF the route is the destination alone, which suits open floors only: steering cannot leave a concave pocket.

| Profile | How a mover avoids others |
| --- | --- |
| Improved (default) | Priority steering's collision force, then seek-and-avoid with exact rectangular clearance |
| Original | Priority steering alone, as in the reference |
| RVO experiment | Tangent steering around predicted conflicts |
| Reciprocal | Kinetra's reciprocal avoidance, rectangular envelopes, 2 mm clearance; parked and held movers do not cooperate |

Each is an alternative of the `std::variant` `ProfileSteering` ([mover_steering.h](include/i4sim/simulation/detail/mover_steering.h)); none alone prevents contacts.

### Safety stop

On by default. Before a mover moves, Kinetra's `clear_box_move` cuts its move where it would come within 0.05 mm of a neighbor where that one stands now, or cross a border; only the part toward the obstacle is cut, so movers slide along walls. Movers then never touch unless they start touching. Each stop means steering would have let it touch, so stops are counted (`safety_stops()`), logged and exported; every cut, also one of at most 2 mm/s that only keeps a flush mover at the gap, counts in `safety_cuts()`, and the cuts above 2 mm/s, the stop ticks, are the first tier of the [experiments' objective](tests/README.md#experiments). Under Reciprocal it costs no throughput and about 2 % of the ticks per second; Improved locks more often on tight floors, because it got past parked neighbors by touching them ([measurements](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-28-i4sim-no-contacts)).

That cut judges one mover's sweep against its neighbors' places in mover order, those earlier in the fleet already moved, so it depends on the order and errs by up to a step's travel. With `NumericsSettings::pair_time_of_impact` every mover first takes its velocity, and `SafetyStop::plan()` then cuts every move at once with Kinetra's `box_pair_time_of_impact`: each pair at the time of impact of its relative move, both movers by the same share on the axis of impact and neither on the axis along which it slides, each border as a fixed box. A mover keeps the smallest share per axis over its pairs and borders, and where that cuts it, the farthest of that and its move along each axis alone, each cut so (the corner rule of the sequential cut, which keeps a mover flush against a wall that steers a hair into it from stopping at the corner of the next border). The cuts repeat in rounds, each on the last round's moves, until none changes: then every pair is clear, no mover order decides, and a pair closing at any step stops at the gap. A mover still changing after 16 rounds (`most_pair_rounds`) stands, with every mover that then would be cut; none did in the measured runs. Borders keep their 0.001 mm gap. A follower faster than its leader also cuts the leader, which keeps moving away: the pair stops at the shared time of impact, as the design chose (D6). With `NumericsSettings::receding_keeps_move` (`recedingKeepsMove`, off by default) a mover that moves away from its partner on the axis of impact keeps its move, and the partner closing in is cut against where it ends the step: along that axis the gap changes linearly in the step, so the follower never comes closer than at its end. Rounds that cut every pair whole follow, so every pair still ends clear. Under D6 a faster follower braked its leader, which cost the RVO experiment 31 % more cut ticks; the switch takes that back. A SAFETY STOP event names as blocker what cut the axis the move lost the most on. With `NumericsSettings::flush_exit_at_touch` (`flushExitAtTouch`, off by default), SAFETY STOP passes `kinetra::FlushExit::at_touch` to both cuts: a mover that rounding put a hair inside a neighbor or border on one axis, within the flush, counts as leaving it only once it is out to touching. Off, it counts as leaving as soon as it moves away by however little, and its move on the other axis can slide it into the obstacle on both axes: a contact with SAFETY STOP on, which runs under Kinetra's former edge avoidance showed.

### Traffic policies

Each is off by default, in DEBUG → TRAFFIC; the exact rules are in the [architecture](../../docs/factory-simulation-architecture.md#execution).

- **Junction and corridor traffic.** Two movers entering a one-cell crossing or corridor together block each other. Each detected junction or straight corridor gets a `kinetra::TrafficGate`: first come, first served, and only with a free exit pocket. Corridor recovery backs one of two movers already facing each other inside out to its entrance room.
- **Predictive passing** (Improved and Reciprocal). Two head-on movers on an open floor brake in front of each other; Kinetra's [`PassingCoordinator`](../../external/Kinetra/docs/engine/navigation.md#predictive-passing) pairs them early on checked side lanes, guarded every tick ([pressure measurements](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-21-i4sim-passing-under-pressure#step-3-measured-result)).
- **Parking traffic.** A return whose parking footprint lies on another mover's route waits at a staging cell, so it cannot seal in a neighbor about to leave.
- **Make way.** When a parked mover blocks a stall, the policy first looks for a checked route around it, else an idle mover leaves for a refuge and returns on a checked route, keeping its product and reservation ([Kinetra's lifecycle](../../external/Kinetra/docs/engine/navigation.md#making-way)); stranded for 1.2 s, it goes back to the factory ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-27-i4sim-make-way), [standstills](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-make-way-standstills)).
- **Departure check.** Where no refined route exists, a departing mover's plain route can run through a parked neighbor. With the check it waits at its holding place for one, at most 6 s, so a sealed-in mover still moves and MAKE WAY can see its stall. When it came (2026-11-27) it raised products and cut waiting by about 40 % under Reciprocal ([measurements](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-27-stall-remedies-in-the-engine)); the stall remedies since have taken that over. The check stays as it is, opt-in and unchanged ([#374](https://github.com/SMB-M87/Kinetra-Lab/issues/374), 2026-12-03): on the lexicographic objective it never loses a tier, it spares Improved its worst jams, and it leaves fewer movers stuck under both profiles. Measured with `kinetra_bench` on 30 seeds of 600 s with 60 s of warm-up on the five standard floors, each profile without the check against itself with it:

  | Without the check, against with it | Tier 1: cuts and contacts, in mover-seconds | Tier 2: products per hour | Tier 3: waiting per goal-hour | Stuck at the end, of 150 runs | Verdict |
  | --- | --- | --- | --- | --- | --- |
  | Reciprocal ([departure-check.json](experiments/departure-check.json)) | +0.7 % [−3.8, +5.8], inconclusive | +0.1 % [−0.3, +0.4], equivalent | −2.9 % [−5.8, 0.0], inconclusive | 13 in 10 runs, against 7 in 7 | inconclusive |
  | Improved ([departure-check-improved.json](experiments/departure-check-improved.json)) | +43 % [−8, +108], inconclusive | 0.0 % [−0.4, +0.3], equivalent | +58 % [+4, +147], worse | 3, against 2 | **worse** |

  No run of either has a contact or an invariant violation. Improved's loss comes from jams the check prevents: on `1680x960+` seeds 11 and 27 wait 114 and 269 mover-seconds without it against 20 and 11 with it, and seed 27 completes 37 products instead of 44.
- **Right of way.** Under Reciprocal, a neighbor whose route runs through a mover's place drives it back, both giving way; two movers nose to nose lock. Kinetra's [`RightOfWay`](../../external/Kinetra/docs/engine/navigation.md#right-of-way) grants a mover that made no route progress for 0.6 s while pushed back or opposed head-on a window of up to 2.4 s in which the others see it as a fixed body; a head-on neighbor steers aside. Original and RVO cannot use it (`LEGACY`) ([head-on](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-29-i4sim-head-on-standstills)).

## Invariants and contracts

- **Determinism.** The same blueprint, seed, settings and commands give the same run tick for tick; the only randomness is the seeded workload. The [golden and pressure lines](tests/README.md#golden-and-pressure-lines) pin every position, so they need exact floating point (no fast-math, no FMA contraction).
- **No contacts.** With SAFETY STOP on, no move brings movers into touch or across a border.
- **Units.** Millimeters and seconds outside; `per_tick_settings()` converts them once per settings change into `PerTickSettings`, per step, for the components and Kinetra. Every rule with a time in it is named in seconds in [simulation_constants.h](include/i4sim/simulation/detail/simulation_constants.h) and converts at the default step to exactly the count the factory had before. Every length and speed there, and every one a component holds or passes to Kinetra, is multiplied by the blueprint's `length_scale` (1 for every file), so a floor scaled by a power of two runs bit for bit scaled ([relation](tests/README.md#metamorphic-relations)). Positions are floor coordinates, from the floor's top-left corner; where the floor lies in the world is the blueprint's `origin` ((0, 0) for every file), which only what shows the floor in the world adds, so a floor far from the world's origin simulates as precisely as one at it and a moved floor runs bit for bit ([#381](https://github.com/SMB-M87/Kinetra-Lab/issues/381)). A mover keeps what its float position could not take for its next move (`kinetra::advance`).
- **Views read, commands change.** A component's view (`fleet()`, `traffic()`, `motion()`, ...) is a const reference; only `Simulation`'s commands change state, in tick order. Components hold no references to each other, so copies are deep.
- **Motion tick.** The order is the two type lists; no system references another, and no state outlives a tick in a context.
- **Trips.** `route` follows a trip exactly while the mover is `moving()`; its last waypoint is the destination (within 0.05 mm after a recovery detour). The simulation starts a trip only with a route it found and ends it at arrival; the follower never plans or ends one (`route_settings` in [model.h](include/i4sim/simulation/model.h)).
- **Only goals move goals.** A destination changes only through `Goals`, which cancels what depended on the old one. A queue changes only through `Production::enqueue()` and `dequeue()`, whose count reschedules waiting products.
- **Observation does not decide.** Stall detection, the event log, `FlowMetrics` and drawing change no decision.
- **Controller.** Calls that touch the simulation require `loaded()`; a load, restart or close invalidates `simulation()`. A failed load changes nothing.
- **Layers.** The logic library uses `Kinetra::Simulation` and only `input.h` and `debug.h` of `kinetra_lab` ([Lab boundaries](../../.agents/README.md#lab-boundaries)).

## Changing this module

| To | Change | Test with |
| --- | --- | --- |
| Add a key or menu row | `FactoryController::handle_keys`, or the section's function in `controller_menu.cpp` (a layer also needs `Layer`, `layer_rows` and drawing in `world_view.cpp`) | `controller_tests.cpp`; the graphics suite clicks rows by label |
| Change simulation behavior | The component that owns it | Golden and pressure lines change: print with `KINETRA_PRINT_GOLDEN=1` and explain why in the commit |
| Restructure | Anything | Golden and pressure lines stay identical, and the standard experiment equals its recording ([experiments](tests/README.md#experiments)) |
| Add a motion-tick step | A type with `run(MotionTick &)` or `run(MoverStep &)` in its type list; hand-offs in the context, state as members | As above, plus a `MotionBench` case |
| Add a rule with a time | Seconds in `simulation_constants.h`, converted in `per_tick_settings()` | The step cases, then the convergence experiments |
| Add a setting or policy | `MotionSettings`, its component, `configure_motion`, a row, `scenario.cpp` and the [format](blueprints/README.md#scenario-section-format) | Simulation cases; a scene that shows it becomes a showcase scene |
| Add a blueprint field | `blueprint.cpp` and the blueprint guide; the bundled originals stay unchanged | Loader cases |

Pitfalls: convert Y with `flip_y` at the camera, never in the simulation; divide world-unit line widths by the zoom; the drawing order is the layering. No test is pixel-exact: compare frames saved with `I4SIM_CAPTURE`.

## Tests

The headless suites are `kinetra_i4sim` (rules), `kinetra_i4sim_golden` and `kinetra_i4sim_pressure` (pinned runs), `kinetra_i4sim_contact` (label `soak`: 100,000 ticks without contact on every factory), `kinetra_i4sim_controller`, `kinetra_i4sim_relocation`, `kinetra_i4sim_arguments` and `kinetra_i4sim_bench_adapter`; `kinetra_i4sim_graphics` and `kinetra_smoke:i4sim*` need OpenGL. The [test guide](tests/README.md) describes each.

```sh
cmake --preset release && cmake --build --preset release
ctest --preset release -R '^kinetra_i4sim'
cmake --workflow --preset graphics   # adds kinetra_i4sim_graphics
```

## Provenance and differences

Reference: [SMB-M87/i4sim](https://github.com/SMB-M87/i4sim) at `47230111b69c535d59fda4fe8af90fb7aaa80787`. Five of its blueprints are bundled with only the cap changed (`timeCap` in seconds), `MAS-demonstrator` is the test fixture `test-environment`, and `H` became a showcase scene; MIT attribution is in [LICENSE](LICENSE), and translated engine algorithms carry the [engine license](../../external/Kinetra/LICENSE). Both recipes are implemented: Trimmer with four interactions and TrimmerPersonalized with six, 5 s each. Deterministic ticks replace MQTT and the actors; waypoint paths replace Bezier curves; each mover keeps its own parking place; contacts are episodes instead of a cooldown; one `summary.json` replaces the text logs; `RVODeadlock` became the RVO experiment, and radial-border steering is no mode. Bit-for-bit parity is therefore ruled out.

## Open points

- With every layer on, the debug menu needs about 700 pixels (810 with AIDS).
- A parked mover can still seal an exit that MAKE WAY cannot open; DEPARTURE CHECK only delays the departure into it.
- Predictive passing and RIGHT OF WAY stay off by default: passing is mixed under Improved, and RIGHT OF WAY costs a few products ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-27-stall-remedies-in-the-engine)).
- A free mover whose enclosed place is shut in waits in the aisle, up to 150 s, and RIGHT OF WAY sees a first stall only after a route recovery ([standstills](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-make-way-standstills#open-points)).
- The HUD does not show SAFETY STOP's count, nor which systems are off; only the SYSTEMS rows do.
- Waiting under Original and Reciprocal, and Improved's contacts without SAFETY STOP, still move with the step ([convergence](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-convergence-checks#open-points)).
- Improved waits about four times as long at the default step as at 1600 steps per second (#244). The cause is Kinetra's `steer()`: its avoidance switches on when a ray along the mover's velocity meets a neighbor's box widened by the clearance and then turns toward an escape velocity at top speed. The acceleration limit gives a velocity change of 120 mm/s per step at 200 steps per second, more than the speeds of a slow approach, so the mover overshoots the switching point and turns back every few steps: a limit cycle in place, where at 1600 steps per second (15 mm/s per step) it slides along the clearance ([tests](tests/README.md#convergence-checks)). Neither the exact relaxation nor the pair time of impact touches it; it needs a change to `steer()` in Kinetra. Kinetra's bounded escape (`kinetra::SteerAvoidance::bounded_escape`, Kinetra #188 and #189) is that change, behind `NumericsSettings::bounded_escape` (`boundedEscape`, off by default). It ends the chatter, and SAFETY STOP cuts 90 % fewer ticks at the default step, but it does not yet converge, and movers wait longer at every step: about 21 s per mover-hour with a goal at 1600 steps per second, against about 5.5 with the plain escape. `steer()` sees no walls. Where a mover meets another in an aisle too narrow for both, as the 240 mm between a producer's block and the floor's edge, the bounded escape takes a side a wall closes, or finds every side closed, and stands. The plain escape backs the mover off there. Listing the borders as obstacles of `steer()` does not help: a mover running flush along a wall is then inside its clearance.
- No result pins two orders of a motion tick. Route preparation before the snapshot changes no run today: preparation changes only routes and progress counts, which the snapshot does not read, as a moving mover always keeps a waypoint. Progress before arrival decides only whether an arriving mover keeps its count of ticks without progress; until its next goal resets it, only `stalled()` and the plan to that goal read it, and that plan only for a manual goal or a holding place, which no recorded run gives right after such an arrival. `NumericsSettings::arrival_resets_progress` (`arrivalResetsProgress`, off by default, [#363](https://github.com/SMB-M87/Kinetra-Lab/issues/363)) ends the count at the arrival, whatever the order: a probe found one such arrival in the standard experiment's 400 runs (after 279 ticks without progress) and none in the 300 runs of [arrival-progress.json](experiments/arrival-progress.json) and [arrival-progress-reciprocal.json](experiments/arrival-progress-reciprocal.json), and no plan reading a stale count; with the switch on, all of them and their event logs stay bit for bit as with it off. It is turned on with the plan's other switches (#244, step 11).
