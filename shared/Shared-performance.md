# Performance

Where Lab's applications spend their time, and how to measure a change. Each optimization is its own pull request, with this page's workload before and after and the golden lines unchanged; it updates the numbers here.

## Table of contents

- [Current state](#current-state)
- [How to measure](#how-to-measure)
- [The baseline of 2026-11-23](#the-baseline-of-2026-11-23)
- [i4sim](#i4sim)
- [Demo](#demo)
- [Dotio](#dotio)
- [Hotspots](#hotspots)
- [Measured changes](#measured-changes)
- [Open points](#open-points)

[Documentation index](Home) · [Project overview](Project-overview) · [Issues](https://github.com/SMB-M87/Kinetra-Lab/issues)

## Current state

The latest number per application, from the last hotspot that measured it and scaled to the [baseline](#the-baseline-of-2026-11-23)'s machine, which also has the history:

- **Demo:** about 0.17 ms per tick at the default 48 agents and 1.4 ms at 240, so 480 ticks per second take 0.08 s and 0.68 s of every second (hotspot 3).
- **i4sim:** about 1.5% of a core on the large layout at its default 200 ticks per second, 2.5% with predictive passing (hotspot 4); a run of a million ticks reaches about 9,800 ticks per second (hotspot 7).
- **Dotio:** 0.3% of a 60 Hz frame on an average tick; a failed shelter search costs about 8 ms, once each time a cornered enemy or the player changes cell (hotspot 6).

Evo is not in this baseline or its hotspots: it measures itself, `kinetra_evo --speed-table` prints how fast a tick runs at 100 to 3,000 creatures ([reference](Evo-reference)).

## How to measure

Build the workloads in the `release` preset:

```sh
cmake --preset release
cmake --build --preset release --target kinetra_i4sim_motion_benchmark kinetra_bench kinetra_demo_crowd_tests \
    kinetra_demo_crowd_characterization_tests kinetra_dotio_cornered_benchmark
```

| Application | Command | Time it reports |
| --- | --- | --- |
| i4sim | `./build-release/kinetra_i4sim_motion_benchmark` runs 1,000,000 ticks per layout and seed by default. Add `--ticks 50000` to reproduce the earlier baseline | `elapsed_ms` and `ticks_per_second` per layout and seed ([motion benchmark](I4sim-tests-experiments#the-motion-benchmark)) |
| i4sim | `./build-release/kinetra_bench run labs/i4sim/experiments/standard.json` runs 400 runs of 50,000 ticks on every hardware thread; `--compare DIR` checks a change against an earlier output | The wall time against the experiment's budget, 150 s; 90 s on the cloud machine's four threads ([experiments](I4sim-tests#experiments)) |
| Demo | `./build-release/kinetra_demo_crowd_tests --test-case='agents stay around a standing player*' --duration=true` | Doctest's elapsed time for each 100,000-tick case. Divide ticks by seconds for measured UPS |
| Demo | `./build-release/kinetra_demo_crowd_characterization_tests --duration=true` | the same for the golden scenarios, 1.6–2.2 s each; 90% of it is the simulation, with the same profile as the soak cases |
| Dotio | `./build-release/kinetra_bench run labs/dotio/experiments/standard.json --jobs 1` plays the behavior benchmark's 36 games of 10,800 ticks one after another | The time per tick and the slowest tick per difficulty, `elapsed_ms` and `ticks_per_second` per run in `runs.csv` (the simulation updates without the scripted player), and the wall time ([experiments](Dotio-tests#experiments)) |
| Dotio | `./build-release/kinetra_dotio_cornered_benchmark` | The time per update of a cornered enemy whose every shelter search fails |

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

## The baseline of 2026-11-23

History: the state before the hotspots below, kept as the reference each optimization was measured against. The current state is [above](#current-state).

The baseline is Lab `bae378f` with Kinetra `bc17b4f`, built in the `release` preset (GCC 13.3, `-O3`) and run headless on a cloud machine with four cores of an Intel Xeon at 2.3 GHz. Absolute times depend on the machine, so compare only runs on one machine. The i4sim times the roadmap quoted before came from a faster machine (9–10.5 s against 13–14.5 s on the large layout); the ratio between the two policies is about the same.

The times in this page's tables are the baseline's. The shares, in *Where the time goes* and in each application's profile, are profiled again after each optimization; the optimization's own before and after are in its design document, and up to 2026-11-30 in the [performance log](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-performance-log#measured-changes).

| Application | Workload | Time | Per tick | Where the time goes |
| --- | --- | --- | --- | --- |
| i4sim | Motion benchmark: three layouts, two seeds, 50,000 ticks each | 28.0–28.6 s; 40.1–40.3 s with predictive passing | 0.25 ms on `8640x4800` (106 movers); 0.36 ms with passing | `priority_steer` (26%, 16% with passing); with passing, the spatial queries that form plans (25%). Contact resolution over every pair of movers was 46% until hotspot 2, the queries 32% with passing until hotspot 3, `priority_steer` 48% until hotspot 4 |
| Demo | Crowd soak: 60 simulated seconds, 7,200 ticks | 20.8–23.2 s at 240 agents; 9.4–10.0 s at 48 | 3.1 ms at 240 agents; 1.3–1.4 ms at 48, the default | Steering (69% at 240 agents) and `World::step` (54% at 48); `SpatialGrid::query` 40% and 32% of the run across both. `World::step` rebuilding its grid 14 times per tick from every body was 35% and 64% until hotspot 1 |
| Dotio | Behavior benchmark: 12 seeds, three difficulties (before LEGENDARY), `--seconds 180`; now Dotio's standard experiment | 20.7–21.5 s | 0.055 ms, scripted player included | Prop contacts (41%); a shelter search over the whole window that finds nothing costs 7.5 ms |

What this means for a running application:

- **Demo** ran short of time. At the default 48 agents the simulation needed 1.3 ms per tick, so at 480 ticks per second (four times real time) it took 0.64 s of every second before anything was drawn, at any frame rate; 240 agents would have needed 1.5 s per second. The fixed clock's cap of 16 ticks per frame, replaced on 2026-11-27 by a budget of three quarters of a frame ([Demo open points](Demo-changing#open-points)), is where this showed, not its cause.
  - Hotspot 1 cut a tick to 0.22 of its time at 48 agents and 0.65 at 240, measured on another machine; scaled, that is about 0.3 ms and 2.0 ms per tick, 0.14 s and 0.97 s of every second at 480 UPS, so 240 agents were still at the limit.
  - Hotspot 3 cut a tick again to 0.56 of its time at 48 agents and 0.70 at 240: about 0.17 ms and 1.4 ms per tick, 0.08 s and 0.68 s of every second at 480 UPS.
- **i4sim** at its default 200 ticks per second spent 5% of a core on the large layout, 7% with passing, which put its ceiling there at about 4,000 ticks per second, 2,700 with passing.
  - Hotspot 2 cut a tick on that layout to 0.51 of its time, 0.64 with passing, measured on another machine; scaled, that is about 2.6% and 4.5% of a core, and a ceiling of about 7,800 and 4,200 ticks per second, so the highest UPS settings still fell behind.
  - Hotspot 3 cut a tick on that layout again to 0.80 of its time, 0.67 with passing: in all about 2.0% and 3.0% of a core, a ceiling of about 9,800 and 6,300 ticks per second.
  - Hotspot 4 cut it again to 0.72, 0.83 with passing: in all about 1.5% and 2.5% of a core, a ceiling of about 13,600 and 7,600 ticks per second.
  - A run of a million ticks reaches fewer, because the factory fills up: 6,700–7,200 ticks per second before hotspot 7 and about 9,800 after it, measured headless on 2026-11-27.
- **Dotio** spends 0.3% of a 60 Hz frame on an average tick. Its risk is a spike: a shelter search over the whole window that finds nothing costs 7.5 ms, about half a frame, and a cornered recovering enemy repeated its search at every decision, 20 times a second, until hotspot 6; since then it searches again only when its cell, the player's, the fear or the walls change.

## i4sim

Run time per layout in the baseline, both seeds, three runs:

| Layout | Movers | Default | Predictive passing |
| --- | --- | --- | --- |
| `test-environment` | 11 | 0.36–0.38 s | 0.41–0.43 s |
| `3840x2400` | 25 | 1.1–1.3 s | 1.3–1.4 s |
| `8640x4800` | 106 | 12.2–13.1 s | 17.8–18.9 s |

The large layout is 86% of the run after hotspot 2 (88% in the baseline), so the profile is mostly its profile. Share of the run time after hotspot 4, profiled on the machine of its [measured change](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-performance-log#measured-changes) from about 5,700 samples (default) and 9,400 (with passing):

| Where | Default | With passing | Why |
| --- | --- | --- | --- |
| `MotionStep::choose_acceleration` (since then `MoverSteering::run`, [mover_steering.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/src/simulation/mover_steering.cpp)) | 39% | 25% | `kinetra::priority_steer` (26% and 16%), which tests only the steps of a neighbor that can overlap each step of the mover; it tested all (horizon + 1)² = 1,089 pairs, 48% and 31%, until hotspot 4. `kinetra::steer` 10% and 7% |
| `PredictivePassing::form_plans` (since then `kinetra::PassingCoordinator::step`, which i4sim's [predictive_passing.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/src/simulation/predictive_passing.cpp) calls and which forms the plans) | – | 30% | One `SpatialGrid::query` per eligible mover per tick, over a square that grows with the passing horizon: 25% in the query. Before hotspot 3 the query and its sort were 32% of a longer run |
| `MotionStep::surroundings` (since then `NeighborQuery::run`, [neighbor_query.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/src/simulation/neighbor_query.cpp)) | 18% | 15% | `SpatialGrid::query` per moving mover (11% and 10%) |
| `MotionStep::resolve_contacts` (since then `ContactResolver::run`, [contact_resolver.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/src/simulation/contact_resolver.cpp)) | 15% | 11% | It tests every pair of movers each tick, 5,565 pairs on `8640x4800`, on bounds computed once per mover; before hotspot 2 it computed both bounds again for each pair, 46% and 32% of the run. About a third of what is left is the distance from every mover to every border |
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

The world holds 489 bodies at 48 agents and 681 at 240; 362 of them are fixed terrain. Share of the run time after hotspot 3, profiled on the machine of its [measured change](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-performance-log#measured-changes) from about 6,700 samples (240 agents, seed 123, steering wander) and 1,700 (48 agents, standing player, steering wander):

| Where | 240 agents | 48 agents | Why |
| --- | --- | --- | --- |
| `kinetra::World::step` ([physics.cpp](https://github.com/SMB-M87/Kinetra/blob/main/src/simulation/physics.cpp)) | 26% | 54% | Two substeps, each with a sweep pass and six correction passes. Before hotspot 1 it was 55% and 88% |
| of which `SpatialGrid::rebuild` | 4% | 8% | Every pass rebuilds the index of the moving bodies, at least 14 times per tick; the fixed terrain has an index of its own, rebuilt only when a fixed body changes. Before hotspot 1 every rebuild took all bodies, 35% and 64% |
| of which `SpatialGrid::query` | 11% | 20% | About 3,900 queries per tick at 240 agents (callgrind, baseline): bodies in the sweep passes, moving bodies in the correction passes. A moving body queries both indexes; a fixed body, in the sweep passes, only the moving one |
| The agents' steering: `NavigateAgents` and `SteerAgents` ([tick.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/src/world/tick.cpp)), profiled as `Scene::steer_agents` | 69% | 31% | |
| of which `SpatialGrid::query` | 29% | 12% | Two queries per agent per tick, for neighbors and terrain. The neighbor query covers the whole avoidance horizon, so it visits many cells and boxes; the query itself no longer hashes, deduplicates or, for one cell, sorts |
| of which `kinetra::avoid_collisions` | 23% | 7% | Reciprocal avoidance |

Allocation and freeing take 6% of the run at 240 agents and 8% at 48; before hotspot 1, 21% and 34%, mostly from the grid.

## Dotio

The behavior benchmark ran 388,800 ticks in 20.7–21.5 s over two runs: 55 µs per tick with the scripted player. Its share of the run time:

| Where | Share | Why |
| --- | --- | --- |
| `Simulation::update_objects` ([simulation.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/src/simulation.cpp)) | 41% | Six contact passes; each tests every prop (a crate per loaded room) against the player, the whole enemy pool and every other prop, then against the walls |
| `Simulation::update_enemies` | 20% | Enemy movement, separation and walls |
| `Simulation::stream_enemies` | 5% | Residency and spawning |

The benchmark's enemies recover for at most 0.1% of the time, so the shelter search does not show in the profile. Its worst case was measured on its own: Kinetra's `WeightedGrid::search` on Dotio's 155 × 155 window, with every fourth cell of every fourth row blocked and a predicate that accepts nothing, offers 22,504 cells and takes 7.5 ms. Dotio's own search ([route.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/src/navigation/route.cpp)) enters only cells on the enemy's side of the player, a quarter to a half of the window, but casts a ray for every cell it is offered. `RecoverState::update` ([state.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/src/ai/state.cpp)) searched again at every decision, every third update, while the player is within 2.5 cells, or while the enemy sees the player and has no route. Since hotspot 6 it does not repeat a search that found nothing until the enemy's or the player's cell, the fear or the walls change. `kinetra_dotio_cornered_benchmark` times this case: an enemy recovering two cells from the player in an arena without a shelter, where one failed search takes about 8 ms.

## Hotspots

Hotspots 1 to 18 are done; their table, with each share and what was done, is in the [performance log](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-performance-log#hotspots). A new profile lists its hotspots here, ordered by what an optimization would save; the direction is a proposal, and its pull request decides. The candidates after hotspot 18 are under [Open points](#open-points).

Not worth an optimization now: Dotio's prop contacts (41% of 0.3% of a frame). i4sim's production scheduling and `validate` were 4% each in the baseline and were 13% and 10% after hotspot 4. Since then:

- Hotspot 9 listed the supporting producers once;
- Hotspot 10 validates each steering input once;
- Hotspot 12 tests a body's fields together;
- Hotspot 13 copies Lab's bodies only where they are needed;
- Hotspot 14 validates each steering body once a tick and computes the diagnostic forces only for a view;
- Hotspot 15 plans fewer departures and keeps the queues in vectors;
- Hotspot 16 gives the stall detector valid bodies;
- Hotspot 17 leaves out the scheduling of a product that still waits and validates the snapshot's bodies by their motion alone;
- Hotspot 18 gives the stall detector the movers' bodies only when an episode starts.

The shares that lead now are under [Open points](#open-points).

## Measured changes

Each optimization measures its workload before and after on one machine, in one session, three runs each, gives the median, and records it in its design document. Absolute times differ per machine, so compare a change's before and after, not a change with the baseline tables above. The changes up to 2026-11-30 are in the [performance log](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-performance-log#measured-changes).

## Open points

- The runs are headless: drawing and the runtime are not in this baseline, and neither is the desktop target (Artix). A frame-time check of Demo at 480 UPS belongs in a playtest, with the frame-time graph of the debug menu.
- After hotspot 18, on `3840x2400`: `steer` 12.9% with what it calls; `SpatialGrid::query` 10.2%, mostly from `surroundings`, and `SpatialGrid::rebuild` 5.0%, 19.3% on `8640x4800`; the engine's stall detector 4.8%, which still reads every mover every tick. In Lab: `surroundings` 20.2% with the query, contact resolution 14.6% with what it calls, production 8.5% with routing (`WeightedGrid::path` 4.1%), and the stall observation 6.7% with the engine's detector ([design, open points](https://github.com/SMB-M87/Kinetra/wiki/2026-11-29-stall-progress#open-points)).
- After hotspot 6, one failed Dotio shelter search still costs about 8 ms, once each time a cornered enemy or the player changes cell; a bound on the cells the search offers would cap it, at the price of far shelters in open areas ([design, open points](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-28-dotio-shelter-search#open-points)).
