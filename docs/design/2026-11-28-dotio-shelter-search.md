# Dotio shelter search without spikes

Status: implemented · Branch: `perf/dotio-shelter-search` · Related: [roadmap item *Dotio shelter search without spikes*, removed by this branch](../roadmap.md#later), [performance, Dotio](../performance.md#dotio), hotspot 6; [Dotio open points](../../labs/dotio/README.md#open-points)

A recovering enemy next to the player searched for a shelter at every decision, and a search that finds nothing settles every cell it may enter. The recovery state now remembers its last failed search and runs it again only when the enemy's or the player's cell, the fear, the walls or the spawn changed. The behavior benchmark gets a time per tick, the slowest tick and a cornered-enemy table, which show the change.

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

`RecoverState::update` ([state.cpp](../../labs/dotio/src/ai/state.cpp)) calls `plan_shelter` at every decision, every third update, while the player is within 2.5 cells or while the enemy is seen without a route. `plan_shelter` ([route.cpp](../../labs/dotio/src/navigation/route.cpp)) runs `kinetra::WeightedGrid::search` over the cells on the enemy's side of the player and casts a ray to the player from every cell it is offered. With no shelter it offers every one of them. The performance page measured the engine's search on its own at 7.5 ms ([performance, Dotio](../performance.md#dotio)), and the behavior benchmark reported no time.

Measured with the new cornered-enemy table on Lab `75b3b59`: an enemy that recovers two cells from the player in an arena with walls only along its border offers 11,775 cells per search with the player standing, 6,002 on one side of a walking player, and takes 2.7 ms per update on average, 15.9 ms at the slowest, with the player standing. A callgrind run of two such searches spends 27% in `segment_grid` (the rays), 20% in `WeightedGrid::clear` and 13% in `WeightedGrid::search`.

In the 24 seeds of the normal benchmark, no shelter search failed; the largest successful one offered 27 cells.

## Goals and non-goals

Goals:

- A cornered recovering enemy does not repeat a failed search at every decision.
- Dotio's behavior unchanged: the fingerprints of the behavior benchmark and the golden fingerprint test.
- The behavior benchmark reports the time per tick and the slowest tick, and times a cornered enemy.

Non-goals: a bound on the cost of one failed search (see *Decisions* and *Open points*); a faster `WeightedGrid::search` or `segment_grid`, which are Kinetra's; Dotio's `presentation/`, where another session works.

## Decisions

| Decision | Choice | Why |
| --- | --- | --- |
| Bound the search or search again only on a cell change | Search again only when the enemy's or the player's cell changes, for a search that found nothing | The roadmap item offers both. A bound on the cells offered changes which shelters exist: an enemy in an open area would give up on a far shelter. Remembering a failure keeps every result of the normal benchmark, and a failed search is the only expensive one (the largest successful search offered 27 cells). Decided by the author; the user was not available in this parallel session |
| What the remembered failure depends on | Enemy cell, player cell, fear, `Grid::revision()` and the enemy's spawn generation | The cells and the fear are the search's inputs at cell resolution. The walls change when the window streams or a test writes them; `Grid::revision()` counts the writes through `set_cell()`. The generation ends the memory when a pool slot is refilled (review lesson from #139) |
| Within the player's cell | Counted as failed again | Sight is tested from the player's exact position, so a step within the cell can hide a cell that was in sight. Waiting for the next cell change costs at most the time to cross a cell; no fingerprint moved |
| Where it lives | A private member of `RecoverState` | Each enemy embeds its own states, and only the recovery searches for shelters; `plan_shelter` stays a pure function |
| Time column | Rows *Time per tick (µs)* and *Slowest tick (ms)* per difficulty, and the time and slowest tick in `--per-seed` lines | The table's columns are the difficulties; a time per difficulty fits as rows. The timing wraps each `advance` with `steady_clock`, about 0.1% of a tick |
| Cornered case | A second table: an enemy recovering two cells from the player in a bordered arena, the player standing or walking three cells to and fro, Medium, as many updates as one run, at most 3,600 | A bordered arena has no shelter at all, the worst case. The walking player changes cell about once a second, which shows the cost that remains |

## Design

1. **Grid revision.** `Grid::revision()` counts the writes through `set_cell()`, which `fill()` and `generate()` use too.
2. **Remembered failure.** `RecoverState` keeps an optional `Search` key. When a decision would search, it forms the key from the enemy's cell, the player's cell, the fear, the grid's revision and the enemy's generation. If it equals the remembered failure, the search is not run and counts as failed. Otherwise `plan_shelter` runs: a found route replaces the path and clears the memory; a failure is remembered. A failure, remembered or new, at one hit left turns the enemy kamikaze, as before.
3. **Benchmark.** `Totals` sums the wall time of every tick and keeps the slowest; the report prints both per difficulty. `cornered()` builds a `World` with a bordered arena, places the player in its center and the enemy two cells below, out of arrows and in the recovery state, keeps its hits at two, and runs decisions every third update and `World::update_enemies` every update, timing each.

## Affected areas

`labs/dotio/include/dotio/ai/state.h`, `labs/dotio/src/ai/state.cpp`, `labs/dotio/include/dotio/navigation/grid.h`, `labs/dotio/src/navigation/grid.cpp`, `labs/dotio/tests/dotio_tests.cpp` (one case), `labs/dotio/tests/behavior_benchmark.cpp`, `labs/dotio/README.md`, `docs/performance.md` (Dotio, hotspot 6, a measured change, an open point), `docs/roadmap.md` (the item removed), this document and the design index. No Kinetra change, pointer move or `presentation/` change.

## Test plan

| Behavior | Test | Level |
| --- | --- | --- |
| A failed search is remembered and still counts at one hit left; a new player cell searches again and finds a shelter; changed walls search again although both cells are those of the failure | New: *a shelter search that found nothing is repeated only after a cell or a wall changes*. Without `Grid::revision()` in the key it fails at the last check | Targeted |
| Shelters out of sight, kamikaze only at one hit | Existing: *projectile segments and line of sight…*, *a failed escape triggers kamikaze only at exactly one health* | Targeted |
| Behavior unchanged | The golden fingerprint case, all of `^kinetra_dotio:`, and the behavior benchmark's fingerprints at 24 seeds, `--seconds 90`, before and after | Targeted |
| The benchmark runs | `kinetra_dotio_behavior_smoke` | Targeted |
| The cost | The cornered table, three interleaved runs before and after, the median | Targeted |

## Review

- The memory must not outlive the walls it was computed on: streaming writes the entering strips through `set_cell()`, so `Grid::revision()` covers it, and the new case's last step fails without it.
- The memory must not pass to the next occupant of a pool slot: the key holds the generation, which `Enemy::reset()` increments.
- A remembered failure must keep the kamikaze rule: the new case's second step checks it.
- The case asserts outcomes (a route behind a wall, kamikaze), not that the search was skipped, which has no observable result but its cost; the cornered table measures that.

## Verification

On 2026-11-28, cloud machine with four cores, GCC 13.3:

- `dev` preset: `kinetra_dotio_tests` and `kinetra_dotio_behavior_benchmark` built without warnings in `labs/dotio`; `ctest --preset dev -R '^kinetra_dotio:'` 56 of 56; `ctest --preset dev -R kinetra_dotio_behavior_smoke` 1 of 1.
- New case against the mutation without `Grid::revision()` in the key: fails at *Changed walls must search again*; passes with it.
- `release` preset, `kinetra_dotio_behavior_benchmark --seeds 24 --seconds 90`, three runs before (`75b3b59` with the benchmark commit) and after, interleaved: fingerprints `f960a88e95ddfd89 aecaf203dd8ed70c 94cd4b6559068b4c` in all six; the cornered table, median:

| Case | Before: per update, slowest | After: per update, slowest |
| --- | --- | --- |
| Player standing | 2,694 µs, 15.9 ms | 3.5 µs, 8.9 ms |
| Player walking | 1,584 µs, 12.8 ms | 71.4 µs, 9.7 ms |

- The normal benchmark's run, five interleaved runs each on one pinned core (`taskset -c 2`): median 22.61 s before and 22.77 s after, +0.7%; every pair was 0.6–5.8% slower after, within the before runs' spread of 21.8–23.3 s. The benchmark's enemies spend less than 0.1% of their time recovering, so the change cannot save time there.

## Pull request

Title: `perf(dotio): repeat a failed shelter search only after a cell or a wall changes`

Summary: a recovering enemy beside the player no longer repeats a shelter search that found nothing at every decision; the behavior benchmark reports times and a cornered enemy. Closes the roadmap item *Dotio shelter search without spikes* (hotspot 6).

Changes:
- `RecoverState` remembers its last failed search (both cells, fear, `Grid::revision()`, spawn generation) and counts the same inputs as failed again.
- `Grid::revision()` counts the writes to the walls.
- Behavior benchmark: time per tick and slowest tick per difficulty, and a cornered-enemy table.
- One new case; Dotio README, performance page, roadmap.

Verification, review notes and follow-up: as in this document. Dependencies and merge order: none; no Kinetra change or pointer move. Dotio's behavior, fingerprints and captures are unchanged.

## Open points

- One failed search still costs about 8 ms, once per cell change of the enemy or the player: a walking player beside a cornered enemy causes about one such update a second. A bound on the cells the search offers would cap it, at the price of far shelters in open areas; so would a faster `segment_grid` or `WeightedGrid::search` in Kinetra.
