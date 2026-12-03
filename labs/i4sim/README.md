# i4sim

A local C++20 factory simulation, ported from the C# Industry 4.0 reference. Movers carry products between producers on a grid floor, and optional traffic policies keep them from blocking each other. It runs as a graphical session, from the bundled launcher or on its own, and as a batch program without a window. People use it to watch and compare motion and traffic policies; the [optimization issues](https://github.com/SMB-M87/Kinetra-Lab/issues?q=is%3Aissue+label%3Aarea%3Ai4sim) build on those results; Demo and Dotio pass with Kinetra's `PassingCoordinator`.

## Table of contents

- [Purpose and scope](#purpose-and-scope)
- [Build and run](#build-and-run)
- [Controls](#controls)
- [Concepts](#concepts)
- [Structure](#structure)
- [How it works](#how-it-works)
  - [A frame of the session](#a-frame-of-the-session)
  - [A tick of the simulation](#a-tick-of-the-simulation)
  - [A motion tick](#a-motion-tick)
  - [Waiting for a producer](#waiting-for-a-producer)
  - [Steering profiles](#steering-profiles)
  - [Safety stop](#safety-stop)
  - [Junction traffic](#junction-traffic)
  - [Corridor traffic and recovery](#corridor-traffic-and-recovery)
  - [Predictive passing](#predictive-passing)
  - [Parking traffic](#parking-traffic)
  - [Make way](#make-way)
  - [Departure check](#departure-check)
  - [Right of way](#right-of-way)
- [Invariants and contracts](#invariants-and-contracts)
- [Changing this module](#changing-this-module)
- [Tests](#tests)
- [Provenance and differences](#provenance-and-differences)
- [Open points](#open-points)

[Parent guide](../README.md) · [Project overview](../../README.md) · [Documentation index](../../docs/README.md)

## Purpose and scope

i4sim answers one question: how does a fleet of movers behave on a given factory layout under a given steering profile and set of traffic policies? It loads a layout from a JSON blueprint, generates a product workload, and reports throughput, contacts and waiting.

- **In scope:** blueprint loading and validation, production scheduling, routes, traffic policies, the session with its inspection and debug views, and a summary export.
- **Not in scope:** the reusable mechanisms. The weighted grid, A*, steering, reciprocal avoidance, contact resolution, the traffic gate, the launcher menu and the overlays live in [Kinetra](../../external/Kinetra/README.md). i4sim chooses when and with which values to use them.
- **Not reproduced from the reference:** MQTT, the actor framework and the Windows rendering. See [provenance and differences](#provenance-and-differences).

The exact rules and limits of every policy are in the [factory simulation architecture](../../docs/factory-simulation-architecture.md). This page explains how the module is built and how its algorithms work; the blueprint and scenario formats are in the [blueprint guide](blueprints/README.md), and the suites and the benchmark in the [test guide](tests/README.md).

## Build and run

i4sim needs the header-only nlohmann JSON package (3.11+, `nlohmann-json3-dev` on Debian) in every build; the graphical session also needs SDL2 and OpenGL. From the repository root:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j2
./build/kinetra --variant i4sim
./build/kinetra_i4sim
./build/kinetra_i4sim --blueprints /path/to/Blueprint
./build/kinetra_i4sim --blueprint labs/i4sim/blueprints/3840x2400.json --run --ups 200
```

The session opens on the **blueprint screen**, a paged list of the catalog. Choose a blueprint with the arrows and Enter, or with the mouse; it loads paused, with a RUN button at the top of the window until it runs for the first time: click it or press Space. LAUNCHER and EXIT below the list, on both pages, return to the launcher and end the program. The first row, SHOWCASE, opens a page with the [showcase scenes](blueprints/README.md#showcase-scenes): small blueprints whose `scenario` section sets the profile, the policies, the workload, mover goals and how the scene repeats, so a scene plays as soon as it loads. The scenes repeat: their movers drive back and forth between start and goal and turn together after a two-second pause, or, for corridor recovery, the scene starts again from its blueprint after the same pause.

CMake copies the catalog to `i4sim-blueprints/` beside the executables, and the session finds it through the executable's location, whatever the working directory is. Move that directory together with the executable, or pass `--blueprints DIR` for another catalog; `--blueprint FILE` loads one file directly. A file that fails to load reports its name and the cause, and the blueprint screen stays open. A missing or empty catalog shows the directory on screen and on standard error; restore the directory and press Enter to read it again.

The batch mode needs no window and also builds with `KINETRA_LAB_BUILD_RUNTIME=OFF`:

```sh
./build/kinetra_i4sim --blueprint labs/i4sim/blueprints/3840x2400.json --ticks 1000000 --seed 42 --output /tmp/i4sim-results
```

It prints the ticks it ran, the completed products and the ticks per second of the tick loop, for example `i4sim: 1000000 ticks, 1042 completed products, 108470 ticks/s`. The rate depends on the machine and the blueprint: on the cloud machine of the [performance](../../docs/performance.md) page, a few hundred thousand on the smallest factories and about 10,000 on `8640x4800`.

| Option | Effect |
| --- | --- |
| `--blueprint FILE` | Load this file directly; with a `scenario` section, apply it |
| `--blueprints DIR` | Catalog directory of the blueprint screen |
| `--ticks N` | Batch mode: run N ticks (up to 100,000,000) without a window, as fast as the processor allows, or fewer when the blueprint's time cap comes first, and report the ticks per second. `--ups` does not apply. Needs `--blueprint` |
| `--output DIR` | Batch mode: write `summary.json` with run totals and per-mover, per-producer and per-product counters. A graphical session writes no summary |
| `--seed N` | Seed of the workload; 42 by default |
| `--run`, `--ups N` | Graphical: start every loaded blueprint running, not only showcase scenes, and its ticks per second (1 to 1,000,000, default 200) |
| `--frames N` | Graphical: stop after N frames, for smoke runs |

## Controls

Ctrl or the SETTINGS button opens the modal settings panel, which pauses the simulation and takes all input; closing it restores the earlier run state. BLUEPRINTS and EXIT are in that panel: BLUEPRINTS closes the blueprint and returns to the blueprint screen, in Debug Mode or not. Debug Mode, the statistics and every debug layer with all its parts start on, except HEATMAP and CONTACT SHAPES. Shift+Ctrl, or the DEBUG button next to SETTINGS, opens the debug menu.

| Input | Action |
| --- | --- |
| LAUNCHER, Escape / M on the blueprint screen | Leave i4sim: back to the bundled launcher, or exit the direct `kinetra_i4sim`. On the SHOWCASE page Escape and M return to the blueprint list, and LAUNCHER still leaves |
| Space / P | Pause or resume; also starts a blueprint that shows the RUN button |
| R | Restart the blueprint with the same seed and keep the current tick rate and motion settings. A blueprint restarts paused and shows the RUN button again; a showcase scene also gets its goals, workload and repeat setting again and restarts running, so a changed setting can be compared with the original run |
| G | Toggle the automatic workload |
| Q / E | Halve / double the ticks per second, within 1 to 1,000,000 |
| 1–6 | Toggle the Grid, Heatmap, Paths, Forces, Borders and Detection layers (drawn only in Debug Mode); a layer's parts keep their own selection. Velocity and Contact Shapes have a row and no key |
| WASD / arrows | Pan the camera; ends LOCKED |
| Wheel (in Debug Mode) / F | Zoom / fit the floor in the window; F ends LOCKED |
| Left click / plain right click | Inspect a mover or producer / also hold the mover or block the producer |
| Shift + right click | Inspect only, as in Dotio: it holds and blocks nothing |
| Shift + left click | Send the selected mover there as a manual goal; near a wall or a blocked cell it stops where it fits, at the nearest such point of the clicked cell |
| Inspector X | Close the inspector and clear the mover selection |
| Inspector LOCKED | Keep the camera on the selected mover, for the session, until panning, F or FRAME SCENE |

The debug menu has four sections. A click on a heading opens its rows below it and closes the open section; a second click closes it. SIMULATION is open at the start. On/off settings are check boxes, a number shows its value with `[-]` and `[+]` buttons, and PROFILE and PLANNER open a list of choices below them that closes on a choice. Below a rule follow ZOOM, with buttons of one zoom step each, and FRAME SCENE.

| Section | Rows |
| --- | --- |
| SIMULATION | RUNNING, SINGLE TICK, UPS (ticks per second, 1 to 1,000,000; type a number over it or halve and double it), FPS (VSYNC, a limit or UNCAPPED), WORKLOAD |
| LAYERS | GRID, HEATMAP, PATHS, VELOCITY, FORCES, AIDS, BORDERS, DETECTION, CONTACT SHAPES. While PATHS, FORCES, AIDS or BORDERS is on, its parts are listed below it: ROUTES, RETREAT TARGETS and PASSING TARGETS; SEEK, COLLISION, BORDER, PREDICTIVE and RESULT; ENCOUNTER, WANTED, TRAIL, SENSING and ALL BODIES; WALLS and TRAFFIC ZONES. AIDS starts off with its parts on but ALL BODIES. A part is drawn only while it and its layer are on. VELOCITY draws each mover's velocity as its share of SPEED, and the parts of FORCES each steering component as its share of FORCE: an arrow as long as the largest mover extent at the limit, so a full arrow reaches half a mover beyond its own, half as long at half of it. RESULT, white and widest, is the acceleration that is applied after all components, the limit and the borders. Arrows scale with the world, so they look the same at every zoom ([debug arrows](../../docs/architecture.md#session-ownership-and-frame-flow)); while VELOCITY or FORCES is on, a ring of that length around the selected mover shows where an arrow at its limit ends. A target arrow ends at its target. ROUTES, DETECTION and the target arrows go under the movers, with the start of each route and target arrow over its own mover; VELOCITY, every FORCES part and WANTED go over them, so an arrow that ends on a neighbor still shows how it ends. A color swatch beside a row is the color it is drawn in |
| MOTION | PROFILE, PLANNER (HEAT A*, plain A*, or OFF: no route, straight at the goal), RECOVERY, SAFETY STOP, SPEED (mm/s), FORCE (mm/s²), HORIZON (seconds, by one step), STEP (steps per simulated second: halves or doubles the step and UPS with it, from 25 to 3,200, and refuses a step at which the horizon would span more than 1024 steps, Kinetra's longest prediction; the default 0.16 s spans 512 at 3,200), RESET PARAMETERS (the four defaults) |
| TRAFFIC | CORRIDOR TRAFFIC, JUNCTION TRAFFIC, PARKING TRAFFIC, PREDICTIVE PASS (`LEGACY` when the profile has no predictive passing), MAKE WAY, DEPARTURE CHECK, RIGHT OF WAY (`LEGACY` likewise) |

Motion settings can change while the factory runs: assignments, positions and routes stay, and a new SPEED, FORCE, HORIZON or PROFILE applies from the next tick. RESET PARAMETERS restores the default speed, force and 32-tick horizon. A PLANNER change replans ordinary routes. MAKE WAY retains its checked routes until return or cancellation. Turning passing off ends plans as `disabled`. Turning MAKE WAY off cancels relief requests and returns the yielding movers when their parking routes are clear. A setting the simulation rejects, and a goal it rejects with its one reason (the mover is held or carries a product, the cell is blocked or off the floor, the cell has no room for the mover, or no route leads there), shows a message for four seconds, including time spent on the blueprint screen, and changes nothing.

Messages use Kinetra's [HUD style](../../external/Kinetra/docs/engine/launcher-overlays.md#hud-text-and-errors): red, in the font and size of the statistics, directly above the two statistics lines, which keep their place when STATISTICS is off. A long message wraps over up to four lines and pushes the producer inspection and the scene description up. On the blueprint menu a load error shows in an error panel that keeps clear of LAUNCHER and EXIT, as high as it needs; only a message too long for the space above them grows over the whole window, and the wheel scrolls one longer than the window. Its X closes it. Without a catalog, the load-error screen shows the error on its bottom lines.

The two statistics lines show ticks, ticks per second, contacts and contact duration, and the counters of the policies that are on: `PASS` (active passing pairs), `RETREAT` (corridor recoveries), `AVOID LIMIT` (Reciprocal: movers whose constraints were infeasible or overridden in the last tick), `PARK WAIT`, `CROSS WAIT` and `LANE WAIT` (waiting movers, with the number of detected zones) and `EXIT` (movers waiting for exit space).

The top-right inspector shows the selected mover's state, settings, goal, route, speed, steering forces and active passing plan; outside Debug Mode the forces fill from the tick after the mover is selected. Click another mover to switch. The check LOCKED in its title bar centers the camera on the selected mover every frame, at every zoom; it stays on for the session and follows the next selected mover, and panning, F and FRAME SCENE clear it. Without a selection the camera stays where it is.

AIDS explains the motion of the selected mover, or with ALL BODIES of every mover, from what its steering took into account in the last tick (`Simulation::motion().aids`, [`MoverAids`](include/i4sim/simulation/motion_aids.h)), recorded only while AIDS shows in Debug Mode and without changing a run: ENCOUNTER, pink, a line to the neighbor its profile's steering answers, both movers outlined where they are predicted to touch and the seconds until then (Original: priority steering's soonest predicted overlap, with each mover at its own predicted step; Improved: the obstacle of `steer`'s nearest hit; Reciprocal: the mover that touches first at the current velocities, Kinetra's `first_contact`; Experimental RVO names none); WANTED, teal, the velocity its steering aims for without neighbors, as its share of SPEED; TRAIL, gray, where it was drawn in the last three simulated seconds; SENSING, pale amber, the square in which steering takes movers and the circle within which it takes borders, with an outline on each mover and a line over each border it took. The square is the query's, wider than DETECTION's circle, which shows the prediction's reach ([screenshot](../../docs/media/i4sim-aids.png)). A choice made while paused (another selected mover, AIDS, ALL BODIES or Debug Mode turned on) shows at once, aids and forces both, bit for bit what the last tick recorded under it: the controller turns `Simulation::keep_steering()` on, steering keeps what each mover read in the last tick, and `advance()` ends with the refill step, Kinetra's [`RefillDiagnostics`](../../external/Kinetra/src/simulation/README.md#diagnostics-of-a-paused-simulation) with i4sim's `ReplaySteering`, which fills the forces and aids again from it. Keeping is opt-in, off for headless runs, sweeps and recordings, because copying each steered mover's bodies costs about 4 % of the large factory benchmark's ticks per second (Kinetra's rule for when a lab keeps its inputs). Inspecting a producer, setting a goal and using the debug menu's RUNNING row all work while the inspector is open. The frame-time graph moves below it.

The current wait counts consecutive ticks in which the mover has a goal, is free to move, travels below 10 mm/s and is more than 10 mm from its destination. The total adds all such ticks since the run started. The inspector reports STALLED after 0.6 seconds of observations without route progress (120 at the default step). Held movers and movers under passing or traffic control are excluded. The inspector shows the onset tick and the evidence observed at onset, including the neighbor's ID when its footprint blocked the next leg. Repeated direction reversals can also be reported. The diagnosis is unknown when the detector finds none of these clues.

`kinetra_i4sim --blueprint FILE --ticks N --inspect MOVER_ID` writes one JSON object per executed tick to standard output. Use the zero-based number at the start of the panel title or the exact model-qualified ID from the blueprint, such as `APM4220_west`. Every object has a tick number, a mover ID and the same ordered groups of labels and values shown on screen. The run summary goes to standard error.

## Concepts

| Term | Meaning |
| --- | --- |
| Blueprint | A JSON file with the floor size, the grid cell size, movers, producers and forbidden zones. Validated on load; a data format, so changing a field is a contract change |
| Factory space | Millimeters from the floor's top-left corner, **Y down**. Blueprints, the simulation and every `Simulation` query use it. The camera's world has Y up; Kinetra's `flip_y` ([math.h](../../external/Kinetra/include/kinetra/simulation/math.h)) converts either way |
| Tick, step, UPS | The simulation advances in fixed ticks; each runs one step of `MotionSettings::steps_per_second` (200 by default, 5 ms). Speeds are millimeters per second and every rule is in seconds, so a shorter step simulates the same factory more finely, and changing the ticks per wall-clock second (UPS) changes only how fast the wall clock runs: UPS equal to the step rate is real time. A frame runs at most the ticks that fit in three quarters of its interval; at a UPS the processor cannot reach, the HUD's `UPS 9800/1000000` shows the rate reached and the one asked for |
| Mover | A rectangular transport vehicle. It has a parking place (its start), at most one goal, and at most one product |
| Route, trip | A mover's way to its goal: the waypoints still ahead, the next one first, kept by Kinetra's [`RouteFollower`](../../external/Kinetra/docs/engine/navigation.md#route-following) (`Mover::route`). The simulation decides when a mover plans and when it arrives; the follower holds the waypoints and passes them by i4sim's rule, `PassWithinReach` in [routing.h](include/i4sim/simulation/detail/routing.h): a waypoint within 3 mm whose next leg is clear, never the last and never one merely in sight. Corridor recovery's retreat is a trip of its own |
| Producer | A robot or manual station with a processing place where a mover stands while it works, and a bounded queue |
| Product, recipe | A product needs a fixed sequence of interactions, each at a producer that supports it. It keeps one mover until it is complete |
| Workload | The generator that opens a random product while fewer products than movers are open |
| Goal kind | Who chose a mover's goal (`Mover::goal_source`): the factory (`automatic`), the operator (`manual`), parking traffic (`parking_staging`), or MAKE WAY (`making_way`) |
| Hold, block | The operator's stop for a mover (`Mover::operator_held`: it keeps goal and product) and for a producer (it accepts and processes nothing) |
| Route recovery, corridor recovery | Two policies with one word: route recovery (RECOVERY, `MotionSettings::route_recovery`) gives a mover that makes no progress a Navigation route around blocked cells and movers; corridor recovery, part of corridor traffic, backs one of two facing movers out of a corridor (`Traffic::corridor_recoveries()`, RETREAT in the HUD). Neither is Kinetra's `overlap_recovery`, the push that takes overlapping bodies apart |
| Steering profile | How movers avoid each other: Improved (default), Original, RVO experiment, Reciprocal |
| Traffic policy | An optional rule on top of steering: parking, junction or corridor traffic, predictive passing, MAKE WAY, DEPARTURE CHECK or RIGHT OF WAY. All are off by default |
| Zone | A junction or corridor that a traffic policy admits movers to, one at a time |
| Exit pocket | The space behind a zone that an admitted mover needs to leave it; it is reserved with the admission |
| Contact | A mover pair, or a mover and a wall segment, that starts touching. It counts once however long it lasts; the duration is counted separately in ticks |
| Scenario, showcase scene | A `scenario` section in a blueprint with motion settings, the workload switch, mover goals and a repeat mode; a showcase scene is a small blueprint with one |
| Shuttle | Movers that drive back and forth between their start and a goal and turn together after `shuttle_pause_seconds` (`Simulation::shuttle`); how most showcase scenes repeat |
| Event log, flow metrics | Opt-in passing, contact, stall, make-way and safety-stop events ([events.h](include/i4sim/simulation/events.h)). Waiting and stuck movers are measured through [FlowMetrics](include/i4sim/simulation/flow_metrics.h). |

## Structure

```mermaid
flowchart TD
    Main["main.cpp<br/>arguments, batch loop"] --> Session["FactorySession<br/>frame order, panels"]
    Main --> Simulation
    Launcher["bundled launcher"] --> Session
    Session --> Screen["BlueprintScreen<br/>catalog as a menu"]
    Session --> Controller["FactoryController<br/>frame order, input to commands"]
    Session --> World["draw_world"]
    Session --> Hud["draw_hud"]
    Controller --> Blueprint["BlueprintSession<br/>load, restart, run, message"]
    Controller --> View["ViewControl<br/>layers, selection, camera, trails"]
    Controller --> Menu["ControllerMenu<br/>debug-menu rows"]
    Menu --> Blueprint
    Menu --> View
    Blueprint --> Loaders["load_blueprint<br/>load_scenario, apply_scenario"]
    Blueprint --> Simulation["Simulation<br/>commands, tick order"]
    View --> Simulation
    World --> Simulation
    Hud --> Simulation
    Simulation --> Core["Components<br/>Fleet, Traffic, Production, ...<br/>read through views"]
    Flow["FlowMetrics"] --> Simulation
    subgraph headless ["kinetra_i4sim_logic: no window"]
        Controller
        Blueprint
        View
        Menu
        Loaders
        Simulation
        Core
        Flow
    end
    subgraph presentation ["kinetra_i4sim_presentation: SDL2 and OpenGL"]
        Session
        Screen
        World
        Hud
    end
```

*Takeaway:* everything that decides something is in the headless library and is tested without a window: the simulation, the loaders and the controller that turns input into commands. The controller orders a frame over three parts, each with one reason to change: `BlueprintSession` (the loaded blueprint and the run of its simulation), `ViewControl` (what the view shows and from where) and `ControllerMenu` (the debug menu's rows over both). The presentation only orders a frame, shows panels and draws; the world view and the HUD read the simulation and never change it.

The files follow the [directory layout](../../external/Kinetra/docs/conventions.md#directory-layout), by topic: `simulation/` is the rules and their components, `blueprint/` the file formats, `presentation/` the window side. Each topic keeps its private headers in `detail/`; `src/` mirrors the topics.

```text
include/i4sim/
  controller.h
  control/      blueprint_session.h view_control.h controller_menu.h
  simulation/   simulation.h model.h events.h flow_metrics.h view.h
    detail/     the components (fleet, traffic, production, ...), routing, constants
  blueprint/    blueprint.h scenario.h
    detail/     json_fields.h
  presentation/ session.h
    detail/     world_view.h hud.h blueprint_screen.h
src/            controller.cpp main.cpp control/ simulation/ blueprint/ presentation/
tests/include/i4sim/testing/   recorder.h event_counts.h showcase.h
```

Public headers, in [include/i4sim/](include/i4sim/):

| File | Responsibility |
| --- | --- |
| [blueprint.h](include/i4sim/blueprint/blueprint.h) | The validated layout types, the model tables, `load_blueprint`, catalog discovery |
| [scenario.h](include/i4sim/blueprint/scenario.h) | The optional `scenario` section: `load_scenario`, `apply_scenario` |
| [simulation.h](include/i4sim/simulation/simulation.h) | `Simulation`: its components as values, a view on each, its own state, the commands, and the tick |
| [model.h](include/i4sim/simulation/model.h) | The data model: `MotionSettings`, the mover, producer and product types, `GoalResult` and `PassingDetails` |
| [events.h](include/i4sim/simulation/events.h), [flow_metrics.h](include/i4sim/simulation/flow_metrics.h) | The event log's types; waiting and stuck movers measured from outside |
| [view.h](include/i4sim/simulation/view.h) | `Layer`, `parent_layer` and `ViewLayers` and the zoom limits: view state as plain data |
| [controller.h](include/i4sim/controller.h) | `FactoryController`: the frame order, the keys and the pointer over its three parts, and the functions the session and the tools call |
| [blueprint_session.h](include/i4sim/control/blueprint_session.h) | `BlueprintSession`: loading, closing, restarting and replaying a scene, the wait for RUN, the modal pause, the tick rate and step, the motion setter and the operator's message |
| [view_control.h](include/i4sim/control/view_control.h) | `ViewControl`: the debug layers, the selection, the camera's fit, pan, zoom row and lock, and the trails of the AIDS layer |
| [controller_menu.h](include/i4sim/control/controller_menu.h) | `ControllerMenu`: the debug menu's rows over a `BlueprintSession` and a `ViewControl`, its open sections and the FPS setting |
| [session.h](include/i4sim/presentation/session.h) | `create_session`: the only entry to the graphical session |

Sources and private headers, in [src/](src/) and the `detail/` folders:

| File | Responsibility |
| --- | --- |
| [main.cpp](src/main.cpp) | Command line; the batch loop, or a `Runtime` with the session |
| [blueprint.cpp](src/blueprint/blueprint.cpp), [scenario.cpp](src/blueprint/scenario.cpp), [json_fields.h](include/i4sim/blueprint/detail/json_fields.h) | The loaders and the case-insensitive JSON field readers they share |
| [simulation.cpp](src/simulation/simulation.cpp), [model.cpp](src/simulation/model.cpp) | The commands and the tick over the components; the free functions of the data model |
| [floor_plan.cpp](src/simulation/floor_plan.cpp), [routing.cpp](src/simulation/routing.cpp), [goals.cpp](src/simulation/goals.cpp), [traffic.cpp](src/simulation/traffic.cpp), [predictive_passing.cpp](src/simulation/predictive_passing.cpp), [production.cpp](src/simulation/production.cpp), [motion_step.cpp](src/simulation/motion_step.cpp), [shuttle.cpp](src/simulation/shuttle.cpp) | The components of the simulation; their ownership and dependencies are in the [simulation structure](../../docs/factory-simulation-architecture.md#simulation-structure) |
| [motion_step.h](include/i4sim/simulation/detail/motion_step.h), [motion_tick.h](include/i4sim/simulation/detail/motion_tick.h), [right_of_way_adapter.cpp](src/simulation/right_of_way_adapter.cpp), [neighbor_query.cpp](src/simulation/neighbor_query.cpp), [mover_steering.cpp](src/simulation/mover_steering.cpp), [mover_motion.cpp](src/simulation/mover_motion.cpp), [safety_stop.cpp](src/simulation/safety_stop.cpp), [contact_resolver.cpp](src/simulation/contact_resolver.cpp) | The motion tick: its two pipelines and their contexts, and one file per system or group of steps. The bounds, the overlapping pairs and the border candidates come from Kinetra's [broad phase](../../external/Kinetra/include/kinetra/simulation/broad_phase.h) ([a motion tick](#a-motion-tick)) |
| [fleet.h](include/i4sim/simulation/detail/fleet.h), [event_log.h](include/i4sim/simulation/detail/event_log.h), [geometry.cpp](src/simulation/geometry.cpp), [simulation_constants.h](include/i4sim/simulation/detail/simulation_constants.h) | Shared mover data, the event log (Kinetra's `EventLog` over i4sim's events), geometry helpers and the named tuning values |
| [stall_detector.cpp](src/simulation/stall_detector.cpp) | Feeds Kinetra's `StallDetector` the movers' states and route progress after the tick and records its episodes |
| [make_way.cpp](src/simulation/make_way.cpp) | Optional parking relief for active stall episodes |
| [flow_metrics.cpp](src/simulation/flow_metrics.cpp) | `FlowMetrics` |
| [controller.cpp](src/controller.cpp), [control/](src/control/) | `FactoryController`; `BlueprintSession`, `ViewControl` and `ControllerMenu` |
| [session.cpp](src/presentation/session.cpp) | `FactorySession`: the frame order, the settings overlay and the debug menu |
| [blueprint_screen.cpp](src/presentation/blueprint_screen.cpp) | `BlueprintScreen`: the catalog on Kinetra's `LaunchMenu`, with the SHOWCASE page, the error panel over it and the load-error screen |
| [world_view.cpp](src/presentation/world_view.cpp), [hud.cpp](src/presentation/hud.cpp) | Drawing in the world, with the names of movers and producers stacked by Kinetra's `DebugLabels`, and the screen-space text in Kinetra's HUD style (`hud_lines` places it) |

The headers in `detail/` hold the components. A caller reads one only through its view on `Simulation` (`sim.fleet()`, `sim.traffic()`, `sim.production()`, ...), a const reference with the component's own queries, and changes the simulation only through its commands; only the component tests build a component themselves. A query belongs to the component whose state it reads: the waiting counts are `Fleet`'s, a junction's center `FloorPlan`'s, an exit reservation `Traffic`'s.

## How it works

### A frame of the session

The host (the launcher loop or `run_session`) calls `advance` and then `render`. Every frame starts in the controller to age transient messages. While no blueprint is loaded, the blueprint screen handles input and drawing. With a blueprint:

```mermaid
sequenceDiagram
    participant H as Host
    participant S as FactorySession
    participant P as Settings overlay and debug menu
    participant C as FactoryController
    participant Sim as Simulation
    H->>S: advance(elapsed, input, camera)
    S->>C: begin_frame(elapsed)
    Note over C: closes the blueprint after BLUEPRINTS,<br/>ages the message
    S->>P: settings.update(input)
    S->>C: suspend(panel open)
    S->>C: close_later() after BLUEPRINTS, which the session clears in the panel
    Note over S: an open panel ends the frame here
    S->>C: menu() (ControllerMenu's rows)
    S->>P: update_debug(rows)
    P-->>C: action of a clicked entry
    S->>C: handle_input(elapsed, input, camera, panels)
    C->>Sim: commands; BlueprintSession advances, ViewControl moves the camera and the trails
    H->>S: render(runtime)
    S->>C: update_camera
    S->>Sim: draw_world, draw_hud (read only)
    S->>P: draw menu and panel
```

*Takeaway:* the panels see the input first. An open settings panel takes the whole frame; the debug menu takes the pointer while it is over the menu. Only then does the controller map what is left to commands and advance the simulation.

- **Why the controller is separate.** Which key does what, when a click selects, how long a message stays and how the camera fits are rules, and rules need tests. In the controller they are tested from the frames of a `kinetra::SyntheticInput`, without a window ([controller tests](tests/controller_tests.cpp)).
- **The controller's parts.** `FactoryController` maps keys and clicks and orders the frame; what it changes lives in three parts. `BlueprintSession` owns the simulation of the loaded blueprint and its scenario: load, close, R, a scene's scheduled replay, the wait for RUN, the modal pause, the tick rate, the step and the message. `ViewControl` holds the view's choices: the layers, the selected mover and producer, the camera's fit, pan, ZOOM row and LOCKED, and the trails; it reads a simulation passed to it and never commands one. `ControllerMenu` builds the rows over both and keeps the open sections and the FPS setting. A selection indexes the simulation it was made in, so the controller forgets it wherever `BlueprintSession` replaces or closes that simulation (a load, R, a replay, a close).
- **Menu entries.** `ControllerMenu` describes each debug-menu row as a `kinetra::DebugEntry`: a label, a kind (button, check box, list choice or heading), a nesting depth, and optionally an action, a state, a value text, `[-]` / `[+]` functions and a swatch. A `kinetra::DebugFolds` keeps which section and which list are open and builds the PROFILE and PLANNER lists (`DebugFolds::choices`); the sections and the RUNNING and SINGLE TICK rows come from `kinetra_lab/debug.h`, as in Demo and Dotio, and a `kinetra::ZoomControl` collects the steps of the ZOOM row for the next camera update. The motion and traffic rows go through `BlueprintSession::motion_setter()`, a `kinetra::DebugSetter<MotionSettings>`: it reads a copy of the motion settings, and a check box or a `[-]` / `[+]` passes a changed copy to `configure_motion`, which may refuse it; the refusal shows as a message and changes nothing. STEP and RESET PARAMETERS go through `BlueprintSession::change_step` instead, which scales UPS with the step. The engine's menu draws marks, indentation and values, so the session passes the entries on unchanged. The colors stay with the drawing code: the session hands `layer_color` to `menu()`, which asks it for the swatch of every layer row. Every action changes the state where it lives, so no flag has to be mirrored between the menu and the simulation.
- **Deferred close.** BLUEPRINTS, the settings panel's first button, asks for `SessionRequest::configurations`. i4sim's configuration page is its own blueprint screen, so the session serves the request instead of its host: it calls `close_later()` and clears the panel's request, which would otherwise close the next blueprint too. The frame that clicked it still finishes with its simulation; the next `begin_frame` closes it.
- **Drawing between ticks.** Movers are drawn between their last two ticks (`Mover::previous_position`, `Simulation::interpolation()`), so motion stays even at 60 frames and 200 ticks per second ([drawing between ticks](../../docs/architecture.md#session-ownership-and-frame-flow)).

### A tick of the simulation

`Simulation` holds the components and runs the tick over them. Each tick opens a product when the workload allows it, refreshes the heatmap every ten ticks, runs the parking interlock, moves, advances production and turns shuttling movers whose pause has ended. It then observes stalls, advances any MAKE WAY trips and updates waiting counters. During movement, the simulation grants and ends rights of way, prepares routes, takes one snapshot of all bodies, runs corridor recovery, predictive passing and zone admission against that snapshot, steers every mover, cuts its move short where SAFETY STOP requires it and integrates it, and counts and resolves contacts; [a motion tick](#a-motion-tick) names the system for each. See the [simulation structure](../../docs/factory-simulation-architecture.md#simulation-structure) for the component diagram, tick order and mover state.

Two design choices explain most of the code:

- **One snapshot per tick.** Every decision of a tick reads the same positions, and movers are handled in a stable order. That makes a run reproducible: the same blueprint, seed, settings and commands give the same run, tick for tick.
- **Policy targets.** A traffic policy can put up a stop line or select a temporary target that the existing steering follows. A stop line only brakes: a mover that already reaches past it gets the line at its own front face, so the border constraint never pushes it out sideways into a neighbor. MAKE WAY assigns a temporary goal and retains the parking reservation and any product. The mover returns to its reserved parking place on a checked route.

### A motion tick

`MotionStep` ([motion_step.h](include/i4sim/simulation/detail/motion_step.h)) runs the movement of a tick as two of Kinetra's [pipelines](../../external/Kinetra/include/kinetra/simulation/pipeline.h): the systems of the tick, each once over the fleet, and inside the system that moves the movers, the steps of one mover's move, once for every mover that moves.

```mermaid
flowchart LR
    subgraph T["MotionPipeline = kinetra::Pipeline#lt;MotionTick, ...#gt;, once a tick"]
        direction LR
        R[RightOfWayAdapter] --> P[PrepareRoutes] --> S[SnapshotBodies] --> C[CoordinateTraffic] --> M[MoveMovers] --> X[ContactResolver]
    end
    subgraph V["MoverPipeline = kinetra::Pipeline#lt;MoverStep, ...#gt;, once a moving mover"]
        direction LR
        N[NeighborQuery] --> G[ChooseTarget] --> St[MoverSteering] --> A[Accelerate] --> Ss[SafetyStop] --> Ad[Advance] --> Tp[TrackProgress] --> Ar[Arrive]
    end
    M -- "for each mover that moves, in fleet order" --> V
```

*Takeaway:* the order of a motion tick is the two type lists. Each system keeps its own state and buffers, and what one hands the next goes through the context.

| System or step | What it does | What it keeps from tick to tick |
| --- | --- | --- |
| `RightOfWayAdapter` | Grants and ends rights of way from the state the last tick left, logs them, and finds the direction in which a head-on holder's neighbor clears its leg ([right of way](#right-of-way)) | The grants |
| `PrepareRoutes` | With coordination on, follows every mover's route before coordination reads the routes: a replan after sustained lack of progress, a recovery after a stall, and the waypoints it reached, which its `RouteFollower` passes by `PassWithinReach` | Nothing |
| `SnapshotBodies` | Copies every body before anyone moves, with its bounds (Kinetra's `BoundsCache`) and a spatial index over them. A held or standing mover is a fixed body in it, and so is the holder of a right of way | Its storage, the bounds of the rotated movers |
| `CoordinateTraffic` | Clears the last tick's stop lines, controls and flags, marks the holders of the right of way again, then runs corridor recovery, predictive passing and zone admission against the snapshot | Nothing: the gates and plans are `Traffic`'s and `PredictivePassing`'s |
| `MoveMovers` | Counts idle ticks, follows the route of a mover whose route was not prepared, and runs the steps below for every mover that moves, one mover after the other | The steps |
| `ContactResolver` | Finds the touching pairs on the bodies as they moved, among the movers whose bounds overlap (Kinetra's `BoundsCache` and `OverlapSweep`) and the borders near each mover (`WideQuery`), counts a contact for each pair that Kinetra's `ContactTracker` reports as started, logs it, and pushes the bodies apart | The tracker, the counters, the bounds of the rotated movers, the sweep's order, each mover's near borders and border candidates |
| `NeighborQuery` | What the mover steers around: the movers of the snapshot in a square around it, and the borders within reach (from Kinetra's `WideQuery`) followed by its stop lines | Validated bodies, each mover's border candidates, each mover's surroundings of the last tick it moved |
| `ChooseTarget` | Where it steers: its next waypoint, a traffic control's target, where it stands for a make-way stop, or along its clearing direction | Nothing |
| `MoverSteering` | The acceleration under the selected [profile](#steering-profiles), and what AIDS and the diagnostic forces show of it The count of limited movers; its record (`kinetra::DiagnosticRecord<MoverAids, NoForces, std::size_t>`), which holds the choice of diagnostic forces and aided movers and the aids of the last tick by fleet index; under `keep_steering()` what each mover's steering read, so that the refill step (`MotionStep::refill_steering()`: `kinetra::RefillDiagnostics` with `ReplaySteering`, which calls `replay()`) gives the forces and aids of another choice between ticks |
| `Accelerate` | The new velocity, limited to the top speed | Nothing |
| `SafetyStop` | Cuts the move short where it would touch a neighbor where that one stands now, or cross a border ([safety stop](#safety-stop)) | The stop counters, and when it last stopped each mover |
| `Advance` | Moves the mover, with what earlier moves left over, and adds the distance to the mover's and its product's | Nothing |
| `TrackProgress` | Resets the steps without route progress when the remaining route shrank, and counts a transport tick | Nothing |
| `Arrive` | Stops a make-way mover that braked to a standstill, or snaps a mover at its destination onto it when that touches nothing | Nothing |

The two contexts are in [motion_tick.h](include/i4sim/simulation/detail/motion_tick.h). `MotionTick` holds the tick's `Goals` view and `Production`, and what the systems hand each other: RIGHT OF WAY's grants and clearing directions, whether the routes were prepared, and the snapshot with its bounds and index. `MoverStep` holds the tick and the mover, and what the steps hand each other: the surroundings, the target, and whether SAFETY STOP guarded the move, which decides whether the arrival checks the neighbors where they stand now or as the snapshot holds them. Both are made anew, per tick and per mover; everything that outlives a tick is in a system, which the pipeline holds by value, so a copied simulation carries it along.

The movers move in turn, each through all its steps, and not step by step across the fleet: SAFETY STOP keeps a mover clear of its neighbors where they stand now, those before it in the fleet having moved already, and a mover that follows its route in its own step replans around the fleet as it stands then. Splitting the loop into passes over the fleet would change both.

Every system and step is on, and nothing in i4sim switches one off: no setting, command, blueprint or menu row reaches the pipelines' switches, which Kinetra offers as a debug function. Where a setting switches a behavior, the setting stays the switch, and a test shows that the system switched off under the setting gives the same run as the setting off: SAFETY STOP and RIGHT OF WAY.

### Waiting for a producer

*Problem:* a parking block holds movers that cannot leave while their neighbors stand beside them, such as the top row of `test-environment`'s 4 × 2 block, between the north wall and a forbidden zone. A mover there that waited for its producer turn at its own parking place was shut in by the neighbors that parked around it meanwhile, among them the mover of the next product in the same queue, and the factory stopped for good: after about 110,000 ticks with both benchmark seeds ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-29-i4sim-enclosed-parking)).

Three rules, always on:

- **Enclosed parking places.** At construction, with every mover at its parking place, a mover that has no clearance route to any processing goal past the others has an *enclosed* parking place (`Fleet::enclosed`). On `test-environment` these are movers 0 to 2.
- **Outer movers first.** A new product takes the nearest free mover that can depart, as before, but a mover at an enclosed place counts one mover length (`mover_max_extent`) farther, so an outer mover goes first unless an inner one stands clearly nearer.
- **Holding places.** A mover whose product waits for its turn holds at its own parking place, unless that place is enclosed: then it waits at the reachable free cell that is nearest the producer and clear of other movers, their goals, processing cells and, by two mover lengths beyond touching, the producer's processing goal, so that the mover whose turn it is can drive in.

When its product heads the queue, a waiting mover leaves along a route refined around the movers that stand still (Kinetra's `route_around_boxes`), as a newly allocated mover does, when there is one; otherwise along the plain grid route. On the plain route a mover in a parking row steered into the corner of the neighbor beside it, where SAFETY STOP held it. DEPARTURE CHECK adds the wait for such a route ([departure check](#departure-check)).

### Steering profiles

A route comes from A* on the weighted grid. With the heatmap, cells where movers stand cost more, so routes avoid crowds. A mover that makes no progress along its route for 0.5 seconds plans again. With path planning off (PLANNER → OFF, or `pathPlanning` in a scenario), the route is the destination alone: the mover steers straight at its goal, slides along walls that stand in the way, and passes their convex corners. A goal still needs a grid route to be accepted. Steering alone cannot leave a concave pocket, so OFF suits open floors such as the H.

| Profile | How a mover avoids others |
| --- | --- |
| Improved (default) | Priority steering (overlap safety, then predicted conflicts, then seek and arrive) followed by seek-and-avoid, with the exact rectangular clearance between movers instead of enclosing circles |
| Original | Priority steering alone, as in the reference |
| RVO experiment | Tangent steering around predicted conflicts |
| Reciprocal | Kinetra's reciprocal avoidance on the tick's snapshot, with rectangular envelopes and 2 mm clearance; parked and held movers do not cooperate |

Only Original moves by priority steering's whole result; the other profiles take its collision force alone. Its predictive, seek and border forces, which the FORCES layer draws and the inspector lists, are computed only while Debug Mode is on or a mover is selected (`Simulation::diagnose_forces()`); they then fill from the next tick. A run is the same tick for tick either way, and a headless run skips them ([design](https://github.com/SMB-M87/Kinetra/wiki/2026-11-28-valid-bodies)).

`MotionSettings::profile` is the setting, an enum that files, the menu and the sweeps name; how each profile steers is an alternative of `ProfileSteering` ([mover_steering.h](include/i4sim/simulation/detail/mover_steering.h)), a `std::variant` of `ImprovedSteering`, `OriginalSteering`, `ExperimentalRvoSteering` and `ReciprocalSteering`, which `MoverSteering` visits: every profile but Original starts from priority steering's collision force and ends at the borders, and only Reciprocal's steering can count as limited.

Profiles never switch on their own. No profile alone guarantees a run without contacts; SAFETY STOP, below, does. The [benchmark](tests/README.md#motion-benchmark) shows what each achieves on the large layouts, and with `--no-safety-stop` what steering achieves alone.

### Safety stop

**DEBUG → MOTION → SAFETY STOP** is on by default. Just before a mover moves, its move is cut where it would come within 0.05 mm of another mover, at that mover's current place (movers earlier in the tick have already moved), or cross a border (a 0.001 mm gap: a mover may touch a wall, as at a parking place against it). Steering's choice does not matter: under every profile and every traffic policy movers then never touch, unless they start touching. On each axis a mover may come no closer than the gap, or than it already is, so a mover flush with a wall slides along it and past its convex corners. Where a move meets an obstacle, only its component toward the obstacle is cut and the rest is kept (Kinetra's `clear_box_move`, [physics.h](../../external/Kinetra/include/kinetra/simulation/physics.h)); at a corner the safer of the move and its two axis parts wins. The mover brakes at once, harder than FORCE allows, as a safety stop does. The last snap onto a destination closes the gap, so parking places beside walls and neighbors stay reachable.

A stop means steering would have let the mover touch. `Simulation::motion().safety_stops()` counts the stops that started (a mover stopped in consecutive ticks counts once), `safety_stop_ticks()` the mover-ticks; a cut of at most 0.01 mm, the end of an approach steering already slows, is applied but not counted. The event log records `safety_stop` with the mover and what it stopped short of, and `summary.json` carries `safetyStops` and `safetyStopTicks`. Measured on 2026-11-28 over 300,000 ticks per run: under Reciprocal on plain A* with every policy, `4320x2400` touched in nine of ten seeds before (up to 16 times per run) and `test-environment` in three. With the stop none of 44 runs touched, `8640x4800` included, at about 5 stops per 10,000 ticks on `4320x2400` and 30 on `8640x4800`, with about as many products (`4320x2400` 366 on average against 372 without the stop). Under Improved's defaults the floors touched 3 to 1,578 times per run; with the stop never, but on the tight floors Improved then locks more often, for it got past parked neighbors by touching them: over seven seeds `1680x960+` completes 23 products on average instead of 48 and `test-environment` 29 instead of 38, while `3840x2400` and `4320x2400` complete as many. It costs about 2% of the ticks per second. The contacts that the sections on the traffic policies below report were measured before, of steering alone. [Design and measurements](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-28-i4sim-no-contacts)

### Junction traffic

*Problem:* at a crossing of one-cell corridors, two movers that enter together block each other.

- **Detection.** At construction, the floor plan marks every free cell with three or four open neighbors that are themselves corridor cells: an isolated T or + junction. Open floors and junctions next to each other are not detected.
- **Admission.** Each junction has one `kinetra::TrafficGate`. A mover whose route enters the junction within a bounded lookahead requests it; the gate grants requests first come, first served, one mover at a time.
- **Exit pocket.** A grant needs room to leave. The simulation follows the mover's route to the first place where it is clear of the junction and reserves that swept footprint plus braking space. If other bodies or reservations are in that pocket, the request waits and a later request with a free exit may go first.
- **Waiting.** A mover without a grant gets a stop line before the junction, enforced by the same controller that keeps movers off walls. Its goal is untouched. A mover inside may always leave.

Cyan outlines mark junctions and lime outlines the reserved exit. *Limit:* this reserves the space to clear the junction, not the route behind it.

### Corridor traffic and recovery

*Problem:* in a corridor one cell wide, two opposing movers cannot pass.

- **Detection.** A corridor is a straight run of free cells with blocked cells on both sides, up to 256 cells long, whose ends both open into a room at least three cells wide and two deep. Dead ends and bends are excluded.
- **Admission.** The gate and exit-pocket machinery of junctions is reused, for the whole run: one mover traverses, and the opposite approach waits in its room, far enough back to leave the holder a full exit pocket.

When corridor traffic is switched on late, or a mover parked inside starts, two movers can already face each other in the corridor. Recovery handles exactly that case:

```mermaid
stateDiagram-v2
    [*] --> Standstill: two opposing movers, 0.6 s without progress
    Standstill --> Retreating: a refuge and a retreat path are free
    Standstill --> Standstill: none free, check again after 0.6 s
    Retreating --> InRefuge: the yielding mover settled beside the entrance
    InRefuge --> [*]: the other mover cleared the corridor, both resume
    Retreating --> [*]: new goal, or corridor traffic off
    InRefuge --> [*]: new goal, or corridor traffic off
```

*Takeaway:* one mover backs out to the side of an entrance room, the other passes, and both continue to their own goals. Up to four candidates are checked (either mover, to either side of its room); the shortest valid retreat wins. The pink arrow shows the retreat target and `RETREAT` counts active recoveries. *Limits:* two movers only, and a refuge is checked when the retreat starts, not during it.

### Predictive passing

*Problem:* on an open floor, two movers on a head-on course brake in front of each other, and local avoidance may take long or fail to separate them.

The policy pairs such movers early and has them agree on sides. It works for Improved and Reciprocal.

```mermaid
stateDiagram-v2
    [*] --> Formed: head-on conflict predicted, lanes fit
    Formed --> Crossing: both stopped at their entry points
    Crossing --> [*]: both reached their exit points (completed)
    Formed --> [*]: cancelled or obstructed
    Crossing --> [*]: cancelled or obstructed
    state Formed {
        [*] --> Driving
        Driving --> Waiting: a mover with priority predicted in the lane ahead
        Waiting --> Driving: lane ahead clear for 0.1 s
    }
    state Crossing {
        state "Driving" as Driving2
        state "Waiting" as Waiting2
        [*] --> Driving2
        Driving2 --> Waiting2: a mover with priority predicted in the lane ahead
        Waiting2 --> Driving2: lane ahead clear for 0.1 s
    }
```

*Takeaway:* a plan is checked against the movers around it in every tick; each participant may wait on its own, and an obstruction that waiting cannot clear ends the plan.

- **Prediction.** From the tick's snapshot, with preferred speed and a lookahead that depends on the footprints, the policy finds pairs with roughly opposite headings that would meet. Pairs are sorted by encounter time and mover index, so pairing is deterministic; a mover joins one pair at most.
- **Plan.** Each mover gets an *entry point* in its own side lane and an *exit point* beyond the encounter. The lanes are offset by the footprints plus 8 mm. Two side choices and three shared sideways shifts are tried, so a pair can also pass next to a wall.
- **Checks.** A plan is accepted only if both swept paths clear the static grid (with 2 mm inflation), every other mover in the snapshot, the detected junctions and corridors, and the paths of existing pairs. If nothing fits, ordinary steering continues.
- **Guard.** In every tick each participant's remaining legs are checked again. A mover that stands still on them (idle, unreachable or held), or one that drives toward the participant along its lane, ends the plan as `obstructed`. A mover predicted to enter the *lane ahead* (what the participant reaches within the steering horizon plus its braking distance) makes the participant stop at its braking point and wait until that lane has been clear for 20 ticks; a wait of 240 ticks also ends the plan as `obstructed`. A participant yields to movers outside every plan and to participants of older plans, never to younger ones, and ignores movers behind it, so two plans cannot wait for each other and a decision does not flip back and forth.
- **Two stages.** Both movers first reach their entry points and stop (*formed*), then both drive to their exit points (*crossing*), and then they plan routes to their unchanged goals.
- **Cancellation.** A plan ends early when a participant is held, corridor recovery takes a participant, the guard finds it obstructed, or the pair makes no progress for 1.2 seconds; the movers then wait 0.6 seconds before trying again. When the feature is switched off or a participant gets a new goal, the plan ends without that wait. After a completed plan they may pair with the next oncoming mover from the next tick, along their routes planned again.

Mint arrows show the temporary targets (a waiting participant's braking point while it waits) and `PASS` counts active pairs. With the event log on, every plan records its formation, crossing and end with the reason. The [pressure scenarios](tests/README.md#golden-and-pressure-lines) require that three oncoming movers, a mover crossing or stopping in a lane, two simultaneous pairs and a narrow aisle end without contact and with every mover at its goal. *Limits:* the guard predicts other movers along their current velocity; it is no general collision-free or starvation-free scheduler. Under Improved it removes the contacts in plans but not Improved's own jostling beside parked movers ([phase 7 measurements](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-21-i4sim-passing-under-pressure#step-3-measured-result)). Passing stays off by default.

### Parking traffic

*Problem:* a mover returning to its parking place can seal in a neighbor that is about to leave.

Before movement, an automatic parking return whose parking footprint lies on another mover's active route is sent to a free staging cell instead (goal kind `parking_staging`). The mover keeps its parking place, is not given a new product while it waits, and resumes its own parking goal when the route is clear. `PARK WAIT` counts the movers that wait. Manual goals and new production take precedence.

### Make way

**DEBUG → TRAFFIC → MAKE WAY** is off by default. The policy tries a checked alternate route when a parked mover blocks an active stall. If it needs a refuge, one idle mover can leave its own parking place temporarily. It keeps its product, recipe step, parking reservation and producer queue slot. The inspector shows `MAKE WAY` as the yielding mover's goal type. The [make-way showcase scene](blueprints/README.md#showcase-scenes) shows it on a one-cell lane with a side bay. The beneficiary still uses ordinary traffic admission. If a new zone or exit reservation encloses the yielding mover, it may brake in place or withdraw outward while it continues to count as an occupant. Kinetra runs the [request lifecycle](../../external/Kinetra/docs/engine/navigation.md#making-way), using the factory's refuge candidates and route checks. A yielding mover whose trip ended can be stranded: its way home stays blocked, often by the mover it made way for, which in turn waits for the place it stands on, or it drives without getting nearer, as when a mover bound for the place behind it drives it past its own and the two end nose to nose. No stall is observed for a yielding mover and production skips its product, so after 1.2 seconds (`stranded_seconds`) of standing still on its own, or of driving without route progress, it goes back to the factory: its goal becomes automatic again, so production resumes its product, and without one it heads for its parking place. The driving kind stopped `test-environment` for good at 400, 800 and 1600 steps per second, in 6 of 366 runs of 1,500 seconds under Reciprocal with every policy, and cost two more four and five minutes; none falls behind now (`sweeps/make-way.json`). [Design and replay results](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-27-i4sim-make-way), [stranded movers](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-28-i4sim-no-contacts), [movers stranded while they drive](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-make-way-standstills)

### Departure check

*Problem:* a mover that carries a product waits for its turn at its holding place, often its own parking place in a row of parked movers. When its product heads the producer queue it leaves along a route refined around stationary footprints when there is one ([waiting for a producer](#waiting-for-a-producer)); when there is none, the plain grid route runs through a parked neighbor's footprint: it squeezes past under Improved or stalls under Reciprocal.

**DEBUG → TRAFFIC → DEPARTURE CHECK** is off by default. With it, that departure uses the same check as a newly allocated mover (`plan_route` with `require_departure`) and does not fall back at once. When no such route exists, the mover stays at its holding place with its product and tries again every tick, so the producer waits. This holds for a mover standing at its holding place, whether its product queued there or was rescheduled while it waited (after a blocked producer, for example); a mover still driving to its holding place turns toward the producer as before. After 6 seconds (`departure_wait_seconds`, longer than any wait measured on the bundled floors) it departs as without the check, so a mover sealed in for good still moves and its stall can be observed and handed to MAKE WAY. A departure from a processing place to the next producer is not held back: a mover waiting there would block the producer. The check paid off under Reciprocal, measured while a departure without it took the plain route: over the 50,000-tick benchmark products rise (334 → 347, or 344 → 349 with MAKE WAY) and waiting falls by 40 to 44%, without a contact. Under Improved it is a trade: contacts halve, but products fall by 2 to 4, and without MAKE WAY waiting doubles. [Design and measurements](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-27-stall-remedies-in-the-engine)

### Right of way

*Problem:* under Reciprocal, most long stalls left after MAKE WAY are a mover close to its goal that a neighbor drives back. The neighbor's route runs through the mover's place, and reciprocal avoidance has both give way, so they creep off together at about 50 mm/s (0.25 mm per tick at the default step), for hundreds or thousands of ticks. Two movers that stand nose to nose, each heading for the place behind the other, are worse: avoidance cancels their seek exactly, and they lock for good.

**DEBUG → TRAFFIC → RIGHT OF WAY** is off by default. Kinetra's [`RightOfWay`](../../external/Kinetra/docs/engine/navigation.md#right-of-way) grants a stalled mover the right of way when its route has made no progress for 0.6 seconds and a neighbor pushes it back, by the same test as the stall reason `pushed_back`, or else when a neighbor opposes it head-on, by the test of `opposing_mover`: of such a pair the first to reach the 0.6 seconds, then each in turn. It keeps it for 2.4 seconds (`right_of_way_seconds`), or less when it leaves its route: it arrives, changes goal, stops, is held, waits at a junction or corridor, or comes under another traffic control, a passing plan or a make-way trip. While it has it, it steers at its goal as before, but the other movers no longer count on it to make room: they see a fixed body. Under Reciprocal the pushing neighbor then takes the whole avoidance instead of half; under Improved the others avoid it as a standing body. The holder still avoids them itself. A head-on neighbor also steps out of the way: while it blocks the holder's leg it steers aside and back, across the leg to the side it lies on and away from the holder (Kinetra's `clearing_direction()`), then follows its route again. Original and RVO experiment read nothing from a fixed body, so under them the policy is off: it grants nothing, choosing one of them ends every right of way at once, and its TRAFFIC row shows `LEGACY`. Turning the policy off ends every right of way at once. The inspector shows `RIGHT OF WAY` as its coordination, and the event log records `right_of_way_granted`, with the pushing or head-on neighbor, and `right_of_way_ended`. A mover still stalled and pushed when its window passes gets a new one at once. A pusher gets none against a holder it pushes: Kinetra checks a candidate's first pusher in mover order, so a pair that two other neighbors push can still both hold one.

Over the 50,000-tick benchmark with MAKE WAY, on Kinetra's final rule, it lowers products from 344 to 340 under Reciprocal, with 16% more waiting and no contact, and from 352 to 351 under Improved, with nearly three times the contacts (835 → 2,276). An earlier version of the rule raised products in both; whether to keep the policy is an open point of the design. [Design and measurements](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-27-stall-remedies-in-the-engine)

With the head-on rule, over 300,000 ticks of Reciprocal with every policy (`sweeps/head-on.json`), `test-environment` completes 106 products instead of 87 on average, and of 40 seeds 2 stopped producing instead of 7; the other floors keep or gain products, without a contact. Since the step-independent steering of 2026-11-30 none of the 40 stops, at 108 products on average. [Head-on design and measurements](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-29-i4sim-head-on-standstills)

## Invariants and contracts

- **Determinism.** The same blueprint, seed, motion settings and commands give the same run tick for tick. Randomness comes only from the seeded workload generator. The [golden and pressure suites](tests/README.md#golden-and-pressure-lines) pin this with fingerprints of every position after every tick, so they need exact floating-point results (no fast-math, no FMA contraction).
- **No contacts.** With SAFETY STOP on, no move brings two movers into touch or a mover across a border; a contact can only start from a state that already touches, such as a blueprint that places movers on top of each other. The [contact suite](tests/README.md#suites) runs every bundled factory for 100,000 ticks to check it.
- **Units.** Millimeters, seconds, millimeters per second; inside, `detail::per_tick_settings()` converts them once per settings change to millimeters per step and counts of steps, which Kinetra's steering and coordinators take. A mover's `body.velocity` and `body.acceleration` are per step. Every rule and tuning value with a time in it is named in millimeters and seconds in [simulation_constants.h](include/i4sim/simulation/detail/simulation_constants.h), under every profile and policy, and at the default 200 steps per second each is the tick count or the value per step of the factory before the physical time step, exactly. A change of step converts the movers' velocities and accelerations; a count of steps that runs across it counts its earlier steps at the new length. The frame time only selects how many ticks run; it never scales a physical value.
- **Small moves count.** A mover's position is a float, which near the far corner of the largest floor holds steps of a thousandth of a millimeter, and a slow approach moves less than that in a fine step. Each mover keeps what its moves leave over and adds it to the next one (`kinetra::advance`), so a mover reaches its goal at every step; a safety stop, a contact and an arrival clear what is left over.
- **Observation.** Kinetra's [stall detector](../../external/Kinetra/docs/engine/navigation.md#stall-detection) observes the movers after each tick; i4sim tells it which movers follow their own route and how long each went without route progress. Its onset diagnosis (`stationary_blocker`, `opposing_mover`, `pushed_back`, `oscillating` or `unknown`) is exposed through `Simulation::stalls().details`. MAKE WAY uses the active episode and checks present geometry before intervening. The event log records `stall_started`, `stall_ended` and make-way events when enabled. Log recording, `FlowMetrics` and rendering are independent of simulation decisions.
- **Views read, commands change.** A component's view (`fleet()`, `floor_plan()`, `production()`, `traffic()`, `passing()`, `motion()`, `stalls()`, `event_log()`, `shuttle()`) is a const reference; only the commands of `Simulation` change it, so a tick and a goal change always run in their order. A view lives as long as its simulation.
- **Motion tick order.** The order of a motion tick is the type lists `MotionPipeline` and `MoverPipeline` in [motion_step.h](include/i4sim/simulation/detail/motion_step.h); a system reads what an earlier one handed it through the context and holds no reference to another system. State that outlives a tick lives in a system, never in a context. Every recorded result is of a run with every system and step on.
- **Copies are deep.** Copying a `Simulation` copies its whole state, including the event log. Components store no references to each other, so a copy cannot point into the original.
- **Trips.** A mover's `route` follows a trip exactly while the mover is `moving()`, and its last waypoint is the destination, or within 0.05 mm of it after a route-recovery detour. The simulation plans and arrives itself: a trip starts with `follow(route)` only for a route that was found, so a failed replan keeps the route, and ends with `stop()` at arrival. The follower never plans and never ends a trip (`route_settings` in [model.h](include/i4sim/simulation/model.h): an infinite replan interval, an arrival distance of zero). It passes waypoints once a tick, in route preparation, before the mover steers.
- **Only goals move goals.** A mover's destination changes only through the `Goals` view, which also cancels the corridor recovery and passing plan that depended on the old goal.
- **Only two functions change a queue.** A producer's queue changes only through `Production::enqueue()` and `dequeue()`, which count the change, as `toggle_producer()` counts a blocked or unblocked producer. A product that found every producer of its step blocked or full is scheduled again only when that count moved, so a queue changed elsewhere would leave it waiting.
- **Controller preconditions.** Every `FactoryController` call that reads or commands the simulation requires `loaded()`. `simulation()` returns a reference that a load, a restart or a close invalidates; the drawing code takes it anew each frame.
- **Frame order.** `begin_frame`, `suspend`, menu actions, `handle_input`, and `update_camera` before drawing. A frame whose R or scheduled replay fails, and so closes the blueprint, ends there: neither the controller nor the session reads the closed simulation afterwards, and the next `begin_frame` returns false. Menu entries borrow the controller's `BlueprintSession`, `ViewControl` and `ControllerMenu` and are built anew for every update and every draw, because the open section, the open list and the selected layers decide which entries exist.
- **Failed loads change nothing.** `load_blueprint` never loads partially, and `BlueprintSession::load` builds the new simulation aside, so a failure leaves the loaded blueprint as it was.
- **Layers.** The headless library depends on `Kinetra::Simulation` and the headless `kinetra_lab/input.h` only; the presentation adds `Kinetra::Runtime`, the Lab session helpers and `Kinetra::Launcher` for the blueprint screen ([Lab boundaries](../../.agents/README.md#lab-boundaries)).

## Changing this module

| To | Change | Test with |
| --- | --- | --- |
| Add a key | `FactoryController::handle_keys`; the help lines in `session.cpp`; the [controls](#controls) table | A case in `controller_tests.cpp` |
| Add a debug-menu entry | The `add_*_entries` function of its section in `control/controller_menu.cpp`; keep a row with `[-] [+]` within 21 characters | The section-listing cases in `controller_tests.cpp`. The graphics test clicks rows by number (`menu_row` in `presentation_tests.cpp`), so a new row above a clicked one moves those numbers |
| Add a debug layer or part | A `Layer` value (and `parent_layer` for a part), a row in `layer_rows` in `control/controller_menu.cpp`, the drawing in `world_view.cpp` and its color in `layer_color`; a key in `handle_keys` for a top-level layer | Controller cases for the rows and `ViewLayers::shows`; the graphics suite for the drawing |
| Change what the HUD shows | `hud.cpp`; its scale, line height and colors are Kinetra's `hud_text.h` | The graphics suite compares the statistics lines and checks `hud_lines` |
| Change simulation behavior | The component that owns it ([simulation structure](../../docs/factory-simulation-architecture.md#simulation-structure)) | The golden and pressure lines change: print them with `KINETRA_PRINT_GOLDEN=1`, update them, and explain the change in the commit |
| Restructure without changing behavior | Anything | The golden and pressure lines must stay identical after every commit, and the standard sweep must equal its recording, `--recorded sweeps/standard.recording.csv` ([sweeps](tests/README.md#sweeps)) |
| Add a step to a motion tick | A type with `run(MotionTick &)`, or `run(MoverStep &)` for a step of one mover's move, in the file of its topic, at its place in the type list in `motion_step.h`. What it hands a later system is a field of the context, with the name of the system that writes it; what it keeps from tick to tick is its own member. Update the table in [a motion tick](#a-motion-tick) | The golden and pressure lines and the standard sweep's recording; a case on the `MotionBench` of `simulation_tests.cpp`, which runs the pipeline alone and can switch a system off |
| Add a rule or tuning value with a time in it (a speed, an acceleration, a duration, anything per step) | Name it in millimeters and seconds in [simulation_constants.h](include/i4sim/simulation/detail/simulation_constants.h) and convert it in `per_tick_settings()`; a new setting of a Kinetra function that counts in the caller's time unit is converted the same way, its default included | The two step cases (`the default step converts …`, `a finer step keeps …`), and a case that shows the value in use at a finer step; then both convergence sweeps ([sweeps](tests/README.md#sweeps)) |
| Add a motion setting or policy | `MotionSettings` in `model.h`, its component, `configure_motion`, a menu entry, the scenario reader in `scenario.cpp` and the [format table](blueprints/README.md#scenario-section-format) | Simulation cases. When a test sets up a small scene that shows the policy at work, also turn that scene into a [showcase scene](blueprints/README.md#showcase-scenes): its file in `blueprints/showcase/`, its setup in the showcase cases of `simulation_tests.cpp`, and its clip in the capture tool, the root README and the [media guide](../../docs/media/README.md) |
| Add a blueprint or scenario field | `blueprint.cpp` or `scenario.cpp`, and the [blueprint guide](blueprints/README.md). A blueprint field is a contract change; the five originals in the catalog and the `test-environment` test fixture stay unchanged | The loader cases in `simulation_tests.cpp` |
| Change how a mover passes waypoints or follows its route | `PassWithinReach` in [routing.h](include/i4sim/simulation/detail/routing.h) is the waypoint rule, the target policy of every `RouteFollower`; `route_settings` in `model.h` is the follower's part. Following waypoints in sight is Kinetra's `route_target` as another policy on the same follower | The case `a mover passes a waypoint within reach …` in `simulation_tests.cpp`, then the golden and pressure lines and the standard sweep's recording, which change with the rule |
| Add a tuning value | `simulation_constants.h` when components share it, otherwise a named constant where it is used | |
| Show more of the simulation | A `const` query on the component that holds the state, read through its view; a change is a new command on `Simulation`, never a mutable view | A case that reads it through the view |

Pitfalls:

- Positions in factory space have Y down. Convert with `flip_y` at the camera, never inside the simulation.
- A line width or marker size in world units must be divided by the camera zoom, or it changes with the zoom.
- The drawing order is the layering: later calls cover earlier ones.
- Warnings are errors for all of `labs/i4sim` in the `dev`, `ci` and `windows` presets.
- The session has no pixel-exact test in the repository. A restructuring of the drawing code is best checked by saving frames before and after and comparing them; `I4SIM_CAPTURE` in the graphics test saves one.

## Tests

| Suite | Covers | Needs |
| --- | --- | --- |
| `kinetra_i4sim` | Blueprints, recipes, production, motion and every traffic policy, the event log, flow metrics, scenarios | Nothing |
| `kinetra_i4sim_golden`, `kinetra_i4sim_pressure` | Twelve seeded runs, among them one without SAFETY STOP whose movers touch and one under RIGHT OF WAY and MAKE WAY, both with their event log, and ten passing cases under pressure (five scenarios, two profiles), each pinned to one recorded line; the pressure cases also require no contact and every mover arrived. Ten more pressure cases run each scenario at 200, 400, 800 and 1600 steps per second and require the same plans, arrival times within 0.05 s and a closest approach within 2 mm | Exact floating point for the recorded lines |
| `kinetra_i4sim_contact` (label `soak`) | 100,000-tick runs without a contact on every bundled factory under the fullest motion configuration and under every profile's defaults; products complete, SAFETY STOP stays rare and no mover stays stranded after MAKE WAY, or under it for more than 10 seconds after its trip; `test-environment` keeps producing for 250,000 ticks, and for 500 seconds at 400 steps per second with the seed that locked under MAKE WAY | Nothing; about 30 seconds in Release |
| `kinetra_i4sim_controller` | Loading, keys, pointer, camera, modal pause and the debug-menu entries, and the controller's three parts on their own | Nothing |
| `kinetra_i4sim_graphics` | The session as a whole: blueprint screen, panels, rendered overlays, catalog recovery, showcase scenes | An OpenGL context |
| `kinetra_smoke:i4sim`, `kinetra_smoke:i4sim-run` | `kinetra_i4sim --frames 120` on the blueprint screen, and with `3840x2400.json` running, starts, draws and exits with 0; the running one also fails when its blueprint does not load | An OpenGL context |
| `kinetra_i4sim_relocation` | The catalog is found beside a relocated executable | Nothing |
| `kinetra_i4sim_arguments` | A number that is text, negative or followed by a character stops `kinetra_i4sim` with `Invalid numeric argument`, and a `--ticks` above 100,000,000 with `Argument outside supported range` | Nothing |
| `kinetra_i4sim_sweep`, `kinetra_i4sim_sweep_end_to_end` | Sweep files, the order of the runs, results independent of the threads, the summary, the comparison of two sweeps and of a sweep with a committed recording; the program `kinetra_i4sim_sweep` itself runs outside CTest ([sweeps](tests/README.md#sweeps)) | Nothing |

```sh
cmake --preset release
cmake --build --preset release --target kinetra_i4sim_tests kinetra_i4sim_golden_tests kinetra_i4sim_pressure_tests kinetra_i4sim_contact_tests kinetra_i4sim_controller_tests kinetra_i4sim kinetra_i4sim_motion_benchmark kinetra_i4sim_sweep kinetra_i4sim_sweep_tests
ctest --preset release -R '^kinetra_i4sim'
cmake --workflow --preset graphics   # adds kinetra_i4sim_graphics
```

Not covered: desktop feel and real-time performance, which software rendering cannot show. The [test guide](tests/README.md) describes each suite, the demonstrations and the motion benchmark with its baseline.

## Provenance and differences

Reference: [SMB-M87/i4sim](https://github.com/SMB-M87/i4sim), local source revision `47230111b69c535d59fda4fe8af90fb7aaa80787`. Five of its fourteen JSON blueprints are bundled unchanged apart from their cap, now `timeCap` in seconds instead of `tickCap`, and a sixth, `MAS-demonstrator`, is kept as the [test fixture](tests/README.md#suites) `test-environment`, unchanged apart from its file name, its `name` and its cap; `H` became the h-crossing showcase scene (same floor and movers without its four stations, which the scene never used, with a scenario, a longer cap and a descriptive name), and the seven city aliases, each identical to one of the others apart from its name, were removed. MIT attribution is preserved in [LICENSE](LICENSE); translated engine algorithms carry the [engine license](../../external/Kinetra/LICENSE).

| Reference | This port |
| --- | --- |
| MQTT, Akka.NET actors, .NET, Win32/Direct2D | Absent. Deterministic state transitions per tick replace the actors, so the asynchronous scheduling and the pixel appearance are not reproduced |
| Bezier curves between cells | Waypoint paths that are checked against the mover's footprint, and optional geometric replanning; weighted costs use physical cell distances |
| Parking places compact and switch between model-specific spaces | Each mover keeps its own parking place |
| A cooldown counter for collisions | Contact episodes, with their duration counted separately |
| Per-tick text logs and dump formatting | One `summary.json` |
| `RVODeadlock` | Exposed as the RVO experiment, not as a collision-free solver |
| Radial-border steering | Not a separate mode |

These differences rule out bit-for-bit parity with the reference. Both recipes are implemented: Trimmer with four interactions and TrimmerPersonalized with six, at 5 seconds (1000 ticks at the default step) per interaction.

## Open points

- With LAYERS open and every layer on, the debug menu is 25 rows high. It fits the default 1280 × 800 window, but in a window lower than about 680 pixels FRAME SCENE falls below the edge until a section or layer is closed. With AIDS on too it is 30 rows, about 790 pixels: at 1280 × 720 ZOOM and FRAME SCENE fall below the edge.
- The main graphics case clicks debug-menu rows by number. The numbers in `menu_row` follow the menu's layout by hand.
- A parked mover can seal an exit when MAKE WAY is off or one eligible blocker cannot open a checked route. DEPARTURE CHECK keeps a queued mover from leaving into such a seal, for at most 6 seconds. [MAKE WAY and the departure replay](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-27-i4sim-make-way), [departure check](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-27-stall-remedies-in-the-engine)
- Predictive passing stays off by default. Under Improved its benchmark results stay mixed because of Improved's own contact episodes; under Reciprocal it raises throughput without contact ([phase 7](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-21-i4sim-passing-under-pressure#step-3-measured-result)). Demo, Dotio and i4sim run passing on [Kinetra's `PassingCoordinator`](../../external/Kinetra/docs/engine/navigation.md#predictive-passing); i4sim maps its factory states onto it and keeps its traffic controls and event log ([ADR 0018](https://github.com/SMB-M87/Kinetra/wiki/2026-11-27-decision-0018-stall-remedies-in-the-engine)).
- Under Reciprocal with every policy no run of 1,500 seconds falls more than 7% behind the median of its floor and step any more: 780 runs, four floors at the default step, `test-environment` and `1680x960+` up to 1600 steps per second and the two large floors up to 800. A free mover whose enclosed parking place is shut in by a parked neighbor still waits in the aisle until that neighbor leaves, up to 150 seconds, while production goes on; the standstill of two movers behind parked ones did not show again. RIGHT OF WAY sees a mover's first stall only after its first route recovery. [MAKE WAY standstills, open points](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-make-way-standstills#open-points)
- Under SAFETY STOP, Improved locks more often on the tight floors, because it got past parked neighbors by touching them; Reciprocal with every policy does not lose products. [Design, open points](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-28-i4sim-no-contacts#open-points)
- From 200 to 1600 steps per second every profile completes the same products per run on the five floors of the convergence sweeps, to within 4%, and RVO to within 6%, and the pressure scenarios agree run by run. Three things still move with the step. The sweep's waiting measure reads the speed of one step, so under Original, whose velocity alternates while a mover stands still, it misses six sevenths of the waiting at the default step. Reciprocal waits half as long at the default step as at finer ones, for a reason only partly known. And the contacts of Improved without SAFETY STOP vary several-fold between steps. The pressure scenarios do not reach the stall time, a plan's retry and progress distance, the lane check's sample time or the reaction time of traffic. [Convergence checks, open points](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-convergence-checks#open-points), [step independence, open points](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-step-independence#open-points)
- The HUD does not show SAFETY STOP's count; the event log, `summary.json` and the benchmark do.
- The pipelines of [a motion tick](#a-motion-tick) have no switch in the debug menu: every system and step is on, and nothing in i4sim reaches the switches Kinetra's `Pipeline` offers. The [refactor program](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-refactor-program#the-pipeline) allows a debug row per system, with a run that switched one off saying so in its summary and its `--inspect` trace; neither is built. Predictive passing is no system of its own: `CoordinateTraffic` calls it, and its setting is its switch.
- Three orders in a motion tick are pinned by no recorded result and no case: RIGHT OF WAY's decision before route preparation (no recorded run has RIGHT OF WAY with junction traffic, corridor traffic or predictive passing, which is when routes are prepared together), route preparation before the snapshot, and the progress measurement before the arrival. Swapping each pair passes the golden and pressure lines, the standard sweep's recording and every case. The type lists keep the order the tick had as one function.
- Desktop playtests and performance checks stay manual.
