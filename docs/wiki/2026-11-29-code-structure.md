# Code structure: engine moves, class splits and names

*Moved from [`docs/design/2026-11-29-code-structure.md`](https://github.com/SMB-M87/Kinetra-Lab/blob/053389ea082922c5bf76d7cd47861bcb477f57f9/docs/design/2026-11-29-code-structure.md) at commit 053389e.*

Status: implemented · Branch: `ccr-f145c072-fbwunm` (Lab) and `docs/engine-boundary` (Kinetra) for the plan and the rule; one `refactor/<topic>` branch per step in each repository, listed under [Design](#the-foundation) · Related: [ADR 0019](https://github.com/SMB-M87/Kinetra/blob/a312a547240437d026234d1756538aaa651368ee/docs/decisions/0019-mechanisms-without-game-rules.md), [Shared Lab duplication](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-29-shared-lab-duplication)

The user finds the code base fairly good, but some classes hold too many responsibilities. The user wants as much generic code as possible to move from Lab into Kinetra, readable code and good names, and a structure in which things are clearer and better arranged. The first phase of the earlier plan removed what the applications repeat. This document holds the survey for what follows, the decisions settled with the user, and the plan in phases. It is the one design document of the foundation's stack; each later phase writes its own.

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

[Directory guide](https://github.com/SMB-M87/Kinetra-Lab/blob/053389ea082922c5bf76d7cd47861bcb477f57f9/docs/design/README.md) · [Project overview](https://github.com/SMB-M87/Kinetra-Lab/blob/053389ea082922c5bf76d7cd47861bcb477f57f9/README.md) · [Documentation index](https://github.com/SMB-M87/Kinetra-Lab/blob/053389ea082922c5bf76d7cd47861bcb477f57f9/docs/README.md)

## Problem

Four read-only surveys on 2026-11-29, at Lab `978321f` and Kinetra `05890c8`, each read every header and source of its area: the shared Lab code with the launcher and the capture tool, Dotio, Demo, and i4sim. Line numbers are of that state. On the same state `cmake --build --preset dev` gave no warning and `ctest --preset dev -j4` passed 482 of 482 tests in 446 s.

### Classes that do too much

| Class | Size | Responsibilities | Where it does not cut cleanly |
| --- | --- | --- | --- |
| `dotio::Application` (`labs/dotio/include/dotio/application.h:82`) | 29 data members, 20 of them public; `advance` of 93 lines in the header | 9: run control, one game tick, snapshots for drawing, camera, activity window, view flags, menu rows, statistics, inspector selection | The snapshots are taken inside the tick loop; three test files copy the tick's order |
| `dotio::World` (`labs/dotio/include/dotio/world.h:27`) | 29 data members, 41 public functions | 10: entities and pools, terrain window, population and spawning, props, enemy step and neighbor index, passing, projectiles and combat, balance, random streams, drawing | A terrain shift rewrites every other group; retiring, spawning and freezing share one pass whose order of random draws the fingerprint pins |
| `dotio::Enemy` (`labs/dotio/include/dotio/entities/enemy.h:19`) | 34 data members, 36 public functions | 7: state machine, weapon counters, perception, movement and separation, contact combat, lifetime, drawing | The state is known by comparing addresses, so label, color and force per state are chains of conditions in 7 places |
| `demo::Scene` (`labs/demo/include/demo/world/scene.h:33`) | 26 data members, 42 public functions; code in `scene.cpp` and `scenarios.cpp` | 10: body store, construction and layouts, terrain streaming and population, navigation, player walking, camera, selection and commands, steering per tick, passing, showcase script | `kinetra::World` cannot remove a body, so `Scene` keeps movers first and rebuilds the world on every terrain change; that renumbering reaches 9 other members |
| `demo::Application`, `DebugPanel`, `Showcase`, `Agent` | 10, 13, 14 and 16 data members | Gravity and the layers are stored three and two times and kept alike through "toggles" per frame; `Showcase` holds three scripts behind a kind; `Agent` holds five activity flags | |
| i4sim `MotionStep` (`labs/i4sim/include/i4sim/simulation/detail/motion_step.h:25`) | 32 data members; `resolve_contacts` of 134 lines | 7: tick order, RIGHT OF WAY adapter, route following, neighbor query, steering per profile, integration with SAFETY STOP, contacts | `integrate` mixes five concerns; the contact code shares buffers with the neighbor query |
| i4sim `Simulation` and `SimulationCore` | 58 member functions each; the core has 22 data members | `Simulation` forwards every function in one line; the core forwards 39 of them again | Every query is written three times; `simulation.h` is the facade and the data model, so every detail header includes it; `simulation_tests.cpp` includes ten detail headers |
| i4sim `FactoryController` (`labs/i4sim/include/i4sim/controller.h`) | 19 data members; 214 of 553 lines build menu rows | 9: blueprint lifecycle, message, keys, pointer, camera, pause, setting edits, menu rows, frame pacing | |
| Capture `Tour` (`tools/capture/include/capture/tour/tour.h:50`) | 28 data members, 35 public functions | 5: launcher loop, synthetic input, human timing, video compositor, overlay locator | `Stage` repeats three of them |

Functions above the conventions' 60 lines, the longest first: Dotio's `render` 205, Demo's `render` 171, capture's `demo_chapter` 145, i4sim's `resolve_contacts` 134, capture's `i4sim_chapter` 117, Dotio's `stream_enemies` 115, `Grid::terrain_cell` 107 and i4sim's `main` 107, `Enemy::spatial_partitioning` 99, `Application::advance` 93, Demo's `maze` 87, and 14 more between 61 and 83 lines.

### Mechanisms without game rules that live in Lab

| Group | What | Evidence |
| --- | --- | --- |
| Three copies | Run control around `TickClock`: pause, single tick, rate, tick cap, and a blend of 1 while paused | `labs/dotio/include/dotio/application.h:353-362`, `labs/demo/src/application.cpp:97-117`, `labs/i4sim/src/simulation/simulation_core.cpp:167-208` |
| Three copies | The poses before and after the last tick, blended for drawing | `labs/dotio/include/dotio/application.h:241-250`, `labs/demo/src/application.cpp:121-133`, i4sim's `Mover::previous_position` |
| Many copies | A uniform value from the raw bits of a seeded `std::mt19937`, the same on every standard library | `labs/dotio/include/dotio/math/random.h:12`, five times in Demo, twice in the capture tool; Kinetra has none |
| Shared, rule-free | About half of `labs/shared`: `ScopedCameraShift`, `layer_row`, `add_sections`, `without_keys`, `ModalPause`, `route_start`, `rows_while_shown`, `timed_ticks`, `draw_line_start`, `draw_vector_start`; with a label or number as a parameter also `ZoomControl`, the inspector's layout and `draw_route` | `labs/shared/include/kinetra_lab/` |
| Two users, small | Seconds to whole ticks (`ticks_in`, `steps_in`), pixels to a world length (four times), camera pan with a frame-time cap (three times), a fixed box or circle `Body`, a box swept along a polyline (five loops), a position to a raster cell and back (six times in Dotio), an intercept point (Dotio and the capture tool) | Demo `scene.cpp:35`, i4sim `step_motion.cpp:22`, and the rows of the surveys |
| Capture tool | One launcher frame with supplied input and time, a synthetic input device (written by hand 74 times in Lab's tests and 24 times in Kinetra's), the screen point of a menu or settings row | `tools/capture/src/tour/tour.cpp:145-163`, `tools/capture/src/stage.cpp:120-200` |
| One user | i4sim's `overlapping_pairs`, `BorderCandidates`, `fitting_goal`, `LabelStack`, the clip of a box move with a gap; Demo's chunk cache; Dotio's raster and planner kept in step | Rule-free, but shaped by the one application that uses them |
| Gaps in the engine that an application fills by hand | Removing a body, sleeping bodies, rotated obstacles in reciprocal avoidance, `steer` combined with `avoid_collisions`, a route follower that keeps its own state, contact events, `Navigation`'s index cell fixed at 4 | Demo `scene.cpp:203-281`, `:45-68`, `:549-561`; i4sim `routing.cpp:156-194` |
| Replaced by the engine, with a changed result | Dotio's neighbor hash against `SpatialGrid`, its entities against a held `kinetra::Body`, its `Route` against `route_target` | The fingerprint depends on the neighbor order and on the order of floating-point operations |

What stays in Lab by the [boundary rule](https://github.com/SMB-M87/Kinetra/blob/a312a547240437d026234d1756538aaa651368ee/AGENTS.md#architecture-boundaries): labels, key bindings, tuning values, world generation, AI decisions, combat, spawning, the factory's traffic, production and parking rules, and the shape of the `--inspect` trace. The four i4sim files that share a name with an engine header (`make_way`, `stall_detector`, `traffic`, `predictive_passing`) add only such policy on top of the engine type.

### Names

- **One role, three names.** The headless world is `demo::Scene`, `dotio::World` and i4sim's `Simulation`; `dotio::World` also collides with `kinetra::World`, the physics world.
- **One thing, several words.** Tick, step and update; path and route; entry, row and menu for a `DebugEntry`; `ups`, `updates_per_second`, `update_rate` and "ticks per second"; active, awake, dormant, sleeping and asleep for one agent state; collisions and contacts; held and blocked.
- **One word, several things.** "Partition" (four meanings in Dotio), "world" (three), "recovery" (four in i4sim), "scenario" and "showcase", "frame" in the capture tool.
- **Names that say something else.** `Enemy::debug` means invulnerable; `countdown_` counts up; `ammo_` counts arrows fired; `apply_force(force, mass)` ignores the mass; i4sim's `force` is an acceleration limit; `MotionStep` and `StepMotion` are two unrelated types; `Mover::goal` is who chose the goal; `Tracker` is a pool; `DebugPanel` is no panel; `Showcase` is a script; `route_start` clips to a radius; `under_bodies.h` draws over a body.
- **Names that are contracts.** `--variant`, the blueprint value `experimental_rvo`, the summary's `blocked`, the menu's PATH against the inspector's ROUTE, the CTest prefix `kinetra_i4sim` for the simulation suite.

### The safety net

| Area | Pinned | Not pinned |
| --- | --- | --- |
| Dotio | A fingerprint of 1,800 ticks at seed 42 (`labs/dotio/tests/dotio_tests.cpp:681`) | Passing, projectiles, props and routes are not in the hash; the tests set up worlds by writing fields directly |
| Demo | Four crowd fingerprints, terrain with reciprocal avoidance only | Legacy steering, every authored scenario, passing, the player's route, teleport, gravity; eviction of a selected agent |
| i4sim | Ten golden and ten pressure fingerprints; the standard sweep of 400 runs outside CTest | Contact resolution (every golden records no contact), RIGHT OF WAY and MAKE WAY |
| Capture tool | The whole tour played, by hand | |

### Found on the way

- `Tour::step` renders the first frame of a new session without advancing it, where `run_launcher` advances first (`tools/capture/src/tour/tour.cpp:147-159`, `external/Kinetra/src/runtime/launcher.cpp:353-364`). Read, not run.
- i4sim's `core.h:62-66` describes `configure_motion` otherwise than the code does; Dotio's README and the roadmap call `route_target` missing while Kinetra has it.
- Dead code proven by a search: three members of `TrackerData`, the virtual functions of Dotio's entity bases, `Tour::right_click` with its flags, `kinetra::ZoomRow`, i4sim's `mover_status`, and about twenty smaller items.

## Goals and non-goals

Goals of the whole work, which the phases reach together:

- Every class of the first table holds one responsibility, or is a thin class that orders others.
- A mechanism without game rules that is an engine topic exists once, in Kinetra ([ADR 0019](https://github.com/SMB-M87/Kinetra/blob/a312a547240437d026234d1756538aaa651368ee/docs/decisions/0019-mechanisms-without-game-rules.md)).
- One word per concept across Lab and Kinetra, and names that say what a thing means.

Goals of the foundation, the phase this document designs:

- The mechanisms of the first five rows of *Mechanisms without game rules that live in Lab* live in Kinetra, with a `///` contract and their own engine tests, and Demo, Dotio, i4sim and the capture tool use them; no copy stays behind.
- No behavior changes: every golden, fingerprint and characterization test passes without a recorded line changing, and the 482 tests of the baseline pass after every step.
- The boundary the user chose is a rule that later sessions follow: an ADR, and the rule in both `AGENTS.md`.
- The later phases are roadmap items in both repositories.

Non-goals:

- Splitting a class: the later phases. The foundation only takes out of a class what moves to the engine.
- A changed recorded result: a replacement that changes one is a pull request of its own after the split of its application (*Decisions*).
- Command-line options, JSON fields of blueprints, sweeps and `summary.json`, CTest names, units and timing: they stay as they are.
- Coroutines, and a base class that fixes a session's frame order: decided on 2026-11-29 ([Shared Lab duplication](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-29-shared-lab-duplication#decisions)).
- New features in the applications.

## Decisions

Carried over from 2026-11-29 and not asked again: no coroutines; templates only where they remove demonstrated duplication; the shared session steps are free functions; Kinetra's pull request merges before Lab's; i4sim's own classes come after the convergence stack.

Settled with the user on 2026-11-29, in rounds, after the surveys of *Problem*.

| Decision | Choice | Why |
| --- | --- | --- |
| Order: what comes first | The foundation: the mechanisms that the applications share move to Kinetra and all three applications use them; the classes follow per application | As recommended. Chosen over Dotio first, as the roadmap had it, which splits the tick loop and touches it again when it moves, and over a rename pass first, part of which would rename code that then moves or goes |
| Threshold for a move to Kinetra | Everything without game rules, also with one user | **Differs from the recommendation**, which was two users or an addition to an existing engine type. Chosen over that and over proven duplication only. The engine grows by roughly 55 functions and types; a piece shaped by its one application is made general first |
| How far "everything" reaches | Engine topics only: simulation, view, runtime and launcher. Command-line numbers, the program's path, JSON readers, the PNG writer and test helpers stay in `labs/shared` | **Differs from the recommendation**, which also moved the command line, the path and the test helpers, without a new library. Chosen over that and over optional targets for JSON and zlib. Kinetra stays an engine and gets no new dependency |
| A recorded result that changes when a Lab mechanism is replaced by the engine's | Allowed, each in a pull request of its own after the split of its application, with the results before and after compared; the user approves the new recording | As recommended. Chosen over no recorded result changing, which keeps Dotio's own neighbor index, entities and route, and over replacing during the split, where a changed result has more than one possible cause |
| Existing public API of Kinetra | May change: a name or header may be renamed, split or removed, with Lab and the consumer test following in the same stack | As recommended. Kinetra is at 0.1.0 and the known consumers are Lab and its own consumer test. Chosen over additions only and over a deprecated old form kept for a time |
| Gaps in the engine that an application fills by hand | Each addition is a Kinetra pull request of its own, in the phase of the application that needs it | As recommended. Chosen over body removal alone and over no new feature, which leaves `Scene` rebuilding the world in one class |
| i4sim in the foundation | i4sim adopts the shared mechanisms; `MotionStep`, `Simulation` and the traffic rules wait for the convergence stack | As recommended. Chosen over i4sim waiting altogether, which keeps its copy, and over splitting its classes now, which reverses the decision of the same day |
| Where the new boundary is recorded | An ADR in Kinetra, and the rule in the `AGENTS.md` of Kinetra and of Lab, each in a docs-only pull request | As recommended. Chosen over the rule alone, which loses the reason, and over this document alone, which no later session reads at the start of a task |
| Pace of the foundation | The agent builds, verifies, opens and merges each step under the merge rule and goes on to the next; the user checks afterwards | As recommended. Chosen over waiting for the user after every step and over the first step alone with the rest as roadmap items |
| Lab branches | A branch per step in Lab, `refactor/<topic>`, with the pull requests stacked; the session's own branch `ccr-f145c072-fbwunm` carries this document, the roadmap and the rule | **Differs from the recommendation**, which was one Lab branch that starts again from `main` after each merge. The user allowed the extra branches on 2026-11-29, so a step does not wait for the merge of the one below |
| The foundation's fifth step: one launcher frame, a synthetic input device, the place of a menu row | Out of the foundation, into the phase that splits the capture tool's `Tour` and `Stage`; decided on 2026-11-30 | As recommended. Chosen over building it now with the tour's frame made the launcher's, which moves every picture of a tour's session by one frame, and over moving the input and the row place alone, which leaves the copy of the launcher's frame. The mechanisms have one user outside the tests, the capture tool, and its phase rebuilds the classes that hold them |

## Design

### Phases

| Phase | What | Where it is planned |
| --- | --- | --- |
| 0 | This document, the roadmaps, ADR 0019 and the rule in both `AGENTS.md` | Docs-only pull requests from `docs/engine-boundary` (Kinetra) and `ccr-f145c072-fbwunm` (Lab) |
| 1 | The foundation: the mechanisms that the applications share move to Kinetra | Below; merged on 2026-11-29 and 2026-11-30 |
| 2 | Dotio: `Application`, `World`, `Enemy` | Roadmap *Later* |
| 3 | Demo: `Scene`, after body removal in the engine | Roadmap *Later* |
| 4 | The capture tool: `Tour` and `Stage`, with the launcher frame, the synthetic input device and the place of a menu row that the foundation planned as its fifth step | Roadmap *Later* |
| 5 | i4sim: `MotionStep`, `Simulation`, `FactoryController`, after the convergence stack | Roadmap *Later* |
| 6 | The engine: `Runtime::Impl`, `World::step`, `debug_view.h` | Kinetra's roadmap |
| Apart | Replacements that change a recorded result, each approved by the user | Roadmap *Later*, after the phase of their application |

Each phase after the foundation gets its own design document and its own decision round.

### The foundation

Four steps; a fifth was planned and moved to the capture tool's phase (*Decisions*). Each is a pull request in Kinetra and one in Lab that uses it, on a branch of the same name in both, stacked on the step below. The names are proposals until the code exists; a piece gets its good name at the move.

| Step | Branch | Moves to Kinetra | Lab then uses it in |
| --- | --- | --- | --- |
| 1. Numbers and time | `refactor/seeded-random` | Uniform values from the raw bits of a seeded `std::mt19937` (a value in [0, 1), a value in a range, an index), in a new `simulation/random.h`; seconds to whole ticks, at least one, beside `TickClock` | Dotio's `math/random.h`, Demo's five copies, the capture tool's two, Demo's `ticks_in`, i4sim's `steps_in` |
| 2. The tick loop | `refactor/run-control` | `RunClock`, a `TickClock` the user can pause and step: the ticks of a frame from a `RunMode` (running, paused, single tick), the rate, a blend of 1 unless the last frame ran, and the signal that a run resumed. The poses before and after the last tick stay in the applications ([below](#what-stayed-as-it-was)) | `dotio::Application::advance`, `demo::Application::advance`, `SimulationCore::advance` |
| 3. Menu, input and camera | `refactor/shared-view-helpers` | From `labs/shared`: sections of a debug menu (`DebugFolds::sections`), the layer row with a swatch (`debug_layer`), input without keys, the pause of a modal panel (`ModalPause`), the camera shift, the zoom row (`ZoomControl`, with the label as an argument), entries only while the menu shows, the timing of a frame's ticks, the inspector's layout (with the strip at the bottom as an argument), a polyline clipped to a radius and the drawing of a route, a line and an arrow, the label and depth of each row | The three debug menus and sessions, the three renderers, the capture tool |
| 4. Camera lengths | `refactor/camera-lengths` | The world length that a number of pixels covers at the camera's zoom (`Camera2D::world_length`), and the distance a camera pans in a frame at a speed in pixels, with a cap on a long frame (`pan_step`) | i4sim's world view and controller, Demo's renderer, Dotio's presentation and ghost camera |

What stays in `labs/shared` after step 3 is Lab's policy, 255 lines of the 551 it held: the labels of its rows (`zoom_entry`, `ups_entry`, `add_run_rows`), the WASD binding, the limits of UPS, the share of a frame for ticks, the width of a route line with `draw_route`, the strip for the statistics lines, the settings rows, the `--inspect` trace, the number parser and `kinetra_lab::Session`.

### What stayed as it was

Read again for a step, parts of the plan did not hold:

- **Most of the geometry of step 4, and the rows and layers of the applications** (planned as steps 3b and 4). Each candidate was read again at its call sites, and each belongs to the phase of its application:
  - *A box swept along a polyline, and a box body over an area*: the loops sit in i4sim's `traffic.cpp`, `make_way.cpp`, `goals.cpp` and `routing.cpp`, the traffic rules that wait for the convergence stack (*Decisions*).
  - *A position to a raster cell and back, and an intercept point*: Dotio's forms differ in their arithmetic from what `CollisionGrid` and the capture tool compute, and both lie under the seeded fingerprint.
  - *A fixed box or circle body*: Demo's scenario builders and its test helpers are the users; i4sim's `box_over` leaves the shape at its default, so it is not the same builder.
  - *Menu rows that write through a setter and one number format*: i4sim's controller is the one user.
  - *A layer set with parts*: i4sim has one; Demo keeps a struct of flags and Dotio public flags and an array. Making them one set changes how both store their layers, which their phases do with the split of `DebugPanel` and `Application`.
  What two applications wrote alike stays in step 4: the world length of a number of pixels, and the pan step.

- **The poses before and after the last tick** (step 2). The blend is `kinetra::lerp`, which Demo and i4sim call and Dotio writes out. What each application adds is its own rule for when a pose is stale, and the three rules differ: Demo draws position and angle exactly as soon as either changed since the tick, Dotio compares a position with the world's offset added and takes the offset off again, and i4sim keeps one earlier position per mover and no later one. A shared function for one field would change Demo's joint test, and a container for two vectors of snapshots would hide no rule.

### Method

- **One refactoring per commit**, named in its message, built and tested before the next (`refactor` skill). A refactoring commit changes no behavior; a bug found on the way is reported under *Open points*, not fixed in passing.
- **The engine first, then the use.** A step's Kinetra commits add the mechanism with its contract and tests; its Lab commits replace each copy by a call, one application per commit.
- **The same bits.** A mechanism that a recorded result depends on moves with its arithmetic unchanged: the same operations in the same order. The step compares the recorded lines before and after, and no line may differ.
- **Made general where it had one user.** A tolerance bound to an application's unit becomes an argument, and the engine test runs the mechanism translated and at another scale of world units ([lesson](https://github.com/SMB-M87/Kinetra/wiki/Review-lessons#code), Kinetra#64).
- **Names.** One word per concept: tick, not step or update; route, not path; entry for a `DebugEntry`; contact, not collision. A name that is a contract (an option, a JSON field, a label, a CTest name) is not changed in this phase.
- **Every copy of a changed name** is searched with `check_copies.py` and `git grep --recurse-submodules`, as [Verification in Lab](https://github.com/SMB-M87/Kinetra-Lab/blob/053389ea082922c5bf76d7cd47861bcb477f57f9/AGENTS.md#verification-in-lab) says.

## Affected areas

Phase 0: `docs/design/`, `docs/roadmap.md`, `AGENTS.md` and the `external/Kinetra` pointer in Lab; `docs/decisions/`, `AGENTS.md`, `docs/conventions.md` and `docs/roadmap.md` in Kinetra.

The foundation, by step; each step fills in its files when it is built:

- Kinetra: new headers under `include/kinetra/simulation/`, `view/` and `runtime/` with their sources and tests, and additions to `clock.h`, `camera.h`, `input.h`, `debug_menu.h`, `debug_view.h`, `inspector_view.h`, `collision_grid.h`, `physics.h`, `math.h` and `launcher.h`; the module guides and the engine contract pages; the external-consumer test where a public name changes.
- Lab: `labs/shared/include/kinetra_lab/` (headers shrink or go), the logic and presentation of Demo, Dotio and i4sim where they hold a copy, `tools/capture/`, the tests that use a moved helper, the module READMEs, `docs/launcher-overlays.md`, `tools/verify/impact.md` and the functionality index in `AGENTS.md`.
- Public API: additions to Kinetra, and changes of existing names where a move asks for one, each named in the pull request that makes it.
- Media: none expected, since nothing drawn changes; a step that changes a capture refreshes it.

## Test plan

Level: **Full** for every step of the foundation (public engine headers, presentation code, the pointer). Phase 0 is the Docs level.

| Goal | Scenario | Check |
| --- | --- | --- |
| A moved mechanism does what its contract says | Ordinary use, the edges of its arguments, invalid input; for geometry also translated and at another scale | New cases in Kinetra's suites, per step; each fails when its rule is left out |
| The applications behave as before | Every seeded run of Demo, Dotio and i4sim | The golden, pressure, contact, fingerprint and characterization suites, with no recorded line changed; the 482 tests of the baseline |
| Each application uses the engine's mechanism | The run control, the menus and the drawing of each application | Each application's own cases for pause, single tick, UPS, the menu rows and routes, unchanged; the three `*_graphics` suites and the smoke runs in CI |
| No copy stays behind | The names of the removed copies | `git grep --recurse-submodules` for each removed name finds only this document and history |
| The capture tool still records | Every scene and the tour's scripts | `kinetra_capture` in `dev`, and `kinetra_capture_smoke` with the graphics suites in CI, for every step that touched what the tool calls (steps 1 and 3) |

The gaps of *The safety net* do not guard the foundation's moves, which leave the classes as they are; they are closed with characterization tests in the phase that splits the class they guard.

## Review

Each step records the author's review of its own diff, against the branch below it.

### Step 1: numbers and time

| Finding | Resolution |
| --- | --- |
| Demo's `ticks_in` and i4sim's `steps_in` are not one function: Demo rounded a float quotient `seconds / dt`, i4sim rounds a double product `seconds * rate`. Over 900,000 tried step lengths the two differ in 35, by one tick, where the quotient lies within float rounding of a half (0.33 s at a step of 1/250 s gives 83 against 82) | The engine holds i4sim's form, which is exact for i4sim. Demo calls it with `1 / dt`: both forms give 40, 480 and 120 ticks at Demo's fixed tick of 1/120 s, and 20, 240 and 60 at the 1/60 s of its tests. Demo does not run another tick length. Named in the commit |
| `uniform_index` throws for a count below one, where Dotio's `index` drew and returned -1 | Both call sites pass a count that is positive: the candidate list is checked for empty one line above, and the other count is a constant |
| `steps_in` gave a wrapped count near 2^64 for a negative duration; `ticks_in` gives one tick | No caller passes a negative duration: the durations are constants, and `FlowMetrics` refuses a `stuck_seconds` that is not positive. i4sim's contract did not name the case |
| `uniform_between` would change the rounding of `0.6f + unit() * 1.8f`, since `2.4f - 0.6f` is not `1.8f` | Demo's terrain keeps that form on `uniform_unit`. `uniform_between` replaces a copy only where the bounds are small whole numbers, or where the old code already computed `low + unit * (high - low)` |
| With `random.h` gone, Dotio's `math/` held one file, against the directory rule | `cell.h` and `cell.cpp` moved to `navigation/`, in a commit of their own; the namespace `dotio::math` stays until the Dotio phase |
| doctest prints both operands of a comparison, and a generator prints its whole state, which does not even compile without `<ostream>` | The three generator comparisons are evaluated before the assertion |
| The consumer test's new exit code 24 was taken | 26 |

Checked without a finding: the order of draws (every replaced pair of draws sits in a braced initializer, which evaluates left to right, as before); that each engine function takes one draw, which the tests assert; the capture tool's `x / 2^23 - 1` against the engine's `x / 2^24 * 2 - 1`, both exact in a float.

### Step 2: the tick loop

| Finding | Resolution |
| --- | --- |
| The three applications did not treat a pause alike. Demo and Dotio kept advancing their `TickClock` while paused and threw the ticks away, so the fraction of a tick left over after a pause depended on the length of the pause; i4sim did not advance its clock while paused | `RunClock` lets no time pass while paused, as i4sim did. In Demo and Dotio the first tick after a resume can therefore come up to one tick length (8 or 17 ms) earlier or later than before. The ticks themselves, and every seeded run, are the same; no test and no recorded run pauses between ticks. Named in both commits |
| Dotio ran its tick loop while paused, as many times as ticks were due, only to write the player's `heading` | `heading` is read in `Player::update` alone, which runs in a tick, after the loop has set it again. The paused write went with the loop's `continue` |
| Demo and Dotio did not take the first frame of all for a resume; i4sim did (`resume_pending_` started true) | `RunClock::resumed()` is true for the first running frame of all. Demo and Dotio then start their snapshots from the current poses in their first frame, where they had none; both draw the exact state either way |
| i4sim sets its rate again on every `updates_per_second()`, also to the rate in effect, and that starts from the last tick; Demo and Dotio pass their UPS in every frame and must not restart | Two functions: `rate()` restarts as `TickClock::rate()` does, `follow_rate()` changes nothing for the rate in effect |
| `interpolation()` is one unless the last `advance()` ran. i4sim's own test was `running()`, so a caller that started a run and drew before the next `advance()` got the clock's fraction and a blend behind the state shown | Kept: the exact state is what that frame should show. i4sim's session advances before it draws, so its frames are as before |
| A changed UPS starts Demo's and Dotio's clock from the last tick, but leaves the snapshots, so the frame after it draws the movers a tick back; i4sim settles its previous positions for this | Not fixed here: a refactoring step changes no drawing. Under *Open points* |
| The first case compared `run.ticks()` with a sum that held `run.ticks()` itself | The case keeps the returned count and compares both with it |

Checked without a finding: that an invalid frame time still throws in a paused frame of Demo and Dotio, as their clock did (`RunClock::advance` checks it in every mode, before it changes anything); that a single tick still runs with a tick limit of zero; Dotio's `float(steps * tick_seconds)`, which is `0.f` for no steps as the old branch gave.

### Step 3: menu, input and camera

| Finding | Resolution |
| --- | --- |
| The step as planned held two kinds of code: the helpers of `labs/shared`, which move as they are, and code that each application holds in its own shape (menu rows through a setter, a layer set with parts, camera pan, pixels to a world length), which must be made general first | Split: this step moves the helpers of `labs/shared`. The rest was read again for step 4: what two applications wrote alike is step 4, and the rest goes with its application's phase ([What stayed as it was](#what-stayed-as-it-was)) |
| Three helpers carried a value of Lab: `ZoomControl` the label "ZOOM" and the rule above its row, the inspector's layout the 70 pixels of Lab's statistics lines, `draw_route` the width of 2.5 pixels | Each is an argument in Kinetra. Lab keeps the values: `kinetra_lab::zoom_entry`, `statistics_space`, and `draw_route` with `route_line_pixels` |
| `route_start`, `draw_line_start` and `draw_vector_start` read as "begin", while they clip to a radius; `rows_while_shown` returned entries; `DebugRow` stood beside `DebugEntry` | Named at the move: `polyline_within`, `draw_debug_line_within`, `draw_debug_arrow_within`, `entries_while_visible`, `DebugRowLabel` |
| `under_bodies.h` drew over a body, against its name, and `inspector.h` and `camera.h` held nothing of Lab | The three headers are gone; `route.h` holds Lab's route width, its `draw_route` and the convention of drawing a body's own lines over it |
| `ScopedCameraShift` and the inspector's area had no test | Kinetra has one for each; the moved route geometry also runs away from the origin and at a scale of 1000 |
| `add_sections` called a section's missing function and crashed | `DebugFolds::sections` throws `std::invalid_argument` before it appends a heading |
| `without_keys` was first inserted above `Input` in its header | The build caught it; it stands below the struct |

Checked without a finding: the arithmetic of the inspector's area (the same expressions with `bottom_space` for 70 and `inspector_margin` for 8); that `labs/shared`'s logic headers stay headless (`debug.h` and `input.h` include only `kinetra/view/`), while `route.h` now needs the runtime and is included by presentations only; every call site, which the compiler checks, since each old name is gone.

### Step 4: camera lengths

| Finding | Resolution |
| --- | --- |
| The plan's fourth step, small geometry, and the rows and layers left from step 3 did not survive a second reading at their call sites | Listed under [What stayed as it was](#what-stayed-as-it-was), each with the phase it goes to. The step holds what two applications wrote alike |
| Dotio's ghost camera panned at a bare `400.f` with a bare `0.1` | `Application::ghost_pan_pixels_per_second`; the cap of a tenth of a second is `pan_step`'s default |
| Demo pans in world units per second, not in pixels | Left as it is: another rule, and one user |

Checked without a finding: the arithmetic of both functions against every replaced expression (`pixels / pixels_per_unit`, and `float(min(elapsed, cap)) * speed / pixels_per_unit` in that order).

## Verification

### Step 1: numbers and time

Kinetra's code at `331d657`, which its branch head `89ab8da` changes only by the merge of `main` and a roadmap line, and Lab's `refactor/seeded-random`, on the cloud machine (GCC 13.3, four threads), 2026-11-29.

| Check | Command | Result |
| --- | --- | --- |
| Baseline before the step | `cmake --build --preset dev`, `ctest --preset dev -j4` at `978321f` | No warning; 482 of 482 passed |
| Kinetra, `dev` | `cmake --build --preset dev`, `ctest --preset dev -j4` in `external/Kinetra` | No warning; 411 of 411 passed, 5 of them new |
| The new engine cases fail without their rule | `ticks_in` without its floor of one tick; `uniform_unit` from 25 bits | 4 of the 5 cases failed (`ticks_in(0.05, 1)`, `ticks_in(-3, 60)`, the first value of a default generator, `signed_unit < 1`); all pass with the rules |
| External consumer | `cmake -S tests/consumer -B build-consumer -DCONSUMER_GRAPHICS=ON`, build, `./build-consumer/consumer` | Exit 0 |
| The two forms of whole ticks | A scratch program over the steps 1/n for n to 100,000 and 0.00001 to 2 s, for 0.33, 4 and 1 s | 35 of 900,000 differ, none at 1/60 or 1/120 s |
| Dotio | `ctest --preset dev -R '^kinetra_dotio:'` | 56 of 56 passed, the seeded fingerprint unchanged |
| Demo | `ctest --preset dev -R '^kinetra_demo' -LE soak` | 100 of 100 passed, the four crowd fingerprints unchanged |
| Whole branch, `dev` | `cmake --build --preset dev`, `ctest --preset dev -j4` | No warning; 482 of 482 passed in 438 s, the soak, golden, pressure, contact, fingerprint and characterization suites included |
| No recorded line changed | `git diff 978321f...HEAD -- '*tests*'` | No test file changed in Lab |
| No copy left | `git grep -n -E '16777216\|8388608\|[^_]signed_unit\|math::unit\|math/random' -- labs tools launcher` | No hit |
| Format, docs | `clang-format --dry-run --Werror` on the changed files of both repositories; `check_docs.py` in both | Clean; all links resolve |

Not run here: the graphics suites, the `headless` preset and the `windows` job. The step is at the Full level only when the pull requests' checks pass.

CI on 2026-11-29: [Kinetra#96](https://github.com/SMB-M87/Kinetra/pull/96) passed `linux` and `checks`; [#197](https://github.com/SMB-M87/Kinetra-Lab/pull/197) passed `linux`, `windows` and `checks` on its head `1cb4d01`. Both merged.

### Step 2: the tick loop

Kinetra's code at `8bf55db`, which its branch head `eff7240` changes only by pages and the merge of `main`, and Lab's `refactor/run-control`, on the cloud machine, 2026-11-29.

| Check | Command | Result |
| --- | --- | --- |
| Kinetra, `dev` | `cmake --build --preset dev`, `ctest --preset dev -j4` in `external/Kinetra` | No warning; 417 of 417 passed, 6 of them new |
| The new engine cases fail without their rule | Time passing while paused; `resumed()` never set; `follow_rate()` always restarting | 1, 2 and 1 of the 6 cases failed; all pass with the rules |
| Demo | `ctest --preset dev -R '^kinetra_demo' -LE soak` | 100 of 100 passed, with the cases for the tick limit, a single step, a pause without replayed time and the drawn poses unchanged |
| Dotio | `ctest --preset dev -R '^kinetra_dotio'` | 64 of 64 passed, the seeded fingerprint and the case for UPS, tick limit and single tick unchanged |
| Whole branch, `dev` | `cmake --build --preset dev`, `ctest --preset dev -j4` | No warning; 482 of 482 passed in 432 s, the soak, golden, pressure, contact, fingerprint and characterization suites included |
| No recorded line changed | `git diff origin/main...HEAD -- '*tests*'` | No test file changed in Lab |
| No copy left | `git grep -n -E 'was_paused_\|resume_pending_\|kinetra::TickClock' -- labs tools launcher` | No hit |
| Format, docs | `clang-format --dry-run --Werror` on the changed files of both repositories; `check_docs.py` in both | Clean; all links resolve |

Not run here: the graphics suites, which hold the sessions' frame loops, the `headless` preset and the `windows` job.

CI on 2026-11-29: [Kinetra#97](https://github.com/SMB-M87/Kinetra/pull/97) passed `linux` and `checks`; [#198](https://github.com/SMB-M87/Kinetra-Lab/pull/198) passed `linux`, `windows` and `checks` on its head `42c8684`. A `checks` run on the commit before it failed because the next push cancelled its `linux` job. Both merged on 2026-11-30.

### Step 3: menu, input and camera

Kinetra's `refactor/shared-view-helpers` at `3aedc36` and Lab's branch of the same name, on the cloud machine, 2026-11-30.

| Check | Command | Result |
| --- | --- | --- |
| Kinetra, `dev` | `cmake --build --preset dev`, `ctest --preset dev` in `external/Kinetra` | No warning; 435 of 435 passed, 18 of them new: 14 cases from Lab's shared suite and 4 written for this step (the camera shift, the labels of a menu's rows, the route geometry away from the origin, the inspector's area) |
| External consumer | `cmake --build build-consumer`, `./build-consumer/consumer` | Exit 0, with the three new headers included |
| Whole branch, `dev` | `cmake --build --preset dev`, `ctest --preset dev -j4` | No warning; 469 of 469 passed in 345 s: the 482 of the step before, less the 13 cases that moved to Kinetra |
| No copy left | `git grep -n -E 'kinetra_lab::(ScopedCameraShift\|without_keys\|ModalPause\|ZoomControl\|layer_row\|add_sections\|DebugRow\|debug_rows_of\|rows_while_shown\|timed_ticks\|inspector_area\|inspector_left\|inspector_graph_scale\|draw_inspector\|route_start\|draw_line_start\|draw_vector_start)'` | No hit in code or in a page outside this document |
| Recorded lines | `git diff origin/main...HEAD -- '*tests*'` | Four test files changed only in the names of the moved helpers; Lab's shared suite lost 13 cases to Kinetra, and its zoom case now checks `zoom_entry`, Lab's label and rule |
| Format, docs | `clang-format --dry-run --Werror` on the changed files of both repositories; `check_docs.py` in both | Clean; all links resolve |

Not run here: the graphics suites, which draw with the moved helpers and hold the sessions that call them, the `headless` preset and the `windows` job. The drawing helpers have no window-free case; CI's graphics run is their check.

CI on 2026-11-30: [Kinetra#98](https://github.com/SMB-M87/Kinetra/pull/98) passed `linux` and `checks`; [#200](https://github.com/SMB-M87/Kinetra-Lab/pull/200) passed `linux`, with the graphics suites that draw with the moved helpers, `windows` and `checks` on its head `46c73fe`. Both merged.

### Step 4: camera lengths

Kinetra's code at `fd88c35`, which its branch head `b1f9266` changes only by the merge of `main` and a roadmap line, and Lab's `refactor/camera-lengths`, on the cloud machine, 2026-11-30.

| Check | Command | Result |
| --- | --- | --- |
| Kinetra, `dev` | `cmake --build --preset dev`, `ctest --preset dev` in `external/Kinetra` | No warning; 437 of 437 passed, 2 of them new |
| Whole branch, `dev` | `cmake --build --preset dev`, `ctest --preset dev -j4` | No warning; 469 of 469 passed in 336 s |
| The pan and the controller | `ctest --preset dev -R '^kinetra_i4sim_controller\|^kinetra_dotio:'` | Passed, with the cases for the pan keys and the ghost camera unchanged |
| No copy left | `git grep -n 'screen_pixels' -- labs tools` | No hit |
| Format, docs | `clang-format --dry-run --Werror` on the changed files of both repositories; `check_docs.py` in both | Clean; all links resolve |

Not run here: the graphics suites, which draw the lines whose width this step computes, the `headless` preset and the `windows` job.

CI on 2026-11-30: [Kinetra#99](https://github.com/SMB-M87/Kinetra/pull/99) passed `linux` and `checks`; [#202](https://github.com/SMB-M87/Kinetra-Lab/pull/202) passed `linux`, `windows` and `checks` on its head `312772d`. A `checks` run on the commit before it failed because the next push cancelled its `linux` job. Both merged.

### The foundation as a whole

| Goal | Check | Result |
| --- | --- | --- |
| The shared mechanisms live in Kinetra with a contract and tests, and the applications use them | Kinetra's suites at `ec8c412`; Lab's at `067a0a7` | Kinetra went from 406 to 437 cases; every step's Lab pull request passed `linux`, with the graphics suites and the smoke runs, and `windows` |
| No behavior changes | The golden, pressure, contact, fingerprint and characterization suites after every step | No recorded line changed in any step. What differs outside a recorded run is named per step under *Review*: Demo's whole ticks at a tick length it does not run, the fraction of a tick after a resume in Demo and Dotio, and one frame of i4sim's `interpolation()` |
| The boundary is a rule | ADR 0019 and the rule in both `AGENTS.md` | Merged in step 0 |
| The later phases are roadmap items | Lab's and Kinetra's roadmap | One item per application phase, the replacements that need a new recording, the engine additions, and the fifth step's mechanisms with the capture phase |

Not reached: the first five rows of *Mechanisms without game rules that live in Lab* named more than moved. The poses before and after a tick, the small geometry, the applications' own rows and layers, and the capture tool's three mechanisms stay where they are, each with its reason under [What stayed as it was](#what-stayed-as-it-was) or in *Decisions*, and each with a roadmap item.

## Pull request

The stack's pull requests, bottom-up. Each description follows the workflow's parts and is written from this document.

| Step | Kinetra | Lab |
| --- | --- | --- |
| 0. Plan and rule | [Kinetra#95](https://github.com/SMB-M87/Kinetra/pull/95), merged | [#195](https://github.com/SMB-M87/Kinetra-Lab/pull/195), merged |
| 0. Pointer | | [#196](https://github.com/SMB-M87/Kinetra-Lab/pull/196), opened and merged by the `lab-pointer` workflow: Kinetra `main` at `714a65c` |
| 1. Numbers and time | [Kinetra#96](https://github.com/SMB-M87/Kinetra/pull/96), merged: `feat(simulation): seeded uniform values and ticks_in` | [#197](https://github.com/SMB-M87/Kinetra-Lab/pull/197), merged: `refactor(labs): seeded values and whole ticks from Kinetra` |
| 2. The tick loop | [Kinetra#97](https://github.com/SMB-M87/Kinetra/pull/97), merged: `feat(simulation): RunClock, a tick clock the user can pause and step` | [#198](https://github.com/SMB-M87/Kinetra-Lab/pull/198), merged: `refactor(labs): the frame's ticks from Kinetra's RunClock` |
| 3. Menu, input and camera | [Kinetra#98](https://github.com/SMB-M87/Kinetra/pull/98), merged: `feat(view): the helpers of Lab's shared code that hold no Lab policy` | [#200](https://github.com/SMB-M87/Kinetra-Lab/pull/200), merged: `refactor(labs): the shared helpers without Lab policy from Kinetra` |
| 4. Camera lengths | [Kinetra#99](https://github.com/SMB-M87/Kinetra/pull/99), merged: `feat(view): a world length from pixels and a pan step` | [#202](https://github.com/SMB-M87/Kinetra-Lab/pull/202), merged: `refactor(labs): line widths and the pan step from Kinetra's camera` |

The foundation closes with a docs-only pull request in each repository, from `docs/foundation-done` (Kinetra) and `ccr-f145c072-fbwunm` (Lab): this document's status, the roadmaps without the foundation's item, and the follow-up items.

Merge order per step: Kinetra's pull request with a merge commit, then Lab's with its pointer at the Kinetra branch commit; the pointer-only pull request of Kinetra's `lab-pointer` workflow follows once no Lab pull request changes the pointer.

## Open points

- `Tour::step` draws a session in the frame that started it, before the session's first `advance()`, while `Session::render` is "called only when request() is `none` after advance()" (`external/Kinetra/include/kinetra/runtime/session.h`) and `run_launcher` advances first. Read, not run: the tour plays to its end, so the sessions tolerate it. One launcher frame that both call would end the difference and move every picture of a tour's session by one frame. On 2026-11-30 the user moved that to the capture tool's phase (*Decisions*), where it is the first question.
- Dotio's maze shuffles its directions with `std::shuffle` (`labs/dotio/src/navigation/grid.cpp:91`), whose order the C++ standard leaves to the library, so the terrain of a seed can differ between standard libraries. Linux and the Windows build of CI both use libstdc++. A shuffle from raw bits would change the terrain and the fingerprint, so it belongs with the replacements that need a new recording.
- Fixed on 2026-12-04 ([#257](https://github.com/SMB-M87/Kinetra-Lab/issues/257)): after a change of UPS, Demo and Dotio drew their movers one tick back for a frame: the clock starts from the last tick, and the snapshots of the tick before stayed. As i4sim settles its previous positions on a rate change, both now start their snapshots from the current poses when the rate changes (`snapshots_.restart` in Demo, `before_tick_ = after_tick_` in Dotio, next to the restart after a pause), each with a case that failed before it. Only drawing changed: the three standard recordings end with "Every run equals the recording".
- Demo's maze and terrain and Dotio's grid draw whole numbers as `random() % n`, which is the same on every library but not the recipe of `uniform_index`; replacing them would change every recorded result.
