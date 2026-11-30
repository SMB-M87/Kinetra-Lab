# Reproducible Dotio captures: neighbors in pool order, and two runs compared

Status: accepted · Branch: `ccr-320cd55b-aeunmg`, on `ccr-7f42a56e-7o0yt5` ([reproducible captures](2026-11-30-reproducible-captures.md)) · Related: [roadmap: Reproducible Dotio captures](../roadmap.md#now), [capture tool](../../tools/capture/README.md), [Dotio](../../labs/dotio/README.md)

Since phase 6 Dotio draws from its seed, and since [reproducible captures](2026-11-30-reproducible-captures.md) every captured session runs each tick that falls due. What the roadmap item left: whether the tour's Dotio chapter is the same on every run, and whether Dotio's scripts, which react to the world, should follow a timeline. This change measures both, keeps the reactive player, makes the order in which an enemy is pushed out of its neighbors the order of the enemy pool instead of the order of a hash table, and lets the capture smoke test render a Dotio clip twice in two processes and require the same frames.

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

- **The tour's Dotio chapter is not checked.** The capture README (`tools/capture/README.md`, *Determinism* and *Open points*), `capture_tour.sh` and the media guide's tour section say that whether Dotio's part of the tour is the same on every run is not checked. Measured on this branch's base, before any change here: see [Verification](#verification).
- **Dotio's screenshots and clips are the same per run, but nothing keeps them so.** On `main` before the base branch, eight runs at once of every Dotio scene on four cores gave the same files, equal to the committed ones. Dotio's suite checks that one seed and one command sequence give the same run, but within one process (`labs/dotio/tests/dotio_tests.cpp:503`, `:681`); no test compares two processes of the capture tool, where the addresses of the heap, and a hash of them, differ per run.
- **Contacts follow the order of a hash table.** `Enemy::spatial_partitioning` resolves the contacts of an enemy with its neighbors one after another, each moving the enemy before the next is tested (`labs/dotio/src/entities/enemy.cpp:155`), so their order changes where the enemy ends. The neighbors of a cell are a `std::unordered_set<PhysicsObject *>` (`labs/dotio/include/dotio/world.h:82`), whose order is that of the standard library's hash table: with libstdc++ it follows the order of insertion and which pointers share a bucket. That is the same per run only because every enemy lives in one array (`TrackerData<Enemy, 666>`), so two pointers share a bucket whatever address the array gets. Another standard library, another bucket count or a registration in another order changes the physics.
- **The reason for the reactive player is stale.** The capture README says Dotio's scripts react to the world "because its AI used to draw from `std::random_device` and `std::rand`"; it no longer does.

## Goals and non-goals

Goals:

- Two runs of the capture tool give the same Dotio screenshots, clips and tour frames, and the documents say so with the measurement.
- An enemy is pushed out of the neighbors of a cell in the order of the enemy pool, whatever order they registered in.
- The capture smoke test fails when two runs of a Dotio clip in two processes differ.
- The documents give the player's actual reason to react to the world.

Non-goals:

- The player keeps reacting to the world; no timeline (decided with the user).
- Demo and i4sim get no second run in the smoke test: their own determinism was the base branch's work, and their captures were compared there.
- Separation keeps its rules: an enemy still tests each neighbor in each of its up to four cells, as before.

## Decisions

| Decision | Choice | Why |
| --- | --- | --- |
| Dotio's scripted player | Keeps reacting to the world (user, 2026-11-30) | It is reproducible now that the world is, and it follows a change to the AI without a timeline written again by hand; a timeline would break without a sign at each change to the AI |
| A guard against a run that differs | `kinetra_capture_smoke` renders `dotio-debug-clip` a second time, in another process, and requires every frame byte for byte (user, 2026-11-30) | Dotio's suite compares runs within one process only; the smoke test already renders this clip, whose player reads the world, so the second run costs a few seconds in CI |
| The order of contacts | Fixed now: the neighbors of a cell in pool order (user, 2026-11-30) | The order then follows from the language, not from a library's hash table; it changes the run, so the fingerprint and Dotio's captures are recorded again in this pull request |
| How | `std::set<PhysicsObject *>` in place of `std::unordered_set`, with a comment | Pointers into one array compare in the order of their indices, so the set iterates in pool order; the calls (`contains`, `insert`, `erase`, `empty`) stay. A sorted vector would do the same with more code; an index per enemy would need a field that the pool already gives |

## Design

- `World::enemy_partition_map` becomes `std::unordered_map<GridEntry, std::set<PhysicsObject *>>`. Its comment states the contract: the enemies of a cell in the order of the enemy pool, so separation resolves them in that order on every run and with every standard library. The map of cells keeps its hash: it is only looked up, never iterated.
- Nothing else in the logic changes. The run changes where an enemy touches two neighbors of one cell, so the fingerprint `a seeded game reproduces its recorded fingerprint` is recorded again, and every Dotio capture is rendered again.
- `smoke.cmake` renders `dotio-debug-clip` once more into `again/` and compares every frame with the first run (`cmake -E compare_files`), and the frame counts.

## Affected areas

- `labs/dotio/include/dotio/world.h`: the container and its comment.
- `labs/dotio/tests/dotio_tests.cpp`: a new case for the order, and the recorded fingerprint.
- `tools/capture/tests/smoke.cmake`: the second run.
- `docs/media/`, `launcher/previews/dotio.*`: Dotio's captures and the launcher's still, rendered again.
- `tools/capture/README.md`, `tools/capture/capture_tour.sh`, `docs/media/README.md`, `labs/dotio/README.md`, `docs/roadmap.md`.

## Test plan

| Goal | Scenario | Check |
| --- | --- | --- |
| Neighbors in pool order | Three enemies registered in one cell in the order 2, 0, 1, and again in 1, 2, 0 | New case in `kinetra_dotio`: the cell lists enemies 0, 1, 2 both times; fails with the `unordered_set` |
| The run changes only through the order | The seeded game of the fingerprint | The recorded fingerprint, recorded again with the reason in the commit; the other Dotio cases, the soak cases included, pass unchanged |
| Two runs of a clip are the same | `dotio-debug-clip` twice, in two processes | `kinetra_capture_smoke`; fails when one frame of the second run is changed |
| Two runs of every Dotio capture are the same | Every Dotio scene, eight runs at once on four cores | Every file of every run compared |
| The tour's Dotio chapter is the same per run | The whole tour, twice at once | Every frame's MD5 compared |
| Existing behavior | Dotio's logic, presentation and graphics suites; the capture suites | Targeted dev and graphics levels; CI for Full |

## Review

## Verification

## Pull request

## Open points
