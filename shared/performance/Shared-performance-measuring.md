# Measuring whether a change made a lab faster

You changed something and want to know whether a lab became faster or slower. That takes less than you might think: one build, one command per lab and the patience to run it three times, before and after. This page has the commands, how to find out *where* the time goes, and what makes a comparison fair.

## Table of contents

- [Before and after](#before-and-after)
- [How to measure](#how-to-measure)
- [Where the time goes](#where-the-time-goes)
- [The reference machine](#the-reference-machine)

[Performance](Shared-performance) · [Documentation index](Home)

## Before and after

A time in milliseconds says little on its own, because it depends on the machine. What counts is the ratio between two versions on the same machine. So:

1. Build the old and the new version, each in a folder of its own, on **one machine** and in one sitting.
2. Run each **three times** and take the middle result. Even without any change, i4sim's total varied by 2% between runs and Demo's by 5%. A gain smaller than that is noise.
3. Check that the **result did not change**. A faster program that computes something else is not faster. Compare i4sim's table, except its two columns with times (`elapsed_ms` and `ticks_per_second`), Dotio's fingerprints and Demo's recorded lines.
4. Write the before and after in the pull request, and bring the numbers on [the performance page](Shared-performance) up to date.

An optimization is a pull request of its own. Mixed with a change of behavior, neither can be judged.

## How to measure

Build the workloads with all optimizations on:

```sh
cmake --preset release
cmake --build --preset release --target kinetra_i4sim_motion_benchmark kinetra_bench kinetra_demo_crowd_tests \
    kinetra_demo_crowd_characterization_tests kinetra_dotio_cornered_benchmark
```

**i4sim** has a benchmark of its own that runs each floor with each seed and prints the time and the ticks per second. By default that is a million ticks each; with `--ticks 50000` it is done much sooner.

```sh
./build-release/kinetra_i4sim_motion_benchmark --ticks 50000
```

**Demo** is measured by its crowd tests, each 100,000 ticks long. They print how long each took; divide the ticks by it. The second program plays the recorded scenes, a few seconds each, and has the same profile.

```sh
./build-release/kinetra_demo_crowd_tests --test-case='agents stay around a standing player*' --duration=true
./build-release/kinetra_demo_crowd_characterization_tests --duration=true
```

**Dotio** plays its standard experiment, 36 games of 10,800 ticks, one after another with `--jobs 1`. The time per run is in `runs.csv`, and per difficulty you get the time per tick and the slowest tick. The second program measures only the worst case, a cornered enemy that finds no cover.

```sh
./build-release/kinetra_bench run labs/dotio/experiments/standard.json --jobs 1
./build-release/kinetra_dotio_cornered_benchmark
```

i4sim has a standard experiment too: `labs/i4sim/experiments/standard.json`, 400 runs of 50,000 ticks on every core. It should finish within 150 seconds, and takes about 90 on the four cores of a cloud machine. With `--compare DIR` the [bench](Tools-bench) checks the results against an earlier output.

## Where the time goes

Once you know that something is slow, a *profile* tells you which function it is. A profiler looks at the program some hundreds of times a second and counts where it finds it.

Build a second tree with the information the profiler needs. It is within 3% as fast as the normal one:

```sh
cmake --preset release -B build-profile -DCMAKE_CXX_FLAGS="-g -fno-omit-frame-pointer"
cmake --build build-profile --target kinetra_i4sim_motion_benchmark
perf record -F 499 --call-graph fp -o i4sim.perf -- ./build-profile/kinetra_i4sim_motion_benchmark --blueprint labs/i4sim/blueprints/8640x4800.json --seed 42 > /dev/null
perf report -i i4sim.perf --no-children --sort symbol
perf report -i i4sim.perf --children --sort symbol
```

The first report counts the time in each function itself, the second also what it calls. You need both: a function that only calls others looks free in the first and expensive in the second.

- `perf` belongs to the kernel tools of your distribution. In a cloud session on Ubuntu, install `linux-tools-generic`; it then stands at `/usr/lib/linux-tools-<version>/perf`.
- Some small functions lose their caller this way. `--call-graph dwarf` finds it, on a shorter run such as `--ticks 20000`.
- To count calls exactly instead of sampling, use `valgrind --tool=callgrind`. It is about fifty times slower, so give it a short run.

## The reference machine

The times on [the performance page](Shared-performance) are scaled to one machine, so that they can be compared with each other: a cloud machine with four cores of an Intel Xeon at 2.3 GHz, GCC 13.3 and the `release` build. This is what it needed before any of the optimizations:

| Lab | Workload | Time per tick |
| --- | --- | --- |
| Demo | 48 agents around a standing player | 1.3 to 1.4 ms |
| Demo | A crowd of 240 agents | 3.1 ms |
| i4sim | The largest floor, 106 movers | 0.25 ms; 0.36 ms with predictive passing |
| Dotio | The standard experiment, script included | 0.055 ms |

To place your own machine, measure the same thing there and look at the ratio, not at the milliseconds.
