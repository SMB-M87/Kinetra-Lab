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

The Demo owns its policy: world generation, the population and where it spawns, agent decisions (wander, commands, sleep, holding), the showcase scripts, the player's controls, the tuning values and the debug menu's content. The mechanisms come from Kinetra: physics and contacts, `Navigation` (A*, swept clearance, route shortening), `steer` and reciprocal avoidance (`reciprocal_steer`, with `avoid_collisions` and `first_contact`), the spatial grid, the fixed clock, the camera, and the runtime with its overlays.

It is not a collision-free crowd simulation. Steering and navigation use conservative envelopes; agents can still touch, and a dense crowd can keep an agent from arriving. Agents on commanded travel can pass each other head-on in agreed lanes with PASSING on, through Kinetra's `PassingCoordinator` ([a tick](#a-tick)).

## Scenarios

Choose DEMO in the launcher to open the [scenario menu](../../docs/media/launcher-demo-scenarios.png). SCENARIOS in the settings panel returns to it, with the running scenario selected, in Debug Mode or not; the page's LAUNCHER button, or M, returns to the application list. In `kinetra_demo`, which has no launcher, SCENARIOS ends the program.

| Scenario | What to try |
| --- | --- |
| Terrain | Explore the seeded world and click to plan routes through its resident terrain. The launcher's `--agents` option sets the initial crowd count |
| Gravity | Watch dynamic shapes fall onto ramps and collide. Use SIMULATION → GRAVITY, RUNNING and SINGLE TICK to examine the contacts |
| Maze | Six agents shuttle between far cells of a labyrinth, each turning one second after it arrives. Click a cell across the maze to send the player; PATHS shows the routes |
| Doorway | Two groups shuttle through one opening and turn together two seconds after the last one arrived. Use MOTION → AVOIDANCE to switch between RECIPROCAL and LEGACY and watch the next encounter |
| Corridor | Two groups of six swap ends through a corridor 7 units wide and form lanes; try PASSING |
| Crossing | Two streams of six cross at right angles between four blocks |
| Circle | Sixteen agents on a circle cross to the opposite point and back; reciprocal avoidance turns them around one another in the middle |
| Bottleneck | Sixteen agents leave a room through one exit 2.4 units wide, and come back |
| Chaos | Forty agents travel to random points between five pillars, each pausing half a second; the points come from the seed |
| Fleet | Two arrow formations of six follow lures around one oval in opposite directions: they meet head-on twice per lap and split around the pillars |
| Swarm | Thirty agents follow one lure along a figure eight and flow around the pillar where it crosses |

`kinetra --variant demo` and `kinetra_demo` start Terrain by default. Use `--scenario` with a lowercase scenario name (`terrain`, `gravity`, `maze`, `doorway`, `corridor`, `crossing`, `circle`, `bottleneck`, `chaos`, `fleet`, `swarm`) with either executable to start that layout directly. `kinetra --scenario maze` selects Demo automatically. Authored scenes have fixed layouts and populations; the launcher shows the scenarios on two pages.

### Showcases

From Maze on every scenario is a showcase: a [`Showcase`](include/demo/world/showcase.h) script tells its agents where to go next, so the motion repeats without input, as in i4sim's [showcase scenes](../i4sim/blueprints/README.md#showcase-scenes). Its agents hold where their commanded travel ends instead of wandering (ACTIVITY HOLDING in the inspector). A script is one of three kinds, each a class of its own in [showcase_scripts.h](include/demo/world/showcase_scripts.h), which `Showcase` holds in a `std::variant` beside the [`ShowcaseLegs`](include/demo/world/showcase_legs.h) that the three share: the time each agent held, the user's release and the agents commanded.

- **Shuttle** (`ShuttleScript`): each agent cycles through its own stops. Turning *together* (Doorway, Corridor, Crossing, Circle, Bottleneck), the agents turn at once when every one has held for the pause; turning *alone* (Maze), each turns after its own pause.
- **Roam** (`RoamScript`): each agent travels to a seeded random point of an area and holds for the pause before it picks the next (Chaos).
- **Follow** (`FollowScript`): lures travel closed loops at a fixed speed, and every quarter second each agent is sent to its slot next to its lure, half a second ahead of the lure's motion; a formation's slots turn with the lure's heading (Fleet), a swarm's do not (Swarm).

A click on a selected agent, or CLICK SETS GOAL, sends agents elsewhere; the script leaves each one alone until it holds at that goal, then takes it back. A group that turns together does not wait for an agent sent away: it turns without it, and the agent joins the next turn after it holds, heading for the same end as its group. After CLICK SETS GOAL, which sends every agent away, the first agents to hold at the click turn, and the others join a later turn in step. An agent whose leg lasts longer than commanded travel's 20 seconds holds where it stands, so a shared turn never waits longer than that. With PASSING on, a showcase's new leg ends the agent's passing plan, as a user's command does; Fleet and Swarm send every agent to its slot four times a second, so PASSING has no effect there. The script runs in the tick's first system, the [`ShowcaseRunner`](include/demo/world/showcase_runner.h), which keeps it between ticks; `Simulation::set_showcase` starts it there, and a command releases the agent.

## Controls

| Input | Behavior |
| --- | --- |
| WASD / arrows | Move player; move camera only in debug Ghost |
| Q/E or Shift+Left/Right | Rotate; manual input cancels walking |
| Click | Select agent, command selected agent, otherwise walk player |
| Shift+Click | Walk player, also while an agent is selected; never selects |
| Inspector X | Close the inspector and clear the selection |
| Inspector LOCKED | Keep the camera on the selected agent, for the session; Ghost wins over it |
| Click in Ghost | Teleport real player to free visible destination, when settings is closed |
| SETTINGS button / Ctrl | Open/close centered settings; pause while open |
| Settings Statistics / Debug Mode | Toggle statistics / enable debug tools |
| Settings Frame Times | Show the frame-time graph |
| Shift+Ctrl | Open/close the upper-left debug menu; switches Debug Mode on when it was off |
| DEBUG button (next to Settings) | Toggle the debug menu in Debug Mode |
| Wheel / ZOOM row of the debug menu | Zoom in Debug Mode: 5–100 px/unit; leaving Debug Mode clamps to 17–100 |
| Settings Scenarios / Exit | Return to the launcher's scenario page / exit the application |

Settings shows the help lines of SIM CONTROLS and DEBUG CONTROLS only after a click on their heading, and consumes all gameplay input. Resume or Ctrl closes settings and resumes the run. Space and M have no gameplay action. F/P/R/G/Tab/C have no gameplay shortcuts.

Demo starts with Debug Mode, statistics and the layers VELOCITY and PATHS on, in every scenario. Gravity starts on in its own scenario. Ghost Camera, the layers FORCES, AIDS, COLLISION SHAPES, ACTIVE AGENTS and HOME RANGE, and CLICK SETS GOAL start off, and the debug menu starts closed.

### Debug menu

The menu is a tree with one section open at a time; SIMULATION is open at the start. [`debug_menu`](include/demo/debug/menu.h) builds its rows in the logic layer over [`DebugChoices`](include/demo/debug/choices.h), the store of what they chose, as Dotio's `debug_menu` does over its application; so the rows and the commands they decide are tested without a window ([launcher and overlays](../../docs/launcher-overlays.md#debug-menu)).

| Section | Rows |
| --- | --- |
| SIMULATION | RUNNING (pause and resume), SINGLE TICK (pauses, then runs one 120 Hz tick per click), UPS (ticks per second, 120 is real time, 1 to 1,000,000; type a number over it or halve and double it), FPS (VSYNC, a limit or UNCAPPED), GRAVITY |
| LAYERS | VELOCITY, FORCES, AIDS, PATHS, COLLISION SHAPES, ACTIVE AGENTS, HOME RANGE. While FORCES is on, its parts are listed below it: SEEK, AVOIDANCE, for legacy steering SEPARATION, and RESULT, all on; while AIDS is on, its parts ENCOUNTER, WANTED, TRAIL and SENSING, on, and ALL BODIES, off. A row drawn in one color shows that color. VELOCITY draws each mover's velocity as its share of MAX SPEED: an arrow of 1.5 units at top speed, half as long at half of it, and no arrow for a body at rest. FORCES draws what set each steered body's acceleration in the last tick as force arrows, with a wider shaft than a velocity and a filled head (Kinetra's [arrow styles](../../external/Kinetra/docs/engine/launcher-overlays.md#presentation-helpers)), each as its share of ACCELERATION: SEEK toward the target, AVOIDANCE what the neighbors and obstacles changed (reciprocal avoidance: the result less what the agent would do alone; legacy steering: `steer`'s turn around the nearest obstacle ahead, which replaces the other two), SEPARATION the push of personal space, and RESULT, white and widest, the acceleration that was applied after all of them and the limit, which shows the direction that wins. A part before the limit can be longer than the result. The simulation computes them only while FORCES is shown in Debug Mode; turned on in a frame without a tick, above all while paused, they show at once from the last tick's steering (below). Arrows scale with the world, so they look the same at every zoom ([debug arrows](../../docs/architecture.md#session-ownership-and-frame-flow)); while VELOCITY or FORCES is on, a ring of 1.5 units around the selected agent shows where an arrow at its limit ends. PATHS is drawn under the player, the agents and the props, with the start of each route over its own body; VELOCITY, FORCES and WANTED are drawn over them, so an arrow that ends on a neighbor still shows how it ends. HOME RANGE draws a line from every awake agent to its home, and the range circle of the selected agent. AIDS explains the motion of the selected agent, or with ALL BODIES of every steered body, the player walking to a goal included, from what the simulation recorded in the last tick ([`MotionAids`](include/demo/world/motion_aids.h)): ENCOUNTER, pink, a line to the neighbor its avoidance answers, both bodies outlined where they are predicted to touch and the seconds until then (legacy steering: the obstacle of `steer`'s nearest hit; reciprocal avoidance: the neighbor that touches first at the current velocities, Kinetra's `first_contact`); WANTED, teal, the velocity its steering aims for without neighbors, as its share of MAX SPEED; TRAIL, gray, where it was drawn in the last three simulated seconds, fading with age; SENSING, pale amber, the squares in which it takes moving neighbors and, without a route, terrain, with a ring on each body it took. The simulation records them only while AIDS shows in Debug Mode, and recording changes no motion. A choice made in a frame without a tick, above all while paused (another selected agent, AIDS, ALL BODIES or FORCES turned on), shows at once: the simulation keeps what the last tick's steering read, the snapshot and every steered body's target (`SteeringInputs`), and the frame's refill step, Kinetra's [`RefillDiagnostics`](../../external/Kinetra/src/simulation/README.md#diagnostics-of-a-paused-simulation) with Demo's `ReplaySteering` (`Simulation::refill_record()`), fills the record again from it, bit for bit what that tick would have recorded under the new choice, without moving anything ([screenshot](../../docs/media/demo-aids.png)) |
| MOTION | AVOIDANCE (RECIPROCAL or LEGACY), MAX SPEED, ACCELERATION, RESPONSE, CLEARANCE; then HORIZON and PASSING BIAS for reciprocal avoidance, or LOOKAHEAD, SEPARATION and SEP WEIGHT for legacy steering |
| AGENTS | WANDER (STEERING or ROUTE), HOME RANGE, then WANDER REACH and WANDER JITTER for steering wander, CLICK SETS GOAL and PASSING (off at the start) |
| Below the rule | ZOOM, GHOST CAMERA, RESET PARAMETERS (the default motion and wander values, reciprocal avoidance, PASSING off, speed 1×) |

The MOTION and AGENTS rows change the simulation's [`Tuning`](include/demo/world/tuning.h) between ticks, within the limits in [debug/menu.h](include/demo/debug/menu.h). The LAYERS rows change one `kinetra::LayerSet` over Demo's `Layer` enum ([debug/layers.h](include/demo/debug/layers.h)), `DebugChoices::layers`, which the renderer reads and from which the frame's commands say what the simulation records; a part shows while it and its layer are selected, and keeps its selection while its layer is off. GRAVITY is `Application::gravity()`, the one store of the choice: the application gives the world its gravity from it in every frame. Debug Mode gates layers, Ghost and gravity in Terrain and in every scenario from Maze on. Gravity keeps its gravity setting outside Debug Mode. The tuning values, avoidance model and UPS persist in all scenarios. CLICK SETS GOAL makes a click command every awake agent. PASSING lets agents on commanded travel pass each other head-on in agreed side lanes ([a tick](#a-tick)). LEGACY uses nearest-obstacle steering. The statistics line shows PAUSED, or the UPS measured and asked for (`UPS 236/240`) when the UPS row is not at real time.

The default camera follows the player in Terrain and frames the center of the authored scenes. Ghost moves only the camera. Clicking in Ghost teleports the player and clears momentum and routes when the destination has clearance. A yellow outline identifies the selected agent. The top-right inspector shows its current state, motion settings, goal, route and steering. Click another agent to switch, or use X to clear the selection; Shift with a click walks the player meanwhile. The check LOCKED in the inspector's title bar keeps the camera centered on the selected agent at every zoom, while the player keeps answering its keys; it stays on for the session, follows the next selected agent, and when the agent goes (evicted or the selection cleared) the camera follows the player again. Ghost wins: while it is on, LOCKED does nothing. A locked camera samples the terrain beyond the player's as Ghost does. The debug menu's RUNNING row pauses or resumes the simulation while inspecting. The frame-time graph moves below the inspector.

For a fixed-seed run without opening a window, use `kinetra_demo --scenario doorway --seed N --ticks N --inspect X,Y` with the exact coordinates shown in the inspector’s CLI SELECTOR row. Omit `--scenario` to trace Terrain. Standard output holds one JSON record per 120 Hz tick. The `groups` field is null when that agent is absent. The trace always uses the default motion and wander settings, RECIPROCAL avoidance, speed 1× and no input, so it differs from a graphical run that switched to LEGACY or changed the MOTION or AGENTS rows.

## Concepts

| Term | Meaning |
| --- | --- |
| World unit | The Demo's length unit. The player is 1.3 by 0.8 units, an agent about 0.64; a terrain chunk is 32 units square |
| Tick | One fixed simulation step of 1/120 simulated second, from `kinetra::RunClock`; a running frame runs as many as its elapsed time is worth at the UPS row's rate, a paused one none, and a single step exactly one, at most `FrameCommands::tick_limit`, which the session sets from a `kinetra::TickBudget` (16 without one), or without a limit in the capture tool (`kinetra_lab::Session::run_every_due_tick`) |
| Mover | A moving body: an agent, the player or one of six passive props. `BodyStore` keeps the movers' handles in the order they were added; a mover's place there is its mover index, by which the tick numbers the movers |
| Body handle | A `kinetra::BodyHandle`: the name of a body in the world for as long as the body exists. A removal changes no other body's handle, so nothing that holds one needs a remap. A body's index in the world is something else: the order in which physics visits the bodies, which every removal changes (swap-remove) |
| Terrain chunk | A 32-unit square of fixed circles and rotated boxes, generated from the seed and its coordinate alone, so it is the same on every visit |
| Resident area | Around the player, 1.25 times the view at the widest debug zoom (5 px/unit): the terrain physics uses, and the agents the simulation keeps |
| Active area | Around the player, 1.75 times the view at the widest normal zoom (17 px/unit): agents inside it are awake, chunks inside it get populated once |
| Awake / dormant agent | An awake agent steers, plans and takes commands. A dormant one stands as a fixed obstacle, its body asleep in the world, keeps its activity, goal and timers, and has no route |
| Activity | What an agent does: it wanders, travels to a commanded goal or holds. One state of `Agent`'s `kinetra::StateMachine`; whether the agent is awake is apart from it |
| Home and home range | Where an agent was placed, and the distance (12 units, tunable) beyond which it turns back |
| Wander | What an agent without a command does: steer toward a drifting point ahead (steering wander, the default) or plan short routes (route wander) |
| Commanded travel | Travel to a clicked goal, always along a planned route, for at most 20 active seconds |
| Trip / walk | An agent's commanded travel or wander leg, and the player's walk to a clicked point: each a Kinetra [`RouteFollower`](../../external/Kinetra/docs/engine/navigation.md#route-following) that keeps the goal, the waypoints ahead, the replan time and the arrival. Holding and steering wander are no trip |
| Ghost camera | A debug camera that moves free of the player. It streams only a preview of terrain for drawing; physics and the population stay around the player |
| Reciprocal avoidance / legacy steering | The two local avoidance models: Kinetra's `reciprocal_steer`, seek through the velocity-obstacle `avoid_collisions` with shared responsibility, or `steer` with obstacle probes and personal-space separation |

## Structure

```mermaid
classDiagram
    class DemoSession {
        frame order, panels
    }
    class DebugChoices {
        what the menu chose: layers, UPS, FPS, zoom
        apply()
    }
    class Application {
        orders a frame: clock, pause, gravity
        camera, lock, pointer
        presented_pose(), trail()
    }
    class Simulation {
        stream(), update(), commands
        views: bodies(), population(), ...
    }
    DemoSession *-- Application
    DemoSession *-- DebugChoices
    DemoSession ..> Application : debug_menu() rows
    Application *-- Simulation
    Application *-- RunClock
    Application *-- TickSnapshots : poses around the last tick
    Application *-- AidTrails : trails of AIDS
    Simulation *-- BodyStore
    Simulation *-- TerrainStreamer
    Simulation *-- PlayerWalker
    Simulation *-- Selection
    Simulation *-- Population
    Simulation *-- SteeringRecord
    Simulation *-- TickPipeline : systems of a tick
    TickPipeline *-- ShowcaseRunner : showcase
    TickPipeline *-- PassingAdapter : passing plans
    Population *-- "0..1200" Agent
    Agent *-- StateMachine : activity
    Agent *-- RouteFollower : trip
    BodyStore *-- World : movers and terrain, by handle
    TerrainStreamer *-- Terrain : terrain and preview
    TerrainStreamer *-- Navigation
    PlayerWalker *-- RouteFollower
    Agent ..> BodyStore : body handle
    Selection ..> Agent : home
    Population ..> BodyStore : spawns movers
    TerrainStreamer ..> BodyStore : removes and inserts terrain
    Population ..> ShowcaseRunner : releases on a command
    TickPipeline ..> SteeringRecord : forces, aids
    PassingAdapter ..> Agent : replans
    ShowcaseRunner *-- "0..1" Showcase : script
    Showcase *-- ShowcaseLegs
    Showcase *-- ShuttleScript : one of
    Showcase *-- RoamScript : one of
    Showcase *-- FollowScript : one of
    ShowcaseRunner ..> Agent : commands
    ShowcaseRunner ..> PassingAdapter : cancels, clears events
```

*Takeaway:* ownership runs one way, from the session down to the simulation and its parts; agents, the player, the steering record and drawing name bodies by their stable `kinetra::BodyHandle`, which no other body's removal changes. `demo::Simulation` orders its parts: streaming, the tick, the population, passing and the showcase. Its callers read the parts through const views (`bodies()`, `streamer()`, `population()`, `walker()`, `selection()`, `record()`, `passing()`, `showcase()`) and change them only through its commands. A tick runs as systems on a `kinetra::Pipeline`, which record what the steering did in the `SteeringRecord`; two of them keep state from one tick to the next: the `ShowcaseRunner` its script, the `PassingAdapter` the passing plans. The `Population` holds the agents and the chunks they spawned in. The debug menu is three parts, as Dotio's: its layers, `DebugChoices`, the one store of what the menu chose, which also decides the menu's part of a frame's commands, and `debug_menu()`, rows without state of their own over the choices and the application. `Application` orders a frame, as Dotio's does: the run clock and the pause, gravity, the camera and its lock, and a click; what drawing keeps of a frame is apart, the poses around the last tick in `TickSnapshots` and the trails of the AIDS layer in `AidTrails`, as Dotio's `frame/snapshots.h` and `debug/trails.h`. `Showcase` holds its three scripts in a `std::variant`, and `Agent` its activity in a `kinetra::StateMachine`. With these, the [split](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-refactor-program#demo) of Demo's classes is complete. Only `DemoSession` and the renderer need a window.

The logic library `kinetra_demo_logic` builds without the runtime and holds everything that decides something; `kinetra_demo_presentation` adds the session and the drawing; `kinetra_demo` is the direct executable. Headers are included by their path below `include/`, for example `"demo/world/agent.h"`; they are Lab interfaces, not part of the Kinetra API.

| File | Target | Responsibility |
| --- | --- | --- |
| [application.h](include/demo/application.h) | logic | Orders a frame: its commands, the camera and its lock, a click and the fixed ticks; holds the pause and the gravity choice; answers where a body is drawn and its trail |
| [frame/snapshots.h](include/demo/frame/snapshots.h) | logic | `TickSnapshots`: every body's pose before and after the last tick, and the pose between them that a frame draws; `Pose` |
| [debug/trails.h](include/demo/debug/trails.h) | logic | `AidTrails`: the trails of the AIDS layer, kept by an agent's home or as the player's |
| [debug/layers.h](include/demo/debug/layers.h) | logic | The debug layers (`Layer`, `parent_layer`, `Layers`, `starting_layers`) and their colors, which the menu switches and the renderer reads |
| [debug/choices.h](include/demo/debug/choices.h) | logic | `DebugChoices`: what the debug menu chose (open section, layers, ghost camera, avoidance, PASSING, UPS, FPS, zoom, a requested pause or tick) and the part of a frame's commands that follows from it |
| [debug/menu.h](include/demo/debug/menu.h) | logic | `debug_menu()`: the menu's rows over the choices and the application, and the `tuning_step` limits |
| [zoom.h](include/demo/zoom.h) | logic | Zoom limits in and outside Debug Mode, apart from the simulation so the launcher can start a Demo without compiling it |
| [scenario.h](include/demo/scenario.h) | logic | The scenario catalog and its CLI names |
| [simulation.h](include/demo/simulation.h) | logic | `demo::Simulation`: orders the parts below (streaming, population, the tick pipeline, passing and the showcase), its commands and the parts' views |
| [world/tick.h](include/demo/world/tick.h) | logic | The systems of a tick on a `TickContext`: the snapshot, the agents' navigation and steering, the player's steering and physics; `SteeringInputs`, what a tick's steering read, and `ReplaySteering`, its replay for the refill step |
| [world/motion_aids.h](include/demo/world/motion_aids.h) | logic | `MotionAids`, what one body's steering took into account, and `SteeringRecord`, a `kinetra::DiagnosticRecord` of the forces and aids by handle |
| [world/showcase_runner.h](include/demo/world/showcase_runner.h) | logic | The showcase: the tick's first system, which keeps the script, clears the last tick's passing events, advances the script and ends the passing plans of the agents it commands |
| [world/passing_adapter.h](include/demo/world/passing_adapter.h) | logic | PASSING: the tick's passing system, which keeps the plans and the last tick's events, and replans the routes of the agents whose plan ended |
| [world/population.h](include/demo/world/population.h) | logic | The agents and where they spawn: the initial population, each newly active chunk's agents once, placed agents, commands, and dropping the agents whose body was evicted |
| [world/body_store.h](include/demo/world/body_store.h) | logic | The `World` of movers and terrain by handle: the movers in mover order, the player's handle, eviction and terrain removal by swap-remove, and a body's sleep in the world |
| [world/terrain_streamer.h](include/demo/world/terrain_streamer.h) | logic | The streamed terrain and its preview, the terrain bodies loaded into the world with their index, and the navigation over them |
| [world/player_walker.h](include/demo/world/player_walker.h) | logic | The player's walk to a clicked point on a `RouteFollower`, which player input ends |
| [world/selection.h](include/demo/world/selection.h) | logic | The selected agent, by its home: the pick near a click and the lookup by home, which is also the inspector's selector |
| [world/agent.h](include/demo/world/agent.h) | logic | One agent: its activity (wander, commanded travel, hold) as a state machine, its trip and whether it is awake |
| [world/route.h](include/demo/world/route.h) | logic | The planner and target policy that the player's walk and the agents' trips give their `RouteFollower`: `Navigation::path` and `route_target` |
| [world/showcase.h](include/demo/world/showcase.h) | logic | `Showcase`: the script that moves a showcase's agents, one of the three below in a `std::variant`, and the update that runs it |
| [world/showcase_scripts.h](include/demo/world/showcase_scripts.h) | logic | The three scripts, `ShuttleScript`, `RoamScript` and `FollowScript`, each with its own state, validation and update; `Turn`, `Lure` and `Slot` |
| [world/showcase_legs.h](include/demo/world/showcase_legs.h) | logic | What the scripts share of their agents: the time held, the user's release, the agents commanded, and the start of a leg, which skips a dormant agent |
| [world/terrain.h](include/demo/world/terrain.h) | logic | Seeded chunk generation; which chunks are resident is Kinetra's `kinetra::ChunkCache` |
| [world/tuning.h](include/demo/world/tuning.h) | logic | Motion and wander values that change while the simulation runs, and their validation |
| [input/commands.h](include/demo/input/commands.h), [input/player_control.h](include/demo/input/player_control.h) | logic | One frame of intent and action results |
| [input/mapping.h](include/demo/input/mapping.h) | logic | Keys, wheel and clicks to commands, without a window |
| [presentation/session.h](include/demo/presentation/session.h) | presentation | `create_session`, the default population, and the session interface the capture tool reads |
| [presentation/renderer.h](include/demo/presentation/renderer.h) | presentation | Drawing the simulation, its debug layers and the overlays; the status text. A body is drawn with Kinetra's `draw_body` and `draw_heading` in the color of its motion |
| [src/main.cpp](src/main.cpp) | `kinetra_demo` | Arguments (`--frames`), a fresh seed per process, the session loop |

The sources mirror the headers in `src/`, `src/debug/`, `src/frame/`, `src/world/`, `src/input/` and `src/presentation/`. `main.cpp` and the launcher's factory create the same session from `session.h`, so a direct launch and a launch from the menu behave alike.

## How it works

### A frame

```mermaid
sequenceDiagram
    participant S as DemoSession
    participant P as DebugChoices
    participant A as Application
    participant Sc as Simulation
    S->>S: settings overlay, debug menu (pointer capture)
    S->>S: read_commands(input), modal pause
    S->>P: apply(commands)
    S->>A: advance(elapsed, commands, camera)
    A->>A: toggles, zoom, ghost pan
    A->>Sc: follow, stream(camera)
    A->>Sc: pointer action, then follow and stream again
    loop each fixed tick
        A->>Sc: update(1/120 s, player control)
    end
    A->>Sc: follow(camera)
    S->>P: zoom.observe(camera)
```

*Takeaway:* everything that changes the simulation happens before its ticks, in a fixed order, so a click resolves against this frame's camera and the ticks see the frame's settings.

The overlays come first: an open settings panel takes the whole frame and pauses the simulation (`kinetra::ModalPause`), and the debug menu takes the pointer while it is over the menu. `DebugChoices::apply` then completes the commands with what the menu decides: layers, the ghost camera, gravity, avoidance model, UPS, a single tick, zoom steps; the session adds the tick limit. `Application::advance` consumes clock time even while paused, so resuming never replays paused time; only the simulation runs at the UPS, the camera keeps real time.

Drawing runs between ticks: `TickSnapshots` keeps every body's pose before and after the last tick, and `Application::presented_pose(handle)` blends them by how much of the next tick has accumulated. A body that changed outside the last tick (a teleport, or a removal that moved it to another index) or a paused simulation shows its exact state. The renderer draws the movers in mover order and then the terrain in loaded order, not in the world's order, which removals shuffle. The renderer moves the camera onto the drawn player for that frame only, so the player does not jitter ([drawing between ticks](../../docs/architecture.md#session-ownership-and-frame-flow)).

### Streaming

`Simulation::stream(camera)` runs every frame, and again after a pointer action. Its areas are centered on the player and scale with the viewport, not with zoom or ghost position, so zooming or a ghost camera never wakes distant simulation:

1. **Evict.** Movers outside the resident area, except the player, are removed, after every passing plan ends. `BodyStore::evict` removes them from the world one by one, in mover order, by the world's swap-remove; the other movers keep their handles and their order. The `Population` drops the agents whose body is gone, and an evicted selected agent.
2. **Forget chunks.** Chunks that left the resident area are forgotten as populated by the `Population`, so a revisit can populate them afresh.
3. **Update chunks.** `Terrain::update` loads the chunks in the resident area and drops the others, through Kinetra's `kinetra::ChunkCache`, which generates each missing chunk from the Demo's seeded generator.
4. **Populate.** Each chunk that overlaps the active area for the first time gets up to 12 agents from 160 seeded attempts (`Population::populate_chunks`), whose bodies the world appends as movers; the seed is the terrain seed plus the chunk coordinate, so the result does not depend on the order of exploration. A spawn keeps 1.5 units from every mover and must not overlap the chunks' obstacles.
5. **Load terrain and rebuild indexes.** If chunks, movers or agents changed, `TerrainStreamer::load` takes the chunks' bodies within the resident area: a body it loaded before keeps its handle, one no longer loaded leaves the world by swap-remove, and a new one is appended, in chunk order. It rebuilds the terrain index for agents that avoid terrain and the navigation over the active area plus a 24-unit margin for wander goals. Every route is replanned.
6. **Wake and sleep.** Agents whose body overlaps the active area wake up; the others sleep.

Streaming changes the world by removal and insertion only, so a body keeps its handle for its whole life. An eviction, for example, of mover `b` from a world of three movers and one terrain body:

```mermaid
flowchart LR
    subgraph Before["World before: index, body"]
        direction LR
        W0["0: mover a"] --- W1["1: mover b"] --- W2["2: mover c"] --- W3["3: terrain t"]
    end
    subgraph After["After evict(b): the last body takes b's index"]
        direction LR
        V0["0: mover a"] --- V1["1: terrain t"] --- V2["2: mover c"]
    end
    Before -- "swap-remove" --> After
```

*Takeaway:* `a`, `c` and `t` keep their handles, and the movers keep their order (`movers()` is `a, c`, so `c` becomes mover index 1); only the world's order changes, which physics visits. Before handles the world was rebuilt as `a, c, t`.

| Region / bound | Policy |
| --- | --- |
| Physics terrain residency | Player-centered 1.25× maximum debug view |
| Ghost preview | Separate cached visible terrain, without distant physics/population |
| Agent activation | Body-AABB overlap with 1.75× maximum normal player view |
| Agent retention | Evict beyond 1.25× maximum debug player view |
| Navigation | Activation area plus 24-unit wander margin |
| Population | 48 initial agents near the player; new activation chunks attempt 12 safe spawns; cap 1,200 |

A ghost camera additionally samples `preview()` terrain around the view, which only the renderer reads. The launcher's `--agents 0..300` sets the initial population; the standalone Demo starts with 48. Initial agents sample a 72 by 48 unit region around the player's start, clear of the player and the props. Terrain validates finite, ordered views within ±200,000 units and at most 4,096 chunks; the camera center is clamped to ±100,000. Neither agent state nor terrain edits survive eviction.

Terrain uses 32-unit chunks of seeded circles and rotated boxes. Kinetra's `kinetra::ChunkCache` keeps the resident ones and bounds a view to ±200,000 units and 4,096 chunks; the Demo supplies only what a chunk holds. The same seed and coordinate always give the same geometry, also for negative coordinates and revisits. Each process picks and prints a new seed. Generation keeps the start area free and rejects overlaps within a chunk; it does not guarantee that the world is connected.

### A tick

`Simulation::update(dt, control)` validates the tuning, selects the selected agent in the `SteeringRecord` and begins it for the tick's movers, keeping them (`kinetra::DiagnosticInputs::kept`). The rest of the tick is a `kinetra::Pipeline` over a `TickContext` ([tick.h](include/demo/world/tick.h)) that holds the simulation's parts and what its systems hand each other; its type lists them in order: `ShowcaseRunner`, `PrepareTick`, `NavigateAgents`, `PassingAdapter`, `SteerAgents`, `SteerPlayer`, `StepWorld`. Every system is on, and the Demo offers no way to switch one off, so every recorded result is a run of all of them.

0. **Showcase.** `ShowcaseRunner` clears the passing events of the last tick and advances the showcase, if one runs ([Showcases](#showcases)): the agents whose leg begins get their new goal, and their passing plans end, before the agents navigate.
1. **Snapshot.** `PrepareTick` copies the movers. In the copy, sleeping agents are fixed and still, and every awake agent is marked cooperative. Every mover's steering reads this one snapshot, so the order in which agents steer cannot matter.
2. **Agents.** `NavigateAgents`: each awake agent advances its navigation (below), which yields a target point, and its body is awake in the world; a sleeping agent's body sleeps in the world (`World::sleep`, through `BodyStore::sleep`). The flag follows the agent's activity at every tick, because streaming wakes, puts to sleep and adds agents between ticks. With PASSING on, `PassingAdapter` then replaces the target of every agent in a passing plan (below); the setting is its switch. `SteerAgents`: `local_acceleration` turns each target into an acceleration and records its forces and aids. The tick lists every body it steered with its target (`SteeredBody`); with the snapshot that is what the steering read, which the simulation keeps after the tick (`SteeringInputs`), so that `ReplaySteering` can fill the record again for another choice while no tick runs. `local_acceleration` reads only the tick's context, its length, avoidance model, snapshot, bodies and terrain, so the replay runs it on a `TickContext` that holds the kept inputs, the same code the tick ran. `SteerAgents` counts the awake agents whose avoidance met its limit in the context (`TickContext::avoidance_limited`), which the simulation keeps as `Simulation::avoidance_limited()`. Reciprocal avoidance seeks the target with Kinetra's `reciprocal_steer`: `steer`'s arrival without obstacles sets the preferred velocity, which `avoid_collisions` keeps clear of the snapshot's neighbors over the predicted horizon (1.5 s); while FORCES or AIDS records, `reciprocal_steer_forces` gives the same result with its parts (the velocity wanted, and what the agent would do alone, FORCES' SEEK). Legacy steering uses `steer` with the neighbors as obstacles and personal-space separation.
3. **Player.** `SteerPlayer`: keyboard input drives the player directly and cancels a walk. A walk follows its route, replanned every two seconds and after streaming, and steers around neighboring movers with `steer`; the player never uses reciprocal avoidance. Its goal is where the first plan ended and stays there; a replan that finds no route leaves the player heading for the goal without one, and the walk ends within 0.4 units of the goal, after the player steered in that tick. Agents treat the player and the props as non-cooperative, so they take the whole avoidance effort themselves.
4. **Physics.** `StepWorld`: `World::step` integrates and resolves contacts. The world takes a sleeping agent's body as a fixed one and leaves every field of it as it was, bit for bit ([sleeping bodies](../../external/Kinetra/docs/engine/math-physics.md#sleeping-bodies)), so gravity, impulses and timers cannot move it, and on waking it goes on from the state it fell asleep with.

**Passing.** With PASSING on, every tick hands the snapshot's moving bodies to Kinetra's [`PassingCoordinator`](../../external/Kinetra/include/kinetra/simulation/passing_coordinator.h) ([contract](../../external/Kinetra/docs/engine/navigation.md#predictive-passing)), with velocities per tick. Only agents on commanded travel are free and give a heading, toward their navigation target; a wanderer's next leg is too short and random for an agreement about lanes, so a wandering agent is busy. Sleeping agents are standing; the player and the props never join a plan and are standing while slower than the stop speed, busy otherwise. Two agents whose headings will bring them into contact agree on side lanes, which the `PassingAdapter` checks against the loaded terrain with a box sweep; each steers to its entry, both cross to their exits, and a participant waits at its braking point for traffic with priority. Every agent of a plan that ends plans its route again, as does an agent that gets a new goal (its plan is cancelled). The coordinator numbers the movers by mover index. The plans live in the `PassingAdapter`; `Simulation` reaches it through the pipeline to end every plan before mover indices change: eviction, `arrange`, `place_agents` and turning PASSING off end every plan. New movers come after the others and change no index. The tuning is in `passing_adapter.cpp`, in world units and seconds converted to ticks: a 0.15-unit gap, exits 0.3 units past the midpoint, 0.6 units of formation room, arrival within 0.3 units below a quarter of the top speed, a 4-second timeout and a 1-second retry. With PASSING off, which is the default, a tick computes exactly what it did before.

Neighbor reach covers the horizon, the largest mover and the fastest current speed. A route keeps its own clearance from terrain, so an agent on a route avoids only movers. An agent that wanders by steering has no route, so it also avoids nearby terrain. For legacy steering terrain counts as bodies. For reciprocal avoidance it counts as non-cooperative agents: a box as itself, turned with the body, which a mover meets as the box rounded by the mover's radius and the clearance (Kinetra's `MixedPairs::shapes`), so the free space beside a long wall stays free; any other shape as its bounding circle. `AVOID LIMIT` in the statistics counts awake agents whose avoidance could not meet every constraint in the last tick; it does not count contacts.

### Agent lifecycle

```mermaid
stateDiagram-v2
    [*] --> Wandering
    Wandering --> Travelling : retarget() (click on a selected agent, CLICK SETS GOAL)
    Travelling --> Travelling : retarget() (a new goal, 20 seconds again)
    Travelling --> Wandering : within 0.6 units of the goal, or 20 active seconds passed
    Travelling --> Holding : travel ends, for an agent that holds on arrival
    Wandering --> Holding : hold_on_arrival() (a showcase starts)
    Holding --> Travelling : retarget() (the showcase's next leg, or a click)
```

The three activities are the states of `Agent::Activity`, a `kinetra::StateMachine<Wandering, Travelling, Holding>`; the inspector's ACTIVITY names Travelling COMMANDED. Each state holds the data of one visit and starts it afresh: `Travelling` the seconds its command has left and whether it ends in a hold, `Wandering` the seconds until its next leg, which a new visit starts at zero. Whether an agent is awake is not a state: a body that leaves the active area puts the agent to sleep, which drops a trip's route and keeps its activity, its goal and its timers; a body that enters it again wakes the agent, which plans its route again at the next tick. A dormant agent ignores `retarget()`, but `hold_on_arrival()` applies at once. `steers_without_route()` is not a state either: it records the last active tick, so after a command or a hold it keeps that tick's answer until the next active tick, and it is false once the agent sleeps.

*Takeaway:* sleep freezes an agent: it keeps its activity, goal and timers and only loses its route, which it replans on waking. In a showcase, an agent holds where its travel ends instead of wandering, until the next command; the authored scenes keep every agent awake.

| Decision | Demo policy |
| --- | --- |
| Home | Where the agent was placed. Beyond its home range (12 units, tunable) it turns back, so the population stays spread over the terrain instead of drifting away from where it was created |
| Wander by steering (default) | No route. The agent aims at a point on a circle ahead of it: WANDER REACH (3 units) along its direction of travel, half of that out at a wander angle that drifts by a seeded random amount of at most WANDER JITTER (4 rad/s). Beyond 60 % of the home range the direction blends toward home, fully at the range |
| Stalled steering wanderer | Slower than 30 % of its top speed, an agent turns its heading on the spot at 2 rad/s, and the pull toward home fades over one second, so it walks out of a pocket between terrain before it heads home again |
| Wander by route | Persistent seeded heading with bounded turns; short reachable goals 4–8 units away; beyond the home range a leg starts toward home |
| Route sampling | At most 12 candidates per choice; retry failed choices after two simulated seconds |
| Replan | Every two simulated seconds and after terrain invalidation. A trip's goal moves to the end of every route found, so an occupied goal becomes the free point beside it; a replan that finds no route drops the route and keeps the goal |
| Route wander timeout | 0.8–1.6 active simulated seconds; bounded acceleration smooths frequent goal changes into curves |
| Command timeout | 20 active simulated seconds |
| Arrival / expired command | Within 0.6 units of a trip's goal the agent arrives before it steers in that tick; a wander leg that lost its route does not arrive. Resume wandering from the current/arrival location; the home range then brings the agent back. A showcase's agent holds there instead: at the goal on arrival, where it stands when the command expired |
| Failed route | Hold position and retry while the relevant policy permits |

Commanded travel always plans a route, because its goal can lie behind obstacles. Route following looks ahead around visible corners and brakes only at the final endpoint. Navigation is Kinetra's [planner](../../external/Kinetra/docs/engine/navigation.md) with one-unit spacing and a conservative 0.85-unit circular envelope. An exact free click stays exact, an occupied click goes to the nearest reachable free node, and a goal outside the area or not connected to it fails. Outward recovery lets a body that a contact pushed into the planning margin leave it without crossing a surface.

## Invariants and contracts

- **Sleep is the world's.** Whether a body sleeps is `kinetra::World`'s flag, which moves with the body through swap-remove; `NavigateAgents` sets it from the agent's activity before every step, and Demo keeps no copy of a sleeper. The snapshot shows a sleeping agent fixed and still to the other movers' steering, as the world shows it to physics.
- **Handles name bodies.** Every body of the world is a mover of `BodyStore::movers()` or a terrain body of `TerrainStreamer::handles()`, and nothing else. Every agent's handle names a mover other than the player. Only `BodyStore` changes the world's bodies: `add_mover`, `evict` and `arrange` for the movers, `insert_terrain` and `remove_terrain`, which the streamer calls, for the terrain; `moving_body` refuses terrain. A handle stays valid until its body is removed or the world arranged anew; a removal changes no other handle, so nobody remaps.
- **Two orders.** The movers' order (mover index) is the order they were added in, which eviction keeps for the others: the tick's snapshot, the avoidance ids, the passing coordinator and the steering numbers follow it, so they do not depend on where a body sits in the world. The world's order is what physics visits: appends, and every removal moves the world's last body into the removed one's place. It follows only from the order of the calls, so a run repeats exactly; but two runs whose worlds hold the same bodies in another order can step differently where a step's contacts depend on their order (Kinetra's [indices and handles](../../external/Kinetra/docs/engine/math-physics.md#bodies-in-a-world-indices-and-handles)). Where the world's order is no concern, read the movers through `movers()` and the terrain through the streamer.
- **Determinism.** A seed fixes the terrain, the initial population, each chunk's population and each agent's random sequence. A run with the same seed, viewport and commands repeats exactly; the characterization tests rely on that. Nothing uses `std::rand` or global state.
- **Units.** World units, simulated seconds and radians in the logic. Logical window pixels for pointer positions and the zoom (pixels per unit).
- **Tuning.** `Simulation::update` throws `std::invalid_argument`, before anything moves, for tuning that `validate` rejects. The debug menu's `tuning_step` limits keep every value valid.
- **Trips.** The player's walk and an agent's commanded travel or wander leg are a `RouteFollower` each, and nothing else changes their goal, route or replan time: `walk_to`, `retarget` and a chosen wander leg start one; arrival ends either, player input, a teleport and `arrange` end a walk, and holding, steering wander and a failed leg choice end a trip; sleep drops only a trip's route; streaming and terrain changes plan either again at the next tick. An agent reports a replan time (`replan_in()`) only during a trip; a wander leg that could not be chosen is tried again by the wander's own leg time.
- **Ghost isolation.** A ghost camera changes what is drawn, never what is simulated: lifecycle areas follow the player.
- **One store each.** What the debug menu chose is `DebugChoices` alone, and its rows hold no state: `debug_menu()` builds them anew over the choices and the application each time. The layers are `DebugChoices::layers` alone: the renderer and the status read `drawn_layers(debug_mode)`, and the frame's commands carry only what the simulation records for them (forces, aids, trails). Gravity is `Application::gravity()` alone: the world's gravity is set from it and Debug Mode in every `advance`, and nothing reads the world's value back.
- **Tick order.** The type of `Simulation`'s tick pipeline is the order of a tick's systems, and every system is on: a system off is a debug function the Demo does not offer, and no recorded result is a run without one. PASSING's setting stays the switch of passing. A system reads and writes only its `TickContext` and its own state; the snapshot it fills is the one every mover's steering reads. Only the `ShowcaseRunner` and the `PassingAdapter` have state, the script and the plans, which a copy of the simulation copies with the pipeline. The `ShowcaseRunner` reaches the `PassingAdapter` through the context's reference, which `Simulation` fills from the pipeline.
- **Drawing state.** The poses around the last tick (`TickSnapshots`) and the AIDS trails (`AidTrails`) are presentation only: `Application` fills them after the simulation moved, and nothing the simulation reads comes from them. A trail is kept by its agent's home, so it survives `arrange`, which gives every body a new handle; its time never goes back.
- **Pause.** A paused simulation consumes clock time, streams and follows the camera, but runs no tick except a requested single one.
- **Views read, commands change.** `Simulation` hands out its parts only as const views; every change goes through one of its commands (`stream`, `update`, `arrange`, `place_agents`, `command_agent`, `set_passing`, …), which orders the parts: passing ends its plans before mover indices change, and the showcase releases an agent to a command. A query that combines parts (`selected_body`) stays on `Simulation`; a query of one part is that part's.

## Changing this module

- **A new tunable value.** Add it to `MotionTuning` or `WanderTuning` with a default equal to today's literal, and check it in `validate`. Give it a `tuning_step` and a row in `debug_menu` ([src/debug/menu.cpp](src/debug/menu.cpp)), and have `PrepareTick` or `Agent` read it. Test the default and the limits in `application_tests.cpp`; the characterization lines must stay unchanged.
- **A new step in a tick.** Add a system with `run(TickContext &)` to [tick.h](include/demo/world/tick.h), put what it hands to a later system into `TickContext`, and list it at its place in `Simulation`'s `TickPipeline`. A system that keeps state between ticks holds it as members, as `ShowcaseRunner` and `PassingAdapter` do, and `Simulation` reaches it with `tick_.system<index>()` under a named index. A system that moves a step out of `update` keeps its order exactly; the characterization shows any change.
- **A new debug layer.** Add a value to `Layer` in the order of the menu and raise `layer_count`; for a part, return its layer from `parent_layer`. Add a color to `layer_color`, a row to `layer_rows` in `src/debug/menu.cpp` (a `static_assert` requires one per layer), the layer to `starting_layers` if it starts on, and the drawing in `render`, which asks `Layers::shows`; if the simulation must record something for it, derive that in `DebugChoices::apply`. `debug_menu_tests.cpp` checks the rows.
- **A new showcase script.** Add a class with the scripts' members (`agent_count`, `update(dt, agents, legs)`, starting legs only through `ShowcaseLegs::send`) to [showcase_scripts.h](include/demo/world/showcase_scripts.h), an alternative to `Showcase::Script`, and a factory on `Showcase` that says how long its agents have held already. A missing `update` does not compile, since `std::visit` calls it on every alternative. Test it on its own in `showcase_tests.cpp`, as the three are.
- **A new agent activity.** Add a state type with the data of one visit to `Agent::Activity`, enter it with `activity_.change<State>(*this)`, and say what `wandering()` and `holding()` report for it; the inspector's ACTIVITY and `PassingAdapter` read those two. An activity is what an agent does, so it outlives sleep.
- **A new query.** Add it to the part that owns the data, and read it through that part's view; only a query that combines parts belongs on `Simulation`.
- **A test with exact geometry.** Build a `Simulation`, then `arrange` the movers, the player and the obstacles, rather than relying on seeded terrain; `terrain_tests.cpp` has examples. `place_agents` puts new awake agents on arranged bodies and `command_agent` sends one to a goal, as `passing_tests.cpp` does.
- **A deliberate behavior change.** The characterization lines will change. Print the new lines with `KINETRA_PRINT_GOLDEN=1`; Linux and Windows give the same lines, and CI runs them on both ([Windows tests](../../docs/windows.md#tests)). Copy them into `crowd_characterization_tests.cpp` and `scene_characterization_tests.cpp`, and explain the change in the commit message.
- **A refactor.** Every characterization line stays as it is. The counts in a line of `scene_characterization_tests.cpp` say which part moved first: a changed fingerprint behind unchanged counts is a change in arithmetic or order.
- **Pitfalls.** Changing the order of floating-point operations in `update` or `stream` changes the characterization lines even when the change looks equivalent, and so does a change in the order of the world's calls (`add_mover`, `insert_terrain`, `evict`, `remove_terrain`): it changes the world's order, which physics visits. A reference from `bodies().world()` or `moving_body()` is only valid until the next `stream`, and a world index until the next removal; hold a handle across frames.

## Tests

Every test program is a doctest suite: each `TEST_CASE` is one behavior, named after its expected outcome, and CTest registers it as `<suite>:<case>` ([writing a doctest suite](../../external/Kinetra/docs/testing.md#writing-a-doctest-suite)). All suites except the presentation one run without a window. The suites share one header, [demo/testing/scenes.h](tests/include/demo/testing/scenes.h) (target `kinetra_demo_testing`): the tick, the session's camera, the walls, movers and arena of a hand-built layout, the overlap between movers, the crowd invariants and the comparison with a recorded line. A class split changes these helpers instead of every case.

| Source | CTest suite (cases) | Coverage |
| --- | --- | --- |
| [crowd_characterization_tests.cpp](tests/crowd_characterization_tests.cpp) | `kinetra_demo_crowd_characterization` (4) | Pins crowd behavior in both wander modes, so a refactor can prove that it preserves behavior. A dense idle crowd (240 agents, seed 123, 480 frames) and a player walking through newly streamed chunks with commanded agents (40 agents, seed 456, 1200 frames) check every frame for finite motion, an intact swept-event budget, a one-to-one agent-to-body mapping and at most 0.01 units of overlap between moving bodies. Each scenario and wander mode is one case and must reproduce a recorded summary line with a trajectory fingerprint; a mismatch shows the expected and actual line. `KINETRA_PRINT_GOLDEN=1` prints the current lines for a deliberate update |
| [scene_characterization_tests.cpp](tests/scene_characterization_tests.cpp) | `kinetra_demo_characterization` (23) | The safety net of the class split ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-refactor-program#demo)): what the crowd characterization leaves out. Every case drives a seeded `Application` for 2400 frames of one tick, checks the crowd invariants after every frame and must reproduce a recorded line. The line ends in a fingerprint of the whole state after every frame: every body of the world with the terrain, every agent with its route, the player's route and goal, the selection, the passing plans and events, the showcase's stops and slots, the recorded forces and aids, and the camera. Before it stand counts of what the run exercised, and each case requires the counts it is about. Ten cases run the ten authored scenarios with the default settings. Six run legacy steering with every force and aid recorded: Terrain with a walking player and commanded agents, Maze, Doorway, Crossing, Chaos and Fleet. Five run PASSING on, and must form and end plans: Corridor, Doorway and Circle, Corridor under legacy steering, and Terrain, where pairs of agents are sent to each other's place while the player walks and streaming evicts movers and swaps terrain. Two follow the player's route: through streamed Terrain with teleports from the ghost camera, a cancelled walk, a selected and commanded agent and the camera lock, and through the Maze with a teleport |
| [crowd_stability_tests.cpp](tests/crowd_stability_tests.cpp) | `kinetra_demo_crowd` (5) | Three 60-second dense crowds check the swept-event budget, finite motion and the spinning tangent-contact freeze with 240 initial agents. The steering cases use seeds 123 and 456 and the route case uses seed 123. Two 100,000-tick cases follow 48 initial agents around a standing player, one per wander mode, with the clock configured for 1,000,000 UPS. At least 80% of the initial active count must remain at the 60-second and 100,000-tick checkpoints. All five cases have the `soak` label and a 900-second timeout |
| [terrain_tests.cpp](tests/terrain_tests.cpp) | `kinetra_demo_terrain` (34) | Deterministic terrain streaming and compaction, crowded polygon population near the initial camera, sleep/wake (the goal and replan time kept, the trip planned again on waking, commanded travel going on with its time left), holding (told to hold while dormant or during travel, and after every later command), the steering report of the last active tick, wandering by steering and by route, a failed leg choice and its retry once the way opens, the home range, commands and a command to no point, detours, clearance, recovery and arrival, the player's walk through a replan and a walk to no point, navigation and Ghost preview isolation |
| [application_tests.cpp](tests/application_tests.cpp), [debug_menu_tests.cpp](tests/debug_menu_tests.cpp) | `kinetra_demo` (50) | Pause/resume, UPS, tick limit and single tick, input commands and bindings, Shift with a click, camera/pointer ordering, avoidance-mode switching and reset behavior; tuning defaults, limits and effect; steering wanderers around terrain in both avoidance models; recorded steering forces that add up to the acceleration and change no motion; recorded motion aids that change no motion and name what steering answers, for the selected agent or every body; while paused, AIDS and FORCES showing the last tick bit for bit for the agent selected and the layers turned on later, under both avoidance models; the trail over a pause; `TickSnapshots` blending a body, showing a changed or unknown one, or one a removal moved to another index, exactly and restarting, and `AidTrails` following the bodies `AidedBodies` names, never going back in time and forgetting the rest, each on its own; LOCKED with Ghost and the end of a selection; the debug menu's rows, limits and commands, PASSING and the FORCES and AIDS parts among them; every layer row in its order and depth, a layer's parts keeping their selection while it is off, GRAVITY per scenario in and outside Debug Mode, what RESET PARAMETERS leaves alone, and `DebugChoices` deciding a frame's commands on its own |
| [world_classes_tests.cpp](tests/world_classes_tests.cpp) | `kinetra_demo` (15 cases) | The parts of the simulation on their own: the body store's handles for movers and terrain and its movers' order, eviction by swap-remove that keeps every other handle and the movers' order and refuses the player, terrain and repeats before it changes anything, and `arrange`; the player's walk ending on input, at its goal and for a point that is not finite; the selection's pick of an awake agent, its lookup with a tolerance and eviction's exact comparison; the streamer loading the retained terrain behind the movers, keeping the handle of a body it loads again and removing one it no longer loads, and rejecting an invalid area before it changes anything; a tick counting the agents its avoidance limits, the same under any choice, and the replay of its kept inputs recording another choice bit for bit as a tick under it, moving nothing and refilling nothing while the choice stays; the tick's systems putting a dormant agent's body to sleep in the world and waking it with its agent, the world holding it still bit for bit through physics and a woken one going on from its kept state, and steering the awake ones; the passing adapter leaving the targets alone while off, forming a plan for two agents commanded head-on with mover indices and replacing their targets, and ending the plan on a cancel and when turned off, with both agents replanning; the showcase runner clearing the passing events without a script, rejecting a script for another number of agents before it changes anything, sending the agents on at the start and ending their plan without an event, sending them again with the ticks except one released to a command, and sending nobody once stopped; the population spawning once per chunk behind the movers and again in a chunk it forgot, starting around the player's start with its chunks marked, rejecting an invalid placement before it changes anything, commands reaching only awake agents, and eviction dropping an agent with its selection while the others keep their bodies |
| [presentation_tests.cpp](tests/presentation_tests.cpp) | `kinetra_demo_graphics` (9) | Inspector interactions, routes, and the seek force at different zoom levels; a velocity arrow and RESULT as long as their share of MAX SPEED and ACCELERATION at two zooms, and half as long at twice the limit; the ring at the limit around the selected agent; the four aids of the selected agent, and none with a part or AIDS off; routes pass under the agents they cross and start over their own body, and forces and velocity arrows go over them; the status's PATHS through the menu row (label `graphics`) |
| [passing_tests.cpp](tests/passing_tests.cpp) | `kinetra_demo_passing` (6) | Passing with PASSING on. A new goal, PASSING off and `place_agents` end a plan; the menu's extreme tuning (MAX SPEED 16, ACCELERATION 1, every HORIZON) runs. Four pressure cases, each under reciprocal avoidance and legacy steering: a head-on pair in the open arena completes its plan, one agent against two in a column, the player stopping on a lane exit (the plan ends as obstructed) and two streams of three through the doorway. Each case checks that its situation occurs, then that every agent reaches its goal and no two moving bodies overlap by more than 0.01 units. They assert outcomes, not recorded lines, so they hold on every toolchain |
| [scenario_tests.cpp](tests/scenario_tests.cpp) | `kinetra_demo` (4 scenario cases) | The catalog's eleven labels and CLI names; Gravity, the player's route through the maze and fixed layout lifetime, and Doorway's groups crossing and coming home |
| [showcase_tests.cpp](tests/showcase_tests.cpp) | `kinetra_demo` (18 showcase cases) | `ShowcaseLegs` and each script on its own, without a simulation: the legs counting the time held, giving a held agent back and skipping a dormant one; a shuttle turning its owned agents together and an agent alone after the pause; a roam drawing from its seed, a copy drawing the same points; a follow moving its lures and sending its owned agents every quarter second; `Showcase` answering stops, lures and slots only for the script that has them. In an arena: holding on arrival and after the command limit; shuttles that turn together (in the same tick, after the last arrival and the pause) and alone; a shared turn without an agent a user sent away, which rejoins the next turn; CLICK SETS GOAL followed by turns in step once the agents hold; a turn alone unaffected by another agent's command; seeded roaming inside its area; following agents near their slots, and a commanded agent taken back once it holds; a showcase's command ending the passing plan of the old goal; Terrain refusing a showcase and a dormant agent waiting for its leg; rejected scripts; and every showcase scenario for 40 seconds: each agent completes its legs, a shuttle's legs end at their stops, Fleet's and Swarm's agents keep near their slots, and no two moving bodies overlap by more than 0.01 units |
| [CMakeLists.txt](CMakeLists.txt) | `kinetra_demo_arguments` (3) | A `--frames` that is text, has a plus sign or is above 100000 stops `kinetra_demo` with `Invalid frame limit` before a window opens |
| [CMakeLists.txt](CMakeLists.txt) | `kinetra_smoke:demo` (1) | `kinetra_demo --frames 120` starts, draws and exits with 0 (label `graphics`) |

Run the suites that need no window from the repository root:

```sh
cmake --preset release
cmake --build --preset release --target kinetra_demo_tests kinetra_demo_terrain_tests kinetra_demo_crowd_tests kinetra_demo_crowd_characterization_tests kinetra_demo_characterization_tests kinetra_demo_passing_tests
ctest --test-dir build-release -R '^kinetra_demo' -LE soak
```

Use `-LE soak` to skip the five crowd runs. With CMake 3.28, use this filter with `--test-dir`. In the Debug `dev` preset the soak cases take minutes. Select a single case through CTest (`-R 'kinetra_demo_terrain:a ghost camera'`) or the executable (`./build-release/kinetra_demo_terrain_tests --test-case='a ghost camera*'`).

The characterization lines hold on Ubuntu 24.04 LTS and on Windows in CI ([Windows tests](../../docs/windows.md#tests)). They hash exact trajectories, so the logic takes `sin`, `cos`, `exp`, `atan2` and `asin` from Kinetra's `math.h`, which round the same on every C library in practice (the rare exception is in `math.h`), never the `std::` functions on floats, and no length from `std::hypot` ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-golden-tests-on-windows#problem)). If a line differs on one platform only, look for such a call first.

For `kinetra_demo_graphics`, use the `graphics` preset ([tests and resources](../../README.md#tests-and-resources)): `cmake --workflow --preset graphics` builds everything and runs every suite with a software OpenGL context.

The contact response of whole bodies, which the Demo relies on, is tested in Kinetra (`kinetra_contact_response_tests`).

The graphics suite covers selected session interactions and rendering. Desktop feel and performance need manual checks.

## Open points

- The circular planning envelope can reject narrow gaps; moving crowds may prevent arrival. An agent whose home lies within its range of the edge of the active area can still walk out and fall asleep there, and in a dense crowd agents stray up to about ten units beyond their range for moments. A frame runs at most the ticks that fit in three quarters of its interval, so at a UPS the processor cannot reach the simulation runs slower than asked, and the statistics line shows by how much; at 480 UPS the simulation itself needed 0.64 s of every second at the default 48 agents, mostly for the engine's spatial-grid rebuilds, and about 0.08 s since the engine indexes fixed bodies once and queries its grid without hashing (Demo does not use `priority_steer`, so hotspot 4 leaves it there) ([performance](../../docs/performance.md#demo)). Rendering culls offscreen bodies and reuses Ghost chunks. Physics and steering still consume resident data. Desktop feel/performance requires manual Artix checks.
- Streaming still drops what the last tick recorded (`kinetra::DiagnosticRecord::forget`) when it changes the movers, as it did when that renumbered them; by handle the record of the bodies that stay would still be right. Keeping it would change the frames the FORCES and AIDS layers draw after a stream, and the characterization, so it is left for a change of its own.
- Passing plans are not drawn yet: no debug layer shows the agreed lanes, the waits or the braking points. In the doorway and in a column most plans end as obstructed, because the other agents of a stream soon stand or drive in the lanes; the agents then pass by avoidance alone.
- Decisions behind this design: [camera-driven terrain](https://github.com/SMB-M87/Kinetra/wiki/2026-11-15-decision-0002-camera-driven-terrain), [application boundary](https://github.com/SMB-M87/Kinetra/wiki/2026-11-15-decision-0004-sandbox-application-boundaries), [agent lifecycle](https://github.com/SMB-M87/Kinetra/wiki/2026-11-15-decision-0005-sandbox-agent-lifecycle).
