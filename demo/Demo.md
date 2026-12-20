# Demo

The Demo is Kinetra-Lab's reference application for the public Kinetra engine. Its scenarios show streamed terrain, physics and contacts, route planning and local avoidance. Start it through the bundled launcher or `kinetra_demo`. [Setup and commands](Project-overview#quick-start) are in the root README.

![Demo: the player walks among physics agents](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/demo-clip.gif)

## Table of contents

- [Purpose and scope](#purpose-and-scope)
- [Concepts](#concepts)
- [Scenarios](#scenarios)
- [Scene files](#scene-files)
- [Controls](#controls)
- [On screen](#on-screen)
- [Structure](#structure)
- [How it works](#how-it-works)
- [Invariants and contracts](#invariants-and-contracts)
- [Changing this module](#changing-this-module)
- [Tests](#tests)
- [Open points](#open-points)

[Parent guide](Labs) · [Project overview](Project-overview) · [Documentation index](Home)

## Purpose and scope

- **Demo owns** its policy: world generation, the population and where it spawns, agent decisions (wander, commands, sleep, holding), the showcase scripts, the player's controls, the tuning values and the debug menu's content.
- **Kinetra gives** the mechanisms: physics and contacts, `Navigation`, `steer` and reciprocal avoidance (`reciprocal_steer`), passing (`PassingCoordinator`), the spatial grid, chunk residency, the fixed clock, the camera, and the runtime with its overlays.

It is not a collision-free crowd simulation: steering and navigation use conservative envelopes, agents can still touch, and a dense crowd can keep an agent from arriving.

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
| Trip, walk | An agent's travel or wander leg, and the player's walk to a click: each a Kinetra [`RouteFollower`](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation#route-following) |
| Ghost camera | A debug camera free of the player; it streams only a drawing preview, never physics or population |
| Reciprocal / legacy | The two avoidance models: Kinetra's `reciprocal_steer` (velocity obstacles, shared responsibility), or `steer` with obstacle probes and separation |

## Scenarios

DEMO in the launcher opens its page of cards, three pages of four: the scenes from Gravity on, each built around one mechanism, then Terrain, each with its still and its line; resting on a card plays its scene in the card's overlay ([the page](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/launcher-demo-scenarios.png)). SCENARIOS in the settings panel returns to the page with the running scene's card. `--scenario <name>` (lowercase) starts one directly, with either executable; Terrain is the default. `kinetra_demo --scene <file>` starts a [scene file](#scene-files). `--data DIR|memory` sets where the run keeps its saved data ([saved data](Shared-saved-data)).

| Scenario | What to try |
| --- | --- |
| Terrain | Explore the seeded world and click to plan routes through it; the launcher's `--agents` sets the crowd |
| Gravity | Dynamic shapes fall onto ramps; use GRAVITY, RUNNING and SINGLE TICK to examine contacts |
| Maze | Six agents shuttle across a labyrinth of 11 by 7 cells of 4 units, three from each side, each route at most 56 units; click a far cell to send the player |
| Doorway | Two groups shuttle through one opening; compare AVOIDANCE RECIPROCAL and LEGACY |
| Corridor, Crossing | Two groups of six swap ends through a corridor 7 units wide and 28 long, or cross on two streets 9 units wide; try PASSING |
| Circle, Bottleneck | Sixteen agents cross a circle, or leave a room through one 2.4-unit exit, and come back |
| Chaos | Forty agents travel to seeded random points between five pillars, each on its own |
| Fleet, Swarm | Two arrow formations of six travel one oval in opposite directions and meet head-on twice a lap; thirty agents swarm around one lure on a figure eight with a pillar at its crossing |
| Rally | Forty agents cross between six pillars to a block of slots and back home, the crowd that [flow fields](Demo-tests#flow-fields) serve |

The maze is a depth-first labyrinth from a constant seed, which links every cell by one path, plus openings that add loops, so agents meet from both sides and a blocked corridor has a way around. A shuttle's stops are an agent's home and its mirror, with the rows of a group swapped, so the agent in front, which arrives first, holds at the far end, out of the way. Swarm's slots lie on a sunflower spiral, about 1.06 units apart.

From Maze on every scenario is a **showcase**, whose script repeats the motion without input ([showcases](#showcases)).

Every scene but Terrain is data: a [`SceneLayout`](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/include/demo/world/scene_layout.h) of walls, the player's start, the agents' homes and their script, which the simulation builds inside the frame of the field ([scenes as data](#scenes-as-data)).

## Scene files

A scene is also a file a person edits and runs without a build (#502): `kinetra_demo --scene <file>` or `kinetra --scene <file>` plays it, and the launcher will list a person's files again with the `+` card (#919). The person's guide, [Your own scenes](Demo-scenes), holds the example file ([tests/data/two-groups.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/tests/data/two-groups.json)) and what each problem means. A file with problems does not open a window: the program prints every problem, each with its place in the file as a JSON pointer, and exits with 2, also for a path outside ASCII (#925).

The envelope is every lab's ([scene files](Shared-saved-data#scene-files)); `data` holds one [`SceneLayout`](#scenes-as-data), in world units inside the field from [-22, -14] to [22, 14], within its frame walls:

| Field | Holds | Limits |
| --- | --- | --- |
| `agents` | Each agent's home `[x, y]`; agent i is agent i of the script | At most 200, inside the field |
| `player` | The player's start | Inside the field; default `[-20, -12]` |
| `radius` | Every agent's radius | 0.2 to 2; default 0.55 |
| `props` | GRAVITY's ramps and falling shapes, which fall without Debug Mode | Default `false` |
| `walls` | `{"box": [x, y], "half": [w, h]}` or `{"circle": [x, y], "radius": r}` | At most 200; centers inside the field; `half` 0.01 to 44 by 28, `radius` 0.01 to 28 |
| `script` | None leaves the agents to the player, or one of: | |
| `shuttle` | `stops`: per agent, the points it cycles through; `turn`: `together` or `alone`; `pause` at each stop in seconds | One list per agent, two or more points each, inside the field; pause 0 to 60 |
| `roam` | `area`: `[[x0, y0], [x1, y1]]`, where agents travel to seeded random points; `pause` | Lower left corner first, inside the field; pause 0 to 60 |
| `follow` | `lures`: `{"loop": [[x, y], …], "speed": v, "start": d}`, closed loops lures travel; `slots`: per agent `{"lure": i, "offset": [x, y]}`; `rotate`: whether slots turn with their lure | One slot per agent; loops of some length; speed above 0, at most 30; `start` 0 to 10000 |

An unknown or misspelt field is a problem rather than silently its default, and so is a second script. The limits keep a friend's file from stalling the program; a layout read without problems builds a world without throwing. Every number is written as the shortest decimal that reads back to the same float (0.55, not the double it widens to). In code, `demo::read_scene(text)` ([scene_file.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/include/demo/presentation/scene_file.h)) gives the name, summary, layout and problems, and `demo::scene_json(layout, name, summary)` writes a layout, a built-in's too (`builtin_layout()`), as a file that reads back to the same world bit for bit. `Simulation(layout, seed, name)` and `create_session(seed, layout, name, guide)` build and run one; its `scenario()` is none and its `name()` shows in the title and the HUD.

## Controls

| Input | Behavior |
| --- | --- |
| WASD / arrows, Q/E | Move and rotate the player (cancels a walk); in Ghost, move only the camera |
| Click | Select an agent, command the selected agent, otherwise walk the player; in Ghost, teleport the player |
| Shift+click | Walk the player, never select |
| SETTINGS / Ctrl | Open the settings panel and pause |
| Space, T, V, in debug mode | Pause and play, run one tick, and slow motion (1, 1/2, 1/4, 1/8 of the UPS): the [time controls](Launcher-overlays#time-controls) every lab shares, held in `Application::time()` |
| DEBUG / Shift+Ctrl | Open the debug menu, which switches Debug Mode on |
| Wheel, pinch, ZOOM row | Zoom in Debug Mode: 5–100 px/unit, 17–100 outside it |
| Touch: left stick | Move the player |
| Touch: `<` and `>` | Turn the player left and right while held |
| Touch: tap | As a click: select, command or walk |

Demo's bindings (`demo::bindings()`) add Q and E, or Shift with Left and Right, to turn, and Shift for the click that walks the player; its on-screen controls (`demo::touch_controls()`) are the stick and the two buttons above, and show and hide as in every lab ([touch controls](Labs#touch-controls)).

The inspector shows the selected agent's state, motion settings, goal, route and steering; LOCKED keeps the camera on it (Ghost wins). `kinetra_demo --scenario doorway --seed N --ticks N --inspect X,Y`, with the coordinates of the inspector's CLI SELECTOR row, writes one JSON record per tick without a window, at the default settings. `kinetra_demo --seed N [--scenario S] --control-port N` runs it without a window under the [agent channel](Shared-diagnostics#agent-channel); `inspect X,Y` there names the same agent. Both work in a build without the runtime too.

SETTINGS and DEBUG open the [settings panel](Launcher-overlays#settings-policy) and the [debug menu](Launcher-overlays#debug-menu) every lab shares; Demo's rows and tuning are listed with their cards ([cards](Demo-docs-cards#the-debug-menu)).

## On screen

Everything Demo draws has an explain card, as in every lab ([explain cards](Labs#explain-cards)): the `?` button at the right of the toolbar turns explain mode on. Demo's card blocks are on its [cards page](Demo-docs-cards), compiled into [cards.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/src/cards.h). A test runs every scene a few frames and requires that nothing on screen lacks a card (`kinetra_demo_explain_tests`).

- **Explain mode.** While `?` is lit, Kinetra's kit draws a thin border around the window and a small `?` beside the pointer; nothing starts by itself at a first start, and no strip of hints shows (#938).
- **Sparks and shake** ([#1163](https://github.com/SMB-M87/Kinetra-Lab/pull/1163)). A click that sends the player or the controlled agents walking throws a small burst of sparks (12) at the goal; a teleport throws a larger one (32) at the arrival and shakes the view; a click refused (no route, a teleport blocked) only shakes it, less than a teleport. Only the world shakes, the HUD stays still. In calm mode there are neither; how to change or remove them is under [changing this module](#changing-this-module).
- **Memory.** Each scene starts a new session, so the run's CALM MODE, SOUND and store live in a `GuideMemory` ([shared Lab code](Labs#explain-cards)) that the launcher keeps for the run and hands to every Demo session.


## Structure

Ownership runs one way, from the session down, in three layers: the session and what drawing keeps, the simulation's parts, and the agents and the tick.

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
        clock, time, gravity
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
    Application *-- AidTrails : trails of AIDS
```

*Takeaway:* the session owns the window's side; what drawing keeps sits in `Application` beside the simulation and is never read by it.

```mermaid
classDiagram
    Simulation *-- BodyStore
    Simulation *-- TerrainStreamer
    Simulation *-- Population
    Simulation *-- PlayerWalker : the player's walk
    Simulation *-- Selection : by home
    Simulation *-- SteeringRecord : forces and aids
    Simulation *-- FlowFields
    Simulation *-- TickPipeline : systems of a tick
    BodyStore *-- World : bodies by handle
    TerrainStreamer *-- Navigation
```

*Takeaway:* every part is a member of `Simulation`, which hands it out only as a const view; `BodyStore` alone changes the world.

```mermaid
classDiagram
    TickPipeline *-- ShowcaseRunner : first, holds the script
    TickPipeline *-- PassingAdapter : holds the plans
    ShowcaseRunner *-- Showcase
    Population *-- "0..1200" Agent
    Agent *-- StateMachine : activity
    Agent *-- RouteFollower : trip
    Agent ..> BodyStore : body handle
```

*Takeaway:* of the tick's systems only the script and the passing plans keep state, and an agent names its body by its stable handle.

`Simulation` orders its parts and hands them out only as const views (`bodies()`, `streamer()`, `population()`, `walker()`, `selection()`, `record()`, `passing()`, `showcase()`); every change is one of its commands. Of the tick's systems only `ShowcaseRunner` (the script) and `PassingAdapter` (the plans) keep state. `DebugChoices` is the one store of what the menu chose, and `debug_menu()` builds stateless rows over it. Only `DemoSession` and the renderer need a window ([class split](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-refactor-program#demo)).

`kinetra_demo_logic` holds everything that decides and builds without the runtime; `kinetra_demo_presentation` adds `presentation/`; `kinetra_demo` is `main.cpp`. Headers sit under `include/demo/` by topic, mirrored in `src/`:

| Folder | Holds |
| --- | --- |
| `world/` | The simulation's parts, agents, showcases, terrain, tuning, the tick |
| `debug/` | Layers, choices, menu, trails |
| `frame/` | Snapshots |
| `input/` | Commands and the window-free key mapping |
| `presentation/` | Drawing, the inspector, the theme, the sparks and shake (`effects.h`), the session and the scene file (`kinetra_demo_presentation`) |
| The top | `application.h`, `simulation.h`, `scenario.h` and `zoom.h` |
| `tests/` | The suites and their helpers ([test guide](Demo-tests)) |
| `experiments/` | The experiments of `kinetra_bench` ([experiments](Demo-tests#experiments)) |
| `docs/` | The [cards page](Demo-docs-cards) |

## How it works

### A frame

The `?` button keeps its presses from the rest (`Guide::world_input`), and hides with the toolbar while the settings panel is open. The UI kit's frame uses the camera `render` draws with (`drawn_camera_shift`), so explain mode sees the drawn screen. The settings panel and debug menu take the input first (an open panel pauses through `kinetra::ModalPause`); `DebugChoices::apply` completes the frame's commands with what the menu decided. The time keys (in debug mode) act on the application's `kinetra::TimeControl` (`Application::time()`), as the RUNNING and SINGLE TICK rows do. `Application::advance` then applies toggles and zoom, streams, resolves a click against this frame's camera, streams again, and runs the ticks the clock owes at the UPS rate times the slow-motion speed. Everything that changes the simulation happens before its ticks, in a fixed order. The clock consumes time even while paused, so resuming never replays it.

**The effects.** `Application` counts the pointer results it reports (`actions()`, with `action_at()` the point and `last_action()` the result), where `apply_pointer` sets them; nothing of this enters `Simulation`. After `advance`, the session's `demo::Effects` (`effects.h`) steps Kinetra's `ParticleField` and `Shake` and, for a count it has not seen, emits sparks or adds trauma by the result, scaled by the frame theme's `Motion` (`theme_for(accessibility, demo::theme())`), so calm motion emits nothing and adds no trauma. `render` gets both through `FrameOverlays::particles` and `shake`: it sets a `kinetra::ScopedShake` after `runtime.begin()`, draws the sparks after the bodies and debug layers, and drops the shake before the statistics and the UI kit.

Drawing blends each body's pose before and after the last tick (`TickSnapshots`, `Application::presented_pose`); a teleported or moved body shows its exact state, and after a pause or a change of UPS the blend starts from the current poses. Last come the UI kit's parts, in its order: `explain_screen` registers every body in view and every overlay with its card, then the `?` button and explain mode. They act on the frame's presses at the end of `advance`, and `render` draws them again over everything without the presses. The renderer draws movers in mover order and terrain in loaded order, never in the world's order, which removals shuffle ([drawing between ticks](Shared-architecture#drawing-between-ticks)).

### Streaming

`Simulation::stream(camera)` runs every frame. Its areas follow the player and the viewport, never the zoom or Ghost, so zooming never wakes distant simulation:

```mermaid
flowchart LR
    Far{"Player more than 16 chunks<br/>from the origin?"} -->|yes| Rebase[Rebase the origin]
    Far -->|no| Evict
    Rebase --> Evict[1. Evict movers<br/>outside the resident area]
    Evict --> Chunks[2. Forget and update chunks]
    Chunks --> Populate[3. Populate new active chunks]
    Populate --> Load[4. Load terrain, rebuild<br/>navigation, replan if changed]
    Load --> Wake[5. Wake and sleep agents]
```

*Takeaway:* the areas follow the player, never the zoom, so a step only changes the world near the player.

1. **Evict** movers outside the resident area (never the player), after every passing plan ends; `BodyStore::evict` removes them one by one by swap-remove, so the others keep their handles and their order.
2. **Forget** chunks that left, so a revisit populates them afresh; **update** the resident chunks through Kinetra's `ChunkCache`.
3. **Populate** each chunk that reaches the active area for the first time with up to 12 agents in 160 attempts, seeded by terrain seed and chunk coordinate, so exploration order does not matter, until the population holds 1,200. A spawn point keeps 1.5 units from every body and off the terrain; new agents start dormant.
4. **Load terrain** if anything changed: a body loaded before keeps its handle, one no longer loaded is removed, a new one appended. Rebuild the navigation over the active area plus a 24-unit margin, and replan every route.
5. **Wake** agents whose body overlaps the active area, and put the rest to sleep.

**A floating origin** (#244's step 9, [#381](https://github.com/SMB-M87/Kinetra-Lab/issues/381)). Before step 1, when the player is more than `Simulation::rebase_chunks` (16) chunks from `Simulation::origin()` on an axis, `stream()` moves the origin to the player's chunk (`Simulation::rebase()`): the movers move by the difference of the two corners, every loaded terrain body becomes its chunk's body in the new frame (`TerrainStreamer::rebase()`), the agents' homes, goals and trips, the player's walk, the selection, the passing plans (`kinetra::PassingCoordinator::translate()`, `kinetra::RouteFollower::translate()`) and the view move with them, and the terrain loads again in step 4. A point near the new origin moves exactly; one nearer the old origin rounds once. The chunks, the preview and the spot kept free at the start stay in world coordinates, which seed the terrain; the streamer and the population convert at that boundary (`TerrainStreamer::local()`), and `Application` moves its camera by the same difference and starts the drawn poses and trails afresh. So far out the simulation still computes in coordinates below a few hundred units.

The world changes only by removal and insertion, so a body keeps its handle for life; only the world's order, which physics visits, moves. Terrain chunks are seeded circles and rotated boxes, at most 9 per chunk and none overlapping another of its chunk, the same on every visit; generation keeps the start free (x within ±32, y within ±19) but does not guarantee a connected world. Terrain's first agents are drawn from the seed in a 72 by 48 unit region around the player's start at (0, -18), clear of the terrain and of the spot kept for the player and the props, which count the twelve chunks around the start as populated; an agent that finds no free point in 1,000 attempts stops the start with an error. Kinetra's `ChunkCache` decides which chunks are resident; `Terrain::maximum_chunks` bounds how many one update may load, so a far zoom cannot exhaust memory.

### A tick

`Simulation::update` validates the tuning and runs a `kinetra::Pipeline` over a `TickContext` ([tick.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/include/demo/world/tick.h)), whose type list is the order:

```mermaid
flowchart LR
    Runner[ShowcaseRunner] --> Prepare[PrepareTick] --> Navigate[NavigateAgents]
    Navigate --> Passing["PassingAdapter<br/>(PASSING on)"] --> SteerA[SteerAgents]
    SteerA --> SteerP[SteerPlayer] --> Step[StepWorld]
```

*Takeaway:* everything that steers reads one snapshot taken before it, so the order of the agents cannot change a result.

1. `ShowcaseRunner` clears last tick's passing events and advances the script: legs begin, and their plans end, before agents navigate.
2. `PrepareTick` copies the movers into one snapshot: sleeping agents fixed and still, awake ones cooperative. Every mover's steering reads it, so steering order cannot matter.
3. `NavigateAgents` advances each awake agent's navigation to a target and sets its body's sleep flag in the world from its activity.
4. `PassingAdapter` (with PASSING on) replaces the targets of agents in a passing plan.
5. `SteerAgents` turns each target into an acceleration with `local_acceleration`, under the avoidance model, and records forces and aids when asked.
6. `SteerPlayer`: keys drive the player and cancel a walk; a walk follows its route and steers around movers with `steer`.
7. `StepWorld`: `World::step` integrates and resolves contacts; a sleeping body stays bit for bit as it fell asleep.

The SYSTEMS rows of the debug menu switch a system off ([switching systems off](Launcher-overlays#switching-systems-off)); a system has a row only when no later system reads its output without a guard (`tick_systems` in [simulation.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/include/demo/simulation.h)):

| System | Off |
| --- | --- |
| SHOWCASE RUNNER | The script pauses and the agents keep their goals |
| PrepareTick, NavigateAgents | No row: passing and both steering systems index the snapshot and the targets by mover, and the dormant agents' bodies must sleep before the step |
| PassingAdapter | No row: PASSING in AGENTS is its switch |
| STEER AGENTS, STEER PLAYER | Their bodies coast: `PrepareTick` clears last tick's acceleration and turn, so the step integrates none of a skipped steering |
| STEP WORLD | Nothing moves |

A steered body turns toward its travel above a small speed, within about 0.2 seconds and at most 5 radians per second. Movers use their mover index as avoidance id and terrain ids start beyond any world's size, so the two never collide. The snapshot's neighbor index and the world's broad phase have cells of 4 units.

Agents treat the player and props as non-cooperative and take the whole avoidance. An agent on a route avoids only movers, since the route keeps its own terrain clearance; when avoidance has pushed it so far off the route that terrain blocks a circle of its bounding radius plus the clearance swept straight to its next waypoint, `NavigateAgents` plans its route again from where it stands, at most every `Agent::off_route_replan_seconds` (a quarter second) after the trip's last plan. A steering wanderer also avoids terrain, which reciprocal avoidance meets as turned boxes (Kinetra's `MixedPairs::shapes`), so the space beside a wall stays free. `AVOID LIMIT` counts agents whose avoidance could not meet every constraint.

**Geometry switches** (#245, [design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-geometry-guarantee#plan-in-pull-requests)). `MotionTuning::geometry` ([tuning.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/include/demo/world/tuning.h)) holds one switch per step of #245's plan, each off by default, so that a run without them is the run before them bit for bit; only a bench variant's `geometry` object sets them ([the guarantee](Demo-tests#the-guarantee)). `PrepareTick` applies them: `exact_predicates` gives reciprocal avoidance exact signs (`kinetra::Predicates::exact`), `rotational_sweep` lets the world sweep turning boxes and polygons (`kinetra::RotationalSweep::on`), and `guaranteed_avoidance` turns on Kinetra's guaranteed avoidance (`kinetra::AvoidanceGuarantee::hard`) under reciprocal avoidance. With it, awake agents cooperate as circles of their bounding radius, which turning leaves as they are; the player, the props and sleeping agents are noncooperative, the sleeping ones at rest; every agent avoids terrain too, since a contact with a wall would change its velocity in the world's step, outside the guarantee, an agent on a route through the hard constraints alone (`kinetra::AvoidanceAgent::hard_only`), since its route keeps it clear and ORCA planes would trade its progress for a wall it passes; the guarantee computes with the world's own step (`kinetra::StepDisplacement::world_step`); and the neighbor and terrain ranges cover every mover and wall that the agent's `kinetra::guarantee_bounds()` can meet (`TickSnapshot::guarantee_reach`).

**Arrival after the move.** Every awake agent arrives at the end of `StepWorld`, at the state the step left (`Agent::arrive()`), before the `ShowcaseRunner` of the next tick can give its next command (D3's phases).

### Agent lifecycle

The three activities are the states of `Agent::Activity`, a `kinetra::StateMachine<Wandering, Travelling, Holding>`; each state holds the data of one visit.

```mermaid
stateDiagram-v2
    [*] --> Wandering
    Wandering --> Travelling: retarget(), a click, CLICK SETS GOAL or a showcase leg
    Holding --> Travelling: retarget()
    Travelling --> Wandering: within 0.6 units of the goal, or 20 active seconds passed
    Travelling --> Holding: the travel ends for an agent that holds on arrival
    Wandering --> Holding: a showcase starts, hold_on_arrival()
```

*Takeaway:* travel always ends, by arrival or after 20 active seconds, and only a new goal leaves Holding.

Sleep is no state: it drops a trip's route and keeps activity, goal and timers, and the agent replans on waking.

| Decision | Demo policy |
| --- | --- |
| Wander by steering (default) | No route (Reynolds' wander): aim at a point on a circle WANDER REACH ahead, of half that radius, whose angle drifts by seeded jitter, blending toward home beyond 60 % of the range; a stalled wanderer turns on the spot, half a turn in about 1.5 s, to leave a pocket, and the pull toward home fades while it is stalled and returns as it travels |
| Wander by route | Seeded headings with bounded turns, short reachable goals 4–8 units away, legs of 0.8–1.6 s |
| Commanded travel | Always a planned route, since the goal can lie behind obstacles; an occupied click goes to the nearest free node |
| Replan | Every two seconds and after terrain changes; a replan without a route drops the route and keeps the goal |

Navigation is Kinetra's [planner](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation) with one-unit spacing and a conservative 0.85-unit envelope; outward recovery lets a body pushed into the margin leave it. The player's walk is a trip too (`PlayerWalker`): its goal is the end of the first route, it replans every two seconds and after streaming, arrives within 0.4 units, and any key that moves or turns the player ends it. A click selects the first awake agent within one unit; the selection keeps the agent by its home, which also names it on the command line.

### Showcases

From Maze on every scenario is a **showcase**: a [`Showcase`](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/include/demo/world/showcase.h) script sends its agents on, so the motion repeats without input, and its agents hold where their travel ends instead of wandering. A script is one of three classes in a `std::variant` ([showcase_scripts.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/include/demo/world/showcase_scripts.h)): `ShuttleScript` (each agent cycles its stops, turning together or alone), `RoamScript` (seeded random points of an area) and `FollowScript` (slots beside lures that travel closed loops). A user's command takes an agent from the script until it holds at that goal; a group that turns together does not wait for it, and it joins the next turn at the group's stop. Every agent starts as if it had held for the whole pause, so the first update sends the shuttle's agents to their second stop and the roamers to their first point at once, and the goals show before the first tick. A follow script sends each agent every quarter second to its slot half a second ahead of its lure, the slot turning with the lure where the formation rotates. A dormant agent ignores a leg and starts it once awake; the authored scenarios keep every agent awake. The script names each new goal, so the `ShowcaseRunner` ends that agent's passing plan, as a user's command does.

### Scenes as data

A scene other than Terrain is a value, `demo::SceneLayout` ([scene_layout.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/include/demo/world/scene_layout.h), #502): its walls (`Wall::box` or `Wall::circle`), the player's start, the agents' homes and radius, whether GRAVITY's props fall, and an optional `ScriptPlan`, a `std::variant` of `ShuttlePlan` (stops, turn, pause), `RoamPlan` (area, pause) and `FollowPlan` (lures, slots, rotate): the arguments of `Showcase::shuttle`, `roam` and `follow`, as data. `builtin_layout(scenario)` gives a built-in scene's layout, the same for every seed: the maze, the sampled loops and the follow scenes' homes at their first slots are computed there, so the layout holds explicit points. The simulation builds the frame and the layout inside it, and `build_showcase(plan, agents, seed)` the script; a roam's points come from the run's seed, not from the layout. A scene file (#502) is another value of the same type.

### Passing and rules in seconds

**Passing.** With PASSING on (off by default), Kinetra's [`PassingCoordinator`](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation#predictive-passing) gets the snapshot's movers by mover index. Only agents on commanded travel are free: a wanderer's leg is too short and random to agree on lanes. Lanes are checked against the terrain with a box sweep; an agent whose plan ends replans. Every change of mover indices (eviction, `arrange`, `place_agents`, PASSING off) first ends every plan. With PASSING off a tick computes exactly what it did before.

**Rules in seconds** (#244, S5). The rules that once counted in ticks keep their values at 120 ticks per second, the reference tick of 1/120 s (`reference_tick_seconds`), at every tick rate: the passing lane guard samples another mover's path every 4 reference ticks, rounded to whole ticks of the run; a passing plan's progress is a share of one reference tick's travel at the top speed; reciprocal avoidance asks an overlapping pair to come apart within one reference tick (`AvoidanceSettings::overlap_horizon`); a steering wanderer's angle drifts by one draw per reference tick of time; and a follow script (Fleet, Swarm) commands its agents every quarter second, keeping the remainder. Every rounding guard of Kinetra's steering, avoidance and contacts is relative to the magnitudes it compares (`kinetra::ToleranceMode::relative`, D7), so none is scaled with `length_scale`. Demo itself runs at 120 ticks per second; another rate is a bench variant's `ticksPerSecond` ([convergence](Demo-tests#convergence)).

## Invariants and contracts

- **Its look is its theme.** Demo's look is Calm itself (`demo::theme()` in [theme.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/include/demo/presentation/theme.h)), the neutral one among the labs, handed over as in every lab ([its look is its theme](Labs#its-look-is-its-theme)).
- **Determinism.** A seed fixes terrain, the population and every agent's random sequence, drawn from a seeded `std::mt19937`; the same seed, viewport and commands repeat exactly, on Linux and Windows, by the Lab's [determinism rules](Labs#determinism). The viewport counts because the streamed areas scale with it ([streaming](#streaming)), so a wider window wakes and populates more of Terrain. Without `--seed`, `kinetra_demo` draws one from `std::random_device`; a windowed run prints it (`World seed: N`) and the run log records it, so any run can be repeated. `--inspect` needs `--seed`.
- **Effects are presentation.** The sparks and the shake are seeded by the Demo's own seed (`Application::seed()`), so the same seed and actions give the same sparks and offset; the action counter and its point are not in `Simulation::store()` or `fingerprint()`, so snapshots, recordings and the characterization lines do not see them. A preview takes no pointer commands and shows none.
- **Handles name bodies.** Every world body is a mover of `BodyStore::movers()` or a terrain body of `TerrainStreamer::handles()`; only `BodyStore` changes the world, and a removal changes no other handle.
- **Two orders.** Mover order (the order added, which eviction keeps) drives the snapshot, avoidance ids, passing and the steering record. The world's order is what physics visits and follows only from the order of calls, so a run repeats exactly, but the same bodies in another world order can step differently ([indices and handles](https://github.com/SMB-M87/Kinetra/wiki/Engine-math-physics#bodies-in-a-world-indices-and-handles)).
- **Sleep is the world's.** The sleep flag lives on `kinetra::World` and moves with the body; `NavigateAgents` sets it before every step, and Demo keeps no copy.
- **Trips.** The player's walk and an agent's trip are each a `RouteFollower`, and nothing else changes their goal, route or replan time.
- **Ghost isolation.** A ghost camera changes what is drawn, never what is simulated.
- **One store each.** What the menu chose is `DebugChoices`; gravity is `Application::gravity()`; drawing state (`TickSnapshots`, `AidTrails`) is presentation only and never read by the simulation.
- **Tick order.** The pipeline's type list is the order, and every system is on unless a SYSTEMS row switched it off; a system reads and writes only its context and its own state. Every recorded result is a run of all of them.
- **Views read, commands change.** Parts are handed out as const views; every change is a `Simulation` command, which orders the parts.
- **Origin.** Every position the simulation holds, takes and gives is relative to `Simulation::origin()`, a chunk's corner in the world; only the terrain's chunks and preview are in world coordinates. It moves in `arrange()` and in Terrain's `stream()`, and every kept point moves with it.
- **Tuning.** `Simulation::update` throws `std::invalid_argument` before anything moves for tuning that `validate` rejects. Units are world units, seconds and radians; pointer and zoom in logical pixels.
- **A snapshot is the whole state.** `demo::store_snapshot()` writes Kinetra's snapshot header and `Simulation::store()`: the length scale and seed `Simulation::restored()` builds from, then what each part changes while it runs (`store_state()` in `src/snapshot.cpp`, and the engine's mechanisms their own); `demo::restored_snapshot()` refuses a result whose `fingerprint()` is not the header's ([snapshots](Shared-diagnostics#snapshots)). A part that gains a member that changes while running stores it, or `snapshot_tests.cpp`, which compares the whole state of the restored run with the original's as both go on, fails.

## Changing this module

**A tunable value:**

1. Add it to `MotionTuning` or `WanderTuning` with today's literal as default, and check it in `validate`.
2. Give it a `tuning_step` and a row in [src/debug/menu.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/src/debug/menu.cpp).
3. Give it a card: a card block in [its cards page](Demo-docs-cards#the-debug-menu), and the row's label and card id in that section's table of `menu.cpp` (`motion_cards`, `agent_cards`).
4. Run `make_cards.py` again ([the command](Labs#explain-cards)). The characterization lines stay unchanged.

**A debug layer:**

1. Add a `Layer` value (and `parent_layer` for a part), a color and a row in `layer_rows`.
2. Draw it, and derive in `DebugChoices::apply` what the simulation must record for it.
3. Give it a card: a block in [its cards page](Demo-docs-cards#layers), an entry in `layer_cards`, and `make_cards.py` run again. `debug_menu_tests.cpp` checks the rows.

**A behavior change:**

1. Print the new characterization lines with `KINETRA_PRINT_GOLDEN=1`, and copy them into `crowd_characterization_tests.cpp` and `scene_characterization_tests.cpp`.
2. Record [standard.recording.csv](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/experiments/standard.recording.csv) anew from `recording.csv` of the standard experiment ([experiments](Demo-tests#experiments)).
3. Explain why in the pull request. A refactor leaves every line as it is; a changed fingerprint behind unchanged counts means changed arithmetic or order.

**Smaller changes:**

- **The sparks and shake.** Every count and strength is a named constant in [effects.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/src/presentation/effects.cpp) (a teleport's shake 0.35, a refusal's 0.25, at most 24 pixels, fading in 0.5 s; Kinetra's shake scales its offset by the trauma squared). The effect comes out whole by removing the `Effects` member of `DemoSession`, its one `advance` call and the two `FrameOverlays` pointers; `effects_tests.cpp` pins what it shows.

- **A step in a tick.** A system with `run(TickContext &)` at its place in the `TickPipeline`, and its entry in `tick_systems` (a row, or `false` when a later system needs its output unguarded); hand-offs in the context, state as members. The characterization shows any change of order.
- **A showcase script.** A class with `agent_count` and `update(dt, agents, legs)`, starting legs only through `ShowcaseLegs::send`, as an alternative of `Showcase::Script`; test it alone in `showcase_tests.cpp`.
- **An agent activity.** A state type in `Agent::Activity`, entered with `activity_.change<State>(*this)`, saying what `wandering()` and `holding()` report.
- **A test with exact geometry.** `arrange` the movers and obstacles instead of relying on seeded terrain; `place_agents` and `command_agent` set up agents (`terrain_tests.cpp`, `passing_tests.cpp`).

**Pitfalls.** Reordering floating-point operations or the world's calls (`add_mover`, `insert_terrain`, `evict`, `remove_terrain`) changes the lines even when it looks equivalent. A reference into the world is valid until the next `stream`, an index until the next removal: hold a handle.

## Tests

All suites but the graphics one run without a window. The [test guide](Demo-tests) lists each suite and what it guards, how to [run them](Demo-tests#running), Demo's metamorphic relations, and its experiments with their latest results; the dated measurements are in the [measurement history](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-demo-measurements).

## Open points

- #245's guarantee still fails Demo's acceptance with Kinetra `d0a82da` ([the guarantee](Demo-tests#the-guarantee)): Swarm's authored start overlaps (its slots apart by two radii and the clearance, a scenario change for the re-recording of #245's step 10), and legs per minute fall 6.7 %, most in Doorway (−14 %), Bottleneck (−17 %) and Swarm (−15 %).
- Demo's convergence check is *equivalent* at 240 and *inconclusive* at 60 and 120 ([convergence](Demo-tests#convergence)): at 60 by Fleet's formation race and the contact episodes the observer misses at a coarse tick; 120 is *equivalent* on 100 seeds.
- Metamorphic finding ([relations](Demo-tests#metamorphic-relations)): the doorway under legacy steering parts under every turn and a reorder. Long runs of the relations need the showcases transformed in the adapter.
- A Terrain run that rebases mid-run rounds differently from the move on than one that would not, so the two part as under any change of rounding; only far out, where both evicted everything, are they exact ([relations](Demo-tests#metamorphic-relations)).
- The circular planning envelope can reject narrow gaps, and moving crowds may prevent arrival; an agent near the edge of the active area can walk out and fall asleep there.
- At a UPS the processor cannot reach, the simulation runs slower than asked and the statistics line shows by how much ([performance](Shared-performance#demo)).
- Streaming still drops the last tick's steering record when it changes the movers, although by handle it would stay right; keeping it changes the characterization, so it is left for a change of its own.
- No layer draws passing plans; in the doorway and in a column most plans end obstructed, and agents pass by avoidance alone.
- The experiments measure the showcases with seeded start offsets of up to 0.1 units, a family of runs near the authored scene ([experiments](Demo-tests#experiments)); seed 0 is the authored scene.
- Decisions behind this design: [camera-driven terrain](https://github.com/SMB-M87/Kinetra/wiki/2026-11-15-decision-0002-camera-driven-terrain), [application boundary](https://github.com/SMB-M87/Kinetra/wiki/2026-11-15-decision-0004-sandbox-application-boundaries), [agent lifecycle](https://github.com/SMB-M87/Kinetra/wiki/2026-11-15-decision-0005-sandbox-agent-lifecycle).
