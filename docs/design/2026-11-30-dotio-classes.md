# Split Dotio's classes

Status: accepted · Branch: `refactor/dotio-safety-net` (this document and step 0), the later steps below · Related: [code structure](2026-11-29-code-structure.md), [roadmap](../roadmap.md#later), [ADR 0019](../../external/Kinetra/docs/decisions/0019-mechanisms-without-game-rules.md)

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
| Base | The branch of *Reproducible Dotio captures* (`ccr-320cd55b-aeunmg`, another session), which touches `world.h`, `dotio_tests.cpp` and Dotio's README; until it is pushed, this document starts from `main` | The user's instruction of 2026-11-30 |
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

*Guess*: where in Kinetra the mechanisms go (`kinetra/simulation/`, beside `collision_grid.h` and `weighted_grid.h`) is settled in step 1's design section.

## Affected areas

`labs/dotio/` (logic, presentation, tests, README), `tools/capture/` where it names Dotio's types, `docs/roadmap.md`; Kinetra only if a mechanism moves.

## Test plan

To be written after the decisions.

## Review

## Verification

## Pull request

## Open points
