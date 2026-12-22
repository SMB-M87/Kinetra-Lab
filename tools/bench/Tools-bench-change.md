# Changing the experiment harness

The harness itself knows no game. Kinetra runs the matrix of runs and does the statistics; each lab explains its own scenarios and measures; the tool in between reads files, writes tables and gives the verdict. This page is for whoever adds a lab, a measure or a rule.

## Table of contents

- [How the parts fit](#how-the-parts-fit)
- [What must stay true](#what-must-stay-true)
- [Adding a lab](#adding-a-lab)
- [Other changes](#other-changes)
- [Tests](#tests)
- [Open points](#open-points)

[Experiment harness](Tools-bench) · [Documentation index](Home)

## How the parts fit

```mermaid
flowchart LR
    F["experiment.json"] --> A["the lab's adapter:<br/>scenarios, variants, one run"]
    F --> M["Kinetra: the order of the runs"]
    A --> P["Kinetra: play them<br/>on all threads"]
    M --> P
    P --> T["runs.csv and other tables"]
    T --> C["equal to an earlier output<br/>or a recording?"]
    T --> S["pairs by scenario and seed,<br/>Kinetra's statistics"]
    S --> J["verdict: comparison.csv, report.md"]
```

*Takeaway:* the comparison reads only `runs.csv`, never the simulation, so judging a fresh run and judging two old outputs is the same code.

The file is read and the adapter built before the first run, so a mistake stops the tool at once. Each run writes its own event log from its own thread. The main thread writes the tables after the last run has ended. If a run throws, the others stop at their next run and the error is reported.

In `tools/bench`, [experiment_file.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/include/bench/experiment_file.h) reads an experiment. [tables.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/include/bench/tables.h) writes and compares `runs.csv`, recordings and event logs, and [run_record.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/include/bench/run_record.h) writes `run.json`. [comparison.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/include/bench/comparison.h) pairs the runs, gives the verdict and writes the report.

[tuning.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/include/bench/tuning.h) holds the tuning file, the score and the ranking. [main.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/bench/src/main.cpp) is the command line, and picks the lab.

The runner, the statistics and the search are Kinetra's [experiment library](https://github.com/SMB-M87/Kinetra/wiki/Engine-experiment).

## What must stay true

**A run shares nothing with another.** Its result may not depend on `--jobs`.

**Tables compare by column name.** A lab adds a new column at the end, so that older recordings keep working.

**`runs.csv` starts with variant, scenario and seed**, and ends with the time, the ticks per second and the command that repeats the run. i4sim calls the first two `mode` and `blueprint`, as its older recordings do.

**Too few pairs give no interval**, never a narrow one.

**A variant against its own copy is *equivalent*** on every measure, within a build and across two. If it is not, something in the run is not deterministic.

**A failure is reported after every table is written**, so the evidence is there.

## Adding a lab

A lab joins with an *adapter*, a class in its test helpers. i4sim's [bench_adapter.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/tests/include/i4sim/testing/bench_adapter.h), [Dotio's](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/tests/include/dotio/testing/bench_adapter.h) [Demo's](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/tests/include/demo/testing/bench_adapter.h) and [Evo's](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/include/evo/testing/bench_adapter.h) are the examples.

1. Write the adapter: a `Result` with at least `ticks` and `seconds`, and the functions `columns`, `run`, `write_values`, `event_file` and `report`. If the lab can check its own rules, give the result a `violation()`; the harness then fails a run that breaks one.
2. Add the lab's name to `run_command()` in `main.cpp`, and link its adapter to `kinetra_bench`.
3. For comparisons, add a type like i4sim's `BenchMetrics`: the measures, their order and margins, and how to read them from a line of `runs.csv`. Pass it to `run_with()` and add the lab to `compare_command()`. Without this step the lab runs, and compares nothing.

Check it by running one experiment twice: the outputs must be equal, and a comparison of a variant with its own copy must be equivalent.

## Other changes

| Change | Where | Mind |
| --- | --- | --- |
| A measure or tier of a lab | Its `BenchMetrics` | A margin is the user's decision |
| The verdict rule | `judge()` and `compare()` in `comparison.h` | Tests pin each outcome on made-up runs |
| The statistics | Kinetra | |
| A field of the experiment file | `experiment_file.cpp` | Also [its page](Tools-bench-run#the-experiment-file) |
| A column of a lab | Its adapter, last | Recording i4sim's results again needs the user's approval |

## Tests

| Test | Holds |
| --- | --- |
| `kinetra_bench:*` | Experiment files and their mistakes, tables, recordings, the verdict rule at its borders, every gate, the tuning's score and ranking |
| `kinetra_bench_end_to_end` | The real program: two equal runs, a replay, refused input, comparisons, a run whose robots start touching and must fail |
| `kinetra_bench_tune_smoke` | The example tuning, on one thread and on two, with equal outputs |
| `kinetra_bench_standard:<lab>` | A slice of each lab's standard experiment still equals its recording |
| `kinetra_bench_guarantee_mutation:<lab>` | A [broken guarantee](Tools-bench-gates#checking-that-a-gate-can-fail) fails its gate |
| `kinetra_<lab>_bench_adapter` | Each lab's side, with a smoke run for Dotio, Demo and Evo |

```sh
cmake --build --preset dev --target kinetra_bench kinetra_bench_tests kinetra_i4sim_bench_adapter_tests \
    kinetra_dotio_bench_adapter_tests kinetra_demo_bench_adapter_tests kinetra_evo_bench_adapter_tests
ctest --preset dev -R '^kinetra_(bench|i4sim_bench_adapter|(dotio|demo|evo)_bench_adapter:|(dotio|demo|evo)_bench_smoke$)'
```

`compare_with_main.sh` builds a second copy of the project, so no test runs it. Try it by hand after changing it.

## Open points

- Dotio has measures but no order of importance, so its experiments compare only with gates. Its easy difficulties would have to stay within a band and not simply get harder, and no rule expresses that yet.
- The labs' own rules are always checked and cost about a tenth of the running time; there is no option to switch them off.
- The harness writes no summary of its own per variant, scenario and measure, although its design has one. Each lab writes its own form, and `comparison.csv` holds the rest when there is a baseline.
- Evo has measures without an order too, on purpose: more creatures is not a better world.
- Long [metamorphic runs](Tools-bench-relations#long-runs-in-the-harness) exist only for i4sim.
- Two limits of the tuning stand [on its page](Tools-bench-tuning#what-it-writes).
