# Running i4sim's experiments

One run tells you what happened with one seed. Whether a policy really helps, you know only after many: other seeds, other floors, and the same set again without the policy. That is an experiment. This page shows how to run one, which ones exist, and how an experiment also protects a refactoring.

## Table of contents

- [Running one](#running-one)
- [What an experiment file says](#what-an-experiment-file-says)
- [The files](#the-files)
- [The recording](#the-recording)
- [The motion benchmark](#the-motion-benchmark)

[i4sim's tests](I4sim-tests) · [i4sim](I4sim) · [Documentation index](Home)

## Running one

[`kinetra_bench`](Tools-bench) runs the experiments of all labs. Without `--jobs` it uses every core of your computer.

```sh
./build-release/kinetra_bench run labs/i4sim/experiments/standard.json --output /tmp/bench-main
./build-release/kinetra_bench run labs/i4sim/experiments/standard.json --output /tmp/bench-branch --compare /tmp/bench-main
```

The first line runs the standard experiment. The second does it again, for example after your change, and compares the two.

If one run stands out, repeat only that one, with its events:

```sh
./build-release/kinetra_bench run labs/i4sim/experiments/standard.json \
    --variant rvo --scenario 3840x2400 --seed 7 --output /tmp/one --events
```

The output folder has `runs.csv` with a line per run, `summary.csv` per variant, `floors.csv` per variant and floor, and with a comparison a readable `report.md`. What the columns mean and how the verdict is reached is on [what a run measures](I4sim-tests-metrics).

If a run breaks one of the [invariants](I4sim-tests-metrics#invariants), something is wrong with the simulation itself. The tool names the run and the command that repeats it, and exits with code 2.

## What an experiment file says

An experiment is every combination of three things:

- **Floors**, called *scenarios* in the file: the name of a bundled blueprint, `test-environment`, or a path.
- **Seeds.**
- **Variants**: the settings to try. They are written in a `motion` object, as in the [scenario of a blueprint](I4sim-blueprints#scenario-section-format): a steering profile, policies, steps per second.

A variant can have four more objects. `transform` turns, moves or relabels the floor ([metamorphic relations](I4sim-tests-metamorphic)). Its `shiftStarts` moves every start, which is a parking place too, by at most that many millimeters. The seed decides how far, the same for every variant. That shows whether a result hangs on exact starts. A start that could then come too close to another, a wall or the edge is refused. `geometry` turns on switches that are still being studied: `exactPredicates` and `guaranteedAvoidance`, both off by default. `numerics` has one switch, also off by default: `routeTiesByTravel`, which lets [the direction of travel](I4sim-tests-metamorphic#ties-by-the-direction-of-travel) choose between equal routes. `planning` lets movers [plan together](I4sim-planning#the-switches).

An experiment also has a length in simulated seconds, and often a `warmupSeconds`: the first minute, in which the factory still has to get going, does not count. With a `baseline` every other variant is compared with that one, and `gates` say what has to hold for the experiment to pass.

## The files

They are in [labs/i4sim/experiments](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/i4sim/experiments).

| File | What it runs | What for |
| --- | --- | --- |
| `standard.json` | Eight variants, five floors, ten seeds, 250 s: 400 runs | The safety net of a refactoring |
| `original-reciprocal.json` | Original against reciprocal, 300 runs of 600 s | A known difference: reciprocal is worse on every point |
| `departure-check*.json` | With and without the departure check | [Why it stays](I4sim-tests-checks#departure-check) |
| `convergence*.json` | 200, 400 and 800 steps per second against 1600 | [Does the step matter?](I4sim-tests-checks#convergence-checks) |
| `guarantee.json`, `guarantee-1600.json` | Guaranteed avoidance against the safety stop, 600 runs each | [The guarantee check](I4sim-tests-checks#guarantee-check) |
| `guarantee-mutation.json` | The same with two faults built in | [The mutation check](I4sim-tests-checks#mutation-check) |
| `metamorphic*.json` | Floors against themselves, turned, moved and relabeled | [Whole factories](I4sim-tests-metamorphic#whole-factories) |
| `head-on.json`, `make-way.json` | Long runs with every policy on | The standstills that right of way and make way were made for |
| `planning.json` | Plain routes, routes around the crowd, and every policy, under the guarantee; 450 runs of 600 s | [What each wait is behind](I4sim-tests-metrics#what-a-wait-is-behind), as the starting point for planning. It does not pass |
| `planning-graph.json`, `planning-assignment.json` | Every policy, with and without planning switches; 600 and 300 runs of 600 s | [What planning together gives](I4sim-planning#what-it-gives-so-far). Neither passes yet: a few standstills last too long |
| `planning-shut-in.json` | Two long runs in which a mover once waited 89 and 150 seconds | A free mover whose [parking place is shut in](I4sim-parking#shut-in-by-the-neighbors) |
| `plan-only.json` | Routes planned in time beside the factory, 300 runs of 120 s | [No two plans may collide](I4sim-planning-routes#can-the-check-fail) |
| `reservations.json`, `reservations-heat.json` | Movers that drive by planned routes, against plain routes and against routes around the crowd; 300 runs of 600 s each | [What planned routes give](I4sim-planning-routes#what-it-gives-so-far). `reservations.json` does not pass: two standstills and a ring last too long |
| `demand-parking.json` | Movers that drive by planned routes, with their own parking places and with shared ones; 300 runs of 600 s | [What sharing gives](I4sim-parking-demand#what-it-gives). It ends undecided, because of the waiting |
| `reservations-mutation.json` | The same movers, and a planner that ignores the others; 450 runs of 600 s | It has to fail, [on purpose](I4sim-planning-routes#can-the-check-fail) |
| `default.json` | The planned new default against today's, plain routes and routes around the crowd; 600 runs of 600 s | [The default check](I4sim-tests-checks#default-check). It ends with exit code 1, because the last two are only there to compare with and miss the limits |
| `default-shifted.json`, `default-turned.json`, `default-steps.json`, `default-mutation.json` | The new default with shifted starts, on a turned floor, at finer steps, and with a fault in its guarantee | The last one has to fail |
| `paths.json` | Today's routes on five floors, thirty seeds | How much movers turn, as the starting point for smoother routes. Its variant `smoothed` is still empty, so the experiment does not pass |
| `disruption-smoke.json` | One floor undisturbed, with a broken mover and a stopped station, and with a closed aisle and a rush | Scripted [disruptions](I4sim-disruptions) in an experiment |

Files with `smoke` in the name are small versions that CTest runs, to check that the tool and the comparison work. The others you start yourself.

Expect minutes. On four threads the convergence checks took 15 and 27 minutes, the guarantee checks half an hour and almost an hour, the metamorphic runs less than seven minutes. A file states a time budget of its own.

## The recording

A refactoring may change nothing. The [golden lines](I4sim-tests-golden) check that for a few runs; the standard experiment does it for 400. Their results are kept in `standard.recording.csv`, and this compares yours with it:

```sh
./build-release/kinetra_bench run labs/i4sim/experiments/standard.json --output /tmp/bench-refactor \
    --events --recorded labs/i4sim/experiments/standard.recording.csv
```

It has to end with `Every run equals the recording`. That takes about two minutes, which is why it is not part of CTest. Run it yourself before you hand over a refactoring of the simulation.

If you change behavior on purpose, copy the new `recording.csv` from the output folder over the old file, in the same commit, and say why.

## The motion benchmark

There is an older, separate program for a few very long runs: `kinetra_i4sim_motion_benchmark`. It runs `test-environment`, `3840x2400` and `8640x4800` for a million ticks each, with two seeds, and writes a line per run:

```sh
./build-release/kinetra_i4sim_motion_benchmark --profile reciprocal --parking-traffic --junction-traffic > /tmp/i4sim.csv
```

`--profile` takes `improved`, `original`, `rvo` or `reciprocal`, `--planner` takes `heat`, `astar` or `off`. `--blueprint` and `--seed` can be repeated, `--ticks` sets the length, and each policy has an option of its own, such as `--make-way`. `--no-safety-stop` turns the safety stop off, and `--events DIR` writes the event log of each run. Compare only runs with the same options.

It takes about five minutes and is not in CTest. Use it for the speed of the simulation and for problems that show only after hours of factory time. For a verdict on a policy, use an experiment, because two seeds prove nothing.

Two options time one floor instead, where a wall keeps every mover from every station. The editor and RUN have to stay quick there too. The size is movers by stations:

```sh
./build-release/kinetra_i4sim_motion_benchmark --walled 4000x2700
./build-release/kinetra_i4sim_motion_benchmark --cut-off 700x175
```

- `--walled` starts with the wall. It writes the milliseconds of `floor_problems`, of building the simulation, of the first tick, of all ticks (200, or `--ticks`) and of the slowest.
- `--cut-off` adds the wall to a run in which the movers carry orders. It writes the milliseconds of [the change](I4sim-floor-change-orders#only-stations-in-reach) and of each of the three ticks after it, and takes no `--ticks`.

Both take at most one `--seed`, and no `--blueprint` or `--events`.

What the long runs have shown: predictive passing makes reciprocal steering faster without contacts and gives mixed results under improved steering. Parking traffic does not help on every floor. Junction and corridor traffic change nothing on these three floors, because they have no junction or corridor that qualifies. Earlier figures are in the [benchmark baselines](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-i4sim-motion-baselines).
