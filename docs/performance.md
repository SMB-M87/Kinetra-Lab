# Performance

Where Lab's applications spend their time, measured on 2026-11-23, and how to measure a change against it. Each optimization is its own pull request, with this page's workload before and after and the golden lines unchanged; it updates the numbers here.

## Table of contents

- [Summary](#summary)
- [How to measure](#how-to-measure)
- [i4sim](#i4sim)
- [Demo](#demo)
- [Dotio](#dotio)
- [Hotspots](#hotspots)
- [Measured changes](#measured-changes)
- [Open points](#open-points)

[Documentation index](README.md) · [Project overview](../README.md) · [Roadmap](roadmap.md)

## Summary

The baseline is Lab `bae378f` with Kinetra `bc17b4f`, built in the `release` preset (GCC 13.3, `-O3`) and run headless on a cloud machine with four cores of an Intel Xeon at 2.3 GHz. Absolute times depend on the machine, so compare only runs on one machine. The i4sim times the roadmap quoted before came from a faster machine (9–10.5 s against 13–14.5 s on the large layout); the ratio between the two policies is about the same.

The times in this page's tables are the baseline's. The shares, in *Where the time goes* and in each application's profile, are profiled again after each optimization; the optimization's own before and after are under [Measured changes](#measured-changes).

| Application | Workload | Time | Per tick | Where the time goes |
| --- | --- | --- | --- | --- |
| i4sim | Motion benchmark: three layouts, two seeds, 50,000 ticks each | 28.0–28.6 s; 40.1–40.3 s with predictive passing | 0.25 ms on `8640x4800` (106 movers); 0.36 ms with passing | `priority_steer` (26%, 16% with passing); with passing, the spatial queries that form plans (25%). Contact resolution over every pair of movers was 46% until hotspot 2, the queries 32% with passing until hotspot 3, `priority_steer` 48% until hotspot 4 |
| Demo | Crowd soak: 60 simulated seconds, 7,200 ticks | 20.8–23.2 s at 240 agents; 9.4–10.0 s at 48 | 3.1 ms at 240 agents; 1.3–1.4 ms at 48, the default | Steering (69% at 240 agents) and `World::step` (54% at 48); `SpatialGrid::query` 40% and 32% of the run across both. `World::step` rebuilding its grid 14 times per tick from every body was 35% and 64% until hotspot 1 |
| Dotio | Behavior benchmark: 12 seeds, three difficulties, `--seconds 180` | 20.7–21.5 s | 0.055 ms, scripted player included | Prop contacts (41%); a shelter search over the whole window that finds nothing costs 7.5 ms |

What this means for a running application:

- **Demo** ran short of time. At the default 48 agents the simulation needed 1.3 ms per tick, so at 480 ticks per second (four times real time) it took 0.64 s of every second before anything was drawn, at any frame rate; 240 agents would have needed 1.5 s per second. The fixed clock's cap of 16 ticks per frame, replaced on 2026-11-27 by a budget of three quarters of a frame ([Demo open points](../labs/demo/README.md#open-points)), is where this showed, not its cause. Hotspot 1 cut a tick to 0.22 of its time at 48 agents and 0.65 at 240, measured on another machine; scaled, that is about 0.3 ms and 2.0 ms per tick, 0.14 s and 0.97 s of every second at 480 UPS, so 240 agents were still at the limit. Hotspot 3 cut a tick again to 0.56 of its time at 48 agents and 0.70 at 240: about 0.17 ms and 1.4 ms per tick, 0.08 s and 0.68 s of every second at 480 UPS.
- **i4sim** at its default 200 ticks per second spent 5% of a core on the large layout, 7% with passing, which put its ceiling there at about 4,000 ticks per second, 2,700 with passing. Hotspot 2 cut a tick on that layout to 0.51 of its time, 0.64 with passing, measured on another machine; scaled, that is about 2.6% and 4.5% of a core, and a ceiling of about 7,800 and 4,200 ticks per second, so the highest UPS settings still fell behind. Hotspot 3 cut a tick on that layout again to 0.80 of its time, 0.67 with passing: in all about 2.0% and 3.0% of a core, a ceiling of about 9,800 and 6,300 ticks per second. Hotspot 4 cut it again to 0.72, 0.83 with passing: in all about 1.5% and 2.5% of a core, a ceiling of about 13,600 and 7,600 ticks per second. A run of a million ticks reaches fewer, because the factory fills up: 6,700–7,200 ticks per second before hotspot 7 and about 9,800 after it, measured headless on 2026-11-27.
- **Dotio** spends 0.3% of a 60 Hz frame on an average tick. Its risk is a spike: a shelter search over the whole window that finds nothing costs 7.5 ms, about half a frame, and a cornered recovering enemy repeats its search at every decision, 20 times a second.

## How to measure

Build the workloads in the `release` preset:

```sh
cmake --preset release
cmake --build --preset release --target kinetra_i4sim_motion_benchmark kinetra_demo_crowd_tests \
    kinetra_demo_crowd_characterization_tests kinetra_dotio_behavior_benchmark
```

| Application | Command | Time it reports |
| --- | --- | --- |
| i4sim | `./build-release/kinetra_i4sim_motion_benchmark` runs 1,000,000 ticks per layout and seed by default. Add `--ticks 50000` to reproduce the earlier baseline | `elapsed_ms` and `ticks_per_second` per layout and seed ([motion benchmark](../labs/i4sim/tests/README.md#motion-benchmark)) |
| Demo | `./build-release/kinetra_demo_crowd_tests --test-case='agents stay around a standing player*' --duration=true` | Doctest's elapsed time for each 100,000-tick case. Divide ticks by seconds for measured UPS |
| Demo | `./build-release/kinetra_demo_crowd_characterization_tests --duration=true` | the same for the golden scenarios, 1.6–2.2 s each; 90% of it is the simulation, with the same profile as the soak cases |
| Dotio | `./build-release/kinetra_dotio_behavior_benchmark --seeds 1` runs 100,000 ticks per difficulty. Omit `--seeds 1` for all 12 seeds | Total ticks, elapsed seconds and measured UPS ([behavior benchmark](../labs/dotio/README.md#behavior-benchmark)) |

For a profile, build a second tree with frame pointers and symbols. It gave the same benchmark results as the release build, within 3% of its time:

```sh
cmake --preset release -B build-profile -DCMAKE_CXX_FLAGS="-g -fno-omit-frame-pointer"
cmake --build build-profile --target kinetra_i4sim_motion_benchmark
perf record -F 499 --call-graph fp -o i4sim.perf -- ./build-profile/kinetra_i4sim_motion_benchmark --blueprint labs/i4sim/blueprints/8640x4800.json --seed 42 > /dev/null
perf report -i i4sim.perf --no-children --sort symbol   # time in each function itself
perf report -i i4sim.perf --children --sort symbol      # including what it calls
```

- `perf` comes with the kernel tools of the distribution. In a cloud session on Ubuntu, `linux-tools-generic` installs it as `/usr/lib/linux-tools-<version>/perf`.
- Frame pointers lose the caller of some small functions. `--call-graph dwarf` on a shorter run (`--ticks 20000`) finds it.
- `valgrind --tool=callgrind` counts calls exactly; it runs about 50 times slower, so give it a short run.
- A comparison builds both versions on one machine, runs each three times and reports the median. The workload's results must not change: i4sim's CSV columns other than `elapsed_ms` and `ticks_per_second`, Dotio's fingerprints, and Demo's golden lines. Over three runs here, i4sim's total varied by 2% and Demo's cases by 5%.

## i4sim

Run time per layout in the baseline, both seeds, three runs:

| Layout | Movers | Default | Predictive passing |
| --- | --- | --- | --- |
| `test-environment` | 11 | 0.36–0.38 s | 0.41–0.43 s |
| `3840x2400` | 25 | 1.1–1.3 s | 1.3–1.4 s |
| `8640x4800` | 106 | 12.2–13.1 s | 17.8–18.9 s |

The large layout is 86% of the run after hotspot 2 (88% in the baseline), so the profile is mostly its profile. Share of the run time after hotspot 4, profiled on the machine of its [measured change](#measured-changes) from about 5,700 samples (default) and 9,400 (with passing):

| Where | Default | With passing | Why |
| --- | --- | --- | --- |
| `MotionStep::choose_acceleration` | 39% | 25% | `kinetra::priority_steer` (26% and 16%), which tests only the steps of a neighbor that can overlap each step of the mover; it tested all (horizon + 1)² = 1,089 pairs, 48% and 31%, until hotspot 4. `kinetra::steer` 10% and 7% |
| `PredictivePassing::form_plans` (since then `kinetra::PassingCoordinator::step`, which i4sim's [predictive_passing.cpp](../labs/i4sim/src/simulation/predictive_passing.cpp) calls and which forms the plans) | – | 30% | One `SpatialGrid::query` per eligible mover per tick, over a square that grows with the passing horizon: 25% in the query. Before hotspot 3 the query and its sort were 32% of a longer run |
| `MotionStep::surroundings` | 18% | 15% | `SpatialGrid::query` per moving mover (11% and 10%) |
| `MotionStep::resolve_contacts` ([motion_step.cpp](../labs/i4sim/src/simulation/motion_step.cpp)) | 15% | 11% | It tests every pair of movers each tick, 5,565 pairs on `8640x4800`, on bounds computed once per mover; before hotspot 2 it computed both bounds again for each pair, 46% and 32% of the run. About a third of what is left is the distance from every mover to every border |
| `Production::update` | 13% | 8% | Product scheduling |
| `SpatialGrid::rebuild` | 4% | 2% | Mostly the index of mover bounds, built anew every tick; 9% and 6% before hotspot 3 |

`kinetra::validate`, which each steering and collision call runs on every body it is given, takes 10% (7% with passing); allocation and freeing 6% (7%); `kinetra::bounds` 3% (2%), with `sincosf` 2% (1%).

## Demo

| Case | Agents | Time, three runs | Per tick |
| --- | --- | --- | --- |
| Dense crowd, seed 123, steering wander | 240 | 22.2–22.6 s | 3.1 ms |
| Dense crowd, seed 456, steering wander | 240 | 22.6–23.2 s | 3.2 ms |
| Dense crowd, seed 123, route wander | 240 | 20.8–21.2 s | 2.9 ms |
| Standing player, steering wander | 48 | 9.6–10.0 s | 1.3–1.4 ms |
| Standing player, route wander | 48 | 9.4–9.5 s | 1.3 ms |

The world holds 489 bodies at 48 agents and 681 at 240; 362 of them are fixed terrain. Share of the run time after hotspot 3, profiled on the machine of its [measured change](#measured-changes) from about 6,700 samples (240 agents, seed 123, steering wander) and 1,700 (48 agents, standing player, steering wander):

| Where | 240 agents | 48 agents | Why |
| --- | --- | --- | --- |
| `kinetra::World::step` ([physics.cpp](../external/Kinetra/src/simulation/physics.cpp)) | 26% | 54% | Two substeps, each with a sweep pass and six correction passes. Before hotspot 1 it was 55% and 88% |
| of which `SpatialGrid::rebuild` | 4% | 8% | Every pass rebuilds the index of the moving bodies, at least 14 times per tick; the fixed terrain has an index of its own, rebuilt only when a fixed body changes. Before hotspot 1 every rebuild took all bodies, 35% and 64% |
| of which `SpatialGrid::query` | 11% | 20% | About 3,900 queries per tick at 240 agents (callgrind, baseline): bodies in the sweep passes, moving bodies in the correction passes. A moving body queries both indexes; a fixed body, in the sweep passes, only the moving one |
| `Scene::steer_agents` ([scene.cpp](../labs/demo/src/world/scene.cpp)) | 69% | 31% | |
| of which `SpatialGrid::query` | 29% | 12% | Two queries per agent per tick, for neighbors and terrain. The neighbor query covers the whole avoidance horizon, so it visits many cells and boxes; the query itself no longer hashes, deduplicates or, for one cell, sorts |
| of which `kinetra::avoid_collisions` | 23% | 7% | Reciprocal avoidance |

Allocation and freeing take 6% of the run at 240 agents and 8% at 48; before hotspot 1, 21% and 34%, mostly from the grid.

## Dotio

The behavior benchmark ran 388,800 ticks in 20.7–21.5 s over two runs: 55 µs per tick with the scripted player. Its share of the run time:

| Where | Share | Why |
| --- | --- | --- |
| `World::update_objects` ([world.cpp](../labs/dotio/src/world.cpp)) | 41% | Six contact passes; each tests every prop (a crate per loaded room) against the player, the whole enemy pool and every other prop, then against the walls |
| `World::update_enemies` | 20% | Enemy movement, separation and walls |
| `World::stream_enemies` | 5% | Residency and spawning |

The benchmark's enemies recover for at most 0.1% of the time, so the shelter search does not show in the profile. Its worst case was measured on its own: Kinetra's `WeightedGrid::search` on Dotio's 155 × 155 window, with every fourth cell of every fourth row blocked and a predicate that accepts nothing, offers 22,504 cells and takes 7.5 ms. Dotio's own search ([route.cpp](../labs/dotio/src/navigation/route.cpp)) enters only cells on the enemy's side of the player, a quarter to a half of the window, but casts a ray for every cell it is offered. `RecoverState::update` ([state.cpp](../labs/dotio/src/ai/state.cpp)) searches again at every decision, every third update, while the player is within 2.5 cells, or while the enemy sees the player and has no route.

## Hotspots

Ordered by what an optimization would save. The direction is a proposal; its pull request decides.

| # | Hotspot | Repository | Share | Direction |
| --- | --- | --- | --- | --- |
| 1 | `World::step` rebuilds its grid 14 times per tick from every body, fixed ones included | Kinetra | Demo: 64% at 48 agents, 35% at 240 | Done on 2026-11-24: fixed bodies in an index of their own, rebuilt only when one changes, and the bucket storage reused; the candidate pairs keep their order. Demo's soak 78% shorter at 48 agents, 35% at 240 ([measured changes](#measured-changes)) |
| 2 | i4sim's contact resolution tests every pair and recomputes both bounds per pair | Lab | i4sim: 46%, 32% with passing | Done on 2026-11-24: bounds once per mover, the run 47% shorter, 35% with passing ([measured changes](#measured-changes)). A `SpatialGrid` broad phase was slower at 106 movers, so every pair is still tested, on the ready boxes |
| 3 | `SpatialGrid::query` hashes every cell, allocates and sorts on every call | Kinetra | i4sim after hotspot 2: 14%; with passing 32% in plan forming and 10% elsewhere; Demo after hotspot 1: 47% at 240 agents, 43% at 48 | Done on 2026-11-24: a dense cell array for a compact area, each box reported from one cell, and a query into the caller's buffer. i4sim 20% shorter, 33% with passing; Demo's soak 30% shorter at 240 agents, 44% at 48 ([measured changes](#measured-changes)) |
| 4 | `priority_steer` tests (horizon + 1)² pairs of predicted positions per neighbor | Kinetra | i4sim after hotspot 3: 48%, 31% with passing | Done on 2026-11-24: for each step of the mover, only the interval of the neighbor's steps that can overlap, widened by a bound on the rounding error, is tested, so the same first pair is found. i4sim 28% shorter, 18% with passing ([measured changes](#measured-changes)) |
| 5 | `bounds` of a box calls `sincosf` twice | Kinetra | i4sim: 7% in `sincosf`; after hotspot 4 `bounds` 3% (2% with passing), `sincosf` 2% (1%) | Not done, decided on 2026-11-24: after hotspots 1 to 4, one rotation per call would save about half of `sincosf`, about 1% of i4sim, too little for a pull request of its own ([design](../external/Kinetra/docs/design/2026-11-24-engine-hotspots.md#step-4-box-bounds-not-done)) |
| 6 | Dotio's shelter search that finds nothing, repeated at every decision | Lab | none on average; up to 7.5 ms per search | Bound the search's cost, or search again only when the player or the enemy changes cell; the behavior benchmark gets a time column and a cornered-enemy case |
| 7 | `priority_steer` calls `collide()`, which validates both bodies again, for every neighbor, and narrows the neighbor's steps for every one of the mover's (horizon + 1) steps | Kinetra | i4sim, a long run on `8640x4800` profiled on 2026-11-27: `priority_steer` 31% with what it calls, `validate` 11%, of which 6.5% from `priority_steer` and its `collide()` | Done on 2026-11-27: `collide()` only for a neighbor whose box overlaps on both axes, by the same expressions, and only the mover's steps that can lie within the neighbor's predicted path; every result unchanged. i4sim 18% shorter, 15% with passing; a million ticks on `8640x4800` 31% shorter ([measured changes](#measured-changes)) |
| 8 | `MotionStep::surroundings` builds three lists and a query result per mover and tick, and measures the distance to every border | Lab | i4sim, a long run on `8640x4800` profiled on 2026-11-27 after hotspot 7: 27% with the spatial query, allocation and freeing 6–7% | Done on 2026-11-27: the lists and the query buffer are reused, and a `SpatialGrid` over the borders' boxes returns the borders that can be near, in their order; every result unchanged. i4sim 12% shorter, 8% with passing ([measured changes](#measured-changes)) |
| 9 | On `3840x2400`, i4sim's contact resolution measures every mover's distance to every border, waiting products test every producer, and each tick allocates its snapshot, bounds, index and contact set | Lab | i4sim, a million ticks on `3840x2400` profiled on 2026-11-28: contact resolution 30%, `Production::update` 12%, `bounds` 9.5% | Done on 2026-11-28: borders of a contact through the border index, remembered per mover until it moves, the supporting producers listed once, boxes remembered per mover, and the tick's buffers kept; every result unchanged. `3840x2400` from 72,000 to 108,000 ticks per second ([measured changes](#measured-changes)) |
| 10 | After hotspot 9, on `3840x2400`, the stall detector computes every mover's footprint every tick, `SpatialGrid` divides four coordinates per box and query and rebuilds a dense array of 25 movers every tick, steering validates the same bodies again, and contact resolution sends every near border through `collide()` | Kinetra, with Lab | i4sim, 40,000 ticks on `3840x2400` profiled with callgrind on 2026-11-28: the stall detector 13% with `legs_of` 7.8%, `validate` 13%, `SpatialGrid` 20%, contact resolution 10% | Done on 2026-11-28: legs only for a new episode, cells by a product with the reciprocal, every box tested in a query over small grids, which keep no cells, each steering input validated once, and `collide()` skipped for unrotated boxes that are apart. A million ticks 23–35% faster on the bundled floors ([measured changes](#measured-changes)) |
| 11 | After hotspot 10, on `3840x2400`, contact resolution tests the boxes of every mover pair, every moving mover queries the border index twice per tick, and the bounds of a moved mover rotate its axes by an angle of 0 | Lab | i4sim, 40,000 ticks on `3840x2400` profiled with callgrind on 2026-11-28: contact resolution 12% self, `SpatialGrid::query` 12%, `box_of` 3.8% | Done on 2026-11-28: pairs by a sweep over the boxes sorted by their left edge, each mover's border candidates kept for a square 32 mm wider than it needs, and an unrotated box bounded by its position and extents; every result unchanged. A million ticks 14% faster on `test-environment` and `3840x2400`, 200,000 on `8640x4800` 22% ([measured changes](#measured-changes)) |
| 12 | After hotspot 11, on `3840x2400`, `kinetra::validate(Body)` tests and branches on every field of a body about four times per mover and tick, a rebuild of the mover index of 25 boxes computes every box's cells, which a grid of so few boxes does not keep, and the stall observation builds a temporary entry per mover | Kinetra, with Lab | i4sim, 40,000 ticks on `3840x2400` profiled with callgrind on 2026-11-28: `validate` 12%, `SpatialGrid::cells` 7.6% and `rebuild` 2.2%, Lab's stall observation 5% self | Done on 2026-11-28: a body's fields tested together, cell coordinates floored by truncation, a grid of at most 32 boxes rebuilt without its cells, and the stall observation assigned in place; every result unchanged. 6–12% fewer instructions; a million ticks 9% faster on `test-environment` and `3840x2400` ([measured changes](#measured-changes)) |
| 13 | After hotspot 12, on `3840x2400`, i4sim's contact resolution copies every body each tick for the rare tick that resolves a contact, and builds each near border's wall anew; the snapshot and the stall observation copy every body with its empty `vertices` vector; and RIGHT OF WAY, off by default, is asked about every mover twice per tick | Lab | i4sim, 40,000 ticks on `3840x2400` profiled with callgrind on 2026-11-28: contact resolution 15% with what it calls, vector code in it 2.0%, in the snapshot 2.0% and in the stall observation 1.0%; RIGHT OF WAY 0.9% | Done on 2026-11-28: the bodies copied only before a tick's first contact, each border's wall built once with the floor, a body without vertices assigned field by field, and RIGHT OF WAY's checks skipped until it steps; every result unchanged. 4–6% fewer instructions ([measured changes](#measured-changes)) |
| 14 | After hotspot 13, on `3840x2400`, steering validates each moving mover three times a tick and each of its neighbors twice, and every profile but Original computes all of priority steering for its collision force alone | Kinetra, with Lab | i4sim, 40,000 ticks on `3840x2400` profiled with callgrind on 2026-11-28: `validate` 10.8%, of which 7.1% from steering; `priority_steer` 12.7% with what it calls | Done on 2026-11-28: a `kinetra::ValidBody` that steering takes without validating it again, each body validated once a tick, and priority steering's other forces computed only while Debug Mode or the inspector shows them; every result unchanged. 11–13% fewer instructions ([measured changes](#measured-changes)) |
| 15 | After hotspot 14, on `3840x2400` and `8640x4800`, production plans a departure for every free mover nearer than its choice so far, plans a route that the departure replaces at once, and asks every supporting producer's deque for its size for each waiting product every tick | Lab | i4sim, 40,000 ticks on `3840x2400` profiled with callgrind on 2026-11-28: production 13.3% with routing, 2.9% of it departures for movers a nearer one replaced; `deque::size` 6.6% on `8640x4800` | Done on 2026-11-28: the free movers tried nearest first, `Goals::set` given the departure, and the queues kept in vectors; every result unchanged. 0.6–8.3% fewer instructions ([measured changes](#measured-changes)) |
| 16 | After hotspot 15, on `3840x2400`, the engine's stall detector validates every mover's body every tick, of which it reads only the position | Kinetra, with Lab | i4sim, 40,000 ticks on `3840x2400` profiled with callgrind on 2026-11-28: `validate(Body)` from the stall detector 4.2% | Done on 2026-11-28: `StallMover` holds a `kinetra::ValidBody`, which Lab's stall observation moves with `ValidBody::move_to()`, checking only the motion, when every other field is the same; every result unchanged. 2.0–2.6% fewer instructions ([measured changes](#measured-changes)) |

Not worth an optimization now: Dotio's prop contacts (41% of 0.3% of a frame). i4sim's production scheduling and `validate` were 4% each in the baseline and were 13% and 10% after hotspot 4; hotspot 9 listed the supporting producers once, hotspot 10 validates each steering input once, hotspot 12 tests a body's fields together, hotspot 13 copies Lab's bodies only where they are needed, hotspot 14 validates each steering body once a tick and computes the diagnostic forces only for a view, hotspot 15 plans fewer departures and keeps the queues in vectors, hotspot 16 gives the stall detector valid bodies, and the shares that lead now are under *Open points*.

## Measured changes

Each optimization measures its workload before and after on one machine, in one session, three runs each, and gives the median. Absolute times differ per machine, so compare a row's before and after, not a row with the baseline tables above.

| Date | Change | Workload | Before | After | Change in time |
| --- | --- | --- | --- | --- | --- |
| 2026-11-24 | Hotspot 2: i4sim's contact resolution computes bounds once per mover ([design](design/2026-11-24-i4sim-contact-pairs.md)) | i4sim motion benchmark, default; with `--predictive-passing` | 40.6 s; 59.0 s | 21.6 s; 38.2 s | −47%; −35%. On `8640x4800` 0.36 to 0.19 ms per tick, with passing 0.54 to 0.34 ms. Cloud machine: four cores of an Intel Xeon at 2.1 GHz, GCC 13.3, about 1.45 times slower than the baseline's |
| 2026-11-24 | Hotspot 1: `World::step` indexes fixed bodies once, when they change ([design](../external/Kinetra/docs/design/2026-11-24-engine-hotspots.md)) | Demo crowd soak at 48 agents, steering and route wander; at 240 agents, seeds 123 and 456 and route wander | 12.1 s, 12.0 s; 28.0 s, 28.9 s, 26.0 s | 2.7 s, 2.5 s; 18.1 s, 18.5 s, 16.3 s | −78%, −79%; −35%, −36%, −37%. The golden scenarios 1.0–1.5 s instead of 2.0–2.7 s; i4sim and Dotio within run-to-run noise (−1% to −3%). Cloud machine: four cores of an Intel Xeon at 2.1 GHz, GCC 13.3, about 1.25 times slower than the baseline's on Demo |
| 2026-11-24 | Hotspot 3: `SpatialGrid` stores a compact area densely; a query there hashes nothing, needs no deduplication and sorts only across cells, and can write into the caller's buffer (Lab's callers keep the returning one) ([design](../external/Kinetra/docs/design/2026-11-24-engine-hotspots.md)) | i4sim motion benchmark, default; with `--predictive-passing`. Demo crowd soak at 48 agents, steering and route wander; at 240 agents, seeds 123 and 456 and route wander | 19.8 s; 34.3 s. 2.9 s, 2.6 s; 18.8 s, 18.9 s, 16.0 s | 15.8 s; 23.1 s. 1.6 s, 1.4 s; 13.3 s, 13.4 s, 11.7 s | −20%; −33%. −44%, −45%; −30%, −29%, −27%. On `8640x4800` 0.34 to 0.27 ms per tick, with passing 0.62 to 0.41 ms; Dotio unchanged. Measured on top of hotspots 1 and 2, the same machine as hotspot 1 |
| 2026-11-24 | Hotspot 4: `priority_steer` tests only the steps that can overlap ([design](../external/Kinetra/docs/design/2026-11-24-engine-hotspots.md)) | i4sim motion benchmark, default; with `--predictive-passing` | 15.8 s; 22.5 s | 11.4 s; 18.4 s | −28%; −18%. On `8640x4800` 0.27 to 0.19 ms per tick, with passing 0.40 to 0.33 ms; Demo and Dotio unchanged. Measured on top of hotspots 1 to 3, the same machine |
| 2026-11-27 | Hotspot 7: `priority_steer` skips `collide()` for neighbors that do not touch and the mover's steps that cannot meet a neighbor ([design](design/2026-11-27-tick-rates.md#step-2-the-hotspot-of-a-long-run)) | i4sim motion benchmark, `--ticks 50000`, default; with `--predictive-passing`. The default set at a million ticks, once | 12.2 s; 20.1 s. On `8640x4800` 148 s and 138 s | 10.0 s; 17.1 s. 102 s and 102 s | −18%; −15%. On `8640x4800` 9,500 to 12,900 ticks per second at 50,000 ticks, 6,700–7,200 to 9,800 at a million; `MAS-demonstrator` 290,000–310,000 at a million. Cloud machine: four cores, GCC 13.3, `release` preset; the CSV columns other than `elapsed_ms` and `ticks_per_second` unchanged |
| 2026-11-27 | Hotspot 8: i4sim's surroundings reuse their lists and find borders through an index ([design](design/2026-11-27-i4sim-surroundings.md)) | i4sim motion benchmark, `--ticks 50000`, default; with `--predictive-passing` | 9.8 s; 18.4 s | 8.6 s; 17.0 s | −12%; −8%. On `8640x4800` 12,400 to 14,100 ticks per second at 50,000 ticks; a million ticks there about 11,100 (9,800 after hotspot 7). Measured on top of hotspot 7 and Kinetra `main` of 2026-11-27, the same machine; the CSV columns other than `elapsed_ms` and `ticks_per_second` unchanged |
| 2026-11-28 | Hotspot 9: i4sim's contacts find borders through the index and remember them per mover, production lists its supporting producers once, and the tick keeps its buffers ([design](design/2026-11-28-i4sim-100k-ticks.md)) | `kinetra_i4sim --ticks 1000000 --seed 42` on `3840x2400` and `test-environment`, `--ticks 200000` on `8640x4800`; i4sim motion benchmark, `--ticks 50000`, default; with `--predictive-passing` | 72,000, 241,000 and 9,500 ticks per second; 10.9 s; 25.0 s | 108,000, 332,000 and 10,100 ticks per second; 10.0 s; 23.7 s | −34%, −27% and −5% in time; −9%; −5%. Lab `8b1115e`, Kinetra `1dd9c83`; cloud machine: four cores, GCC 13.3, `release` preset; the summaries and the benchmark's columns other than `elapsed_ms` and `ticks_per_second` unchanged in seven modes |
| 2026-11-28 | Hotspot 10: the engine's shares of a long i4sim run, and Lab's contacts of boxes that are apart ([design](../external/Kinetra/docs/design/2026-11-28-i4sim-engine-hotspots.md)) | `kinetra_i4sim --ticks 1000000 --seed 42` on `test-environment` and `3840x2400`, `--ticks 200000` on `8640x4800` | 462,000, 156,000 and 14,000 ticks per second | 623,000, 191,000 and 15,200 ticks per second | −26%, −19% and −8% in time. Lab `2f8f94e`, Kinetra `759534d`; cloud machine: four cores, GCC 13.3, `release` preset, faster than hotspot 9's; the summaries and the benchmark's columns other than `elapsed_ms` and `ticks_per_second` unchanged in ten modes, three of them with contacts |
| 2026-11-28 | Hotspot 11: Lab's contact pairs by a sweep, border candidates kept per mover, unrotated boxes bounded directly ([design](design/2026-11-28-i4sim-hotspot-11.md)) | `kinetra_i4sim --ticks 1000000 --seed 42` on `test-environment` and `3840x2400`, `--ticks 200000` on `8640x4800` | 529,000, 188,800 and 14,200 ticks per second | 614,000, 219,200 and 18,200 ticks per second | −14%, −14% and −22% in time; in instructions −8.5%, −18% and −26%. Lab `28338ed`, Kinetra `2fd1a37`; cloud machine: four cores, GCC 13.3, `headless` preset, one pinned core, medians of five to nine interleaved runs; the summaries and the benchmark's columns other than `elapsed_ms` and `ticks_per_second` unchanged in eleven modes, four of them with contacts |
| 2026-11-28 | Hotspot 12: `kinetra::validate(Body)` tests a body's fields together, `SpatialGrid` floors by truncation and rebuilds a grid of few boxes without its cells, and Lab's stall observation is assigned in place ([design](../external/Kinetra/docs/design/2026-11-28-i4sim-hotspot-12.md)) | `kinetra_i4sim --ticks 1000000 --seed 42` on `test-environment` and `3840x2400`, `--ticks 200000` on `8640x4800` | 657,000, 227,500 and 19,560 ticks per second | 720,000, 251,200 and 20,220 ticks per second | −8.8%, −9.4% and −3.3% in time, the last within the machine's variation; in instructions −11.6%, −10.2% and −5.5%. Lab `028724d`, Kinetra `562931a`; cloud machine: four cores, GCC 13.3, `headless` preset, one pinned core, medians of seven interleaved runs, faster than hotspot 11's; the summaries and the benchmark's columns other than `elapsed_ms` and `ticks_per_second` unchanged in twelve modes, four of them with contacts |
| 2026-11-28 | Hotspot 13: Lab's contact resolution copies the bodies only before a tick's first contact and builds the border walls once, a body without vertices is assigned field by field, and RIGHT OF WAY's checks wait until it steps ([design](design/2026-11-28-i4sim-hotspot-13.md)) | `kinetra_i4sim --ticks 1000000 --seed 42` on `test-environment` and `3840x2400`, `--ticks 200000` on `8640x4800` | 487,000, 189,600 and 14,420 ticks per second | 533,500, 193,600 and 15,020 ticks per second | −9%, −2% and −4% in time, within the machine's variation of up to 40%; in instructions −6.2%, −5.2% and −3.8%. Lab `c1adc81` (#171), Kinetra `09a02ab`; cloud machine: four cores, GCC 13.3, `headless` preset, one pinned core, medians of seven interleaved runs, slower than hotspot 12's; the summaries and the benchmark's columns other than `elapsed_ms` and `ticks_per_second` unchanged in twelve modes, four of them with contacts |
| 2026-11-28 | Hotspot 14: steering takes `kinetra::ValidBody`, validated once a tick, and i4sim computes priority steering's diagnostic forces only while a view shows them ([design](../external/Kinetra/docs/design/2026-11-28-valid-bodies.md)) | `kinetra_i4sim --ticks 1000000 --seed 42` on `test-environment` and `3840x2400`, `--ticks 200000` on `8640x4800` | 625,000, 201,800 and 16,360 ticks per second | 638,300, 223,800 and 19,270 ticks per second | −2%, −10% and −15% in time, on a machine that varied by up to 40%; in instructions −11.9%, −10.6% and −12.8%. Lab `608a358` (Kinetra-Lab#172), Kinetra `09a02ab`; cloud machine: four cores, GCC 13.3, `headless` preset, one pinned core, medians of seven interleaved runs; the summaries and the benchmark's columns other than `elapsed_ms` and `ticks_per_second` unchanged in twelve modes, four of them with contacts |
| 2026-11-28 | Hotspot 15: production tries the free movers nearest first for a departure, `Goals::set` takes the departure, and the queues are vectors ([design](design/2026-11-28-i4sim-hotspot-15.md)) | `kinetra_i4sim --ticks 1000000 --seed 42` on `test-environment` and `3840x2400`, `--ticks 200000` on `8640x4800` | 546,600, 198,900 and 16,590 ticks per second | 541,100, 205,900 and 16,980 ticks per second | +1%, −3% and −2% in time, within the machine's variation of up to 29%; in instructions −0.6%, −3.7% and −8.3%. Lab `75b3b59`, Kinetra `222eacd`; cloud machine: four cores, GCC 13.3, `headless` preset, one pinned core, medians of seven interleaved runs; the summaries and the benchmark's columns other than `elapsed_ms` and `ticks_per_second` unchanged in twelve modes, two of them with contacts |
| 2026-11-28 | Hotspot 16: the engine's stall detector takes `kinetra::ValidBody` bodies, which Lab moves each tick with `ValidBody::move_to()` ([design](../external/Kinetra/docs/design/2026-11-28-stall-valid-bodies.md)) | `kinetra_i4sim --ticks 1000000 --seed 42` on `test-environment` and `3840x2400`, `--ticks 200000` on `8640x4800` | 508,600, 190,700 and 15,980 ticks per second | 525,500, 208,500 and 16,530 ticks per second | −3%, −9% and −3% in time, within the machine's variation of up to 36%; in instructions −2.6%, −2.3% and −2.0%. Against hotspot 15 (Lab `a196b46`, Kinetra `222eacd`); cloud machine: four cores, GCC 13.3, `headless` preset, one pinned core, medians of seven interleaved runs; the summaries and the benchmark's columns other than `elapsed_ms` and `ticks_per_second` unchanged in twelve modes, two of them with RIGHT OF WAY |

## Open points

- The runs are headless: drawing and the runtime are not in this baseline, and neither is the desktop target (Artix). A frame-time check of Demo at 480 UPS belongs in a playtest, with the frame-time graph of the debug menu.
- After hotspot 16, on `3840x2400`: `kinetra::validate` 3.0% self, nearly all of it steering's once-a-tick validation; `steer` 11.3% with what it calls; `SpatialGrid::query` 9.0%, mostly from `surroundings`, and `SpatialGrid::rebuild` 4.4%; the engine's stall detector 4.3%. In Lab: `surroundings` 18.8% with the query, contact resolution 15.5% with what it calls, production 10.1% with routing (`WeightedGrid::path` 3.7%), and the stall observation 10.1% with the engine's detector ([design, open points](../external/Kinetra/docs/design/2026-11-28-stall-valid-bodies.md#open-points)).
- The Dotio benchmark reports no time, and the shelter search's worst case was measured with a program that is not in the repository; hotspot 6 adds both to the benchmark.
