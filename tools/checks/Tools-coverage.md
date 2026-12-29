# Coverage report: lines that no test runs

Which lines of the labs does no test ever run? The coverage report shows that, line by line. It is made after every merge and stands [on the site](https://smb-m87.github.io/Kinetra-Lab/coverage/). It sets no minimum and stops nobody. It is there so that a reviewer can ask: this part you changed, does anything test it?

## Table of contents

- [Reading the report](#reading-the-report)
- [Making one yourself](#making-one-yourself)
- [What it counts](#what-it-counts)
- [The step's margin](#the-steps-margin)
- [Changing this tool](#changing-this-tool)
- [Tests](#tests)

[Tools](Tools) · [Kinds of tests](https://github.com/SMB-M87/Kinetra/wiki/Tools-testing#test-kinds) · [Documentation index](Home)

## Reading the report

The first table has a row per module and says how many lines, functions and branches were run, out of how many. A *branch* is one side of a decision, so an `if` has two. A file can have all its lines run and still never have taken the other side of an `if`.

Click through to a file to see its lines, colored by whether they ran.

A low number in a part you changed is a question, not a fault: which of its situations has no test? And a high number proves less than it seems. It says that a line was *run*, not that a test noticed what it did.

The title names the commit that was measured. CI also adds the table to the page of each run on `main`, and keeps the whole report with it as `coverage-report`.

## Making one yourself

```sh
cmake --workflow --preset coverage
python3 -m venv .venv-gcovr && .venv-gcovr/bin/pip install gcovr==8.9
python3 tools/coverage/coverage_report.py --gcovr .venv-gcovr/bin/gcovr
```

The first command builds the labs with counters in them and runs the tests, in `build-coverage/`. [gcovr](https://gcovr.com) then turns the counters into a report. Open `coverage-report/index.html`.

The counters keep adding up. For a second report, build again or delete the `.gcda` files first; otherwise the old run is still counted. When a test has left the coverage build, delete `build-coverage/` as a whole: building again does not remove that test's old counters.

| Option | Effect | Default |
| --- | --- | --- |
| `--gcovr PROGRAM` | The gcovr to use; CI has 8.9 | |
| `--build DIR` | Where the build with counters is | `build-coverage` |
| `--output DIR` | Where the report goes | `coverage-report` |
| `--title TEXT` | The title of the report | |

## What it counts

**The code**: everything in Demo, Dotio, i4sim, Reversi, Skatepark, the shared code and the experiment harness that works without a window. What draws is left out, because this build has no window. The launcher and the capture tool are left out for the same reason. Evo is not in the report either.

**Not the engine**: Kinetra counts its own code. Here it gets no counters and is optimized (`-O2`), because the tests spend most of their time in it. The labs' own code stays unoptimized, so that each line is counted as it is written. The preset asks for this with the CMake option `KINETRA_LAB_COVERAGE`. Compiler flags set for the whole build would reach the engine too.

**The tests**: all that need no window, except three groups. The soak tests run long but reach no other code than shorter ones. The *gates*, tests that replay whole experiments, add almost nothing and take long. Evo's tests are of no use here while Evo is not counted. Together the last two took nearly half of the time for less than one percent of the lines. All of them still run elsewhere in CI.

**What is built**: every program that one of these tests runs, but not Evo's own tests, since building them would only cost time. One of them is the exception: `control_tests.cpp` never runs here, yet it is the only file that compiles some of the shared code's counted lines. Without it those lines would drop out of the report.

Branches that only exist for an exception, or that the compiler made up, are not counted.

Now and then a counter goes wrong. Some tests use several threads, and two threads that raise the same counter at once can spoil it. The report then warns and counts zero. Counters that threads can share safely would prevent this, but they made the tests about five times slower and changed nothing in the outcome. The opposite also happens: a few lines really run more than four billion times, which gcovr takes for a fault. The script raises that limit (`SUSPICIOUS_HITS`).

## The step's margin

In CI this step may take 40 minutes. As tests are added it creeps toward that limit, and a slow machine takes one and a half times as long as a fast one. It once was cut off with a single test to go.

So the step ends by reporting its own time: how much was left, and which five tests took longest. Above 75 % of the limit, so after 30 minutes, it warns. The remedy is then to give a slow test that adds no coverage the label `gate`, which takes it out of this step. Raising the limit comes second. The warning never fails a run, since a slow machine is nobody's fault.

```sh
python3 tools/coverage/step_budget.py --elapsed 1500 --limit-minutes 40 --ctest-log ctest.log
```

## Changing this tool

| To | Change |
| --- | --- |
| Count another module | `MODULES` in `coverage_report.py`. For Evo, its tests must come back into the preset and into the build (`EXCLUDE_FROM_ALL` in `labs/evo/CMakeLists.txt`), and the step then needs more time |
| Leave a test out | Give it the label `gate` beside `unit`, and compare the report before and after |
| Leave a test program out of the build | `EXCLUDE_FROM_ALL` under `KINETRA_LAB_COVERAGE`, and compare the report's totals before and after: a test that never runs can still supply counted lines |
| Change the time limit | `timeout-minutes` and `--limit-minutes` in `ci.yml`, together |
| Change when it warns | `BUDGET_SHARE` in `step_budget.py` |
| Take another gcovr | `GCOVR_VERSION` in `ci.yml` |

## Tests

`kinetra_coverage_report` covers the totals per module, the table, the warning and the list of slow tests, and needs no gcovr. It also checks that `ci.yml` and the preset agree with the script: the step passes on its own time limit, and gates and Evo stay out.

```sh
ctest --preset dev -R '^kinetra_coverage_report$'
```
