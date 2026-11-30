# Split Dotio's classes

Status: implemented · Branches: `refactor/dotio-safety-net` (this document and step 0) and the later steps below · Related: [code structure](2026-11-29-code-structure.md), [roadmap](../roadmap.md#later), [ADR 0019](../../external/Kinetra/docs/decisions/0019-mechanisms-without-game-rules.md)

The second phase of the code structure work: `dotio::Application`, `dotio::World` and `dotio::Enemy` each hold one responsibility or are thin classes that order others, without changing a recorded result. The foundation merged on 2026-11-29 and 2026-11-30; on 2026-11-30 the user chose this phase before *Smoother pursuit in Dotio*, whose route change waits for the split by the decision of 2026-11-29.

## Table of contents

- [Problem](#problem)
- [Goals and non-goals](#goals-and-non-goals)
- [Decisions](#decisions)
- [Design](#design)
- [Affected areas](#affected-areas)
- [Test plan](#test-plan)
- [Review](#review)
- [Verification](#verification)
- [Pull request](#pull-request)
- [Open points](#open-points)

[Directory guide](README.md) · [Project overview](../../README.md) · [Documentation index](../README.md)

## Problem

At Lab `5d60ba9` (Kinetra `997d888`), measured again from the survey of 2026-11-29 ([code structure](2026-11-29-code-structure.md#classes-that-do-too-much)):

| Class | Size | Responsibilities |
| --- | --- | --- |
| `dotio::Application` (`labs/dotio/include/dotio/application.h:93`, 534 lines, all in the header) | 29 data members, 20 public; `advance` of 93 lines (`:438`) | Run control, one game tick, snapshots for drawing, camera, activity window, view flags, menu rows (`add_*_entries`, `:158-257`), statistics, inspector selection and trails |
| `dotio::World` (`labs/dotio/include/dotio/world.h:27`, `src/world.cpp` 628 lines) | 29 data members, 41 public functions | Entities and pools, terrain window (`stream_around_player`), population and spawning (`stream_enemies`, 115 lines), props (`update_objects`), enemy step and neighbor index (`enemy_partition_map`, public), passing (`coordinate_passing`, 75 lines), projectiles and combat (`update_arrows`, `update_bolts`), balance (`settings_`, `enemy_tuning_`), four random streams, drawing |
| `dotio::Enemy` (`labs/dotio/include/dotio/entities/enemy.h:19`, `src/entities/enemy.cpp` 358 lines) | 34 data members, 36 public functions | State machine, weapon counters, perception, movement and separation (`spatial_partitioning`, 99 lines), contact combat, lifetime, drawing |

Further evidence:

- **The state is known by its address.** `is_attacking()` and its four siblings compare `state_` with an embedded state object; 54 lines in Dotio's sources use them or `get_*_state()`, in `enemy.cpp`, `world.cpp`, `inspector.cpp`, `presentation.cpp` and four test files. Label, color and force per state are chains of these conditions.
- **The states point back.** Each `Enemy` embeds five state objects that point at it, so an enemy must not be copied once `initialize()` bound them (`enemy.h:15`); `RecoverState` keeps the memory of a failed shelter search (`state.h:57`).
- **Names that say something else.** `dotio::World` beside `kinetra::World`; `Enemy::debug` means invulnerable; `countdown_` counts pursuit cycles up; `ammo_` counts arrows fired; "partition" for the neighbor cells (63 lines); `is_pursueing`.
- **Dead code** (survey of 2026-11-29): three members of `TrackerData` (`ai/tracker.h:68-84`: `capacity_`, `index_`, `add_instance`, which calls a missing `AddInstance`) and the virtual functions of the entity bases.
- **The safety net.** The fingerprint (`labs/dotio/tests/dotio_tests.cpp:681`, 1,800 ticks at seed 42) hashes the player, the reset count and each active enemy's position, fear and state; passing, projectiles, props and routes are not in it. Tests build worlds by writing fields directly, with helpers copied per file (`fixture`, `open_map`, `cell_center`, `carve` in `dotio_tests.cpp:34-200`, the `Arena` in `passing_tests.cpp`), and three test files copy the tick order of `Application::advance`.

## Goals and non-goals

Goals:

- `Application`, `World` and `Enemy` each hold one responsibility, or are thin classes that order others.
- An enemy's state is a value that can be compared, named and drawn without comparing addresses.
- No recorded result changes: the fingerprint, and a new characterization of a seeded run with PASSING on that also hashes routes, projectiles, props and passing events, pass unchanged after every step.
- Dotio's rule-free mechanisms named for this phase move to Kinetra, or are recorded as part of the replacement that changes a result (*Decisions*).

Non-goals:

- A changed recorded result: the neighbor index against `SpatialGrid`, held bodies and `route_target` (*Replace Lab mechanisms by the engine's, with new recordings*, and *Smoother pursuit in Dotio*).
- New behavior, menu rows or labels; the captures stay as they are.
- Demo, the capture tool and i4sim: later phases.

## Decisions

Carried over from 2026-11-29 and not asked again ([code structure](2026-11-29-code-structure.md#decisions)): no recorded result changes in a split; everything without game rules that is an engine topic moves to Kinetra; Kinetra's pull request merges before Lab's.

Settled with the user on 2026-11-30, in two rounds.

| Decision | Choice | Why |
| --- | --- | --- |
| This phase before *Smoother pursuit in Dotio* | The split first; the route change waits for it | The user's choice, over taking the pursuit item now against the decision of 2026-11-29 and over skipping to the next item |
| Base | The branch of *Reproducible Dotio captures* (`ccr-320cd55b-aeunmg`, another session), which touches `world.h`, `dotio_tests.cpp` and Dotio's README; it merged as #215 while step 0 was built, so the stack starts from `main` at `02fd55d` | The user's instruction of 2026-11-30 |
| Order of the classes | After the safety net: `Enemy`, then `World`, then `Application` | As recommended. Bottom-up, so each step changes the interface the layer above uses before that layer is itself rewritten. Chosen over outside-in, which touches the split `Application` again in every later step, and over `World` alone |
| An enemy's state | An `EnemyState` enum held by `Enemy`; each state's movement and decision are functions that take the enemy; label, color and force from one table; the memory of a failed shelter search a field of `Enemy` | As recommended. No back pointers, so an `Enemy` can be copied. Chosen over keeping the state objects with a `kind()`, which keeps the back pointers and the copy ban, and over a `std::variant` |
| Name of Dotio's headless world | `dotio::Simulation`, in `dotio/simulation.h` | **Differs from the recommendation** (`dotio::Game`). The user chose i4sim's word, so one name can serve the role in all three labs; Demo's `Scene` is decided in its own phase. Chosen over `Game` and over keeping `World` |
| Rule-free mechanisms to Kinetra | All three in this phase: the raster kept in step with its route planner, a position to a raster cell and back, and the intercept point, with Dotio's arithmetic, so no recorded result changes | **Differs from the recommendation** (only the raster now, the other two with the replacement that records new results). Dotio's cell arithmetic is the same as `CollisionGrid`'s (`floorf((p - origin) / cell_size)`, `labs/dotio/src/navigation/cell.cpp:27`, `external/Kinetra/src/simulation/collision_grid.cpp:21`), so the engine gains no second form of it |
| Drawing | Out of the logic into the presentation: `Renderer`, the entities' `draw` functions and the `after_enemy` hook leave the logic; the color per state comes from the state table | As recommended. Chosen over keeping `Renderer` in the logic, which keeps drawing among the game rules and the entities' virtual functions |
| Branches and pace | A branch per step, `refactor/dotio-<topic>` (in Kinetra too where a step has an engine part), stacked pull requests; the agent builds, verifies, opens and merges each step under the merge rule and goes on; the user checks afterwards | As recommended; the user allowed the extra branches with this choice. Chosen over stacked pull requests that wait for the user and over one branch with one pull request at a time |

Cosmetic, proposed in the first round and accepted by silence: `Enemy::debug` becomes `invulnerable`, `is_pursueing` `is_pursuing`, `countdown_` `pursuit_cycles_used_`, `ammo_` `arrows_fired_`, "partition" "neighbor cells"; the dead members of `TrackerData` and the virtual functions of the entity bases go; the rename of `World` is a commit of its own at the start of its step.

## Design

One pull request per step, stacked, each keeping every recorded result:

| Step | Branch | What |
| --- | --- | --- |
| 0. Safety net | `refactor/dotio-safety-net` | Dotio's test helpers in one header (`labs/dotio/tests/include/dotio/testing/`), and a second seeded characterization with PASSING on and path wander that hashes routes, projectiles, props and passing events |
| 1. Mechanisms | `refactor/dotio-mechanisms`, in Kinetra and Lab | The raster kept in step with its `WeightedGrid`, a position to a raster cell and back, and the intercept point in Kinetra, with engine tests; Dotio uses them and its copies go |
| 2. Enemy | `refactor/dotio-enemy` | `EnemyState` and its table; the state functions; weapon counters and perception out of `Enemy`; the names |
| 3. Simulation | `refactor/dotio-simulation` | `World` renamed `Simulation` (its own commit); props, passing, projectiles and combat, balance and the random streams out of it; drawing to the presentation; the neighbor index private; the dead code |
| 4. Application | `refactor/dotio-application` | The tick in a class of its own, the menu rows, the snapshots, the inspector selection and trails out of `Application`; the view flags as one layer set; `advance` in a source file |

### Step 1: the mechanisms in Kinetra

| Mechanism | Kinetra | Dotio before | Dotio after |
| --- | --- | --- | --- |
| The raster kept in step with its planner | `OccupancyRaster` in a new `kinetra/simulation/occupancy_raster.h`: `rows` by `columns` cells of `cell_size` with the corner of cell (0, 0) at the origin, as `WeightedGrid` has it; `cell`, `set_cell`, `fill`, `revision`, `navigation()` and `view()`, a borrowed `CollisionGrid`. Bounds are checked; a size whose extent the planner would cover with fewer whole cells is rejected | `Grid` held `int cells_[155][155]`, a `WeightedGrid` and a revision counter, and wrote them together | `Grid` holds one `kinetra::OccupancyRaster` and forwards to it; terrain, collision and sight stay Dotio's |
| A position to a raster cell and back | `GridCell`, `grid_cell(position, cell_size, origin)`, `grid_cell_center(cell, cell_size, origin)` and `contains(grid, cell)` in `collision_grid.h`, beside the raster type they serve | `GridEntry::from_world`, two copies of `cell_of`, `center_of`, two centers and two floors in `world.cpp`, a center in `grid.cpp`, and the unused `GridEntry::to_world` | `Grid::cell_of` and `Grid::center_of` once, `from_world` through `grid_cell`, the rest through `grid_cell` and `grid_cell_center`; `to_world` goes |
| The intercept point | `lead_angle(target_speed, projectile_speed, angle)` in `math.h`, beside the `sin` and `asin` it takes | `intercept` in `state.cpp` | `kinetra::lead_angle` |

The arithmetic is Dotio's: `floor((p - origin) / cell_size)` in float, `origin + (index + 0.5) * cell_size`, and the clamped `asin(sin(angle) * target_speed / projectile_speed)`. With Dotio's origin at zero, `p - 0` and `0 + v` are exact, and `float(column) * 100 + 50` equals `(float(column) + 0.5) * 100` for every column of the window, so the recorded values hold. The capture tool's own lead (`lead_offset` in `tools/capture/src/dotio_player.cpp`) solves for a time instead of an angle; it is the capture phase's.

### Step 2: the enemy

Three commits, each with every recorded result unchanged:

| Commit | Before | After |
| --- | --- | --- |
| The state as a value | Each `Enemy` embedded `AttackState`, `WanderState`, `PursueState`, `RecoverState` and `KamikazeState`, which pointed back at it, and knew its state by comparing addresses (`is_attacking()` and four siblings); label, color and force were chains of those queries in `enemy.cpp`, `inspector.cpp`, `presentation.cpp` and `world.cpp`; `RecoverState` held the memory of a failed shelter search | `EnemyState` (`dotio/ai/state.h`) held by `Enemy`, `state()` and `set_state(EnemyState)`; `execute()` and `decide()` dispatch to one function per state in `state.cpp`; `traits(state)` gives the label, the color and the force of `EnemyTuning` from one table; the memory is `Enemy::failed_shelter`. An enemy may be copied. The suites' `AiState` is an alias of `EnemyState`, so no case changed |
| The bow | `cooldown_`, `ammo_` (arrows fired, counting up from 1), `ammo_capacity` and eleven functions on `Enemy`; `countdown_`, which counted pursuit cycles up | `Weapon` (`dotio/entities/weapon.h`): `arrows_fired()`, `cooldown()`, `empty()`, `reloaded()`, `used_ratio()`, `fire()`, `reload_two()`, `refill()`, `start_cooldown()`, `count_down()`; `Enemy::weapon()`; `pursuit_cycles_used_` with `count_pursuit_cycle()`, `pursuit_exhausted()` and `reset_pursuit()` |
| The names | "Partition" for the cells an enemy is registered in, the map from a cell to its enemies, a bit mask and `spatial_partitioning`; `Enemy::debug`, which meant invulnerable | `registered_cells`, `World::neighbor_index`, `neighbor_mask`, `neighbor_cells` and `separate_from_neighbors`; `Enemy::invulnerable`, and `invulnerable` for the flags of `World::update_enemies`, `World::update_arrows` and `Player::shoot` |

Perception (the target, its velocity and the line of sight) stays on `Enemy`: three fields the World sets and the states read, with no behavior of their own to move.

### Step 3: the simulation

Eight commits, each with every recorded result unchanged; the first is the rename alone.

| Commit | What moves | Where |
| --- | --- | --- |
| The rename | `dotio::World` in `world.h` and `world.cpp`; `Application::world()` and `Enemy::get_world()` | `dotio::Simulation` in `simulation.h` and `simulation.cpp`; `simulation()` on both. Demo's `Scene::world()`, which returns a `kinetra::World`, keeps its name |
| Crates | `props_`, `populate_objects`, `first_object_hit`, `update_objects`' contact passes and the crate parts of streaming | `Crates` (`entities/crates.h`): `populate`, `shift`, `erase_if`, `update`, `first_hit`, `push` |
| Passing | The coordinator, the generation per slot, the events, the flag, `coordinate_passing`, `end_passing` and their tuning | `EnemyPassing` (`ai/passing.h`): `set`, `step`, `end`, `stop`, `plans`, `events`. `stop()` keeps `initialize()`'s order, which ends the plans without planning again before it turns passing off |
| Projectiles | The arrow and bolt pools, the enemies' positions before they move, `update_arrows` and `update_bolts` with the rewards of a kill | `Projectiles` (`entities/projectiles.h`); `update_arrows` reports a player without health instead of resetting, and `Simulation::update_arrows` resets, as at once as before |
| Balance and streams | `difficulty_`, `settings_`, `enemy_tuning_`, the four generators and their seeding | `Balance` in `difficulty.h`, with `reset()`; `RandomStreams` in `simulation.h`, with `seed()` |
| Drawing | `Simulation::draw`, the `draw` functions of `Enemy`, `Player`, `Arrow`, `Bolt` and `StaticObject`, and `renderer.h` | `draw_bodies()` in `presentation.cpp`, in the same order and colors; the logic case of the draw hook goes, since the order is one function of the presentation, and the PATHS case of the graphics suite still sees each path's start over its own enemy |
| Dead code | The virtual functions and destructors of the entity bases, which nothing called through a base, `MovingObject::tick` and `PhysicsObject::tick`, which did nothing, and five members of `TrackerData`, three of which called functions `Tracker` does not have | Gone |
| The neighbor index | The public field `enemy_partition_map`, renamed `neighbor_index` in step 2 | A private member behind `neighbor_index()` |

What stays in `Simulation`: the resident window and its streaming, the enemy pool with spawning, freezing and retiring, the player and the ghost, and the order of an update. Streaming and spawning share one pass whose order of random draws the fingerprint pins, as the survey found; `stream_enemies` stays one function of 110 lines.

### Step 4: the application

Four commits, each with every recorded result unchanged:

| Commit | What moves | Where |
| --- | --- | --- |
| The source file | Every function body of `Application`, the 93-line `advance` among them, from the 527-line header | `src/application.cpp`; the header keeps the declarations and their contracts |
| The layer set | Fifteen flags and two part structs: VELOCITY, COLLISION SHAPES, AI STATES, FORCES and its parts, AIDS and its parts, PATHS with HIDING HITS, STATISTICS, ACTIVE AGENTS, FRAME TIMES, and the layer colors | `Layers` in `debug/layers.h`; `Application::layers`. INVULNERABLE stays on `Application`: a SIMULATION row, no layer |
| The menu's rows | `add_simulation_entries`, `add_layer_entries`, `add_enemy_entries`, `add_spawning_entries` and the body of `debug_entries` | `debug_menu(Application &)` in `debug/menu.cpp`; `debug_entries()` returns it, and `request_single_tick()` is the SINGLE TICK row's action |
| The tick, the snapshots and the trails | The body of the tick loop and its decision counter; `moving_objects` and `moving_positions`; the trails of the AIDS layer and their update | `GameTick` (`frame/tick.h`), `moving_objects`/`moving_positions` of a simulation (`frame/snapshots.h`), `AidTrails` (`debug/trails.h`); `advance` orders them per frame |

`Application` keeps what orders a frame: the run clock, the commands, the camera and zoom, Debug Mode, the selected enemy and the rates of the statistics line. Its header has 194 lines, its source 159.

## Affected areas

`labs/dotio/` (logic, presentation, tests, README), `tools/capture/` where it names Dotio's types, `docs/roadmap.md`; Kinetra only if a mechanism moves.

## Test plan

| Goal | Scenarios | Checks |
| --- | --- | --- |
| No recorded result changes | Every seeded run of the logic, with and without PASSING, routes, projectiles and crates | The fingerprint (`a seeded game reproduces its recorded fingerprint`, 1,800 ticks at seed 42) and, from step 0, the characterization (`a seeded game with passing and path wander reproduces its recorded characterization`): two Hard games of 1,800 ticks, seeds 5 and 11, PASSING on and path wander, whose hash also mixes every active enemy's remaining route and passing target, the passing events, the arrows, bolts and crates. The case requires each of those parts to occur. Both after every step, unchanged |
| The suites follow the split without each case changing | Every case that reads or sets an enemy's state, wakes an enemy or runs the decision tick | Step 0 moves them onto `dotio/testing/worlds.h`; a later step that changes what they reach changes the helpers. The 52 + 11 logic cases, the behavior smoke and soak runs, and the 14 graphics cases pass after every step |
| Behavior that no recorded line pins | The state transitions, passing outcomes, combat, streaming, the debug menu and drawing | The existing suites: `dotio_tests.cpp`, `passing_tests.cpp`, `presentation_tests.cpp`, the inspector traces and the smoke run |
| Mechanisms in Kinetra (step 1) | A position to a raster cell and back on and off the grid, the raster and planner in step after every write, the intercept point at a slow arrow (clamped sine) | Engine tests in Kinetra's own suites; Dotio's fingerprint and characterization unchanged |

Level: every step changes logic and tests, and steps 3 and 4 the presentation, so each ends at Full: the targeted `dev` and `graphics` builds and tests of the Dotio rows of [Lab's table](../../tools/verify/impact.md) locally, then the pull request's CI.

## Review

### Step 0

- **Does the fingerprint still mix the same numbers?** The state used to enter it as `is_attacking() + 2 * is_pursueing() + 4 * is_recovering() + 8 * is_kamikazing()`; `fingerprint_code()` writes out the same values per state, and the recorded value passes unchanged. A first mechanical replacement of that line would have compared `state_of(enemy) == AiState::attack + 2 * …`, which operator precedence turns into another sum; it was written by hand.
- **Could the characterization pass with passing broken?** It requires each part it mixes to occur, and a one-unit change of a passing margin fails it while the fingerprint passes (*Verification*). Seed 42 at Medium formed no plan in 30 seconds, so a characterization on the fingerprint's own run would have pinned no passing at all.
- **Are the helpers the same as the copies they replace?** `walled_world()` was the arena of `passing_tests.cpp` written out (seed 42, all wall, the player sealed in cell (150, 150)); `wake()` writes exactly the four fields the replaced sequences wrote. Cases that wake an enemy with other fields (frozen, or without resetting its velocity) still write them, since `wake()` would change what they set up.
- **Left for step 2:** the capture tool reads `Enemy::is_recovering()` once (`tools/capture/src/dotio_player.cpp:88`); it is tool code, not a suite, and changes with the state.

### Step 1

- **Do the recorded results really keep their bits?** The fingerprint and both characterized games pass unchanged; the arithmetic of each replaced copy is written out under *Design*, step 1.
- **What changes for a caller.** `Grid::cell` and `Grid::set_cell` throw `std::out_of_range` outside the grid, where they read or wrote outside the array before; every caller passes a cell inside it, which the suites confirm. `grid_cell` throws for a nonfinite position, where `int(floorf(NaN))` was undefined behavior.
- **Cost.** A cell read is now a bounds check and a vector index instead of an array index. Out of line, the check and `grid_cell` cost Dotio 11% of its headless ticks per second; Kinetra's `perf(simulation)` commit makes both inline, and the cost is gone (*Verification*).

### Step 2

- **Is every transition the same?** Each state's function is its old member function with `enemy_->` read as `enemy.`; the transitions call `set_state(EnemyState::…)` where they called `set_state(get_…_state())`. `initialize()` no longer binds states and keeps the state an enemy has, as it kept a bound one; `reset()` sets wander, as before. The fingerprint, the characterization and the 52 + 11 cases pass unchanged after each commit.
- **The color of an enemy's body.** `Enemy::draw` shows the state's color only while `invulnerable` (and always for a kamikaze), since `Application` sets the flag to Debug Mode *and* INVULNERABLE; the rename makes that visible. It is kept as it is; drawing moves to the presentation in step 3, which decides it (*Open points*).
- **Shadowing.** Renaming the loop variable of the neighbor cells to `cell` shadowed the spawn's `cell` in `stream_enemies`; the build's `-Wshadow` stopped it, and the loop's variable is `registered`.

### Step 3

- **The order of every update is the same.** Each extracted function keeps its statements in their order; where the parts interleave (shifting the window moves the player, the enemies, the projectiles and the crates, and populates crates), `Simulation` calls them in the old order. The fingerprint and both characterized games pass after each of the eight commits.
- **The pictures are the same.** `draw_bodies()` draws what `Simulation::draw` and the entities' `draw` drew, in the same order; the five Dotio screenshots rendered after the drawing commit are byte-identical to those in `docs/media` (*Verification*).
- **Shadowing, again.** `Balance(Difficulty difficulty)` shadowed its member under `-Wshadow`; the parameter is `preset`.
- **One case fewer.** `the world's draw hook runs right after each active enemy, before the next` tested `Simulation::draw`, which is gone; 51 cases in `dotio_tests.cpp`.

### Step 4

- **The order of a tick is the same.** `GameTick::run` holds the loop body in its order; `advance` takes the snapshot before a frame's last tick before calling it, which is where it took it before the player moved, and only positions enter the snapshot. The rate counters count where they counted, around the call.
- **The rows are the same.** The rows' lambdas capture the application instead of `this` and reach the members through it; the cases of the debug menu, the layers section and the enemies and spawning sections pass unchanged.
- **The pictures are the same.** The five Dotio screenshots rendered at the end of the step, `dotio-aids.png` with its trail included, are byte-identical to `docs/media`.

## Verification

### Step 0: the safety net

On `refactor/dotio-safety-net`, measured on `ab1394d` (*Reproducible Dotio captures*) and rebased onto `main` at `02fd55d`, its merge (#215), whose tree is the same; Kinetra at `997d888`.

| Check | Command | Result |
| --- | --- | --- |
| Baseline before the step | `ctest --preset dev -R '^kinetra_dotio' -j8`, without `kinetra_dotio` built | 64 of 64 logic tests passed, the soak run included; the six runtime tests did not run for lack of the executable |
| The characterization fails before it is recorded | The case with the value `0x0` | Failed with `0xdde2ad04e2b5ee1d` and `0xc1b42e53aed9f5b8`; coverage over both games: 99,927 waypoints, 662 passing targets, 16 passing events, 1,720 arrows, 3,593 bolts, 33,709 crates. A first try at Medium, seed 42, saw no passing target or event; of seeds 1 to 12 at Medium and Hard in 30 seconds, Hard 5 and Hard 11 formed the most plans, eight events each |
| The characterization sees what the fingerprint does not | `passing_gap` from 6 to 7 in `labs/dotio/src/world.cpp`, then both cases | The fingerprint passed, the characterization failed on both games; the change was reverted |
| Logic | `cmake --build --preset dev --target kinetra_dotio_tests kinetra_dotio_behavior_benchmark kinetra_dotio`, `ctest --preset dev -R '^kinetra_dotio' -j8` | No warning; 71 of 71 passed: 63 cases, the behavior smoke and soak runs, two inspector traces and four argument checks |
| Presentation | `cmake --build --preset graphics --target kinetra_dotio_presentation_tests kinetra_dotio`, `ctest --preset graphics -L graphics -R 'kinetra_dotio_graphics\|kinetra_smoke:dotio'` | No warning; 14 of 14 graphics cases (31 assertions in the culling case alone, so they drew) and the smoke run passed |
| Docs and copies | `python3 external/Kinetra/tools/check_docs.py`, `python3 external/Kinetra/tools/check_copies.py --base ab1394d --term fingerprint --term open_map --term walled_world`, `git diff --check` | Links resolve; the names the copies check lists still exist, now in the helper header |

### Step 1: the mechanisms

On `refactor/dotio-mechanisms` in Kinetra (from `main` at `4a3e605`) and in Lab (rebased onto `main` at `60426ac`, #216's merge, after the measurements on its parent `7cff0fa` with the same tree). The Lab pointer moves from `997d888` to `854aaaa`; Kinetra's range adds only the merge `4a3e605`, whose tree equals `997d888`'s, and this branch. The rows below are measured at `854aaaa`, after the inlining that the cost row describes.

| Check | Command | Result |
| --- | --- | --- |
| The cell case fails with truncation | `std::floor` replaced by `std::trunc` in `floor_index` (`src/simulation/collision_grid.cpp`), then `kinetra_tests -tc='a position maps*'` | Three checks failed (a negative offset, a position left of the origin, the round trip through a negative cell); restored, it passed |
| Kinetra | `cmake --build --preset dev`, `ctest --preset dev -j8` | No warning; 464 of 464 passed, the four new cases and the consumer test included |
| Recorded results | `kinetra_dotio_tests -tc='*fingerprint*,*characterization*,one seed and one command*'` after the change | 3 of 3 passed: the fingerprint and both characterized games keep their recorded values |
| Lab logic | `ctest --preset dev -R '^kinetra_dotio' -j8` | No warning; 71 of 71 passed |
| Lab presentation | `ctest --preset graphics -L graphics -R 'kinetra_dotio_graphics\|kinetra_smoke:dotio' -j4` | No warning; 15 of 15 passed |
| Capture tool, which reads Kinetra's README | `ctest --preset dev -R '^kinetra_capture' -j8` | 37 of 37 passed, after building `kinetra_i4sim_blueprints`, whose copy one case reads |
| Docs | `check_docs.py` and `check_copies.py --term "intercept point" --term "raster and planner"` in both repositories, `git diff --check` | Links resolve; no stale copy |
| Cost | `kinetra_dotio_behavior_benchmark --seeds 4 --seconds 120` in `release`, `main` (`60426ac`) and the branch alternating, headless ticks per second | With the bounds check and `grid_cell` out of line (Kinetra `4a528fc`), three runs each: median 11,483 against 12,960 on `main`, 11% fewer. With both inline (`854aaaa`), five runs each: median 12,132 against 11,970, runs between 11,511 and 12,605 on both sides: no cost beyond the noise |

### Step 2: the enemy

On `refactor/dotio-enemy`, rebased onto `main` at `ab03298` (#217's merge, the same tree as its head on which it was built); Kinetra unchanged at `854aaaa`.

| Check | Command | Result |
| --- | --- | --- |
| Recorded results after each commit | `kinetra_dotio_tests -tc='*fingerprint*,*characterization*,one seed and one command*'` | 3 of 3 passed after the state, the bow and the names |
| Lab logic and capture tool | `ctest --preset dev -R '^kinetra_(dotio\|capture)' -j8` | No warning; 108 of 108 passed |
| Presentation | `ctest --preset graphics -L graphics -R 'kinetra_dotio_graphics\|kinetra_smoke:dotio\|kinetra_capture_smoke' -j4` | No warning; 16 of 16 passed |
| Stale names | `git grep -n -i "partition\|is_pursueing\|AttackState\|get_recover_state\|Enemy::debug"` over Lab and `check_docs.py` | No hit outside dated design documents; links resolve |

### Step 3: the simulation

On `refactor/dotio-simulation`, rebased onto `main` at `3d150e0` (#219's merge), with Kinetra at `578cff6`, #218's pointer, whose tree is `854aaaa`'s.

| Check | Command | Result |
| --- | --- | --- |
| Recorded results after each commit | `kinetra_dotio_tests -tc='*fingerprint*,*characterization*,one seed and one command*'` | 3 of 3 passed after each of the eight commits |
| Screenshots | `kinetra_capture <dir> dotio dotio-preview dotio-debug dotio-settings dotio-aids` in `graphics` after the drawing commit, then `cmp` against `docs/media` | All five byte-identical |
| Lab logic, capture tool, verification tool | `ctest --preset dev -R '(^kinetra_dotio)\|(^kinetra_capture)\|(^kinetra_verify_impact$)' -j8` at the rebased head | No warning; 108 of 108 passed |
| Presentation | `ctest --preset graphics -L graphics -R '(kinetra_dotio_graphics\|kinetra_smoke:dotio)\|(kinetra_capture_smoke)' -j4` | No warning; 16 of 16 passed |
| Docs and copies | `check_docs.py`, `check_copies.py --base origin/main --term World --term partition --term renderer.h`, `git grep --recurse-submodules` for the old names | Links resolve; the remaining hits are dated design documents, Kinetra's ADR 0007 and Demo's own `renderer.h` |

### Step 4: the application

On `refactor/dotio-application`, built on `refactor/dotio-simulation` and rebased onto `main` at `10dd514`, #220's merge, whose tree is the same; Kinetra at `578cff6`.

| Check | Command | Result |
| --- | --- | --- |
| Recorded results after each commit | `kinetra_dotio_tests -tc='*fingerprint*,*characterization*,one seed and one command*'` | 3 of 3 passed after each of the four commits |
| Screenshots | `kinetra_capture <dir> dotio dotio-preview dotio-debug dotio-settings dotio-aids`, then `cmp` against `docs/media` | All five byte-identical |
| Lab logic, capture tool, verification tool | `ctest --preset dev -R '(^kinetra_dotio)\|(^kinetra_capture)\|(^kinetra_verify_impact$)' -j8` | No warning; 108 of 108 passed |
| Presentation | `ctest --preset graphics -L graphics -R '(kinetra_dotio_graphics\|kinetra_smoke:dotio)\|(kinetra_capture_smoke)' -j4` | No warning; 16 of 16 passed |
| Docs | `check_docs.py`, `git diff --check` | Links resolve |

### The goals

| Goal | Check | Outcome |
| --- | --- | --- |
| `Application`, `World` and `Enemy` each hold one responsibility, or order others | The steps' tables under *Design* | `Enemy` holds its body, AI state, bow and route; `Simulation` holds the window, the population and the order of an update, with crates, passing, projectiles, balance and streams in their own types; `Application` orders a frame. `Simulation::stream_enemies` stays one pass (*Open points*) |
| An enemy's state is a value | Step 2 | `EnemyState`, with `traits()` |
| No recorded result changes | The fingerprint and the characterization after every commit of every step; the Dotio screenshots after steps 3 and 4 | Unchanged throughout |
| Dotio's rule-free mechanisms named for this phase move to Kinetra | Step 1, Kinetra#107 | `OccupancyRaster`, `grid_cell` with `grid_cell_center`, `lead_angle` |

## Pull request

| Step | Lab | Kinetra |
| --- | --- | --- |
| 0. Safety net | [#216](https://github.com/SMB-M87/Kinetra-Lab/pull/216), merged: `test(dotio): shared world helpers and a recorded characterization with passing` | |
| 1. Mechanisms | [#217](https://github.com/SMB-M87/Kinetra-Lab/pull/217), merged: `refactor(dotio): the raster, the cell of a position and the lead angle from Kinetra` | [Kinetra#107](https://github.com/SMB-M87/Kinetra/pull/107), merged: `feat(simulation): a raster cell from a position and back, a lead angle and an occupancy raster` |
| 2. Enemy | [#219](https://github.com/SMB-M87/Kinetra-Lab/pull/219), merged: `refactor(dotio): an enemy's state as a value, its bow, and names that say what they mean` | |
| 3. Simulation | [#220](https://github.com/SMB-M87/Kinetra-Lab/pull/220), merged: `refactor(dotio): World is Simulation, and its crates, passing, projectiles, balance, streams and drawing apart` | |
| 4. Application | `refactor/dotio-application`: `refactor(dotio): Application orders a frame; its layers, menu rows, tick and trails apart` | |

Step 0's description:

> **Summary.** The first step of *Split Dotio's classes* (`docs/design/2026-11-30-dotio-classes.md`): a safety net before any class moves. Dotio's suites read and set an enemy's AI state, wake enemies and run the decision tick through one helper header, and a second recorded hash pins what the fingerprint leaves out. No logic changes.
>
> **Changes.** `labs/dotio/tests/include/dotio/testing/worlds.h` (target `kinetra_dotio_testing`): `fixture()`, `walled_world()`, `open_map()`, `carve()`, `cell_center()`, `wake()`, `decision_tick()`, `run()`, and `AiState` with `state_of`, `enter`, `move_by_state`, `decide_by_state`; `dotio_tests.cpp`, `passing_tests.cpp`, `presentation_tests.cpp` and the behavior benchmark use them instead of their copies. New case `a seeded game with passing and path wander reproduces its recorded characterization`: Hard, seeds 5 and 11, 30 seconds each, PASSING on, path wander; the hash also mixes routes, passing targets and events, arrows, bolts and crates, and the case requires each to occur. The design document, the roadmap item in *Now*, and Dotio's README.
>
> **Verification.** See the design document's *Verification*, step 0: 71 of 71 Dotio tests in `dev`, 14 of 14 graphics cases and the smoke run in `graphics`, no warning; the characterization failed before it was recorded, and a one-unit change of a passing margin fails it while the fingerprint passes.
>
> **Dependencies and merge order.** On `main` after #215. Steps 1 to 4 follow as their own pull requests.

## Open points

- An enemy's body shows its state's color only while it is invulnerable (Debug Mode with INVULNERABLE), and red otherwise but for a kamikaze (`draw_bodies` in the presentation since step 3); the PATHS swatches and the AI labels show the state colors in Debug Mode alone. Step 3 kept it, since following Debug Mode instead would change `dotio-debug.png` and the debug clip; whether the body should follow Debug Mode is for the user. Decided on 2026-11-30: it follows Debug Mode, a small fix with the captures rendered again; and `EnemyState` becomes a variant on `kinetra::StateMachine`, with Recover's memory kept between visits, in Dotio's step onto the refactor program's base ([program](2026-11-30-refactor-program.md#follow-up-round-after-dotios-split-merged)).
- `Simulation::stream_enemies` stays one function of about 110 lines: retiring, freezing and spawning share one pass whose order of random draws the fingerprint pins.
