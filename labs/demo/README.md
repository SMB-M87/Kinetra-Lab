# Demo

The Demo is Kinetra-Lab's reference application for the public Kinetra engine. Its scenarios show streamed terrain, physics and contacts, route planning and local avoidance. Start it through the bundled launcher or `kinetra_demo`. [Setup and commands](../../README.md#quick-start) are in the root README.

## Table of contents

- [Purpose and scope](#purpose-and-scope)
- [Scenarios](#scenarios)
- [Controls](#controls)
- [Concepts](#concepts)
- [Structure](#structure)
- [How it works](#how-it-works)
- [Invariants and contracts](#invariants-and-contracts)
- [Changing this module](#changing-this-module)
- [Tests](#tests)
- [Open points](#open-points)

[Parent guide](../README.md) · [Project overview](../../README.md) · [Documentation index](../../docs/README.md)

## Purpose and scope

The Demo owns its policy: world generation, the population and where it spawns, agent decisions (wander, commands, sleep, holding), the showcase scripts, the player's controls, the tuning values and the debug menu's content. The mechanisms come from Kinetra: physics and contacts, `Navigation`, `steer` and reciprocal avoidance (`reciprocal_steer`), passing (`PassingCoordinator`), the spatial grid, chunk residency, the fixed clock, the camera, and the runtime with its overlays.

It is not a collision-free crowd simulation: steering and navigation use conservative envelopes, agents can still touch, and a dense crowd can keep an agent from arriving.

## Scenarios

DEMO in the launcher opens the [scenario menu](../../docs/media/launcher-demo-scenarios.png); SCENARIOS in the settings panel returns to it. `--scenario <name>` (lowercase) starts one directly, with either executable; Terrain is the default.

| Scenario | What to try |
| --- | --- |
| Terrain | Explore the seeded world and click to plan routes through it; the launcher's `--agents` sets the crowd |
| Gravity | Dynamic shapes fall onto ramps; use GRAVITY, RUNNING and SINGLE TICK to examine contacts |
| Maze | Six agents shuttle across a labyrinth; click a far cell to send the player |
| Doorway | Two groups shuttle through one opening; compare AVOIDANCE RECIPROCAL and LEGACY |
| Corridor, Crossing | Two groups of six swap ends through a corridor, or cross at right angles; try PASSING |
| Circle, Bottleneck | Sixteen agents cross a circle, or leave a room through one 2.4-unit exit, and come back |
| Chaos | Forty agents travel to seeded random points between pillars |
| Fleet, Swarm | Formations follow lures around an oval and meet head-on; a swarm flows along a figure eight |

From Maze on every scenario is a **showcase**: a [`Showcase`](include/demo/world/showcase.h) script sends its agents on, so the motion repeats without input, and its agents hold where their travel ends instead of wandering. A script is one of three classes in a `std::variant` ([showcase_scripts.h](include/demo/world/showcase_scripts.h)): `ShuttleScript` (each agent cycles its stops, turning together or alone), `RoamScript` (seeded random points of an area) and `FollowScript` (slots beside lures that travel closed loops). A user's command takes an agent from the script until it holds at that goal; a group that turns together does not wait for it.

## Controls

| Input | Behavior |
| --- | --- |
| WASD / arrows, Q/E | Move and rotate the player (cancels a walk); in Ghost, move only the camera |
| Click | Select an agent, command the selected agent, otherwise walk the player; in Ghost, teleport the player |
| Shift+click | Walk the player, never select |
| SETTINGS / Ctrl | Open the settings panel and pause |
| DEBUG / Shift+Ctrl | Open the debug menu, which switches Debug Mode on |
| Wheel, ZOOM row | Zoom in Debug Mode: 5–100 px/unit, 17–100 outside it |

The inspector shows the selected agent's state, motion settings, goal, route and steering; LOCKED keeps the camera on it (Ghost wins). `kinetra_demo --scenario doorway --seed N --ticks N --inspect X,Y`, with the coordinates of the inspector's CLI SELECTOR row, writes one JSON record per tick without a window, at the default settings.

The debug menu ([`debug_menu`](include/demo/debug/menu.h), over [`DebugChoices`](include/demo/debug/choices.h), tested without a window) has one section open at a time:

| Section | Rows |
| --- | --- |
| SIMULATION | RUNNING, SINGLE TICK, UPS (120 is real time), FPS, GRAVITY |
| LAYERS | VELOCITY, FORCES (SEEK, AVOIDANCE, SEPARATION, RESULT), AIDS (ENCOUNTER, WANTED, TRAIL, SENSING, ALL BODIES), PATHS, COLLISION SHAPES, ACTIVE AGENTS, HOME RANGE |
| MOTION | AVOIDANCE (RECIPROCAL or LEGACY), MAX SPEED, ACCELERATION, RESPONSE, CLEARANCE, then HORIZON and PASSING BIAS, or LOOKAHEAD, SEPARATION and SEP WEIGHT |
| AGENTS | WANDER (STEERING or ROUTE), HOME RANGE, WANDER REACH, WANDER JITTER, CLICK SETS GOAL, PASSING |
| SYSTEMS | SHOWCASE RUNNER, STEER AGENTS, STEER PLAYER, STEP WORLD; all start on |
| Below the rule | ZOOM, GHOST CAMERA, RESET PARAMETERS |

MOTION and AGENTS change the simulation's [`Tuning`](include/demo/world/tuning.h) between ticks, within `tuning_step`. Arrows are a share of MAX SPEED or ACCELERATION and scale with the world ([debug arrows](../../docs/architecture.md#session-ownership-and-frame-flow)). FORCES and AIDS are recorded only while shown, change no motion, and show at once when chosen while paused: the simulation keeps what the last tick's steering read (`SteeringInputs`), and Kinetra's [`RefillDiagnostics`](../../external/Kinetra/src/simulation/README.md#diagnostics-of-a-paused-simulation) with Demo's `ReplaySteering` refills them bit for bit ([screenshot](../../docs/media/demo-aids.png)).

SYSTEMS switches systems of a tick off and on again, a debug function ([switching systems off](../../docs/launcher-overlays.md#switching-systems-off)); while one is off, the session's summary and the `--inspect` trace name it (`systems off: …`), and RESET PARAMETERS switches them all on again. Each with a row may be off because no later system needs its output unguarded: without SHOWCASE RUNNER the script pauses, and `PassingAdapter` forgets the last tick's events itself while PASSING is off; `PrepareTick` takes the last tick's acceleration and turn off the awake agents and the player, so without STEER AGENTS or STEER PLAYER they coast; without STEP WORLD nothing moves. `PrepareTick` (its snapshot) and `NavigateAgents` (the targets per agent, and which agents sleep in the world) have no row, as passing, the steering and physics index what they fill; `PassingAdapter` has none because PASSING is its switch (`demo::tick_systems` in [simulation.h](include/demo/simulation.h)).

## Concepts

| Term | Meaning |
| --- | --- |
| World unit | The Demo's length: the player is 1.3 by 0.8 units, an agent about 0.64; a terrain chunk is 32 units square |
| Tick | One fixed step of 1/120 s from `kinetra::RunClock`, at most `FrameCommands::tick_limit` per frame |
| Mover, mover index | A moving body: an agent, the player or a prop. `BodyStore` keeps movers in the order they were added; that place is the mover index, by which the tick numbers them |
| Body handle | A `kinetra::BodyHandle`, a body's name for its whole life; a removal changes no other handle. A body's *index* in the world is the order physics visits, which every swap-remove changes |
| Resident / active area | Around the player: 1.25× the widest debug view is kept (terrain, agents); 1.75× the widest normal view is awake and populated |
| Awake / dormant agent | An awake agent steers, plans and takes commands; a dormant one stands as a fixed obstacle, asleep in the world, keeping activity, goal and timers but no route |
| Activity | Wander, commanded travel or hold: a state of `Agent`'s `kinetra::StateMachine`, apart from being awake |
| Home range | Where an agent was placed, and the distance (12 units, tunable) beyond which it turns back |
| Trip, walk | An agent's travel or wander leg, and the player's walk to a click: each a Kinetra [`RouteFollower`](../../external/Kinetra/docs/engine/navigation.md#route-following) |
| Ghost camera | A debug camera free of the player; it streams only a drawing preview, never physics or population |
| Reciprocal / legacy | The two avoidance models: Kinetra's `reciprocal_steer` (velocity obstacles, shared responsibility), or `steer` with obstacle probes and separation |

## Structure

```mermaid
classDiagram
    class DemoSession {
        frame order, panels
    }
    class DebugChoices {
        what the menu chose
        apply()
    }
    class Application {
        clock, pause, gravity
        camera, lock, pointer
    }
    class Simulation {
        stream(), update(), commands
        const views of its parts
    }
    DemoSession *-- Application
    DemoSession *-- DebugChoices
    Application *-- Simulation
    Application *-- TickSnapshots : poses around the last tick
    Application *-- AidTrails
    Simulation *-- BodyStore
    Simulation *-- TerrainStreamer
    Simulation *-- PlayerWalker
    Simulation *-- Selection
    Simulation *-- Population
    Simulation *-- SteeringRecord
    Simulation *-- TickPipeline : systems of a tick
    TickPipeline *-- ShowcaseRunner
    TickPipeline *-- PassingAdapter
    Population *-- "0..1200" Agent
    Agent *-- StateMachine : activity
    Agent *-- RouteFollower : trip
    BodyStore *-- World : bodies by handle
    TerrainStreamer *-- Navigation
    Agent ..> BodyStore : body handle
```

*Takeaway:* ownership runs one way, from the session down; everything names bodies by their stable handle. `Simulation` orders its parts and hands them out only as const views (`bodies()`, `streamer()`, `population()`, `walker()`, `selection()`, `record()`, `passing()`, `showcase()`); every change is one of its commands. Of the tick's systems only `ShowcaseRunner` (the script) and `PassingAdapter` (the plans) keep state. `DebugChoices` is the one store of what the menu chose, and `debug_menu()` builds stateless rows over it. Only `DemoSession` and the renderer need a window ([class split](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-refactor-program#demo)).

`kinetra_demo_logic` holds everything that decides and builds without the runtime; `kinetra_demo_presentation` adds `presentation/`; `kinetra_demo` is `main.cpp`. Headers sit under `include/demo/` by topic, mirrored in `src/`: `world/` (the simulation's parts, agents, showcases, terrain, tuning, the tick), `debug/` (layers, choices, menu, trails), `frame/` (snapshots), `input/` (commands and the window-free key mapping) and `presentation/`; `application.h`, `simulation.h`, `scenario.h` and `zoom.h` at the top.

## How it works

### A frame

The settings panel and debug menu take the input first (an open panel pauses through `kinetra::ModalPause`); `DebugChoices::apply` completes the frame's commands with what the menu decided; `Application::advance` then applies toggles and zoom, streams, resolves a click against this frame's camera, streams again, and runs the ticks the clock owes at the UPS rate. Everything that changes the simulation happens before its ticks, in a fixed order. The clock consumes time even while paused, so resuming never replays it.

Drawing blends each body's pose before and after the last tick (`TickSnapshots`, `Application::presented_pose`); a teleported or moved body shows its exact state, and after a pause or a change of UPS the blend starts from the current poses. The renderer draws movers in mover order and terrain in loaded order, never in the world's order, which removals shuffle ([drawing between ticks](../../docs/architecture.md#session-ownership-and-frame-flow)).

### Streaming

`Simulation::stream(camera)` runs every frame. Its areas follow the player and the viewport, never the zoom or Ghost, so zooming never wakes distant simulation:

1. **Evict** movers outside the resident area (never the player), after every passing plan ends; `BodyStore::evict` removes them one by one by swap-remove, so the others keep their handles and their order.
2. **Forget** chunks that left, so a revisit populates them afresh; **update** the resident chunks through Kinetra's `ChunkCache`.
3. **Populate** each chunk that reaches the active area for the first time with up to 12 agents, seeded by terrain seed and chunk coordinate, so exploration order does not matter.
4. **Load terrain** if anything changed: a body loaded before keeps its handle, one no longer loaded is removed, a new one appended. Rebuild the navigation over the active area plus a 24-unit margin, and replan every route.
5. **Wake** agents whose body overlaps the active area, and put the rest to sleep.

**A floating origin** (#244's step 9, [#381](https://github.com/SMB-M87/Kinetra-Lab/issues/381), `NumericsSettings::local_origin`, off by default). Before step 1, when the player is more than `Simulation::rebase_chunks` (16) chunks from `Simulation::origin()` on an axis, `stream()` moves the origin to the player's chunk (`Simulation::rebase()`): the movers move by the difference of the two corners, every loaded terrain body becomes its chunk's body in the new frame (`TerrainStreamer::rebase()`), the agents' homes, goals and trips, the player's walk, the selection, the passing plans (`kinetra::PassingCoordinator::translate()`, `kinetra::RouteFollower::translate()`) and the view move with them, and the terrain loads again in step 4. A point near the new origin moves exactly; one nearer the old origin rounds once. The chunks, the preview and the spot kept free at the start stay in world coordinates, which seed the terrain; the streamer and the population convert at that boundary (`TerrainStreamer::local()`), and `Application` moves its camera by the same difference and starts the drawn poses and trails afresh. So far out the simulation still computes in coordinates below a few hundred units.

The world changes only by removal and insertion, so a body keeps its handle for life; only the world's order, which physics visits, moves. Terrain chunks are seeded circles and rotated boxes, the same on every visit; generation keeps the start free but does not guarantee a connected world.

### A tick

`Simulation::update` validates the tuning and runs a `kinetra::Pipeline` over a `TickContext` ([tick.h](include/demo/world/tick.h)), whose type list is the order:

1. `ShowcaseRunner` clears last tick's passing events and advances the script: legs begin, and their plans end, before agents navigate.
2. `PrepareTick` copies the movers into one snapshot: sleeping agents fixed and still, awake ones cooperative. Every mover's steering reads it, so steering order cannot matter.
3. `NavigateAgents` advances each awake agent's navigation to a target and sets its body's sleep flag in the world from its activity.
4. `PassingAdapter` (with PASSING on) replaces the targets of agents in a passing plan.
5. `SteerAgents` turns each target into an acceleration with `local_acceleration`, under the avoidance model, and records forces and aids when asked.
6. `SteerPlayer`: keys drive the player and cancel a walk; a walk follows its route and steers around movers with `steer`.
7. `StepWorld`: `World::step` integrates and resolves contacts; a sleeping body stays bit for bit as it fell asleep.

Agents treat the player and props as non-cooperative and take the whole avoidance. An agent on a route avoids only movers, since the route keeps its own terrain clearance; avoidance can push it off the route, and with `NumericsSettings::replan_off_route` (off by default) `NavigateAgents` then plans its route again from where it stands as soon as terrain blocks a circle of its bounding radius plus the clearance swept straight to its next waypoint, at most every `Agent::off_route_replan_seconds` (a quarter second) after the trip's last plan; a steering wanderer also avoids terrain, which reciprocal avoidance meets as turned boxes (Kinetra's `MixedPairs::shapes`), so the space beside a wall stays free. `AVOID LIMIT` counts agents whose avoidance could not meet every constraint.

**Passing.** With PASSING on (off by default), Kinetra's [`PassingCoordinator`](../../external/Kinetra/docs/engine/navigation.md#predictive-passing) gets the snapshot's movers by mover index. Only agents on commanded travel are free: a wanderer's leg is too short and random to agree on lanes. Lanes are checked against the terrain with a box sweep; an agent whose plan ends replans. Every change of mover indices (eviction, `arrange`, `place_agents`, PASSING off) first ends every plan. With PASSING off a tick computes exactly what it did before.

**Rules in seconds.** Every rule of a tick is in seconds but five, which `NumericsSettings::rules_in_seconds` (#244, step 10, off by default until the plan's last step) also puts in seconds, each at its value at 120 ticks per second, the reference tick of 1/120 s (`reference_tick_seconds`): the passing lane guard samples another mover's path every 4 reference ticks, rounded to whole ticks of the run; a passing plan's progress is a share of one reference tick's travel at the top speed; reciprocal avoidance asks an overlapping pair to come apart within one reference tick (`AvoidanceSettings::overlap_horizon`) instead of one update; a steering wanderer's angle drifts by one draw per reference tick of time, a random walk whose spread per second does not shrink at finer ticks, as a draw per tick scaled by the tick would; and a follow script (Fleet, Swarm) commands its agents every quarter second, keeping the remainder, where per tick it waits a quarter second from the tick that gave the last command and so rounds the interval up to whole ticks (0.267 s at 60 ticks per second, 0.254 s at 240). At 120 ticks per second the switch changes no run, bit for bit; at another tick rate each rule means what it means at 120. Demo itself runs at 120 ticks per second; another rate is a bench variant's `ticksPerSecond` ([convergence](#convergence)).

**Arrival after the move.** An agent arrives in its navigation, at the start of the tick after the step that reached its goal, and by then the `ShowcaseRunner` may already have given its next command: the arrival is lost, a hold does not start, and the leg is not counted. A tick is the window in which this happens, so a coarser tick loses more arrivals. `NumericsSettings::arrival_after_move` (found by step 10's convergence check, off by default) lets every awake agent arrive at the end of `StepWorld`, at the state the step left (`Agent::arrive()`), as D3's phases read the state after every move; it changes runs at every tick rate, 120 included.

### Agent lifecycle

The three activities are the states of `Agent::Activity`, a `kinetra::StateMachine<Wandering, Travelling, Holding>`; each state holds the data of one visit.

| From | To | When |
| --- | --- | --- |
| Wandering, Holding | Travelling | `retarget()`: a click, CLICK SETS GOAL or a showcase leg; 20 active seconds at most |
| Travelling | Wandering | Within 0.6 units of the goal, or the 20 seconds passed |
| Travelling, Wandering | Holding | The travel ends for an agent that holds on arrival, or a showcase starts (`hold_on_arrival()`) |

Sleep is no state: it drops a trip's route and keeps activity, goal and timers, and the agent replans on waking.

| Decision | Demo policy |
| --- | --- |
| Wander by steering (default) | No route: aim at a point WANDER REACH ahead whose angle drifts by seeded jitter, blending toward home beyond 60 % of the range; a stalled wanderer turns on the spot to leave a pocket |
| Wander by route | Seeded headings with bounded turns, short reachable goals 4–8 units away, legs of 0.8–1.6 s |
| Commanded travel | Always a planned route, since the goal can lie behind obstacles; an occupied click goes to the nearest free node |
| Replan | Every two seconds and after terrain changes; a replan without a route drops the route and keeps the goal |

Navigation is Kinetra's [planner](../../external/Kinetra/docs/engine/navigation.md) with one-unit spacing and a conservative 0.85-unit envelope; outward recovery lets a body pushed into the margin leave it.

## Invariants and contracts

- **Determinism.** A seed fixes terrain, the population and every agent's random sequence; the same seed, viewport and commands repeat exactly. The characterization lines hold on Linux and Windows because the logic takes `sin`, `cos`, `exp`, `atan2` and `asin` from Kinetra's `math.h` and no length from `std::hypot` ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-golden-tests-on-windows#problem)).
- **Handles name bodies.** Every world body is a mover of `BodyStore::movers()` or a terrain body of `TerrainStreamer::handles()`; only `BodyStore` changes the world, and a removal changes no other handle.
- **Two orders.** Mover order (the order added, which eviction keeps) drives the snapshot, avoidance ids, passing and the steering record. The world's order is what physics visits and follows only from the order of calls, so a run repeats exactly, but the same bodies in another world order can step differently ([indices and handles](../../external/Kinetra/docs/engine/math-physics.md#bodies-in-a-world-indices-and-handles)).
- **Sleep is the world's.** The sleep flag lives on `kinetra::World` and moves with the body; `NavigateAgents` sets it before every step, and Demo keeps no copy.
- **Trips.** The player's walk and an agent's trip are each a `RouteFollower`, and nothing else changes their goal, route or replan time.
- **Ghost isolation.** A ghost camera changes what is drawn, never what is simulated.
- **One store each.** What the menu chose is `DebugChoices`; gravity is `Application::gravity()`; drawing state (`TickSnapshots`, `AidTrails`) is presentation only and never read by the simulation.
- **Tick order.** The pipeline's type list is the order, and every system is on unless a SYSTEMS row switched it off; a system reads and writes only its context and its own state. Every recorded result is a run of all of them.
- **Views read, commands change.** Parts are handed out as const views; every change is a `Simulation` command, which orders the parts.
- **Origin.** Every position the simulation holds, takes and gives is relative to `Simulation::origin()`, a chunk's corner in the world; only the terrain's chunks and preview are in world coordinates. Only `NumericsSettings::local_origin` moves it, in `arrange()` and in Terrain's `stream()`, and every kept point moves with it.
- **Tuning.** `Simulation::update` throws `std::invalid_argument` before anything moves for tuning that `validate` rejects. Units are world units, seconds and radians; pointer and zoom in logical pixels.

## Changing this module

- **A tunable value.** Add it to `MotionTuning` or `WanderTuning` with today's literal as default, check it in `validate`, give it a `tuning_step` and a row in [src/debug/menu.cpp](src/debug/menu.cpp). The characterization lines stay unchanged.
- **A step in a tick.** A system with `run(TickContext &)` at its place in the `TickPipeline`, and its entry in `tick_systems` (a row, or `false` when a later system needs its output unguarded); hand-offs in the context, state as members. The characterization shows any change of order.
- **A debug layer.** A `Layer` value (and `parent_layer` for a part), a color, a row in `layer_rows`, its drawing; what the simulation must record for it, derived in `DebugChoices::apply`. `debug_menu_tests.cpp` checks the rows.
- **A showcase script.** A class with `agent_count` and `update(dt, agents, legs)`, starting legs only through `ShowcaseLegs::send`, as an alternative of `Showcase::Script`; test it alone in `showcase_tests.cpp`.
- **An agent activity.** A state type in `Agent::Activity`, entered with `activity_.change<State>(*this)`, saying what `wandering()` and `holding()` report.
- **A test with exact geometry.** `arrange` the movers and obstacles instead of relying on seeded terrain; `place_agents` and `command_agent` set up agents (`terrain_tests.cpp`, `passing_tests.cpp`).
- **A behavior change.** Print the new characterization lines with `KINETRA_PRINT_GOLDEN=1`, copy them into `crowd_characterization_tests.cpp` and `scene_characterization_tests.cpp`, record [standard.recording.csv](experiments/standard.recording.csv) anew from `recording.csv` of the standard experiment ([experiments](#experiments)), and explain why. A refactor leaves every line as it is; a changed fingerprint behind unchanged counts means changed arithmetic or order.
- **Pitfalls.** Reordering floating-point operations or the world's calls (`add_mover`, `insert_terrain`, `evict`, `remove_terrain`) changes the lines even when it looks equivalent. A reference into the world is valid until the next `stream`, an index until the next removal: hold a handle.

## Tests

All suites but the graphics one run without a window and share [demo/testing/scenes.h](tests/include/demo/testing/scenes.h) (target `kinetra_demo_testing`), so a class split changes the helpers, not the cases.

| Source | CTest suite | Coverage |
| --- | --- | --- |
| [crowd_characterization_tests.cpp](tests/crowd_characterization_tests.cpp) | `kinetra_demo_crowd_characterization` | Dense idle and streamed crowds in both wander modes, pinned to recorded lines with crowd invariants every frame |
| [scene_characterization_tests.cpp](tests/scene_characterization_tests.cpp) | `kinetra_demo_characterization` | Every authored scenario, legacy steering with every force and aid, PASSING, and the player's routes, each 2400 frames pinned to a fingerprint of the whole state plus counts of what it exercised; the SYSTEMS rows: each system off alone, every row clicked twice, PASSING off equal to its system off |
| [crowd_stability_tests.cpp](tests/crowd_stability_tests.cpp) | `kinetra_demo_crowd` (label `soak`) | 60-second dense crowds and 100,000-tick runs: finite motion, the swept-event budget, the population kept |
| [terrain_tests.cpp](tests/terrain_tests.cpp) | `kinetra_demo_terrain` | Streaming, population, sleep and wake, holding, both wander modes, home range, commands, detours, arrival, the player's walk, Ghost isolation, the local origin of an arrangement and Terrain's floating origin, replanning off a route |
| [application_tests.cpp](tests/application_tests.cpp), [debug_menu_tests.cpp](tests/debug_menu_tests.cpp), [scenario_tests.cpp](tests/scenario_tests.cpp), [showcase_tests.cpp](tests/showcase_tests.cpp), [world_classes_tests.cpp](tests/world_classes_tests.cpp) | `kinetra_demo` | The frame, pause, UPS and input; tuning; forces and aids, also refilled while paused; snapshots and trails; the menu's rows; the scenarios; each showcase script and every showcase for 40 s; each part of the simulation on its own, and the rules in seconds at 60 to 480 ticks per second (passing's sample and progress, the overlap horizon, the wander drift, a follow script's commands) |
| [passing_tests.cpp](tests/passing_tests.cpp) | `kinetra_demo_passing` | Plans ending on a new goal, PASSING off and `place_agents`; four pressure situations under both models, asserting outcomes |
| [metamorphic_tests.cpp](tests/metamorphic_tests.cpp) | `kinetra_demo_metamorphic` | Metamorphic relations (#243, steps 10 and 11): a scene scaled by a power of two runs bit for bit scaled; arranged scenes (head-on, a column, a crossing, a doorway) turned about the arena's center, moved by whole chunks and with their agents added in reverse order give each agent's arrival within 6 ticks, the same passing plans, no deep overlap and the closest approach within 0.02 units, under both models; with the local origin (#244, step 9) a move by whole chunks, 1,024 and −3,000 included, bit for bit, and a Terrain run 1,024 chunks out that rebased on its way as one that did not; the relations that fail are `finding:` cases marked `should_fail` ([relations](#metamorphic-relations)) |
| [presentation_tests.cpp](tests/presentation_tests.cpp) | `kinetra_demo_graphics` (label `graphics`) | The inspector, the length and layering of arrows and routes, the aids |
| [bench_adapter_tests.cpp](tests/bench_adapter_tests.cpp) | `kinetra_demo_bench_adapter` | The experiments' adapter: scenarios, variants and their faults, the tick rate and its ticks and seconds, the rules in seconds at 120 ticks per second equal to the rules per tick bit for bit, a run without offsets equal to the `Application`'s, the start offsets, runs equal on one thread and on four, legs and formation, the event log, `runs.csv` and the statistics, the comparison's metrics read from a line of `runs.csv` with the objective's tiers and margins; a variant against itself equivalent on every tier, and legacy steering against reciprocal avoidance decided, through Kinetra's paired statistics ([experiments](#experiments)) |
| [bench_smoke.cmake](tests/bench_smoke.cmake) | `kinetra_demo_bench_smoke` | The smoke experiment through `kinetra_bench` on two threads and on one, equal by runs and event logs; the comparison smoke experiment, the copy *equivalent* and legacy steering *worse* on tier 2, and two outputs of it *equivalent* by `compare`; the convergence smoke experiment, an A/A at 240 ticks per second, *equivalent* on every gate |
| [CMakeLists.txt](CMakeLists.txt) | `kinetra_demo_arguments`, `kinetra_smoke:demo` | Invalid `--frames`; a 120-frame start and exit |

```sh
cmake --preset release
cmake --build --preset release --target kinetra_demo_tests kinetra_demo_terrain_tests kinetra_demo_crowd_tests kinetra_demo_crowd_characterization_tests kinetra_demo_characterization_tests kinetra_demo_passing_tests kinetra_demo_metamorphic_tests
ctest --test-dir build-release -R '^kinetra_demo' -LE soak
cmake --workflow --preset graphics   # adds kinetra_demo_graphics
```

The contact response of whole bodies is tested in Kinetra (`kinetra_contact_response_tests`). Desktop feel and performance need manual checks.

### Metamorphic relations

A metamorphic relation transforms a scene and states what the run must then give ([design, D13](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#metamorphic-tests)). `metamorphic_tests.cpp` arranges scenes as the passing suite does, in the authored arena with PASSING on, and runs each as authored and transformed: turned by quarter turns about the arena's center (the frame turns with it, 28 units wide and 44 high), moved by one and two chunks (32 units each), or with the agents added in reverse order, which reverses their order in the world.

| Relation | Holds | Fails (a `finding:` case) |
| --- | --- | --- |
| Quarter, half and three quarter turns | Every scene under reciprocal avoidance, and head-on, column and crossing under legacy steering, within 0.003 units of the turned path | The doorway under legacy steering: arrivals up to 425 ticks apart and other passing plans |
| Move by one and two chunks | Every scene but the legacy doorway, within 0.02 units of the path; with the local origin every scene bit for bit, the legacy doorway too | The legacy doorway: an arrival 16 ticks off |
| Reverse order | Every scene but the legacy doorway | The legacy doorway: an arrival 8 ticks off |
| Move by 1,024 and −3,000 chunks | With the local origin, every scene bit for bit, the legacy doorway too | Without it, every scene: floats step by 1/256 unit at 32,768 units, more than the 0.001 contact slop; arrivals 6 to 112 ticks late, the crossing's closest approach 0.58 units nearer |

**The local origin** (#244's step 9, [#381](https://github.com/SMB-M87/Kinetra-Lab/issues/381), `NumericsSettings::local_origin`, off by default): `arrange()` takes its layout in world coordinates and simulates it relative to `Simulation::origin()`, the corner of the terrain chunk that holds the center of its navigation area. When the world's floats hold a layout moved by whole chunks exactly, subtracting its chunk's corner gives back the unmoved layout's coordinates without rounding, since each difference is a float, so its run is the unmoved run bit for bit, wherever it lies (the doorway's rows at 1.8 units do not once moved along y, so the suite moves it along x). Every position the simulation holds, takes and gives is then relative to the origin; the suite commands goals and reads arrivals and the closest approach in those coordinates. Terrain arranges nothing and its showcases lie around the world's origin, and no experiment takes the player far enough out to move Terrain's floating origin ([streaming](#streaming)), so the switch changes no run of the experiments.

In Terrain a moved run is another run, since its chunks seed its terrain. The suite takes the player 1,024 chunks out at once and by way of two stops where the origin moves (600 units east, then 625 chunks the other way): once there, both runs hold the same terrain and agents in the same simulation coordinates and run bit for bit alike, every coordinate below 512 units, where without the local origin they are 32,768.

A turn by quarters only swaps and negates coordinates, which floating point does exactly, and every scene but the legacy doorway keeps to its turned path within 0.003 units; the doorway's six agents jostle under legacy steering, so its run amplifies any change in the order of the world's work. Long runs of the relations, the showcases turned, are not in the harness yet: the adapter would have to rebuild a showcase's script from its stops, and Demo has no metrics type for a verdict.

**Power-of-two scaling** is exact (#243, step 10, [D13](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#d13-which-metamorphic-relations-are-exact-gates)): `Simulation`'s `length_scale` multiplies every length and speed of the simulation itself (the world's cell and contact tolerances, the navigation's resolution and radius, the arrival distances, the route lookahead, the passing geometry, the steering's slow and stop radii, travel speed and floors, the neighbor range and the avoidance tolerances, `disc_line_tolerance` by its square), and an arranged scene with its bodies, goals, area and tuning multiplied by 2^k, the scale with them, gives every position, velocity and acceleration times 2^k and every angle, turn and passing event unchanged, bit for bit. The suite runs every scene under both models, with discs and with discs, boxes and pentagons, and the doorway with route wander, at 2^-2, 2^3 and 2^10, and finds no constant that does not scale. With `NumericsSettings::relative_guards` (#244, step 4) the guards are no longer scaled, as Kinetra derives each from the magnitudes it compares, and every scene with mixed shapes under both models, and the doorway with route wander, still runs bit for bit scaled. The authored layouts and the generated terrain are not scaled.

### Experiments

Seeded runs are experiments of the harness, [kinetra_bench](../../tools/bench/README.md), through Demo's adapter ([bench_adapter.h](tests/include/demo/testing/bench_adapter.h), target `kinetra_demo_bench_adapter`): Demo's first benchmark. A run is a `Simulation` driven as `Application::advance` drives it without input (the camera follows, the world streams, one tick per frame), with the camera of a new 1280 by 800 session, the default settings but the variant's, and an observer that reads the simulation after every tick; a case checks that it gives the `Application`'s motion bit for bit. It measures [Demo's objective](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#demo), tier by tier: no deep overlap and no exhausted sweep budget, then less contact, then more legs per minute, then less waiting; and in Fleet and Swarm the formation error, which decides nothing ([comparison](#the-comparison)).

| In an experiment | For Demo |
| --- | --- |
| Scenario | A showcase by its `--scenario` name (`maze`, `doorway`, `corridor`, `crossing`, `circle`, `bottleneck`, `chaos`, `fleet`, `swarm`), or `terrain-N`: Terrain with N initial agents (0 to 300). Gravity has no agents and is no scenario |
| Variant | The agents' motion: `{}` for the defaults, `"avoidance": "legacy"` for legacy steering instead of reciprocal avoidance, `"passing": true`, `"wander": "route"`; `"ticksPerSecond": N`, the tick rate, a whole number from 60 to 480 (120 by default, Demo's own); and a `numerics` object ([the comparison](#the-comparison)) |
| Seed | Chaos's roaming points and Terrain's world and crowd, as in Demo, and each showcase agent's start offset; seed 0 runs the authored scene |
| `seconds` | Simulated time at the variant's ticks per second, rounded up to a whole tick |
| `runs.csv` | `agents` at the end; `awake_agent_s`; `deep_overlaps`, pair-ticks in which two moving bodies (agents, the player, props) overlap by more than 0.01 units, and `deepest_overlap`; `sweep_exhausted`, ticks after which the world's swept-event budget was exhausted; `contact_pair_s`, pair-seconds in which two moving bodies touch (`kinetra::collide()`, through Kinetra's broad phase), and `contact_episodes`, the times a pair of them, by handle, begins to touch; `legs` that arrived and `legs_timed_out` after their 20 seconds, and `legs_per_min`; `formation_error`, the mean distance of a Fleet or Swarm agent from its slot (zero elsewhere); `waiting_agent_s`, waiting by displacement; `avoidance_limited_agent_s`; and `fingerprint`, every moving body's position and velocity after every tick |
| Output | The mean of each statistic per variant and scenario over its seeds, one column per scenario; `statistics.csv` with `--output` |
| Event log | `events/VARIANT/SCENARIO-SEED.csv`, a line per counted event: `tick,agent,event,detail`, where `event` is `arrive`, `timeout`, `deep_overlap` (no agent; `detail` the two mover indices and the depth) or `sweep_exhausted` (no agent) |

Waiting is Kinetra's `ProgressWindows` with windows of 0.1 simulated seconds and 0.01 units: an awake agent that does not hold and moves at most 0.01 units in a window waits for it, 2.5 % of its top speed, as i4sim's 10 mm/s is of 400 mm/s. A travelling agent's destination is its goal; a wanderer's is its home, since the point it aims at moves every tick, so a wanderer waits when it stands still.

| Experiment | Runs | What for |
| --- | --- | --- |
| [standard.json](experiments/standard.json) | Every showcase and `terrain-48` (the default crowd), 30 seeds of 60 s, reciprocal avoidance | Demo's benchmark; [standard.recording.csv](experiments/standard.recording.csv) is the refactor's check, recorded on Linux with GCC |
| [avoidance.json](experiments/avoidance.json) | The same, reciprocal avoidance and legacy steering, with reciprocal avoidance as the `baseline` | The two avoidance models compared: legacy steering is *worse*, on tier 2 |
| [smoke.json](experiments/smoke.json) | Corridor, Chaos, Fleet and `terrain-24`, 2 seeds of 2 s, both models | `kinetra_demo_bench_smoke`: run on two threads and on one, equal |
| [comparison-smoke.json](experiments/comparison-smoke.json) | Bottleneck, 10 seeds of 10 s: reciprocal avoidance as the `baseline`, a copy of it and legacy steering | `kinetra_demo_bench_smoke`: the copy *equivalent*, legacy steering *worse* on tier 2, and two outputs of it equivalent by `compare` |
| [convergence.json](experiments/convergence.json) | Every showcase and `terrain-48`, 30 seeds of 60 s, reciprocal avoidance with every numerics switch on at 60, 120 and 240 ticks per second against 480 as the `baseline`, under three `gates` | Demo's convergence check ([#244](https://github.com/SMB-M87/Kinetra-Lab/issues/244), D9; [convergence](#convergence)) |
| [convergence-smoke.json](experiments/convergence-smoke.json) | Bottleneck, 10 seeds of 10 s, 240 ticks per second with the rules in seconds against an equal copy | `kinetra_demo_bench_smoke`: an A/A at another tick rate passes every gate |

```sh
cmake --build --preset release --target kinetra_bench
./build-release/kinetra_bench run labs/demo/experiments/standard.json --output /tmp/demo-refactor --events \
    --recorded labs/demo/experiments/standard.recording.csv   # must end with "Every run equals the recording"
```

**Start offsets.** Of the showcases only Chaos draws from the seed (its roaming points); the others hold their agents on arrival from the start and draw nothing, so every seed would run them alike. The adapter therefore moves each showcase agent, before the first tick, from its authored start by at most `start_offset` (0.1 world units) in a direction and by a distance drawn from the seed with Kinetra's random functions; a draw that would make the agent touch a body it did not touch, or overlap one deeper, is drawn again, and after eight draws the agent keeps its start. The benchmark so measures a family of runs near each authored scene, not the scene itself. Seed 0 keeps every authored start, and Terrain, whose world and crowd the seed makes, is never moved.

Not covered: the player's input and clicks, the debug menu's tuning, and a crowd that streams while the player walks.

#### Convergence

Demo's convergence check ([#244](https://github.com/SMB-M87/Kinetra-Lab/issues/244), D9; [several gates](../../tools/bench/README.md#several-gates-the-convergence-check)) runs [convergence.json](experiments/convergence.json): every showcase and `terrain-48`, 30 seeds of 60 s, reciprocal avoidance with every numerics switch on, at 60, 120 and 240 ticks per second against 480. A tick rate converges when every gate is *equivalent*: tier 1, no deep overlap or exhausted sweep, without a margin; contact episodes within 20 %; legs per minute within 1 %. Contact is gated in episodes, not pair-seconds: almost every contact between moving bodies is a touch of one tick at the contact slop's depth (about 0.001 units), and their number is level from 60 to 480 ticks per second, so pair-seconds in contact shrink with the tick by the measure alone (Terrain, 10 seeds: 29 to 33 episodes at every rate, 26 to 32 of them one tick long, 0.14 against 0.013 pair-seconds per run at 60 and 480). For the same reason the objective's tier 2 counts contact episodes since 2026-12-04 ([the comparison](#the-comparison)); pair-seconds in contact stay a descriptive column.

Measured on 2026-12-04 (Linux, GCC, Release, 1,200 runs in 292 s on four threads), with `relativeGuards`, `rulesInSeconds` and `arrivalAfterMove`, and again with `localOrigin` too, with the same numbers, since it changes no run here:

| Ticks per second | Tier 1 | Contact episodes (gate, 20 %) | Legs per minute (gate, 1 %) | Waiting (reported) | Verdict |
| --- | --- | --- | --- | --- | --- |
| 60 | 0 against 0 | −28.4 % [−38.2, −18.3], inconclusive | −1.2 % [−1.9, −0.5], worse | +18.6 % [+7.1, +31.8] | **worse** |
| 120 | 0 against 0 | −10.5 % [−19.8, −1.3], equivalent | 0.0 % [−0.6, +0.6], equivalent | +2.5 % [−9.9, +17.3] | **equivalent** |
| 240 | 0 against 0 | −2.4 % [−12.9, +7.9], equivalent | +0.1 % [−0.5, +0.8], equivalent | −4.1 % [−14.9, +7.4] | **equivalent** |

With `replanOffRoute` too (2026-12-04, the same runs otherwise):

| Ticks per second | Tier 1 | Contact episodes (gate, 20 %) | Legs per minute (gate, 1 %) | Waiting (reported) | Verdict |
| --- | --- | --- | --- | --- | --- |
| 60 | 0 against 0 | −23.6 % [−33.6, −13.4], inconclusive | +0.5 % [−0.3, +1.4], inconclusive | +44.8 % [+19.1, +68.7] | **inconclusive** |
| 120 | 0 against 0 | −15.6 % [−25.5, −6.0], inconclusive | −0.2 % [−0.9, +0.6], equivalent | +13.7 % [−13.2, +40.3] | **inconclusive** |
| 240 | 0 against 0 | −8.5 % [−17.7, +0.9], equivalent | −0.2 % [−0.9, +0.6], equivalent | +1.5 % [−20.1, +17.4] | **equivalent** |

At 60 Doorway now completes the rounds of 480 (−0.1 %), and what keeps legs per minute from equivalent is Fleet's +4.2 % (below). At 120 the contact gate is inconclusive by Maze, Bottleneck and Chaos, whose one or two episodes a run the replanning changes; on 100 other seeds (101–200) 120 is *equivalent* to 480 on every gate, contact −0.3 % [−5.0, +4.5], where without the switch it is −5.2 % [−9.8, −0.6].

Without `arrivalAfterMove`, 120 was *inconclusive* (legs −0.5 % [−1.1, +0.1], Swarm −5.4 %). What still differs, each with its replay (`kinetra_bench run labs/demo/experiments/convergence.json --variant V --scenario S --seed N --events`):

- **Doorway at 60 ticks per second** completes one round fewer in the minute, 36 legs against 42, in every seed, with every switch on or off. The order at the door turns: at 120 and 480 agent 3 passes first (13.71 and 13.61 s in seed 1), at 60 last (15.63 s). At 60 reciprocal avoidance pushes it off its route before the door (avoidance at its limit at 11.3 to 11.5 s), and an agent on a route avoids only movers, since the route keeps its clearance from terrain ([a tick](#a-tick)): it steers straight at the next waypoint, runs into the door frame at 4 units per second at 12.55 s, and needs about a second to come free. The rounds then take 9.4 s against 8.27 s at 120 to 480, whose rounds agree within 0.03 s. No rule in ticks: the coarse tick changes who reaches the door first, and the rest is the model. `replanOffRoute` changes the model (decided with the user on 2026-12-04): the pushed agent plans a route around the frame from where it stands, and Doorway at 60 completes 41.97 legs against 42 at 480 (−0.1 % [−0.3, 0.0], equivalent), every other rate 42 as before. Letting every route agent avoid terrain locally, as a steering wanderer does, was measured first and rejected: it made 60 equal to 480 by slowing every rate to 36 legs, the door frame narrowing the opening for avoidance.
- **Fleet and Swarm's legs** are a formation's arrivals between two commands a quarter second apart, a race against the next command decided by milliseconds: Fleet +1.2 % at 120 in every seed, +4.2 % at 60, from semi-implicit Euler's lead of about half a tick under acceleration (a leg takes 0.1857, 0.1874, 0.1878 and 0.1885 s on average at 60, 120, 240 and 480); Swarm −3.9 % [−7.7, −0.3] at 120. Pooled over the nine scenarios with legs they cancel.
- **Contact episodes fall at coarse ticks** in Maze, Bottleneck and Chaos (−33 % to −54 % at 60), probably because the observer reads the bodies after each tick only, and a touch that begins and ends between two readings is not seen.

The contact gate stays two-sided, *equivalent* within 20 %, and does not take i4sim's one-sided [*not worse*](../../tools/bench/README.md#a-one-sided-gate-not-worse) (checked on 2026-12-04 against the user's rule for i4sim's tier 1): it already has a margin, so it passes while both tick rates touch, and fewer episodes at a coarse tick are the touches it steps over, as above, not a gain, which a one-sided gate would pass unseen. Tier 1 is zero at every tick rate, so without a margin it passes as [0, 0].

#### The comparison

`kinetra_bench` judges a candidate against a baseline by Demo's objective ([the comparison](../../tools/bench/README.md#the-comparison)), through `BenchMetrics` in [bench_adapter.h](tests/include/demo/testing/bench_adapter.h), which reads every value from `runs.csv`: within one output when the experiment names a `baseline`, as `avoidance.json` does, and across two outputs of the same experiment with `kinetra_bench compare`. The tiers and margins were settled with the user on 2026-12-03 ([#377](https://github.com/SMB-M87/Kinetra-Lab/issues/377)); tier 2 counts contact episodes since 2026-12-04 ([#244](https://github.com/SMB-M87/Kinetra-Lab/issues/244)), as the convergence check does, since an episode counts the same at every tick rate where pair-seconds in contact shrink with the tick ([convergence](#convergence)):

| Tier | Metric | Better | Margin |
| --- | --- | --- | --- |
| 1 | `deep_overlaps_and_exhausted_sweeps`: deep overlaps in pair-ticks plus ticks with the sweep budget exhausted | lower | none |
| 2 | `contact_episodes`: the times a pair of moving bodies starts to touch | lower | 5 % of the baseline |
| 3 | `legs_per_min` | higher | 1 % |
| 4 | `waiting_agent_s`, by displacement | lower | 5 % of the baseline |

The verdict rule is the one every lab shares ([rule](../../tools/bench/README.md#the-verdict-rule)): a tier is *worse* when its whole interval lies above zero and reaches past the margin, *better* only when it lies wholly past the negative margin, *equivalent* within the margin, and otherwise *inconclusive*, and the next tier decides. The formation error, a measure of Fleet and Swarm alone, is descriptive: the report shows it, per scenario and pooled, and it never decides, so no tier has to leave scenarios out. The other columns are descriptive too, each with its direction; the deep overlaps, exhausted sweeps and timed-out legs are listed with the rule-of-three bound when no run shows one. Legs per minute is a rate pooled by log ratio over the scenarios that have legs, each weighing the same; Terrain commands no legs, so it leaves tier 3 out, and Fleet's and Swarm's thousands of legs per minute do not outweigh the other showcases' tens (settled with the user on 2026-12-03, [rule](../../tools/bench/README.md#the-verdict-rule)). A seed in which one side completes no leg takes half a leg per run on both sides (`BenchMetrics::continuity`), so that it shows as a loss. An experiment may name `gates` on these tiers; Demo still refuses `warmupSeconds`. Every rate in `runs.csv` is in seconds at the run's own ticks per second; tier 1 counts pair-ticks and ticks, whose goal, zero, is the same at every tick rate. A variant may carry a `numerics` object, the switches of #244's plan in `MotionTuning::numerics` (`NumericsSettings`, each off by default): `relativeGuards` (step 4) sizes every rounding guard of Kinetra's steering, avoidance and contacts relative to the magnitudes it compares (`kinetra::ToleranceMode::relative`), none scaled by `length_scale`; `rulesInSeconds` (step 10) counts in seconds the rules that counted in ticks ([convergence](#convergence)); `arrivalAfterMove` lets an agent arrive at the state after the step that reached its goal ([a tick](#a-tick)); `replanOffRoute` lets an agent that avoidance pushed off its route plan it again when terrain blocks the way to its next waypoint ([a tick](#a-tick)); `localOrigin` (step 9) simulates relative to a local origin: an arranged layout's chunk ([relations](#metamorphic-relations)) and Terrain's floating origin ([streaming](#streaming)), which no experiment arranges or reaches.

Measured on 2026-12-03 (Linux, GCC, Release): the standard experiment against itself, two outputs by `compare`, is *equivalent* on every tier, every interval [0, 0]; `avoidance.json` finds legacy steering *worse* on tier 2, contact 0.024 against 1.083 pair-seconds per run, +4508 % [+4024, +5021], after tier 1 equivalent; with tier 2 in episodes (2026-12-04) it is still *worse* there, 2.30 against 10.15 episodes per run, +341 % [+309, +373], and the tiers after it are unchanged (no deep overlap and no exhausted sweep in either); tier 3 is also worse (−37.0 % [−37.6, −36.4] legs per minute over the nine scenarios with legs; −60.3 % [−62.3, −58.4] when it was pooled by difference) and tier 4 better (−27.4 % [−33.7, −21.0] waiting), and the formation error is 0.32 against 0.76 units, +140 %.

## Open points

- Demo's convergence check passes at 120 and 240 ticks per second and fails at 60 ([convergence](#convergence)): the doorway's order at 60, where an agent on a route runs into the door frame because it does not avoid terrain locally. With `replanOffRoute` Doorway converges at 60, which stays *inconclusive* by Fleet's formation race and the contact episodes the observer misses at a coarse tick; 120 is *equivalent* on 100 seeds and *inconclusive* on the check's 30.
- Metamorphic findings ([relations](#metamorphic-relations)): the doorway under legacy steering parts under every turn and a reorder, and under a move without the local origin; without the local origin, 32,768 units from the origin every scene arrives late (the mark goes when #244's last step turns the switch on). Long runs of the relations need the showcases transformed in the adapter.
- Terrain's floating origin moves positions whose frame changes mid-run, so a run that rebases near the world's origin is not bit for bit the run without the local origin: the two round differently from the move on (the one without at a few hundred units, the other near zero), and Terrain's crowd then parts as under any change of rounding. Only far out, where both runs evicted everything, are they exact ([relations](#metamorphic-relations)).

- The circular planning envelope can reject narrow gaps, and moving crowds may prevent arrival; an agent near the edge of the active area can walk out and fall asleep there.
- At a UPS the processor cannot reach, the simulation runs slower than asked and the statistics line shows by how much ([performance](../../docs/performance.md#demo)).
- Streaming still drops the last tick's steering record when it changes the movers, although by handle it would stay right; keeping it changes the characterization, so it is left for a change of its own.
- No layer draws passing plans; in the doorway and in a column most plans end obstructed, and agents pass by avoidance alone.
- The experiments measure the showcases with seeded start offsets of up to 0.1 units, a family of runs near the authored scene ([experiments](#experiments)); seed 0 is the authored scene.
- Decisions behind this design: [camera-driven terrain](https://github.com/SMB-M87/Kinetra/wiki/2026-11-15-decision-0002-camera-driven-terrain), [application boundary](https://github.com/SMB-M87/Kinetra/wiki/2026-11-15-decision-0004-sandbox-application-boundaries), [agent lifecycle](https://github.com/SMB-M87/Kinetra/wiki/2026-11-15-decision-0005-sandbox-agent-lifecycle).
