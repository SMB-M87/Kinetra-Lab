# Refactor program: shared engine mechanisms and class splits in every lab

Status: accepted · Branch: `ccr-b22d8d99-63fme5` (Lab and Kinetra, docs only) · Related: [Code structure](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-29-code-structure), [Split Dotio's classes](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-dotio-classes), [ADR 0019](../../external/Kinetra/docs/decisions/0019-mechanisms-without-game-rules.md)

The user wants every roadmap item about class splits and refactoring picked up at once, before the code base grows further: every mathematical algorithm and every mechanism without game rules lives in Kinetra, and the labs use them, keeping only their own rules. One session cannot build five phases of stacked pull requests, so this document fixes the priority and every load-bearing choice of the remaining phases in one grilling round of 2026-11-30, so each phase starts without a decision round of its own. It replaces the strict phase order of the [code structure](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-29-code-structure#phases) with parallel lanes.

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

[Issues](https://github.com/SMB-M87/Kinetra-Lab/issues) · [Project overview](../../README.md) · [Documentation index](../README.md)

## Problem

Four read-only surveys on 2026-11-30, at Lab `60426ac` (after #216, before Dotio's steps 1 to 4) and Kinetra `4a3e605`, measured the phases left after the foundation. Line numbers are of that state.

### What the phases start from

| Area | Size today | Where it does not cut cleanly |
| --- | --- | --- |
| Dotio | Split while this document was written: steps 1 to 4 merged on 2026-11-30 (#217 to #221, Kinetra#107), with its tick in `GameTick` (`dotio/frame/tick.h`) and its layers in `Layers` (`dotio/debug/layers.h`) | Built before `Pipeline`, `EventLog` and `LayerSet` exist ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-dotio-classes)) |
| `demo::Scene` (`labs/demo/include/demo/world/scene.h`, `scene.cpp` 786 lines, `scenarios.cpp` 393) | 29 data members, 45 public and 18 private functions | Movers sit at ids `[0, moving_body_count_)`; on every terrain change `stream()` compacts the movers, calls `world_.clear()`, re-adds every body and remaps 13 index users (`scene.cpp:172-293`), because `kinetra::World` cannot remove a body (`physics.h:170`) |
| Demo's other classes | Gravity stored three times (`DebugPanel`, `Application`, `World`), layers twice (`DebugLayers`, `PresentationOptions`), synced per frame; `Showcase` holds three scripts behind `enum Kind` with two `switch`es; `Agent` holds five activity flags | |
| Capture `Tour` (`tools/capture/include/capture/tour/tour.h:50-203`) | 28 data members, 35 public functions; chapters of 145, 117 and 80 lines (`tour_script.cpp`) | `Stage` repeats frame driving, synthetic input and the overlay locator; `Tour::step` draws a new session before its first `advance()` (`tour.cpp:143-159`), against `session.h:21` |
| i4sim `MotionStep` (`detail/motion_step.h`, `motion_step.cpp` 858 lines) | 35 data members, 11 of them for contacts; `resolve_contacts` 137 lines; `integrate` mixes eight concerns | `ids_`, `boxes_of_` and the static candidate buffers are shared by the neighbor query and the contacts |
| i4sim `Simulation` / `SimulationCore` | 60 one-line forwards, then about 37 more; `simulation.h` (522 lines) is data model and facade, included by 26 files; `simulation_tests.cpp` includes 10 detail headers | `Simulation` is copied in tests through its pimpl |
| i4sim `FactoryController` | 21 data members, about 220 of 604 lines build menu rows | |
| Kinetra `Runtime::Impl` (`src/runtime/runtime.cpp:199-257`) | 30 fields: window, batched renderer, texture upload, frame read-back, frame pacing | The public `Runtime` mixes all of them; Lab calls `read_back(` 34 and `.frame()` 43 times |
| Kinetra `World::step` (`src/simulation/physics.cpp:740-883`) | 144 lines, five lambdas, two substeps with force integration, the swept event loop and six correction passes | Results depend on body order (Gauss-Seidel, tie by pair order) |
| `kinetra/runtime/debug_view.h` | 486 lines: debug menu, debug shapes, frame-time graph | 7 Lab files include it |

### Shared work that every lab writes by hand

- **Route following with state.** Kinetra has the stateless `route_target` (`navigation.h:70`); Demo holds two followers (`Agent::advance_navigation`, the player's walk), Dotio its `Route`, i4sim its waypoint consumption (`motion_step.cpp:284`, `traffic.cpp:227`).
- **The order of a tick.** Each lab writes its tick as a function of calls in a fixed order, with buffers shared between the parts.
- **Events and counts.** i4sim keeps a sorted contact list and counts starts with `binary_search` (`motion_step.cpp:755-770`); i4sim's `--events`, the inspectors and the passing events of Demo and Dotio each keep their own log.
- **Layers.** Three forms: Demo's two structs of flags, Dotio's array and public flags (`dotio/application.h:173-192`), i4sim's bitset with parts (`view.h:26-140`).
- **Synthetic input.** 77 hand-set edges in Lab's tests and 53 in Kinetra's, behind local helpers (`settings_key`, `menu_click`, `pressing`, `holding`, …); the point of a debug-menu row or a settings row is mirrored by hand in 13 places.

### Mathematics in Lab not yet on a roadmap

Angle wrapping with `std::remainder(a, 2π)` three times (Dotio `wander.cpp:23`, Demo `scene.cpp:72`, Kinetra `physics.cpp:782`), Dotio's `direction(heading)` which is `rotated({1,0}, h)`, polyline length twice (Demo `showcase.cpp:20`, i4sim `geometry.cpp:8`), Demo's `finite_vector` which is `kinetra::finite`, Demo's `inner_radius` which copies Kinetra's private one with another polygon formula, `Aabb` center, half extent, shrink and body helpers (i4sim `traffic.cpp:28-38`, `geometry.cpp:16`), a y-flip twice (Dotio `application.h:28-32`, i4sim `view.h:18`), and Dotio's own spatial hash beside `SpatialGrid` (`world.h:87`, `cell.cpp:43-130`).

## Goals and non-goals

Goals:

- Every class of the surveys holds one responsibility, or orders others.
- Every mathematical function and every mechanism without game rules exists once, in Kinetra, and every lab uses it; a CI check keeps new copies out of Lab.
- One shape per shared concept in all labs: the tick as a `kinetra::Pipeline`, events through `kinetra::EventLog`, layers as a `kinetra::LayerSet`, routes through a `kinetra::RouteFollower`, the headless world named `Simulation`.
- The work runs in parallel lanes, so it is done before the code base grows further.

Non-goals:

- Changing a recorded result inside a split. A replacement that changes one is its own pull request directly after its lab's split, approved by the user.
- New behavior in a lab while its split runs: the lab's other items are frozen (*Decisions*); bug fixes are allowed.
- Re-deciding what was settled on 2026-11-29 and 2026-11-30 for the foundation and Dotio, except the template rule, which this round revises.

## Decisions

Carried over and not asked again ([code structure](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-29-code-structure#decisions), [Dotio](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-dotio-classes#decisions)): everything without game rules that is an engine topic moves to Kinetra, also with one user; no recorded result changes in a split; Kinetra's public API may change with Lab following in the same stack; Kinetra's pull request merges before Lab's; the agent builds, verifies, opens and merges each step under the merge rule; a branch per step, `refactor/<lab>-<topic>`; every Dotio decision.

Settled with the user on 2026-11-30, in seven rounds.

### The program

| Decision | Choice | Why |
| --- | --- | --- |
| Order of the phases | In parallel, one lane per lab in a session of its own; Kinetra pull requests merge one at a time, and a lane rebases on the latest merged Kinetra | As recommended. Chosen over two lanes and over the strict order, which waits for each phase in turn |
| Other roadmap items of a lab during its split | Frozen until the split of that lab merges; the split items stand at the top of *Now* and *Next*; bug fixes are allowed | As recommended. The classes being split stop growing. Chosen over running beside the split and over freezing i4sim alone |
| Replacements that change a recorded result | Directly after each lab's split, each its own pull request with results before and after, approved by the user | As recommended. Chosen over all of them at the end and over a decision per replacement |
| How Lab is kept from writing mathematics again | The rule in both the agent guide and the review checklist, and a CI script that fails a pull request on a new suspect pattern in `labs/*/src` and `labs/*/include` (free geometry, interpolation, random, raster functions), with an allowlist of the current cases that empties during the program; an exception needs a line with its reason | As recommended for both questions. Chosen over the rule and review alone, over a survey after each phase, and over a warning that does not fail |
| Mathematics not yet on a roadmap | A math sweep first, before the lab phases: the pure functions with the same bits to Kinetra, every lab uses them; Dotio's spatial hash stays a replacement | As recommended. Small, and it removes overlap between the parallel lanes. Chosen over each phase taking its part, where parallel lanes add the same function |
| Design rule for every lab and Kinetra | Static polymorphism: patterns are allowed where they separate responsibilities; `std::variant` with `std::visit` for closed sets (profiles, scripts), templates and concepts for static polymorphism, composition over inheritance; a virtual hierarchy only for open extension; each pattern names in its design the responsibility it separates. Refined in the [follow-up round](#follow-up-round-after-dotios-split-merged): a closed set is always a `std::variant`, also where its alternatives carry no data | As recommended, after the user asked for as much separation as possible, design patterns and C++ structures such as templates (free answer to the i4sim facade question). **Revises** the rule of 2026-11-29, "templates only where they remove demonstrated duplication". Chosen over a free choice per phase and over the old rule |
| The order of a tick | `kinetra::Pipeline<Systems...>`: a template in Kinetra that runs the systems of a tick in compile-time order, each a type with `run(Context&)` checked by a concept, the context a type of the lab; all three labs express their tick with it | **Differs from the recommendation** (explicit calls of named systems in `tick()`, no framework). Chosen for one form in every lab; the cost is heavier compiler messages and debugging |
| A system that runs every N-th tick | `kinetra::Every<N, System>` keeps the phase and runs the system on every N-th tick; whether it ran is written to the lab's context; Dotio's decision becomes `Every<3, Decide>`, counting as `GameTick` does, so no result changes | As recommended, in the follow-up round. Reusable for i4sim's intervals. Chosen over a phase in every system and over the decision outside the pipeline |
| What the pipeline does besides the order | A time per system through an optional hook, which costs nothing without it, and every system can be switched off at run time | **Differs from the recommendation** (the time per system only; the agent's second choice limited switching to systems wrapped in `Optional<>`). Guarded by the rules under [The pipeline](#the-pipeline) |
| Events | `kinetra::EventLog<Event>`, a typed log or sink over the lab's event type, and a `kinetra::ContactTracker` of pairs that start and end; systems write events, counters, `--events` and the inspectors read them; the order and content of events stay as they are | As recommended. Chosen over each lab keeping its own events with only the contact tracker in Kinetra |
| Dotio and the pipeline | Pipeline and `EventLog` are the first Kinetra step of the program, beside the math sweep; Dotio's step 4 was to wait for them | As recommended, over rewriting Dotio's tick a second time afterwards. **Overtaken**: Dotio's step 4 merged (#221) before this document did, so Dotio moves `GameTick`, its passing events and `Layers` onto the base step's `Pipeline`, `EventLog` and `LayerSet` in a step of its own after the base, every recorded result unchanged |
| What comes after this document | Docs only: this document and both roadmaps, pushed with a docs pull request in each repository; the user starts the lanes | The user's choice, over starting the math sweep in this session and over starting every lane as a cloud session now |

### Follow-up round, after Dotio's split merged

Dotio's split (#217 to #221) merged before this document. The user asked whether the design still held; the agent found it did, proposed three refinements, and the user grilled them on 2026-11-30.

| Decision | Choice | Why |
| --- | --- | --- |
| Closed sets of states | Always a `std::variant` of state types, also Dotio's `EnemyState`, which since #219 is an enum with a table of functions and colors; data that holds for one visit (`pursuit_cycles_used`, the reload) moves into its state type | **Differs from the recommendation** (an enum with a table where the alternatives carry no data, a variant where they do). **Revises** Dotio's decision of 2026-11-30 for the enum ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-dotio-classes#decisions)) |
| Data that outlives a visit to a state | A state type may declare a nested `Memory`; the owner keeps `std::tuple<memory_of<States>...>` beside the variant, and an alternative gets its `Memory` on entry. Only Recover has one, `failed_shelter`, which today survives a visit, so no result changes | As recommended, after the user asked whether Recover could differ from the other states. Chosen over saving and restoring `failed_shelter` by hand and over starting Recover empty, which changes the fingerprint |
| Where the state machine lives | `kinetra::StateMachine<States...>` in Kinetra, without game rules: a change of state with enter and exit hooks, a `Memory` per state, the current state through `visit`. Dotio uses it first, in its step onto the base; Demo's `Agent` and i4sim's movers in their lanes | As recommended. Chosen over keeping it in Dotio until a second user |
| When Dotio's state becomes a variant | In Dotio's step onto the base, with `GameTick` on `Pipeline`, its events on `EventLog` and `Layers` on `LayerSet`, every result unchanged | As recommended. Dotio is rebuilt once. Chosen over a pull request of its own now, which touches the files of Dotio's replacements |
| The capture tool's lead | `lead_offset` (`tools/capture/src/dotio_player.cpp:53`), which solves the intercept time from a quadratic, moves to Kinetra as `intercept_time` beside `lead_angle`, with its arithmetic, and the tool uses it in the capture lane; no picture changes | As recommended. Kinetra's `lead_angle` computes an angle by the law of sines, clamped, so replacing one by the other would move the tour's aim. Chosen over that and over keeping it in Lab on the CI check's allowlist |
| The color of an enemy's body in Dotio | In Debug Mode every body shows its state's color, as the AI labels and the PATHS swatches do; today only INVULNERABLE shows it ([Dotio open points](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-dotio-classes#open-points)). A small fix now, allowed since Dotio's split has merged; `dotio-debug.png` and the debug clip are rendered again, no recorded result of the logic changes | As recommended. Chosen over keeping INVULNERABLE as the switch |

### Shared concepts

| Decision | Choice | Why |
| --- | --- | --- |
| Name of the headless world | `Simulation` in every lab: `demo::Simulation` in `demo/simulation.h`, as Dotio decided | As recommended. `Scene` becomes free for drawing. Chosen over keeping `Scene` |
| Layers | `kinetra::LayerSet` over the lab's enum, with parents and parts, and the menu rows derived from it; one store per lab, no toggles per frame; labels and which layers exist stay in the lab | As recommended. Chosen over one store per lab without a shared form |
| Route following | `kinetra::RouteFollower`: it holds the route, the replan timer and the arrival, with the `route_target` policy (skip waypoints in sight or not) and the planner as parameters; Demo adopts it in its split with the same bits, Dotio and i4sim as replacements with a new recording, since their waypoint rules differ | As recommended. Chosen over a `RouteState` struct with free functions, which enforces no invariant |

### Demo

| Decision | Choice | Why |
| --- | --- | --- |
| A body that leaves `kinetra::World` | Stable handles with free slots (swap-remove), a replacement after Demo's split with a new recording; the split itself keeps the rebuild, isolated in a body store | **Differs from the recommendation** (removal that keeps the order and returns a remap, which changes no recording). The agent's follow-up, handles that keep every recording by storing the bodies in order, was also declined: the user chose the faster handles and a new recording |
| Safety net before the split | A characterization of all ten authored scenarios (Gravity included), legacy steering, passing on and the player's route with teleport, each for a fixed number of ticks, and the test helpers in one header, as Dotio's step 0 | As recommended. Chosen over only what the split touches |

### The capture tool

| Decision | Choice | Why |
| --- | --- | --- |
| One launcher frame | `kinetra::launcher_frame()`, called by `run_launcher` and by `Tour`; `Stage` uses `SessionHost`; every picture of a tour's session moves one frame, and Kinetra's five ui GIFs and Lab's tour thumbnail are rendered again in the same pull request | As recommended. Ends the copy of the frame order and the breach of `Session::render`'s contract. Chosen over the tour keeping its own order. **Dropped** later on 2026-11-30: the tour stays as it is and only has to compile, so `launcher_frame()`, which existed for it, goes ([issue](https://github.com/SMB-M87/Kinetra-Lab/issues/240), *Lean process and documentation reset*) |
| Synthetic input | `kinetra::SyntheticInput`, a device that turns key, button and wheel state into one `Input` per frame with each edge once; the capture tool and every test in both repositories move to it, and the local helpers go | As recommended. One way to write input. Chosen over the tool and new tests only |
| Checking the tour | A check per chapter (launcher, Demo, Dotio, i4sim) of an end state, in a `--tour-check` over the whole tour in the graphics CI, before `Tour` is split | As recommended. Chosen over the first 480 frames only. **Dropped** later on 2026-11-30 with the tour's other tests, the 480-frame check included |

### i4sim

| Decision | Choice | Why |
| --- | --- | --- |
| `Simulation` and `SimulationCore` | One layer: `SimulationCore` goes, `Simulation` holds its components (`Fleet`, `Traffic`, `Goals`, …) as copyable values; the data model (`Mover`, `Product`, `MotionSettings`, …) moves to `model.h`, which the detail headers include | As recommended, with the user's wish for as many separated responsibilities as possible (*Design rule*). Chosen over keeping the pimpl |
| Access to the data | Component views: `sim.fleet()`, `sim.traffic()`, `sim.production()` and the others return const references with their own queries; changes go through a narrow command API on `Simulation` | As recommended. No forwards remain, and a component is tested without detail headers. Chosen over one flat API |
| `MotionStep` | Classes with their own state and buffers: `NeighborQuery`, `ContactResolver`, `SafetyStop`, `RightOfWayAdapter`; `MotionStep` becomes the pipeline of a motion tick; `integrate` becomes named steps in the same order; the shared buffers become explicit parameters | As recommended. Chosen over free functions over one `TickState` |
| Safety net before the split | Two more golden scenarios, SAFETY STOP off (with contacts) and the relief policies (RIGHT OF WAY and MAKE WAY), and the standard sweep with `--events` recorded on `main` and compared byte for byte after every step | As recommended, as the roadmap had it. Chosen over also recording a fingerprint in the contact suite |
| Code shaped by the factory | Generic with parameters in Kinetra: the route refinement for a rectangular footprint, `fitting_goal` and `LabelStack` move with i4sim's values (node cap, clearance, pixels) as arguments, tested translated and at another scale | As recommended. Chosen over moving only the pure part |

### The engine

| Decision | Choice | Why |
| --- | --- | --- |
| `Runtime` | Split in public too: `runtime.renderer()`, `.pacer()` and `.reader()` beside the window | **Differs from the recommendation** (only `Runtime::Impl`, no API change) |
| When | `Runtime::Impl` into `Window`, `BatchRenderer`, `FrameReader` and `FramePacer` now, in parallel; the public split last, when the lab lanes have merged, with Lab following in one stack | As recommended for the timing. Chosen over the public split now, which brings conflicts into every running lane |

### Cosmetic, proposed and accepted by silence

- `debug_view.h` becomes `debug_menu.h`, `debug_shapes.h` and `frame_time_graph.h`, at the end with the public split of `Runtime`.
- `DebugMenu::row_point(viewport, row)` and `SettingsOverlay::row_point(viewport, row)` in Kinetra; the mirrors of the panels in tools and tests go.
- Demo: `Scene` into `BodyStore` (with the rebuild until the handles), `TerrainStreamer`, `Population`, `PlayerWalker` (on `RouteFollower`), `Selection`, steering systems in the pipeline, `PassingAdapter` and `ShowcaseRunner`; `Showcase` into `ShuttleScript`, `RoamScript` and `FollowScript` in a `std::variant`; `Agent`'s five flags one state on `kinetra::StateMachine`; gravity one source.
- i4sim: `MotionSettings::force` becomes `acceleration_limit` (the JSON field and the menu row FORCE stay); `StepMotion` becomes `PerTickSettings`; `Mover::goal` `goal_source`; each of the four meanings of "recovery" a name of its own; the steering profiles a `std::variant`; `FactoryController` into `BlueprintSession`, `ControllerMenu` and `ViewControl`.
- Capture: the software canvas stays in Lab. The split of `Tour` into `LauncherDriver`, `HumanTiming`, `Compositor` and `OverlayLocator` and the chapters as scripts per lab were dropped later on 2026-11-30, with the tour's tests.
- `World::step` into named passes inside Kinetra (force integration, the swept event loop, the correction passes), with the same bits.
- A frozen roadmap item carries "Frozen until: the split of <lab>".

## Design

### Lanes

The base comes first; the four lab lanes and the engine's internal splits then run side by side, and the public split of `Runtime` closes the program.

```mermaid
flowchart LR
  B["Base (Kinetra + Lab)<br/>math sweep · Pipeline · EventLog · ContactTracker · LayerSet · CI check"]
  D["Dotio lane<br/>split merged · onto the base"]
  M["Demo lane"]
  C["Capture lane"]
  I["i4sim lane"]
  E["Engine lane<br/>Runtime::Impl · World::step"]
  R["Replacements per lab<br/>new recordings"]
  P["Last: public Runtime split<br/>debug_view.h split"]
  B --> D & M & C & I
  E --> P
  D & M & C & I --> R --> P
```

Every lane starts with its safety net, which needs nothing from the base; a lane's steps that use a base mechanism wait for its merge. Each lane is a session of its own; each step is a pull request (in Kinetra first where it has an engine part), stacked within its lane.

| Lane | Steps, in order |
| --- | --- |
| Base | 1. Math sweep: angle wrap, heading to direction, polyline length, `Aabb` helpers, y-flip in `math.h` or a geometry header, `inner_radius` public; every lab uses them, same bits. 2. `Pipeline` with its timing hook, its switches and `Every<N, System>`, `StateMachine`, `EventLog`, `ContactTracker`. 3. `LayerSet`. 4. The CI check with its allowlist and the rule in both the agent guide (`.agents/README.md`) |
| Dotio | The split is merged ([its design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-dotio-classes#design)). Its replacements now, each with a new recording: neighbor hash against `SpatialGrid`, entities against held `kinetra::Body`, the maze shuffle from `uniform_index`, and `Route` against `RouteFollower` once Demo's lane adds it (which closes *Smoother pursuit in Dotio*). Now, a small fix: an enemy's body shows its state's color in Debug Mode. After the base: `GameTick` on `Pipeline` with `Every<3, Decide>`, `EnemyState` a variant on `StateMachine` with Recover's `Memory`, passing events on `EventLog`, `Layers` on `LayerSet`, every result unchanged |
| Demo | 0. Safety net. 1. `RouteFollower` in Kinetra, Demo's two followers on it. 2. `LayerSet` and one gravity. 3. `Scene` into its classes, renamed `demo::Simulation` in its own commit, with the steering as a pipeline. 4. `Showcase`, `Agent`, `DebugPanel`, `Application`. Then its replacement: handles with swap-remove in `kinetra::World`, and the sleeping state, the rotated obstacles in avoidance and `steer` with `avoid_collisions` from the engine additions, each its own pull request |
| Capture | 1. `SyntheticInput` and the row points in Kinetra, every test in both repositories on them; `intercept_time` in Kinetra, the tool's `lead_offset` on it. The tour's chapter checks, `launcher_frame()` and the split of `Tour` were dropped later on 2026-11-30: the tour only has to compile |
| i4sim | 0. Two goldens and the recorded `--events` sweep. 1. `model.h` and the component views, `SimulationCore` gone. 2. `MotionStep` into its systems on `Pipeline`, contacts through `ContactTracker` and `EventLog`. 3. The rule-free mechanisms to Kinetra with parameters (`overlapping_pairs`, `BorderCandidates`, `clear_move`, the box swept along a polyline, `box_over`, the route refinement, `fitting_goal`, `LabelStack`, menu rows through a setter), and `Navigation`'s index cell from its resolution. 4. `FactoryController` and the names. Then its replacement: waypoints through `RouteFollower` |
| Engine | 1. `Runtime::Impl` into its four classes. 2. `World::step` into named passes. Last, after the lab lanes: the public split of `Runtime` and of `debug_view.h`, with Lab in one stack |

Each lane writes its own design document at its start, linking this one for its decisions; it needs no decision round except for a choice this document does not settle.

### The pipeline

```cpp
template <class S, class Context>
concept TickSystem = requires(S& s, Context& c) { s.run(c); };

template <class Context, TickSystem<Context>... Systems>
class Pipeline;   // runs Systems in order; enabled(i), time per system through a hook

template <int N, class System>
class Every;      // a system itself: runs System on every N-th tick, keeps the phase
```

Rules that keep a switched-off system from changing a result unseen, since the user allowed every system to be switched off:

- Every system is on by default, and every fingerprint, golden and characterization runs with the full set.
- Switching a system off is a debug function in the debug menu, not a setting: a blueprint, a sweep and the command line cannot do it, and a run that switched one off says so in its summary and its `--inspect` trace.
- Where a setting already switches a behavior (SAFETY STOP, PASSING), the setting stays the switch, and a test shows that the setting off and the system off give the same run.
- The timing hook reads a clock around each system and writes nothing the simulation reads.

## Affected areas

This change: `docs/design/2026-11-30-refactor-program.md`, `docs/design/README.md` and `docs/roadmap.md` in Lab; `docs/roadmap.md` in Kinetra.

The program: every lab's logic, presentation and tests, `tools/capture/`, `labs/shared/`; in Kinetra new headers under `simulation/` (pipeline, events, contacts, route follower, the mechanisms of the labs), `view/` (layer set, synthetic input) and `runtime/` (row points, the split `Runtime`), with their tests, module guides and the consumer test; a new CI script in Lab with its allowlist.

## Test plan

This change is docs only: the Docs level (`check_docs.py` in both repositories, `git diff --check`).

For the program, every lane:

| Goal | Check |
| --- | --- |
| No recorded result changes in a split | Each lane's safety net (step 0) and the existing goldens, pressure lines, fingerprints and characterizations, unchanged after every step; for i4sim also the `--events` sweep byte for byte |
| A Kinetra mechanism does what its contract says | Engine tests of ordinary use, edges and invalid input; geometry translated and at another scale; each fails when its rule is left out |
| The pipeline's switches hide no change | A case per setting that switches a behavior: setting off and system off give the same run; a full set gives the recorded result |
| No copy stays behind | `check_copies.py`, `git grep --recurse-submodules` per removed name, and the new CI check with an allowlist that only shrinks |
| A replacement's new recording | Results before and after in its pull request, approved by the user |

Each code step ends at Full (Lab's [table](../../tools/verify/impact.md)), then the pull request's CI.

## Review

The agent's own review of the plan:

- **Parallel lanes and shared Kinetra headers.** Each lane adds headers of its own; the base step comes first so the lanes do not each add the same function. A conflict in Kinetra is resolved by the lane that merges second.
- **Swap-remove handles change Demo's fingerprints.** Accepted by the user as a replacement after the split; the split keeps the rebuild so that it changes no recording.
- **Switches per system.** Allowed by the user for every system; guarded by the rules under [The pipeline](#the-pipeline).
- **The freeze.** Items of a lab that touch the classes it splits wait; the roadmap marks each.

## Verification

Docs level, run before the push: see the pull request.

## Pull request

**docs: the refactor program, every choice settled and the roadmaps in its order**

Summary: the remaining class splits and engine moves as one program in parallel lanes, with every load-bearing choice settled with the user on 2026-11-30; both roadmaps follow its order and freeze the other items of a lab until its split merges. Docs only; Kinetra's pull request carries its roadmap.

## Open points

- Dotio's split merged (#217 to #221) while this document was in review, before the base step it was to wait for; *Decisions* and *Lanes* record what follows for Dotio.
- `Pipeline` with switches on every system is not yet built; if its compiler messages or its debugging prove too heavy in the base step, that is a choice to bring back to the user, not one to change in passing.
