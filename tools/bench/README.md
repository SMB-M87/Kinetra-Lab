# Experiment harness

`kinetra_bench` runs an experiment: every variant × scenario × seed of one lab, headless, each run on its own on every hardware thread, and writes one line per run that a later run, on any machine, compares equal or not. It is the harness of the optimization track ([#243](https://github.com/SMB-M87/Kinetra-Lab/issues/243)); today it runs i4sim, Dotio and Demo, through the adapters in their test helpers, and replaces i4sim's sweep, whose files became [i4sim's experiments](../../labs/i4sim/tests/README.md#experiments), and the statistics of Dotio's behavior benchmark, now [Dotio's experiments](../../labs/dotio/README.md#experiments); [Demo's experiments](../../labs/demo/README.md#experiments) are its first benchmark.

## Table of contents

- [Purpose and scope](#purpose-and-scope)
- [Use](#use)
- [Concepts](#concepts)
- [Structure](#structure)
- [How it works](#how-it-works)
- [Invariants and contracts](#invariants-and-contracts)
- [Changing this module](#changing-this-module)
- [Tests](#tests)
- [Open points](#open-points)

[i4sim's experiments](../../labs/i4sim/tests/README.md#experiments) · [Dotio's experiments](../../labs/dotio/README.md#experiments) · [Demo's experiments](../../labs/demo/README.md#experiments) · [Kinetra's runner](../../external/Kinetra/src/experiment/README.md) · [Design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#the-statistical-harness)

## Purpose and scope

A refactor must keep every result, and an optimization must be judged on many seeds: both need the same runs, fast and repeatable. The runner and the statistics know no lab and live in Kinetra (`Kinetra::Experiment`); this tool reads the experiment file, asks the lab's adapter for each run, and writes and compares the tables. The paired comparison with confidence intervals and the invariants per tick are later steps of the [plan](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#plan-in-pull-requests).

## Use

```sh
cmake --preset release
cmake --build --preset release --target kinetra_bench
./build-release/kinetra_bench run labs/i4sim/experiments/standard.json --output /tmp/bench-refactor --events \
    --recorded labs/i4sim/experiments/standard.recording.csv
```

| Option | Effect |
| --- | --- |
| `--jobs N` | Threads, at least 1; by default the hardware's |
| `--output DIR` | Writes `runs.csv` and the lab's summaries (i4sim: `summary.csv`, `floors.csv`; Dotio and Demo: `statistics.csv`) |
| `--events` | With `--output`: each run's event log under `events/VARIANT/`, and `recording.csv` |
| `--compare DIR` | Every column of `runs.csv` but the times equal to an earlier output's, and with `--events` the logs byte for byte |
| `--recorded FILE` | With `--events`: `recording.csv` equal to a committed recording, such as `standard.recording.csv` |
| `--variant`, `--scenario`, `--seed` | Repeatable filters; a comparison then leaves out the runs not run |

The summary per variant and the wall time against `budgetSeconds` go to the standard output. Exit codes: 0 done, 1 a difference found by `--compare` or `--recorded`, 2 invalid input or a run that failed.

## Concepts

| Term | Meaning |
| --- | --- |
| Experiment | A JSON file: `lab`, `seconds` (simulated per run, at each variant's own step), `scenarios`, `seeds` (a list, or a range `{"from": 1, "count": 30}`), `variants` (named JSON objects that the lab reads), and optionally `description` and `budgetSeconds`. Unknown properties are errors |
| Scenario | What a run is played on: for i4sim a floor (a catalog name, `test-environment` or a path relative to the file), for Dotio a difficulty, for Demo a showcase or Terrain with an agent count |
| Variant | What is compared: for i4sim a `motion` object in the [scenario format](../../labs/i4sim/blueprints/README.md#scenario-section-format), for Dotio an enemy tuning, for Demo the agents' avoidance model, passing and wander mode |
| Run | One variant, scenario and seed; every variant runs every scenario with every seed, which pairs the variants |
| Adapter | A lab's side: its scenarios, variants, one run, its columns, its event log and its summary |
| Recording | `recording.csv`: the compared columns of each run, the number of events in its log and an FNV-1a fingerprint of the log's bytes without carriage returns; small enough to commit |

## Structure

| File | Contents |
| --- | --- |
| [experiment_file.h](include/bench/experiment_file.h) | Reading an experiment file into Kinetra's matrix and the variants' JSON text |
| [tables.h](include/bench/tables.h) | `runs.csv` and `recording.csv`: headers, comparison, fingerprints, event logs |
| [main.cpp](src/main.cpp) | The command line, the dispatch on `lab`, and `run` over any adapter |
| [bench_adapter.h](../../labs/i4sim/tests/include/i4sim/testing/bench_adapter.h) | i4sim's adapter, target `kinetra_i4sim_bench_adapter` in i4sim's test helpers |
| [bench_adapter.h](../../labs/dotio/tests/include/dotio/testing/bench_adapter.h) | Dotio's adapter, target `kinetra_dotio_bench_adapter` in Dotio's test helpers |
| [bench_adapter.h](../../labs/demo/tests/include/demo/testing/bench_adapter.h) | Demo's adapter, target `kinetra_demo_bench_adapter` in Demo's test helpers |

## How it works

```mermaid
flowchart LR
    F[experiment.json] --> R[bench: read the file]
    R --> A[lab adapter: floors, variants]
    R --> M[kinetra::experiment_runs: matrix order]
    M --> P[kinetra::run_experiment: N threads]
    A --> P
    P --> T[runs.csv, summaries, events, recording.csv]
    T --> C[compare with an earlier output or a recording]
```

*Takeaway:* the order of the runs and of the results is the matrix's (variant, scenario, seed), whatever thread finished first, so equal experiments give equal tables but for the times.

The file is read and the adapter built before any run, so a fault stops the tool at once. Each run writes its own event log from the thread that ran it and does not keep it; the main thread writes the tables after every run has ended. A run that throws stops the others at their next run, and its error is reported after every thread has stopped.

## Invariants and contracts

- A run shares no state with another: its result does not depend on `--jobs`.
- `runs.csv` holds the lab's compared columns, the key first (variant, scenario, seed), then `elapsed_ms`, `ticks_per_second` and `replay`, the command that repeats the run alone. i4sim's keep the names of the sweep they replaced (`mode`, `blueprint`), so its recording compared equal across the move.
- A recording is the same on every machine and operating system, Dotio's only with the same C library ([why](../../labs/dotio/README.md#experiments)); a refactor keeps it, a deliberate behavior change records it anew in a commit of its own.

## Changing this module

| Change | Where | Check |
| --- | --- | --- |
| A new lab | An adapter in its test helpers with `Result` (with `ticks` and `seconds`), `columns`, `run`, `write_values`, `event_file` and `report`, its `lab` name in `run_command()` and its target in `kinetra_bench`'s link | The adapter's own tests; an experiment file run twice compares equal |
| A field of the experiment file | `experiment_file.cpp`, its documentation here, and each lab's files | `kinetra_bench_tests`; every bundled experiment loads |
| A column of a lab | The lab's adapter, then its recording anew | The recording changes in that column only |

## Tests

`kinetra_bench_tests` (`kinetra_bench:*`) checks the experiment file and its faults, that every bundled i4sim experiment loads and that the standard recording lists its runs in the runner's order, and the comparison and recording of tables. `kinetra_bench_end_to_end` runs [smoke.json](../../labs/i4sim/experiments/smoke.json) twice with event logs and compares the two by output and by recording, repeats one run by its replay command, and checks that a changed recording, an unknown variant, `--jobs 0` and an unknown command are refused. The adapters' tests are `kinetra_i4sim_bench_adapter` ([i4sim's tests](../../labs/i4sim/tests/README.md#suites)), `kinetra_dotio_bench_adapter`, beside `kinetra_dotio_bench_smoke`, which runs Dotio's smoke experiment twice ([Dotio's tests](../../labs/dotio/README.md#tests)), and `kinetra_demo_bench_adapter`, beside `kinetra_demo_bench_smoke` ([Demo's tests](../../labs/demo/README.md#tests)); Demo's also compare a variant with itself and legacy steering with reciprocal avoidance through Kinetra's paired statistics.

```sh
cmake --build --preset dev --target kinetra_bench kinetra_bench_tests kinetra_i4sim_bench_adapter_tests \
    kinetra_dotio_bench_adapter_tests kinetra_demo_bench_adapter_tests
ctest --preset dev -R '^kinetra_(bench|i4sim_bench_adapter|(dotio|demo)_bench_adapter:|(dotio|demo)_bench_smoke$)'
```

## Open points

- No paired comparison yet: `--compare` says equal or not. The comparison with intervals and a verdict, `report.md` and `compare_with_main.sh` are the next step.
- The experiment format has no `baseline` and no `warmupSeconds` yet; they come with the comparison and with i4sim's new metrics.
