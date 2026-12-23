# Evo's experiments

You change how much energy resting costs, and in the one world you look at the family does better. Was it the change, or that seed? An experiment founds the same worlds many times, with and without a change, and puts the numbers in one table. This page tells what Evo adds to the experiment harness that all labs use, and when its older scripts are the better choice.

## Table of contents

- [Running one](#running-one)
- [Worlds and variants](#worlds-and-variants)
- [What is counted](#what-is-counted)
- [Which is better?](#which-is-better)
- [Checking that nothing changed](#checking-that-nothing-changed)
- [The harness or the scripts?](#the-harness-or-the-scripts)

[Evo: tests](Evo-tests) · [Evo](Evo) · [Documentation index](Home)

## Running one

```sh
cmake --preset release
cmake --build --preset release --target kinetra_bench
./build-release/kinetra_bench run labs/evo/experiments/smoke.json --output /tmp/evo-smoke
```

This plays four worlds under three sets of rules and prints a table for each set. The files are in [labs/evo/experiments](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/evo/experiments):

- `standard.json`: ONE LINE, the river, the settlers, the meadow with hunters and the open world, twelve seeds of two minutes each. The reference for every change.
- `smoke.json`, `gated-smoke.json` and `tune-smoke.json`: a few seconds each. They show that running, gates and tuning work, and are part of the ordinary tests.

[The experiment harness](Tools-bench) explains the file, the options and the output.

## Worlds and variants

**A scenario** is one of Evo's eleven named worlds, in small letters: `one-line`, `river`, `open-world`, `meadow`, `meadow-with-hunters`, `meadow-with-camps`, `settlers`, `maze`, `maze-with-hunters`, `rift` and `rift-with-tools`. Each is founded anew for each seed, from the graduates of the stored schools. No school is held, so a run is short. `open-world` is therefore a fresh world without an edge, not the [world of the release](Evo-schools-and-duels-world). The names stand for the small worlds: `one-line`, `maze`, `rift` and `river` are not the launcher's cards, which start the [large world](Evo-habitats-regions). That one is no scenario; measure it with the [scripts](#the-harness-or-the-scripts).

**A variant** is what differs. An empty one is the world as it is. It may have two parts:

```json
"variants": {
  "own": {},
  "fertile": {"rules": {"food": 2, "mutation": 0.2}},
  "minds": {"founding": {"brain": "mind", "rewardRate": 0.02}}
}
```

- **`rules`** are the [rules you can also change in LAB](Evo-rules): `food`, `mutation` and `hunters`, with the same ranges. The speed is not among them, because it changes nothing in the world.
- **`founding`** sets what a world is founded with: `ecology`, `movement`, `brain`, `night`, and numbers such as `foodPerSecond`, `lifespan` or `bodyDrift`. A name it does not know is refused, with the list of those it does.

A variant that makes no sense in one of the worlds, such as hunters at night where there is no night, stops the experiment before the first run.

## What is counted

Each run is a line in `runs.csv`. It tells how many grazers lived on average, at the end and at the worst moment, how long there was none at all, births and deaths by their cause, food eaten, generations, crafts and camps, and the fingerprint of the world at the end. `statistics.csv` has the means per world. With `--events` each run also writes the births, deaths and events of an [observed run](Evo-reference-observed).

## Which is better?

A world with more creatures is not a better world. So Evo has measures but no order among them, and no verdict of its own. An experiment compares only when it says what must hold, with [gates](Tools-bench-gates):

```json
"baseline": "own",
"gates": [{"metric": "mean_grazers", "rule": "not_worse", "floor": 1, "relative": 0}]
```

Without gates it runs and prints its tables, and `compare` refuses its output.

[Tuning](Tools-bench-tuning) works as well, on a rule (`/rules/food`) or on a number the world is founded with.

## Checking that nothing changed

If you tidy up the code and mean to change nothing, compare with the recording of the standard experiment:

```sh
./build-release/kinetra_bench run labs/evo/experiments/standard.json --output /tmp/evo-same --events \
    --recorded labs/evo/experiments/standard.recording.csv
```

It has to end with `Every run equals the recording`. A change of Evo's world, of a random draw or of a line the observatory writes shows up as a difference.

Two tests make this comparison for you. A change may show in only a few of the sixty runs: a rule about fords, for example, can matter in two of the twelve river seeds and nowhere else. So the quick test alone is not enough:

| Test | Plays | In CI |
| --- | --- | --- |
| `kinetra_bench_standard:evo` | Seed 1 of each world | On a pull request too |
| `kinetra_evo_bench_standard` | Every seed; about a minute in Debug | Only on `main` and in runs started by hand, because of its label `soak` |

Run the second one yourself before you push a change of Evo's logic; [`verify_impact.py --run`](Tools-verify) does so. Otherwise a difference in another seed only turns up on `main`.

If you meant the change, record it again: the same run writes a new `recording.csv` in its output folder. Copy it over the old file in the same commit, and say in the pull request which runs changed and why.

## The harness or the scripts?

Evo also has [scripts of its own](Tools-evo_observe), and both stay.

| | `kinetra_bench` | The scripts in `tools/evo_observe` |
| --- | --- | --- |
| Runs | Minutes, many at once, in one program | Often hours of simulated time, each a program of its own |
| Founders | The stored graduates | Any, also straight from a school |
| Compares | The same seed with and without the change | Groups of seeds |
| Answers | Did anything change? Does a limit hold? | Which crafts, tribes and families came of it? |

In the code, the adapter is [bench_adapter.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/include/evo/testing/bench_adapter.h). `kinetra_evo_bench_adapter` tests it, and `kinetra_evo_bench_smoke` runs the small experiments.
