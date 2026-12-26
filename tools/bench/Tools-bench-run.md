# Running an experiment with the harness

An experiment is a small text file. It names what to play, for how long, with which random seeds and which variants to try. The harness plays every combination and writes one line of results per run. This page explains the file, the command, what comes out, and how to use a run to prove that a change altered nothing.

## Table of contents

- [The experiment file](#the-experiment-file)
- [Running it](#running-it)
- [What it writes](#what-it-writes)
- [Proving that nothing changed](#proving-that-nothing-changed)
- [Repeating one run](#repeating-one-run)
- [Exit codes](#exit-codes)
- [Running it on GitHub](#running-it-on-github)

[Experiment harness](Tools-bench) · [Documentation index](Home)

## The experiment file

This is Dotio's smoke experiment, shortened to two difficulties and two variants. It asks whether enemies that wander along planned paths behave differently from enemies that steer freely.

```json
{
  "lab": "dotio",
  "seconds": 10,
  "budgetSeconds": 30,
  "scenarios": ["easy", "hard"],
  "seeds": [1, 2],
  "variants": {
    "steering": {},
    "path": {"wander": "path"}
  }
}
```

Two difficulties, two seeds and two variants make eight runs of ten simulated seconds. Every variant plays every scenario with every seed. That is what makes the comparison fair later: both variants met the same circumstances.

- **`lab`** is `i4sim`, `dotio`, `demo` or `evo`. The lab decides what a scenario name and a variant mean ([the labs' adapters](Tools-bench#the-labs-adapters)).
- **`seconds`** is simulated time per run, at each variant's own step.
- **`seeds`** is a list, or a range such as `{"from": 1, "count": 30}`.
- **`variants`** maps a name to an object that the lab reads. An empty object is the lab as it ships.
- **`baseline`** is optional and names the variant the others are judged against. **`gates`** may then say what must hold ([gates](Tools-bench-gates)).
- **`warmupSeconds`** is optional: the start of each run that throughput and waiting leave out, so that an empty factory floor filling up does not count. Only i4sim takes it.
- **`budgetSeconds`** is optional: how long the whole experiment should take on the wall clock. The harness reports the real time beside it.
- **`description`** is optional and free text.

A property the harness does not know is an error, so a typing mistake cannot pass unnoticed.

## Running it

```sh
cmake --preset release
cmake --build --preset release --target kinetra_bench
./build-release/kinetra_bench run labs/dotio/experiments/smoke.json --output /tmp/smoke
```

Use a release build; a debug build gives the same results many times slower. The runs are spread over all hardware threads, and each run shares nothing with the others, so the number of threads never changes a result.

| Option | Effect |
| --- | --- |
| `--jobs N` | Threads to use, at least 1; by default all of the hardware's |
| `--output DIR` | Write the results into `DIR` |
| `--events` | With `--output`: also write each run's log of events, and a recording |
| `--compare DIR` | Fail unless the results equal an earlier output |
| `--recorded FILE` | With `--events`: fail unless the results equal a committed recording |
| `--log DIR` | Write each run's [run log](Shared-diagnostics) as JSON lines; only i4sim takes a log |
| `--variant`, `--scenario`, `--seed` | Play only these; each may be repeated |

A comparison with a baseline leaves out the runs that a filter removed. A gate that judges [each scenario by itself](Tools-bench-gates#judging-each-scenario-by-itself) names the scenarios it could not judge.

## What it writes

The summary per variant, the wall time and every failure go to the terminal. With `--output` the harness also writes files:

- **`runs.csv`** has one line per run: the variant, scenario and seed, then the lab's own columns, and last the time it took and the command that repeats that run alone.
- **`run.json`** says what was run: the experiment's text and a fingerprint of it, the commits of Lab and Kinetra, the build, the threads and the times.
- **The lab's summary** is `summary.csv` and `floors.csv` for i4sim, `statistics.csv` for Dotio, Demo and Evo.
- **`comparison.csv` and `report.md`** appear when the experiment has a `baseline` ([comparing](Tools-bench-compare)).
- **`events/` and `recording.csv`** appear with `--events`.

The lines always stand in the order variant, scenario, seed, whichever thread finished first. So the same experiment gives the same tables on every machine, except for the times.

## Proving that nothing changed

When you restructure code, you want every result to stay exactly the same. The harness can check that in two ways.

**Against an earlier output.** Run the experiment before your change, run it again after, and pass the first directory to `--compare`. Every column except the times must be equal, and with `--events` the event logs must match byte for byte.

**Against a recording.** A recording is a file small enough to commit: the compared columns of each run, plus how many events its log had and a fingerprint of that log. Each lab keeps one for its standard experiment, beside the experiment file.

```sh
./build-release/kinetra_bench run labs/i4sim/experiments/standard.json --output /tmp/refactor --events \
    --recorded labs/i4sim/experiments/standard.recording.csv
```

A lab may add columns later, at the end. An older recording is then compared in the columns it has, and the harness names the ones it skipped. A recording with a column the lab no longer has is refused.

A recording is the same on every machine and operating system. A restructuring keeps it. A deliberate change of behavior records it again, in a commit of its own, so that a reviewer sees the change of results apart from the change of code.

## Repeating one run

When a number looks odd, you want to see that one run. The last column of `runs.csv`, and every report that names a seed, holds the command that repeats it. It is the same experiment with the filters filled in:

```sh
./build-release/kinetra_bench run labs/i4sim/experiments/standard.json \
    --variant rvo --scenario 3840x2400 --seed 7 --output /tmp/one --events
```

A lab may also check rules while it plays, such as "two robots never overlap". It does so after every step. A run that breaks such a rule has failed, whatever its other numbers say. The harness still writes all tables first, then names the run, the first violation and the command that repeats it.

## Exit codes

| Code | Meaning |
| --- | --- |
| 0 | Done, and every candidate is better than or equivalent to the baseline; with gates, every gate passed |
| 1 | `--compare` or `--recorded` found a difference, or a candidate is worse. With gates also when a candidate is better where it had to stay equal |
| 2 | The input is wrong, a run failed, or a run broke one of the lab's rules |
| 3 | A candidate is inconclusive: there were too few runs, or they differed too much, to say |

## Running it on GitHub

A large experiment can keep your computer busy for hours. The *Bench* workflow, [bench.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/bench.yml), runs it on a machine of GitHub instead. Push a branch whose name begins with `bench/`, and name the file in the message of its last commit:

```text
Bench: labs/dotio/experiments/verdict-routes.json --scenario hard:mixed
```

Each such line becomes a job of its own. The filters are optional. The line may also name a [tuning file](Tools-bench-tuning), which takes none. You can start the workflow by hand too, with the files separated by `;`.

The report appears in the summary of the run and the tables in its log. A verdict against the candidate is a warning there and not a red job. A job may take almost six hours. An experiment writes its results only after its last run, so one that takes longer leaves nothing.
