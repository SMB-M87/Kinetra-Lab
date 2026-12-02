# Dotio

Dotio is the survival game of Kinetra-Lab: the player walks a seeded, endless maze while enemies wander, attack, pursue, recover and turn kamikaze, decided by a small state machine with fuzzy rules. It was ported from an independent game ([provenance](#provenance)) onto Kinetra's simulation and runtime. The bundled launcher starts it, and so does its own executable `kinetra_dotio`.

## Table of contents

- [Purpose and scope](#purpose-and-scope)
- [Concepts](#concepts)
- [Launch and controls](#launch-and-controls)
- [Structure](#structure)
- [How it works](#how-it-works)
  - [A frame and its ticks](#a-frame-and-its-ticks)
  - [Simulation and residency](#simulation-and-residency)
  - [Population and progression](#population-and-progression)
  - [AI states](#ai-states)
  - [How the AI states use navigation](#how-the-ai-states-use-navigation)
  - [Steering wander](#steering-wander)
  - [Combat](#combat)
  - [Randomness and seeds](#randomness-and-seeds)
  - [Difficulty](#difficulty)
- [Invariants and contracts](#invariants-and-contracts)
- [Changing this module](#changing-this-module)
- [Tests](#tests)
- [Open points](#open-points)
- [Provenance](#provenance)

[Parent guide](../README.md) · [Project overview](../../README.md) · [Documentation index](../../docs/README.md)

## Purpose and scope

Dotio owns its game rules: the maze, the population, the AI states, combat, difficulty and its debug menu. Reusable mechanisms come from Kinetra: route planning (`kinetra::WeightedGrid`) on a raster kept in step with it (`kinetra::OccupancyRaster`), the cell of a position and back (`kinetra::grid_cell`, `kinetra::grid_cell_center`), the lead angle of an aimed arrow (`kinetra::lead_angle`), physics, collision, sweeps, head-on passing (`kinetra::PassingCoordinator`) and the log of its events (`kinetra::EventLog`), the order of a tick (`kinetra::Pipeline`, `kinetra::Every`) and the state machine of an enemy (`kinetra::StateMachine`), all in `Kinetra::Simulation`; the set of debug layers (`kinetra::LayerSet`), and the window, overlays and session hosting (`Kinetra::Runtime`). Dotio does not plan with `kinetra::Navigation` or steer with Kinetra's steering models; those work on body geometry, while Dotio's world is a raster of square cells.

The logic (`kinetra_dotio_logic`) is headless and builds without the runtime. The presentation (`kinetra_dotio_presentation`) maps input to commands and draws; it contains no game rules.

## Concepts

| Term | Meaning |
| --- | --- |
| Legacy pixels | Dotio's own unit: 100 per grid cell, +Y down the screen. Kinetra world units are 25 legacy pixels with +Y up (`to_world`, `from_world` in [application.h](include/dotio/application.h)). Both are `kinetra::Vec2` values: the names, not the type, say which unit a vector holds |
| Update | One fixed step of 1/60 s. Speeds are legacy pixels per update, forces are speed gained per update |
| Decision tick | Every third update (20 Hz): enemies look, decide and plan |
| Grid, cell | The 155×155-cell occupancy raster of the resident window (`dotio::Grid`); a cell is a wall or floor. `GridEntry` is one (row, column) |
| Resident window | The part of the endless maze loaded around the player. Streaming shifts it by 16-cell steps; `Simulation::world_offset()` gives its corner in the unbounded world |
| District | A 32×32-cell part of the maze, generated from the seed and its absolute position |
| Route | The waypoints an enemy follows, planned on the grid's `kinetra::WeightedGrid`; the enemy's trip along them is a `kinetra::RouteFollower` (`Enemy::route`) |
| Fear | An enemy's caution, about 2 to 10: the distance it keeps when attacking (in cells, scaled by ammunition used) and how far it runs to a shelter |
| Shelter | A cell out of the player's sight that a recovering enemy runs to (`plan_shelter`) |
| Activity, retention | The rectangles around the player inside which enemies are simulated, and outside which they are retired |
| Pool | Fixed slots for 666 enemies, 666 arrows and 20 bolts (`TrackerData`); slots are reused, never reallocated |

## Launch and controls

The bundled launcher asks for Easy, Medium or Hard, default Medium ([difficulty page](../../docs/media/launcher-difficulty.png)); DIFFICULTY in the settings panel returns to that page, with the running difficulty selected, in Debug Mode or not. M or the page's LAUNCHER button cancels difficulty selection; in `kinetra_dotio` DIFFICULTY ends the program. Direct `--variant dotio --difficulty hard` skips the menu. The independent `kinetra_dotio` executable accepts `--difficulty`, `--frames` and `--seed N`; it prints the seed it plays, and the same seed gives the same maze and the same enemy decisions for the same input. The bundled launcher prints its world seed at start, random unless `kinetra --seed N` gives one; `kinetra --seed` or `kinetra_dotio --seed` starts that world again. `--agents` in the bundled launcher affects Demo only.

| Input | Behavior |
| --- | --- |
| WASD / arrows | Move player; move only camera in Ghost |
| Hold left click | Aim and shoot |
| Shift+right-click | Inspect the enemy under the pointer |
| Inspector X | Close the inspector and clear the selection |
| Inspector LOCKED | Keep the camera on the selected enemy, for the session; Ghost wins over it |
| Click in Ghost | Teleport real player, when settings is closed; suppress shooting |
| SETTINGS button / Ctrl | Open/close centered settings; pause while open |
| Settings Statistics / Debug Mode | Toggle statistics / enable debug tools |
| Settings Frame Times | Show the frame-time graph |
| Shift+Ctrl | Open/close the upper-left debug menu; switches Debug Mode on when it was off |
| DEBUG button (next to Settings) | Toggle the debug menu in Debug Mode |
| Wheel / ZOOM row of the debug menu | Zoom in Debug Mode: 2.5–50 px/unit; leaving Debug Mode clamps to 25–50 |
| Settings Difficulty / Exit | Return to the launcher's difficulty page / exit the application |

Settings shows the help lines of SIM CONTROLS and DEBUG CONTROLS only after a click on their heading, and consumes all gameplay input. Resume or Ctrl closes settings and resumes the run. Space and M have no gameplay action.

The inspector opens at the top right and follows one enemy at a time. Shift+right-click another enemy to switch. The selected enemy has a yellow outline. The inspector closes if the enemy despawns. The check LOCKED in its title bar keeps the camera centered on the selected enemy, while the player keeps answering its keys, also out of view; it stays on for the session and follows the next selected enemy, and when the enemy goes the camera follows the player again. Ghost wins: while it is on, LOCKED does nothing. Use the debug menu's RUNNING row to pause or resume while inspecting. The frame-time graph moves below the inspector.

`kinetra_dotio --seed N --ticks N --inspect SLOT-GENERATION` runs a fixed-seed inspection without opening a window. For a title of ENEMY 0-1, pass `--inspect 0-1`. Standard output holds one JSON record per 60 Hz update, with null `groups` before that enemy spawns and after it disappears. The trace uses the default 1280 × 800 viewport, neutral input and one update per frame. A graphical run that batches updates can spawn enemies on different ticks.

No reset or click-navigation binding exists. F/P/R/G/Tab/C and V/Shift+V have no gameplay effects. Debug Mode gates velocity arrows, forces, shapes, AI labels, active markers and paths, and colors every enemy's body by its AI state, as the AI labels and the PATHS swatches are; outside it an enemy is red, but a kamikaze, which keeps its own color. Leaving it restores player following. Ghost has no purple player marker. Teleport checks walls, props and live enemies, then clears velocity.

### Debug menu

The menu is a tree with one section open at a time; SIMULATION is open at the start. `Application::debug_entries()` builds it, so its rows are tested without a window ([launcher and overlays](../../docs/launcher-overlays.md#debug-menu)).

| Section | Rows |
| --- | --- |
| SIMULATION | RUNNING (pause and resume), SINGLE TICK (pauses, then runs one 60 Hz update per click), UPS (updates per second, 60 is real time, 1 to 1,000,000; type a number over it or halve and double it), FPS (VSYNC, a limit or UNCAPPED), INVULNERABLE (no damage, no mana cost; starts off) |
| LAYERS | VELOCITY, FORCES with its parts STATE, PASSING, SEPARATION and RESULT while it is on, AIDS with its parts ENCOUNTER, WANTED, TRAIL, SENSING and ALL BODIES while it is on, PATHS with its parts WANDER, PURSUE, KAMIKAZE and RECOVERY while it is on, COLLISION SHAPES, ACTIVE AGENTS, AI STATES, HIDING HITS. A row drawn in one color shows that color; the PATHS parts show the color of their AI state. All start off; the parts of FORCES are on when it is switched on, those of AIDS but ALL BODIES too, those of PATHS off (`starting_layers`). A part is drawn only while it and its layer are on, and keeps its selection while its layer is off (`Layers::shows`) |
| ENEMIES | WANDER (STEERING or PATH), MOVE SPEED, FIRE INTERVAL, ARROW SPEED, PREDICTION, PURSUIT CYCLES, HITS, the force of each state: WANDER, ATTACK, PURSUE, RECOVER and KAMIKAZE FORCE, and PASSING ([passing](#passing); off at the start) |
| SPAWNING | ACTIVE LIMIT, SPAWN RATE, CROWD LOAD, SPACING |
| Below the rule | ZOOM, GHOST CAMERA, RESET PARAMETERS (the difficulty's preset, the default forces and wander mode, PASSING off, speed 1×) |

The ENEMIES and SPAWNING rows change the running world: its copy of the [difficulty preset](#difficulty) and its `EnemyTuning`. Movement, firing, pursuit and spawning follow at once; HITS applies to enemies that spawn afterwards. The rows stop at limits the world can run with (`tuning_step` in [application.h](include/dotio/application.h), within `dotio::validate`). A new session, and RESET PARAMETERS, start from the preset again; the player's death keeps the tuned values.

VELOCITY draws each body's velocity as its share of its top speed, an arrow of 2.4 units (three body radii) at that speed and half as long at half of it: for an enemy the speed at which its steering limit settles under friction (`PhysicsObject::settling_speed`, four times the limit), for the player that of its own gain per update, and for a crate, which has no limit of its own, the player's. FORCES draws what changed each active enemy's velocity in the last update as force arrows, with a wider shaft than a velocity and a filled head (Kinetra's [arrow styles](../../external/Kinetra/docs/engine/launcher-overlays.md#presentation-helpers)), each as its share of the enemy's steering limit (`Enemy::steering_limit`: the force of its state times MOVE SPEED): STATE what its AI state applied (the inspector's STEERING); PASSING the approach to a passing target, which replaces the state's part while a plan holds; SEPARATION the push out of the neighbors it runs into, a contact push and not a prediction, which is zero until two enemies touch and can be several times the limit; and RESULT, white and widest, their sum. Friction is no part of it: it takes a fifth of the speed every update. Arrows scale with the world, so they look the same at every zoom ([debug arrows](../../docs/architecture.md#session-ownership-and-frame-flow)); while VELOCITY or FORCES is on, a ring of 2.4 units around the selected enemy shows where an arrow at its limit ends. The arrows go over the player, the props and the enemies, so an arrow that ends on a neighbor still shows how it ends; paths stay under them. PATHS > WANDER draws nothing while enemies wander by steering, because they plan no path. PATHS draws every path under the player, the props and the enemies, and the start of each path over its own enemy, since the presentation draws it right after its enemy and before the next one (`draw_bodies` in [presentation.cpp](src/presentation/presentation.cpp)).

AIDS explains the motion of the selected enemy, or with ALL BODIES of every one (`Enemy::aided`), from what its last update recorded; every update records the aids of every enemy, so a choice made while the world stands still shows at once: ENCOUNTER, orange, a line to the enemy or player that shares a planned pass with it and that partner's outline, without a time, since Dotio predicts no contact; WANTED, teal, the velocity its update aimed for (`Enemy::wanted`): under a passing target the approach's wanted speed toward it, otherwise the direction its state pushed in at the speed that push settles at, as its share of that speed; TRAIL, gray, where it was drawn in the last three simulated seconds, in coordinates with the world offset, so streaming does not move it; SENSING, pale amber, the grid cells its push out of neighbors searched, those its body covers at its next position (`Enemy::sensed_cells`) and a ring on each enemy it touched (`Enemy::contacts`). Recording changes no motion ([screenshot](../../docs/media/dotio-aids.png)).

Statistics remains visible whenever enabled, even without Debug Mode. It shows FPS/UPS/TPS; Debug Mode adds AGENTS (resident live enemies) and ACTIVE (simulated subset) on a row above. Narrow windows scale/reposition statistics above the health/mana/bullet-speed HUD. Debug pointer capture suppresses all gameplay pointer actions.

## Structure

```mermaid
flowchart LR
    Session["Session: input, commands, debug panel"] --> App["Application: fixed clock, commands, debug rows"]
    App --> Simulation["Simulation: residency, population, order of an update"]
    Simulation --> Grid["Grid: kinetra::OccupancyRaster"]
    Simulation --> Enemy["Enemy: AI state, bow and route"]
    Simulation --> Projectiles["Projectiles: arrows, bolts, hits"]
    Simulation --> Crates["Crates"]
    Simulation --> Passing["EnemyPassing: kinetra::PassingCoordinator"]
    Enemy --> Grid
    Simulation --> Physics["Kinetra physics: held bodies, contacts, sweeps"]
    Presentation["Presentation: camera, drawing"] --> App
    Presentation --> Runtime["Kinetra Runtime"]
```

*Takeaway:* the session and presentation are the only parts that know the runtime and the only parts that draw; the simulation, its enemies, projectiles, crates and the grid are headless, and the grid is the single owner of walls for collision, sight and planning.

`Application` owns the `Simulation` through a `unique_ptr`, so its address stays stable: enemies and their AI states keep pointers to it. The session is a `dotio::Session` ([session.h](include/dotio/presentation/session.h)): a Lab session that also returns its `Application`, so a tool that plays the game reads the world between frames and answers with ordinary input (the [capture tool](../../tools/capture/README.md)'s scripted player). The launcher uses only the base type.

### Layout

Headers live under `include/dotio/` and are included as `"dotio/<folder>/<file>.h"`; `src/` mirrors their folders. `kinetra_dotio_logic` holds everything except `presentation/` and `main.cpp`; `kinetra_dotio_presentation` holds `presentation/`; `kinetra_dotio` is `main.cpp`. These are Lab-owned files, not part of the public Kinetra engine API.

```text
labs/dotio/
  include/dotio/
    application.h simulation.h difficulty.h zoom.h
    entities/      arrow.h bolt.h crates.h enemy.h player.h projectiles.h weapon.h
                   moving_object.h physics_object.h static_object.h neighbors.h
    ai/            state.h wander.h fuzzy.h passing.h tracker.h
    navigation/    grid.h route.h cell.h
    frame/         tick.h snapshots.h
    debug/         layers.h menu.h trails.h
    presentation/  session.h presentation.h
  src/  application.cpp simulation.cpp difficulty.cpp inspector.cpp main.cpp
        entities/ ai/ navigation/ frame/ debug/ presentation/
  tests/  dotio_tests.cpp passing_tests.cpp presentation_tests.cpp include/dotio/testing/worlds.h
```

| Folder | Content |
| --- | --- |
| top level | The application, the world, difficulty presets and the legacy drawing interface |
| `entities/` | Moving and static world objects and their physics |
| `ai/` | The enemy state machine, steering wander, fuzzy decisions and the population tracker |
| `navigation/` | The occupancy grid on Kinetra's `OccupancyRaster`, with its route planner (Kinetra's `WeightedGrid`), enemy routes, and grid cells, in namespace `dotio::math`. Vectors, segments, colors and seeded random values are Kinetra's (`kinetra::Vec2`, `kinetra::Segment`, `kinetra::Color`, `kinetra/simulation/random.h`) |
| `frame/` | One game tick and the snapshots drawing blends between ticks |
| `debug/` | The debug layers, the debug menu's rows and the AIDS trails |
| `presentation/` | Session and drawing; needs `Kinetra::Runtime` |

### Top level

| Header | Source | Responsibility |
| --- | --- | --- |
| [application.h](include/dotio/application.h) | [application.cpp](src/application.cpp), [inspector.cpp](src/inspector.cpp) | The application around the simulation: its stable ownership, the run clock and a frame's ticks, commands, the camera, Debug Mode and its layer set (`Application::layers`), the settings panel's STATISTICS and FRAME TIMES, the selected enemy, and the tuning steps of the debug rows (headless: no runtime header) |
| [simulation.h](include/dotio/simulation.h) | [simulation.cpp](src/simulation.cpp) | The headless game: the resident window and streaming, the enemy pool and population, the order of an update, and the parts it holds: `Balance`, `RandomStreams`, `Crates`, `Projectiles` and `EnemyPassing` |
| [difficulty.h](include/dotio/difficulty.h) | [difficulty.cpp](src/difficulty.cpp) | Difficulty presets, the enemy tuning a world can change while it runs, and their validation |
| [zoom.h](include/dotio/zoom.h) | header only | Zoom limits and initial zoom in pixels per world unit, apart from the world headers so the launcher can start Dotio without compiling the world; the application reads it too, so it stays outside `presentation/` |

### entities/

| Header | Source | Responsibility |
| --- | --- | --- |
| [physics_object.h](include/dotio/entities/physics_object.h) | [physics_object.cpp](src/entities/physics_object.cpp) | Circular controlled body with mass and friction (player, enemies) |
| [moving_object.h](include/dotio/entities/moving_object.h) | [moving_object.cpp](src/entities/moving_object.cpp) | Object integrated along its body's velocity every update |
| [static_object.h](include/dotio/entities/static_object.h) | [static_object.cpp](src/entities/static_object.cpp) | Base of every placed object: its held `kinetra::Body` and active flag |
| [player.h](include/dotio/entities/player.h) | [player.cpp](src/entities/player.cpp) | Player movement, shooting, abilities and resources |
| [enemy.h](include/dotio/entities/enemy.h) | [enemy.cpp](src/entities/enemy.cpp) | Enemy state, updates and AI integration |
| [neighbors.h](include/dotio/entities/neighbors.h) | [neighbors.cpp](src/entities/neighbors.cpp) | `Neighbors`: the broad phase of enemy separation, a `kinetra::SpatialGrid` over the simulated enemies' bodies that finds them in pool order |
| [weapon.h](include/dotio/entities/weapon.h) | header only | An enemy's bow: arrows fired since the last reload and the cooldown |
| [arrow.h](include/dotio/entities/arrow.h) | [arrow.cpp](src/entities/arrow.cpp) | Enemy projectiles |
| [bolt.h](include/dotio/entities/bolt.h) | [bolt.cpp](src/entities/bolt.cpp) | Player projectiles |
| [projectiles.h](include/dotio/entities/projectiles.h) | [projectiles.cpp](src/entities/projectiles.cpp) | The arrow and bolt pools and what each projectile hits: walls, crates, the player, enemies, and the rewards of a kill |
| [crates.h](include/dotio/entities/crates.h) | [crates.cpp](src/entities/crates.cpp) | The crates: one per loaded room, their contacts, shifting with the window, the first one a projectile meets |

### ai/

| Header | Source | Responsibility |
| --- | --- | --- |
| [state.h](include/dotio/ai/state.h) | [state.cpp](src/ai/state.cpp) | The five AI states as types (`Wander`, `Attack`, `Pursue`, `Recover`, `Kamikaze`) with their movement, decisions and transitions, and `EnemyStates`, the `kinetra::StateMachine` over them |
| [wander.h](include/dotio/ai/wander.h) | [wander.cpp](src/ai/wander.cpp) | Steering wander: heading drift, wall feelers and their constants |
| [fuzzy.h](include/dotio/ai/fuzzy.h) | [fuzzy.cpp](src/ai/fuzzy.cpp) | Fuzzy combat and density decisions |
| [passing.h](include/dotio/ai/passing.h) | [passing.cpp](src/ai/passing.cpp) | PASSING: `EnemyPassing` steps Kinetra's `PassingCoordinator` with the enemies that follow a route, records what happened to the plans in a `kinetra::EventLog`, and holds the tuning |
| [tracker.h](include/dotio/ai/tracker.h) | header only | Fixed-pool population storage with circular slot reuse |

An enemy holds its state in a [`kinetra::StateMachine`](../../external/Kinetra/include/kinetra/simulation/state_machine.h) over one type per state (`EnemyStates`) and borrows its Simulation; a state's movement and decision are member functions that take the enemy.

```mermaid
classDiagram
    PhysicsObject <|-- Enemy
    Enemy *-- EnemyStates : current state
    Enemy --> Simulation : borrowed world
    class EnemyStates {
        <<kinetra::StateMachine>>
        Wander
        Attack
        Pursue
        Recover
        Kamikaze
        visit() is() change() memory()
    }
    class Pursue {
        cycles_used : one visit
    }
    class Recover {
        Memory failed_shelter : kept between visits
    }
    class State {
        <<each state type>>
        traits label color force
        execute(enemy, delta)
        decide(enemy)
    }
    EnemyStates o-- Pursue
    EnemyStates o-- Recover
    State ..> Enemy : moves and decides
```

### navigation/

| Header | Source | Responsibility |
| --- | --- | --- |
| [grid.h](include/dotio/navigation/grid.h) | [grid.cpp](src/navigation/grid.cpp) | The world's occupancy raster and route planner (a `kinetra::OccupancyRaster`), the cell of a position and back, seeded terrain, collision and sight queries |
| [route.h](include/dotio/navigation/route.h) | [route.cpp](src/navigation/route.cpp) | `route_settings` and `PassWithin` (how an enemy's `kinetra::RouteFollower` keeps its trip and passes waypoints), `plan_route` and the fear-biased shelter search `plan_shelter`, both on the grid's `kinetra::WeightedGrid` |
| [cell.h](include/dotio/navigation/cell.h) | [cell.cpp](src/navigation/cell.cpp) | Grid cells (`GridEntry`): conversion from legacy positions through Kinetra's `grid_cell` |

### frame/

| Header | Source | Responsibility |
| --- | --- | --- |
| [tick.h](include/dotio/frame/tick.h) | [tick.cpp](src/frame/tick.cpp) | `GameTick`: one 60 Hz tick as a [`kinetra::Pipeline`](../../external/Kinetra/include/kinetra/simulation/pipeline.h) of ten systems on a `TickContext`, with the enemies' decisions as `kinetra::Every<3, Decide>` |
| [snapshots.h](include/dotio/frame/snapshots.h) | [snapshots.cpp](src/frame/snapshots.cpp) | The objects that move each tick and their positions with the window's offset, which drawing blends between two ticks |

### debug/

| Header | Source | Responsibility |
| --- | --- | --- |
| [layers.h](include/dotio/debug/layers.h) | header only | `Layer`, the enum of the 21 debug layers and parts with `parent_layer`; `Layers`, a [`kinetra::LayerSet`](../../external/Kinetra/include/kinetra/view/layer_set.h) over it, which keeps what is on; `starting_layers`; and the layers' colors |
| [menu.h](include/dotio/debug/menu.h) | [menu.cpp](src/debug/menu.cpp) | The rows of the debug menu (`Application::debug_entries()`); the LAYERS rows come from one table, `layer_rows`, through `kinetra::add_layer_rows` |
| [trails.h](include/dotio/debug/trails.h) | [trails.cpp](src/debug/trails.cpp) | `AidTrails`: the trails of the AIDS layer, by slot and lifetime |

### presentation/

| Header | Source | Responsibility |
| --- | --- | --- |
| [session.h](include/dotio/presentation/session.h) | [session.cpp](src/presentation/session.cpp) | `dotio::Session`: input mapping, pointer capture, the debug panel and lifecycle; it also gives its `Application` to a tool that plays the game (the [capture tool](../../tools/capture/README.md)'s scripted player). Holds the factory shared by direct and bundled launch |
| [presentation.h](include/dotio/presentation/presentation.h) | [presentation.cpp](src/presentation/presentation.cpp) | Drawing adapter: coordinates, camera, terrain, actors and overlays |
| – | [main.cpp](src/main.cpp) | Direct executable `kinetra_dotio`: difficulty, seed and frame-limit arguments |

## How it works

### A frame and its ticks

```mermaid
sequenceDiagram
    participant S as Session
    participant A as Application
    participant W as Simulation
    participant E as Enemies
    S->>A: advance(elapsed, commands, camera)
    A->>W: stream_around_player, stream_enemies (residency, spawning)
    loop each 60 Hz update the clock owes
        A->>W: GameTick: MovePlayer, StreamWindow, ConstrainPlayer, ShootBolt
        alt every third update (Every#lt;3, Decide#gt;)
            A->>E: tick(): contact, sight, decide() (choose, fire, plan)
        end
        A->>W: MoveEnemies: update_enemies (execute(), separation, walls)
        A->>W: MoveCrates, MoveBolts, MoveArrows, ClampPlayer
    end
    A->>A: camera follows player or ghost
```

*Takeaway:* movement runs every update and decisions every third, both in a fixed order on one thread, so a run depends only on its seed and its commands.

One update is one run of `GameTick` ([tick.h](include/dotio/frame/tick.h)), a `kinetra::Pipeline` whose type lists the systems in their order: `MovePlayer`, `StreamWindow`, `ConstrainPlayer`, `ShootBolt`, `Every<3, Decide>`, `MoveEnemies`, `MoveCrates`, `MoveBolts`, `MoveArrows`, `ClampPlayer`. Each system is one part of the tick on a `TickContext`, which holds the simulation, the tick's input and the aim, and takes back whether the enemies decided (`decided`); `Every` keeps the count to the next decision. Every system is on: the pipeline can switch a system off, but Dotio offers no row for it, so every recorded result is a run of all ten.

`Application::advance` turns elapsed time into updates of 1/60 s with a run clock (`kinetra::RunClock`) at the UPS row's rate, at most `tick_limit` per frame, which the session sets from a `kinetra::TickBudget` (8 without one), or without a limit in the capture tool (`kinetra_lab::Session::run_every_due_tick`); SINGLE TICK runs exactly one in a paused world. Drawing happens between ticks: `Application` keeps the positions of the player, enemies, arrows and bolts before and after the last update, and `PresentedPositions` swaps blended positions in for one frame's drawing. An update that respawned the player is not blended ([drawing between ticks](../../docs/architecture.md#session-ownership-and-frame-flow)).

### Simulation and residency

Seeded 32-cell districts form irregular narrow passages, jittered junctions, bends, intersections, loops, multiple inter-district exits and occasional rooms ([grid.cpp](src/navigation/grid.cpp), `Grid::terrain_cell`). A district is carved by a depth-first search over an 8×8 lattice of jittered nodes, which tries the four directions in an order shuffled through `kinetra::uniform_index`, then braided with extra links and rooms; its edge ports come from a generator seeded by the edge alone, so both neighbors agree on them. Every draw comes from raw `std::mt19937` bits, so a seed carves the same terrain with every standard library. The original hand-authored maze is a structural reference, not a repeated tile. Absolute coordinates preserve terrain and visible wall gradients across rebases and revisits.

The 155×155-cell window shifts by multiples of 16 cells when the player leaves its middle (cells 48 to 106). Actors, camera, projectiles and props rebase together; routes are dropped. Moving or resizing residency rewrites only the entering and leaving strips through `Grid::set_cell`, and the route planner follows every written cell. Rendering samples Ghost terrain without spawning distant physics and culls full actor/projectile/prop bounds before tessellation.

| Player-centered region | Relative half-extents | Purpose |
| --- | --- | --- |
| Spawn exclusion | 1.1× maximum normal view | Entire spawned body stays outside |
| Local admission | 1.75× maximum normal view | Count nearby enemies against admission bound |
| Activity | 0.9× maximum debug view | Enemies simulate inside; freeze and drop routes outside |
| Retention | 1.25× maximum debug view | Retire enemies and release their routes outside |

Maximum views use viewport size and fixed 25/2.5 px/unit zoom limits. Current zoom and Ghost position do not affect these regions. Brown circular crates are dynamic bodies, without AI: actors push them; drag slows them; walls/crates stop them; projectiles transfer impulses and are blocked by them. Loaded props preserve displacement/momentum; eviction forgets them and seeded room props regenerate on revisit. There is no world save.

### Population and progression

The pool contains 666 reusable enemy slots. Retirement releases routes; reuse restores full durability. Death clears live enemies and resets survival time while preserving difficulty.

Spawn placement expands linearly from 1.75× maximum normal view to the activity rectangle over 300 active simulated seconds. Pause freezes progression and spawn credit; death resets both. The local admission area and fuzzy pressure do not expand.

Fuzzy pressure depends only on nearby enemies, never health/mana. Contribution is full within 500 legacy pixels and falls to zero at 1,200. Sparse/occupied/crowded Sugeno rules blend 1/0.25/0 spawns per simulated second, then difficulty scales load/rate. Crowding and failed attempts do not accumulate catch-up bursts. One credit permits at most eight placement attempts and one successful spawn per update. Spawning rejects walls, props, exclusion bounds and insufficient enemy spacing. Existing threats are not deleted when local density rises.

### AI states

An enemy holds one of five state types, `Wander`, `Attack`, `Pursue`, `Recover` and `Kamikaze` ([state.h](include/dotio/ai/state.h)), in a `kinetra::StateMachine` (`EnemyStates`, `Enemy::states()`). The state's `execute(enemy, delta)` runs every update and accelerates the enemy; its `decide(enemy)` runs at every decision tick and chooses the next state with `Enemy::enter<Next>()`, after which the decision still runs to its end on the state that made it. `Enemy::is<State>()` asks for the current state, and `Enemy::state_traits()` gives the label the debug views show, the color of the state and the force of `EnemyTuning` it moves with, which each state type names as its `traits`. An object of a state type lives for one visit, so what holds for one visit is a member of it and starts afresh on entry: `Pursue::cycles_used`. What a state keeps between its visits it declares as its `Memory`, which the machine holds while the enemy is in another state: `Recover::Memory`, the failed shelter search [below](#how-the-ai-states-use-navigation).

```mermaid
stateDiagram-v2
    [*] --> Wander
    Wander --> Attack: player in sight
    Attack --> Pursue: sight lost
    Pursue --> Attack: player in sight
    Pursue --> Wander: pursuit cycles used up
    Attack --> Recover: out of ammunition
    Recover --> Pursue: reloaded
    Attack --> Kamikaze: fuzzy rule at one hit left
    Recover --> Kamikaze: no shelter at one hit left
```

*Takeaway:* every path out of wander starts with sight of the player, and kamikaze is reachable only at exactly one hit left.

| State | Behavior |
| --- | --- |
| Wander | Until the player is in sight: by steering (default), or along routes to random nearby cells as the original game did |
| Attack | Keeps a distance of fear × ammunition used (plus half a cell) from the player, closing in from farther and backing off from nearer; shoots with a predictive lead |
| Pursue | Follows a route to the player after losing sight; every cooldown without sight uses a pursuit cycle; reloads above six arrows |
| Recover | Runs to a shelter out of sight and reloads two arrows per cooldown while unseen |
| Kamikaze | Runs at the player, shoots what it has left, explodes on contact |

The fuzzy kamikaze rule ([fuzzy.h](include/dotio/ai/fuzzy.h)) fires only for a close, warrior-fear enemy with midway ammunition.

### How the AI states use navigation

All planning goes through the world's grid ([route.h](include/dotio/navigation/route.h)). The grid keeps its walls in a `kinetra::OccupancyRaster`, which owns a `kinetra::WeightedGrid` with one planning cell per raster cell, in legacy pixels; `Grid::set_cell` writes both, so a route never disagrees with the walls an enemy collides with. `Grid::cell_of` and `Grid::center_of` turn a position into its cell and back through Kinetra's `grid_cell` and `grid_cell_center`. Routes are planned for a point (zero half extents) with eight neighbors and no corner cutting; a route is the centers of the cells between start and goal, then the goal itself, without the start.

| State | When it plans | What it plans | How it follows |
| --- | --- | --- | --- |
| Wander, path mode | Its route is empty | `plan_route` to the center of a random free cell at most five cells away (behavior stream) | Toward the next waypoint plus a random sway (the original game's), at the WANDER force |
| Wander, steering | Never | – | Its heading and feelers ([steering wander](#steering-wander)); it clears any route |
| Attack | Never | – | Straight toward or away from the player |
| Pursue | Its route is empty, or the player left the route's last cell | `plan_route` to the player's position; a failed plan keeps the old route | Waypoint by waypoint at the PURSUE force |
| Kamikaze | Out of sight, as pursue | As pursue | In sight straight at the player, otherwise along the route, at the KAMIKAZE force |
| Recover | Seen without a route, or the player within 2.5 cells on both axes | `plan_shelter`; none at one hit left turns kamikaze. A search that found nothing is not repeated until the enemy's or the player's cell, the fear or the walls change | Waypoint by waypoint at the RECOVER force, to the shelter's center |

Following: each enemy keeps its trip in a `kinetra::RouteFollower` (`Enemy::route`, [route following](../../external/Kinetra/docs/engine/navigation.md#route-following)), with Dotio's own planner and waypoint rule. The AI plans in the states above and starts a trip with `follow(route)` only for a route it found, so a failed plan keeps the trip it had; the follower never plans by itself (`route_settings`: an infinite replan interval). The enemy steers toward the next waypoint and passes it within 0.666 cells (0.1 cells for the last waypoint of a shelter route) by the target policy `PassWithin`, so it turns before a cell center instead of stopping on it; it does not skip waypoints already in sight. Passing the last waypoint ends the trip: the enemy steers toward that waypoint once more and the follower stops, so an enemy follows a trip exactly while its route has a waypoint left, and the trip's goal is the route's last waypoint. Routes are whole: there is no length limit, and a pursuit of a standing player plans once.

**Shelter search.** `plan_shelter` uses `kinetra::WeightedGrid::search`, which settles cells from the enemy's cell in order of route cost (Dijkstra) and returns the route to the first cell a predicate accepts. Dotio supplies the rules of the original game: a cell may be entered only on the enemy's side of the player (inclusive along one axis, strict along the other, per the original quadrant test) and more than one cell from the player; a cell counts as hidden when the line from its center to the player meets a wall; the search takes the first hidden cell whose count, the start's cell included, exceeds the enemy's fear. A more fearful enemy therefore runs further. The original search ordered cells by route cost plus their distance back to the start; this one by route cost alone ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-21-dotio-restructuring#step-4-routes-on-the-weighted-grid)).

A search that finds nothing settles every cell it may enter and casts a ray from each, about 8 ms when the enemy is cornered beside the player in an open area. The enemy therefore remembers the inputs of its last failed search (`Recover::Memory::failed_shelter`, which the state machine keeps while the enemy is in another state): the enemy's cell, the player's cell, the fear, `Grid::revision()` (which counts the writes to the walls) and the enemy's spawn generation. While they are the same, the decision counts the search as failed again without running it, so a cornered enemy at one hit left still turns kamikaze. Sight is tested from the player's exact position, so a step within the player's cell can hide a cell that was in sight; such a shelter waits for the next cell change ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-28-dotio-shelter-search)).

### Passing

With PASSING on, `Simulation::update_enemies` first hands every pool slot and the player to Kinetra's [`PassingCoordinator`](../../external/Kinetra/include/kinetra/simulation/passing_coordinator.h) ([contract](../../external/Kinetra/docs/engine/navigation.md#predictive-passing)), in legacy pixels and updates. A slot without an active enemy is absent, so plans keep their indices while the pool fills and empties. A kill can empty a slot after one passing step and a spawn refill it before the next, so the world also keeps each slot's `Enemy::generation()` and cancels the slot's plan when a new lifetime starts in it. An enemy that follows a route (pursue, recover, path wander) and is not frozen is free, with the heading to its next waypoint and its route's end as destination; a frozen enemy is standing; attacking and kamikaze enemies are busy, and so is the player, which never joins a plan and is standing while slower than the stop speed. Two enemies whose headings will bring them into contact agree on side lanes, which `WeightedGrid::clear` checks with the enemy's footprint. While an enemy is in a plan, `Enemy::passing_target` replaces its state's movement: `steer_passing` accelerates toward the target with the state's force and slows down within reach of it, so the enemy stops there. When a plan ends, its enemies plan their routes again from where they stand, to the same destination. What happened to plans in an update (formed, ended, with its outcome) is in `Simulation::passing_events()`, from a [`kinetra::EventLog`](../../external/Kinetra/include/kinetra/simulation/events.h) that is cleared before every update; the log only observes, so the replanning reads the coordinator's own events and not the log. Streaming shifts, `reset` and `initialize` end every plan; a new world starts with PASSING off, the player's death keeps it. The tuning is in `passing.cpp`: a 6-pixel gap, exits 12 pixels past the midpoint, 24 pixels of formation room, a one-second horizon, arrival within 15 pixels below a quarter of the top speed (four times the largest route force times MOVE SPEED), a 4-second timeout and a 1-second retry. Pursuers that converge on the player find no lanes, because an exit must leave room before the destination; passing matters for recovering enemies against pursuers, and for path wanderers. With PASSING off, which is the default, an update computes exactly what it did before.

### Steering wander

[wander.h](include/dotio/ai/wander.h). Every decision tick an enemy's wander heading drifts by up to 0.35 rad, drawn from the world's wander stream. Every update a forward feeler of 0.9 cells and two side feelers of 0.6 cells at 0.6 rad are tested against the grid. A blocked forward feeler turns the heading to the first free direction of a fan (0.8, 1.6, 2.4 rad, to the enemy's preferred side first, then a half turn); a single blocked side feeler turns it away by 0.15 rad per update. The enemy accelerates along its heading with the WANDER force. No route is planned, so a wanderer needs none to exist; it leaves a dead end by turning around in it.

### Combat

Enemy ammunition capacity is ten. Player health and mana regenerate; shooting costs mana; kills increase bolt speed up to the original 100-kill cap. Contact kills restore mana, with state-specific additional rewards; rewards clamp to the maxima. Player death starts fresh population progression.

Player bolts sweep relative to each enemy's start/end movement and include their visible five-pixel radius. Earliest target hits are ordered against walls and crates. Each hit consumes the bolt; only lethal hits award kill and resource rewards. Walls sweep projectile centers; moving enemies are approximated by linear displacement per update. Actor/prop contacts remain discrete.

### Randomness and seeds

Every random value comes from a stream the world seeds in `Simulation::initialize` from its seed and a fixed tag, drawn as raw generator bits (Kinetra's [random.h](../../external/Kinetra/include/kinetra/simulation/random.h)), so standard libraries cannot change a run:

| Stream | Draws |
| --- | --- |
| Population | Spawn positions |
| Wander | Steering headings, preferred sides and drift |
| Behavior | Fear on spawn, reset and reload; path-wander targets and sway |
| Placement | Player respawn, ghost start, the dormant pool's first positions |

Separate streams keep one feature from shifting another's sequence. The executables pick the seed (`--seed`, or a random one they print).

### Difficulty

[Presets](include/dotio/difficulty.h) vary population and enemy behavior; player abilities, maze and spawn exclusion remain shared. A world starts with a copy of its preset, which the debug menu's ENEMIES and SPAWNING sections change while it runs ([debug menu](#debug-menu)).

| Setting | Easy | Medium (default) | Hard |
| --- | --- | --- | --- |
| Ordinary projectile hits to kill | 1 | 2 | 3 |
| Local spawn admission | 8 | 12 | 18 |
| Maximum spawn rate / simulated second | 1 | 1.5 | 2 |
| Spawn spacing, legacy pixels | 350 | 325 | 275 |
| Fuzzy load multiplier | 1 | 0.7 | 0.5 |
| Enemy movement multiplier | 0.85 | 1 | 1.1 |
| Shot interval multiplier | 1.35 | 1 | 0.8 |
| Arrow speed, legacy pixels/update | 11 | 13 | 15 |
| Predictive lead | 45% | 80% | 100% |
| Pursuit cycles | 6 | 10 | 16 |

## Invariants and contracts

- **One seed, one run.** The same seed, difficulty and command sequence give the same world, enemies and outcome on one platform; the golden fingerprint pins it. Nothing in the logic reads `std::rand`, `std::random_device` or the clock, and nothing depends on an address: separation pushes an enemy out of every simulated enemy it overlaps once each, in pool order (`Simulation::neighbors()`, a `kinetra::SpatialGrid` whose answer depends neither on its cell size nor on when it was rebuilt), so two processes give the same run too.
- **The grid owns the walls.** Raster and route planner change only together (`Grid::set_cell`, `Grid::fill`, `Grid::generate`); collision, sight, sweeps and routes read the same cells.
- **Stable addresses.** The world lives behind a `unique_ptr` in `Application` and is not copyable; pool slots never move. Enemies and the neighbor index keep raw pointers into them; the index is rebuilt at every `update_enemies()`, so it holds no state across updates.
- **Held bodies.** Every entity holds its `kinetra::Body` (`StaticObject::body`), as each crate does; the player's and an enemy's is a controlled circle without contact friction or restitution (`PhysicsObject`). Kinetra's integration, contacts and wall collision change it in place, and nothing copies an entity's state into a body and back. Separation (`Enemy::separate_from_neighbors`) moves an enemy's body by its velocity and then pushes it and each simulated neighbor it overlaps apart in place; every neighbor meets it at the velocity of that move, and the enemy's velocity afterwards is its displacement over the update.
- **Trips.** An enemy follows a trip (`Enemy::route.following()`) exactly while its route has a waypoint left; the goal is then the route's last waypoint. Only the AI and passing start trips, with a route already planned; the follower never plans or arrives by itself (`route_settings`), and the state that passes the last waypoint stops it.
- **Units.** Logic positions are legacy pixels of the resident window; anything kept across streaming adds `world_offset()`. `Commands` and the camera are in world units. Both are `kinetra::Vec2`, so a vector crosses between them only through `to_world` and `from_world`. Times are updates (movement) or seconds (cooldowns, spawning).
- **Tuning within limits.** `Simulation::settings()` and `enemy_tuning()` are not checked when written; the debug rows stay inside what `dotio::validate` accepts (`tuning_step` in [application.h](include/dotio/application.h)).
- **Headless logic.** Nothing in `kinetra_dotio_logic` includes a runtime-only header; the debug panel lives in the session.

## Changing this module

- **Change how an enemy plans or follows a route.** Edit [route.cpp](src/navigation/route.cpp) (the planners and the waypoint rule `PassWithin`) or the helpers at the top of [state.cpp](src/ai/state.cpp) (`steering_point`, `follow_target`). Keep the **Trips** invariant: start a trip with `RouteFollower::follow(route)` and end it with `stop()`. Skipping waypoints in sight means another target policy, such as Kinetra's `route_target`. Run the route invariants (`routes between free cells…`, `a pursuer far away…`, `no enemy stands still…`), then the golden fingerprint and the characterization with passing: they will change; record the new values and say why in the commit. Compare with the [behavior benchmark](#behavior-benchmark).
- **Add a random decision.** Draw from the stream of its purpose (or add a stream with its own tag in `Simulation::initialize`) through Kinetra's [random.h](../../external/Kinetra/include/kinetra/simulation/random.h) (`uniform_unit`, `uniform_signed_unit`, `uniform_between`, `uniform_index`); never from a standard distribution. The golden fingerprint changes when an existing stream draws more.
- **Change how the maze is carved.** Edit `Grid::terrain_cell` in [grid.cpp](src/navigation/grid.cpp), drawing only raw generator bits or Kinetra's [random.h](../../external/Kinetra/include/kinetra/simulation/random.h). Every draw it adds, removes or reorders changes the terrain of every seed: `a seed carves its recorded terrain` shows it first, then the fingerprint and the characterization. Record the new values with the reason, check that the characterization's seeds still form passing events (its comment says how they were chosen), and refresh Dotio's captures.
- **Add an AI state.** Add a state type to [state.h](include/dotio/ai/state.h) with its `traits` (label, a color in `state_color`, its force in `EnemyTuning`) and to `EnemyStates`, write its `execute()` and `decide()` in [state.cpp](src/ai/state.cpp), give the data of one visit as members and what must outlive a visit as its `Memory`, add its name to the suites' `AiState`, `name()`, `enter()` and `fingerprint_code()`, and give it a transition test in `dotio_tests.cpp`.
- **Tune a difficulty.** Change the preset in [difficulty.h](include/dotio/difficulty.h), keep it inside `validate`, and update the [difficulty table](#difficulty) and the tests that compare presets.
- **Pitfall:** a constructor parameter with a member's name silently assigns the parameter to itself (`velocity = velocity`); name parameters differently (`start`, `start_velocity`).

## Tests

Both test programs are doctest suites: each `TEST_CASE` is one behavior, named after its expected outcome, and CTest registers it as `<suite>:<case>`. How to write cases is in [Kinetra testing](../../external/Kinetra/docs/testing.md#writing-a-doctest-suite).

| Source | CTest suite (cases) | Coverage |
| --- | --- | --- |
| [passing_tests.cpp](tests/passing_tests.cpp) | `kinetra_dotio` (12) | PASSING runs at the menu's slowest and fastest MOVE SPEED and route forces; a slot refilled between two updates ends its plan; the passing events are those of the last update, or of switching PASSING off; a recovering enemy against a pursuer completes its plan without touching. Passing under pressure with PASSING on, path wanderers on a grid of walls: a head-on pair in an open room completes its plan without touching, while without passing the same pair touches; one against a column; a frozen enemy on a lane exit (the plan ends as obstructed); a corridor one cell wide, where no plan fits. Each case checks that its situation occurs and that every enemy arrives. They assert outcomes, not recorded lines. Two cases check what an enemy records for the FORCES layer: with PASSING its steering and friction account for every change of its velocity, the passing approach replaces the state's part, and its speed settles at `settling_speed(steering_limit())`; without it the push out of a neighbor is recorded only while the pair touches, away from the neighbor; every enemy records what it wanted, the cells it searched and the neighbors it touched, aided or not, and being aided changes neither its motion nor that record |
| [dotio_tests.cpp](tests/dotio_tests.cpp) | `kinetra_dotio` (62) | Routes clear of walls, waypoints passed within their reach and a trip that ends with the last one, a pursuer whose failed plan keeps its route, pursuers that reach the player along one route, no enemy standing still, shelters out of sight, a failed shelter search repeated only after a cell or a wall changes and remembered across a visit to another state, a pursuit that counts a cycle per cooldown from zero and gives up after the difficulty's cycles, determinism per seed, the recorded terrain of two seeds and a recorded fingerprint, a recorded characterization of two Hard games (seeds 7 and 8) with PASSING on and path wander that also pins routes, passing targets and events, arrows, bolts and crates, neighbors pushed out of in pool order, each meeting the enemy at the velocity of its move, a neighbor index that finds every simulated enemy overlapping an area in pool order after the enemies move, independent worlds, geometry, streaming and the planner in step with it, combat, fuzzy AI, difficulty, lifecycle, debug camera and commands; tunable balance and its limits; steering wander (corridor, wall, dead end, corner, feelers, repeatability per seed); a game tick that runs all its systems, with the enemies' decisions in every third; the debug menu's rows, UPS, tick limit, single tick and zoom; the starting layer set and every LAYERS row in its order and depth, each switching its own layer. Needs no window; AIDS and its parts, which aid the selected enemy or every one and nothing outside Debug Mode, and while paused show the last update of the enemy selected and the bodies chosen later; the trail of an aided enemy and LOCKED, which the ghost camera overrides and the end of the selection releases |
| [presentation_tests.cpp](tests/presentation_tests.cpp) | `kinetra_dotio_graphics` (15) | Drawing between ticks without moving the simulation or camera; wall colors without a window; then rendering resources, statistics, zoom-independent AI label placement and Ghost marker presentation in one case, because those checks share one `Runtime`; enemy paths pass under the player, and an enemy's force goes over the player and the player's velocity arrow over the enemies, above the HUD; an enemy's velocity arrow and force start over the enemy; an enemy's velocity, STATE and RESULT are as long as their share of the limit at two zooms and half as long at twice the limit; the ring at the limit around the selected enemy; a path is about 2.5 pixels wide at two zooms; an enemy's body in its state's color in Debug Mode without INVULNERABLE, and red outside it. Needs an OpenGL context (label `graphics`); the aids of the selected enemy (wanted velocity, trail, searched cells), and none with a part off |
| [CMakeLists.txt](CMakeLists.txt) | `kinetra_dotio_arguments` (4) | A `--frames` that is text or zero stops `kinetra_dotio` with `Invalid frame count`, and a `--seed` that is text or negative with `Invalid seed`, before a window opens |
| [CMakeLists.txt](CMakeLists.txt) | `kinetra_smoke:dotio` (1) | `kinetra_dotio --difficulty medium --seed 42 --frames 120` starts, draws and exits with 0. Needs an OpenGL context (label `graphics`) |

Every world owns its grid (`dotio::Simulation::grid()`); cases that build on the plain bordered arena call `open_map()` on it, and `fixture()` starts on one. The suites share their hand-built worlds through [dotio/testing/worlds.h](tests/include/dotio/testing/worlds.h) (target `kinetra_dotio_testing`): `fixture()`, `walled_world()`, `open_map()`, `carve()`, `cell_center()`, `wake()`, the decision tick and `run()`, and the only place where a case reads or sets an enemy's AI state (`state_of`, `enter`, `move_by_state`, `decide_by_state`, and `pursuit_cycles`, `count_pursuit_cycles`, `pursuit_exhausted` and `failed_shelter` for what a state holds), so the split of Dotio's classes changes the helpers, not the cases ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-dotio-classes)). No case depends on another case or on the order in which they run. The golden fingerprint (`a seeded game reproduces its recorded fingerprint`) runs on Linux and Windows with the same recorded value, because the logic takes `sin`, `cos`, `atan2` and `asin` from Kinetra's `math.h` ([Windows tests](../../docs/windows.md#tests)).

From the repository root, for the tests that need no window:

```sh
cmake --preset headless
cmake --build --preset headless --target kinetra_dotio_tests
ctest --preset headless -R '^kinetra_dotio:'
```

One case runs on its own through CTest (`-R 'kinetra_dotio:a failed escape'`) or the executable (`./build-headless/kinetra_dotio_tests --test-case='a failed escape*'`).

`kinetra_dotio_graphics` uses the `graphics` preset, which needs an OpenGL context as described in [Tests and resources](../../README.md#tests-and-resources): `cmake --preset graphics`, `cmake --build --preset graphics --target kinetra_dotio_presentation_tests`, then `ctest --preset graphics -R '^kinetra_dotio_graphics:'`.

### Behavior benchmark

`kinetra_dotio_behavior_benchmark` plays seeded games headless at Easy, Medium and Hard and measures enemy behavior while a scripted player walks the maze and shoots at visible enemies. The report includes a Markdown table with the time per tick and the slowest tick, a fingerprint per difficulty and measured headless UPS. A second table times a cornered enemy: one that recovers two cells from a standing or walking player in an arena with walls only along its border, so every shelter search finds nothing; it runs as many updates as one run, at most 3,600. The times depend on the machine and are not part of the fingerprint. Each seed and difficulty runs 100,000 ticks by default. Set the duration with `--ticks N` or `--seconds T` at 60 ticks per simulated second. The benchmark drives the clock at 1,000,000 requested UPS with one scripted input per update. Other options are `--seeds N` (default 12), `--first-seed S` (default 1), `--wander steering|path`, and `--per-seed`. [Benchmark source](tests/behavior_benchmark.cpp)

CTest runs both `kinetra_dotio_behavior_smoke` (600 ticks per difficulty) and `kinetra_dotio_behavior_soak` (100,000 ticks per difficulty). Both use seed 1. Select the sustained run with `-R kinetra_dotio_behavior_soak` or run a multi-seed comparison from a Release build.

```sh
cmake --build --preset release --target kinetra_dotio_behavior_benchmark
./build-release/kinetra_dotio_behavior_benchmark --seeds 24 --ticks 100000
```

The baseline of phase 6 and the measurements after each step are in [Dotio restructuring](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-21-dotio-restructuring#baseline).

Not covered: gameplay balance and desktop feel (a playtest), recovery under real play (too rare in the benchmark for statistics; the shelter cases test it directly), and a swept teleport route (teleport tests only the destination).

## Open points

- Route following passes waypoints by distance (`PassWithin`); it does not skip waypoints that are already in sight. Kinetra's `route_target` over the grid's `WeightedGrid` does, and would make pursuers cut corners less: it is one target policy for the same `RouteFollower`, planned with any-angle routes in *Optimization 5* ([#247](https://github.com/SMB-M87/Kinetra-Lab/issues/247)).
- `Tracker::add_instance` overwrites the next slot whether it is in use or not.
- Passing plans are not drawn: no debug layer shows the lanes or the waits. In a column, the trailing enemy drives into the first plan's lane, which the guard ends as obstructed; the enemies then pass by contact alone.
- With FORCES and PATHS both on, the debug menu is 23 rows high: in a window 720 pixels high its last row, RESET PARAMETERS, lies over the top of the HEALTH bar until one of the two is switched off or another section is opened. With AIDS on too it is 28 rows, about 740 pixels from the top of the window: at 1280 × 720 RESET PARAMETERS lies partly below the window's edge, and at both 1280 × 720 and 1280 × 800 the menu covers the left part of the HEALTH, MANA and BULLET SPEED bars.
- AIDS has no SENSING range in the usual sense: an enemy senses only by contact, so SENSING shows the neighbor cells of its push out of neighbors, and ENCOUNTER only the partner of a planned pass, which PASSING must form.
- SEPARATION is drawn at its true length, and a contact push can be several times the steering limit, so its arrow can reach far past the ring at the limit for the update in which two enemies meet.
- `GridEntry` keeps three aliases (`GridSize`, `GridPosition`, `GridCoordinates`) for one type; no change is planned.
- `Enemy` keeps three independent flags (`line_of_sight`, `debug`, `frozen`): perception, debug mode and residency, not one lifecycle, so they are not an enum.
- A shelter search that finds nothing still settles every cell it may enter, about 8 ms, once each time the cornered enemy or the player changes cell; a walking player beside a cornered enemy causes about one such update a second ([performance](../../docs/performance.md#dotio)). A bound on the cells the search offers would cap it, at the price of far shelters in open areas.
- Absolute district integers and local float precision remain finite.

## Provenance

The game logic and math sources (everything outside `presentation/` and `main.cpp`) come from the independent Dotio repository and keep their author attribution. Lab's [MIT license](../../LICENSE) applies to them; the upstream repository had no license file of its own. The Windows window, Direct2D backend, platform input and concurrent update threads are not part of the port. In phase 6 its own A*, shelter search, graph, priority queue and path stack were replaced by Kinetra's weighted grid, its randomness was seeded, and its names follow the Lab conventions ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-21-dotio-restructuring)).
