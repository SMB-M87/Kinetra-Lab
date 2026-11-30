# Reproducible Dotio captures: neighbors in pool order, and two runs compared

Status: implemented · Branch: `ccr-320cd55b-aeunmg`, started on [#214](https://github.com/SMB-M87/Kinetra-Lab/pull/214)'s `ccr-7f42a56e-7o0yt5` ([reproducible captures](2026-11-30-reproducible-captures.md)), which merged before this pull request opened · Related: roadmap: *Reproducible Dotio captures*, closed here, [capture tool](../../tools/capture/README.md), [Dotio](../../labs/dotio/README.md)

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

- **The tour's Dotio chapter is not checked.** The capture README (`tools/capture/README.md`, *Determinism* and *Open points*), `capture_tour.sh` and the media guide's tour section say that whether Dotio's part of the tour is the same on every run is not checked. On `main` before #214 two renders of the tour at once already parted at frame 1151, in the Demo chapter, from the tick budget that #214 switches off for captures.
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
| The order of contacts | Fixed now: the neighbors of a cell in pool order (user, 2026-11-30) | The order then follows from the language, not from a library's hash table. It could change a run, so the fingerprint and Dotio's captures were checked again; both stayed |
| How | `std::set<PhysicsObject *>` in place of `std::unordered_set`, with a comment | Pointers into one array compare in the order of their indices, so the set iterates in pool order; the calls (`contains`, `insert`, `erase`, `empty`) stay. A sorted vector would do the same with more code; an index per enemy would need a field that the pool already gives |

## Design

- `World::enemy_partition_map` becomes `std::unordered_map<GridEntry, std::set<PhysicsObject *>>`. Its comment states the contract: the enemies of a cell in the order of the enemy pool, so separation resolves them in that order on every run and with every standard library. The map of cells keeps its hash: it is only looked up, never iterated.
- Nothing else in the logic changes. A run changes only where an enemy touches two neighbors of one cell that the hash table listed against pool order. The seeded game of the fingerprint and every Dotio capture never met one: the fingerprint and every Dotio file stayed as they were ([Verification](#verification)).
- `smoke.cmake` renders `dotio-debug-clip` once more into `again/` and compares every frame with the first run (`cmake -E compare_files`), and the frame counts.

## Affected areas

- `labs/dotio/include/dotio/world.h`: the container and its comment.
- `labs/dotio/tests/dotio_tests.cpp`: a new case for the order.
- `tools/capture/tests/smoke.cmake`: the second run.
- `tools/capture/README.md`, `tools/capture/capture_tour.sh`, `docs/media/README.md`, `labs/dotio/README.md`, `docs/roadmap.md`.

## Test plan

| Goal | Scenario | Check |
| --- | --- | --- |
| Neighbors in pool order | Enemy 0 overlaps enemies 1 and 2, which register in the cells around it in the order 1, 2 in one world and 2, 1 in another | New case in `kinetra_dotio`: each cell lists 1 before 2, and enemy 0 ends at the same position in both worlds; fails with the `unordered_set` |
| The run changes only through the order | The seeded game of the fingerprint | The recorded fingerprint, recorded again with the reason in the commit if it moves; the other Dotio cases, the soak run included, pass unchanged |
| Two runs of a clip are the same | `dotio-debug-clip` twice, in two processes | `kinetra_capture_smoke`; fails when one frame of the second run is changed |
| Two runs of every Dotio capture are the same | Every Dotio scene, eight runs at once on four cores | Every file of every run compared |
| The tour's Dotio chapter is the same per run | The whole tour, twice at once | Every frame's MD5 compared |
| Existing behavior | Dotio's logic, presentation and graphics suites; the capture suites | Targeted dev and graphics levels; CI for Full |

## Review

- The new case was run against the old container first: both checks fail, the order (`{1, 1} == {1, 1}` as doctest prints two pointers) and the end position, so the case shows that the order moves an enemy and that the hash table did not keep it.
- A neighbor registered in several of the enemy's cells is still tested once per cell, as before; the case registers both neighbors in the nine cells around the enemy so that every cell the enemy tests holds them in the same order.
- `std::set` looks a pointer up in logarithmic time instead of constant; a cell holds a handful of enemies. Its cost was not measured against the old container.
- The smoke test's second run was checked to fail: a wrapper around the tool that changes one byte of `frame-0005.png` in the second run stops it with *Two runs of dotio-debug-clip differ in frame-0005.png*.
- The tour's thumbnail is not refreshed: the tour's frames are unchanged.

## Verification

| Check | Result |
| --- | --- |
| Every Dotio scene (`dotio`, `dotio-debug`, `dotio-aids`, `dotio-preview`, `dotio-settings`, `dotio-clip`, `dotio-debug-clip`), eight runs at once on four cores, on `main` before #214 | All eight the same, and the screenshots byte for byte as committed |
| The whole tour (`kinetra_capture --tour -`, 19,128 frames, 318 s), two renders at once, every frame's MD5 compared | On `main` before #214: the renders part at frame 1151, in the Demo chapter (the tick budget). On #214's head: the same 19,128 frames. With this change: two more renders, the same 19,128 frames as those |
| New case, failing first with the `unordered_set` | Fails: the order and the end position |
| The same eight runs of every Dotio scene with this change | All eight the same, and byte for byte as before the change, so no Dotio capture and no launcher still changes |
| Smoke test, failing first: a wrapper that changes one byte of a frame of the second run | `Two runs of dotio-debug-clip differ in frame-0005.png` |
| `cmake --build --preset dev --target kinetra_capture_tests kinetra_dotio_tests kinetra_dotio_behavior_benchmark kinetra_dotio kinetra_capture`, `ctest --preset dev -R '(^kinetra_capture:)\|(^kinetra_dotio(:\|_behavior_smoke$\|_inspector_trace))\|(^kinetra_capture)'` | 102 of 102 passed; the recorded fingerprint unchanged |
| `ctest --preset dev -R '^kinetra_dotio' -L soak` | 1 of 1 passed (173 s) |
| `cmake --build --preset graphics --target kinetra_capture kinetra_dotio_presentation_tests kinetra_dotio`, `ctest --preset graphics -L graphics -R 'kinetra_dotio_graphics\|kinetra_smoke:dotio'` and `-R kinetra_capture_smoke` | Built without warnings; 15 of 15 and 1 of 1 passed |
| `python3 external/Kinetra/tools/check_docs.py` | All links resolve |
| `python3 external/Kinetra/tools/check_copies.py --base origin/ccr-7f42a56e-7o0yt5` with `--term` for *is not checked*, *not checked yet*, *react to the world*, *reacts to the*, *timeline*, `unordered_set`, `enemy_partition_map` and *differs per run*, and `git grep --recurse-submodules -n -i` for `unordered_set`, *not checked yet* and *same on every run is not* | Every hit read: each describes the code as it is now, or is a dated design document |
| CI on the pull request | See the pull request's checks |

## Pull request

Title: `fix(dotio): neighbors in pool order, and Dotio captures checked the same on every run`

Summary: closes the roadmap item *Reproducible Dotio captures*. Dotio's screenshots, clips and the tour's Dotio chapter are measured the same on every run, also with several runs at once on a busy machine. Dotio now pushes an enemy out of its neighbors in pool order instead of in the order of a hash table of pointers, and the capture smoke test renders the Dotio debug clip twice and requires the same frames. The scripted Dotio player keeps reacting to the world.

Changes:

- `dotio::World::enemy_partition_map`: a `std::set` per cell, which lists the enemies in pool order; a new case in `kinetra_dotio`. The recorded fingerprint and every Dotio capture are unchanged.
- `tools/capture/tests/smoke.cmake`: a second run of `dotio-debug-clip`, compared frame by frame.
- Docs: capture tool README and `capture_tour.sh`, media guide, Dotio README, roadmap.

Design: `docs/design/2026-11-30-reproducible-dotio-captures.md`.

Verification: as in the design document: the failing-first runs of the new case and of the smoke test's comparison, eight runs at once of every Dotio scene, four renders of the whole tour, the targeted dev and graphics suites.

Review notes: the fix changes no run that was measured; it removes the dependence on the standard library's hash table, which held only because every enemy lives in one array.

Dependencies and merge order: none; #214, which this started on, is merged.

Follow-up: none.

## Open points

- Demo and i4sim captures get no second run in the smoke test; #214 compared two runs of every scene once.
