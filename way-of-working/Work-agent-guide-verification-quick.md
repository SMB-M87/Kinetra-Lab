# The quick tests: which of Lab's tests Kinetra runs

Every change to the engine is tried on the labs before it merges. Somebody waits for that answer, so it runs only the tests that are fast. This page tells which tests those are, what to do with a slow one, and what a red check about it means.

## Table of contents

- [One second per test](#one-second-per-test)
- [Taking a slow test out](#taking-a-slow-test-out)
- [The check in CI](#the-check-in-ci)
- [When the check is red](#when-the-check-is-red)

[Running Lab's checks by hand](Work-agent-guide-verification) · [Agent guide](Work-agent-guide) · [Documentation index](Home)

## One second per test

Kinetra's CI builds Lab with each change to the engine and runs Lab's tests ([the Lab check](https://github.com/SMB-M87/Kinetra/wiki/Work-workflow-lab#the-lab-check)). Everything Lab runs on a pull request would take 17 to 20 minutes there. The quick selection is meant to take about two minutes, and its test preset is `dev-quick`: `dev-fast` without the labels `long` and `gate`.

A total has no owner: thousands of tests share it, and each new one adds only a little. So the limit is on the single test. **A quick test takes at most one second** in a Debug build on a fast GitHub machine. GitHub also hands out machines that need about one and a half times as long, and the budget leaves room for those.

See what your test takes in the same kind of build:

```sh
ctest --preset dev-quick -R '^kinetra_dotio:'
```

A test that leaves the selection is not lost. It still runs on every pull request in Lab. A break in the engine that only this test sees then shows one step later, when Lab moves to the new Kinetra.

## Taking a slow test out

First see whether the test can be faster, for example with a smaller world or fewer ticks. If not, add its full name, as CTest prints it, to `tools/quick/over_budget.txt`, under the heading of its lab. The test then gets the label `long` and keeps its other labels. Nothing in the lab itself changes, and it works for every kind of test.

Marking the test in its own lab works too, and is shorter for many tests at once:

- **A whole suite or a single CTest test:** put `long` in its `LABELS` in `CMakeLists.txt`.
- **One case in a mixed suite:** write `* doctest::test_suite("long")` after the case's name. The suite needs one line `kinetra_lab_label_long(<executable> <prefix> --test-suite=long)` in `CMakeLists.txt`.
- **Whole source files of a suite:** give that function `--source-file=<patterns>` instead, as Evo does. It asks the built suite which cases the filter selects, and a filter that selects none fails the build.

**A slow test that must stay quick** goes into `tools/quick/kept_quick.txt`. That is for a test that has caught a break of the engine which no faster one sees. Two of Skatepark's rides are there. Keep that list short, because every change to the engine pays for it.

One trap: when a quick test needs another test to prepare something (a CTest *fixture*), the other one runs as well, even with the label `long`. List both.

## The check in CI

Lab's jobs `linux (build-1)` and `linux (build-2)` run all these tests, the listed ones too, each half of them. Afterwards `tools/quick/quick_budget.py` reads in each job how long its half took (`--part 1/2` and `--part 2/2`). It complains about two things:

- **A quick test is too slow.** These jobs build Release, where a test takes about a seventh of its time in Debug. The limit here is 0.4 seconds, which is about three seconds in Kinetra's job. A test over it runs again alone, and counts as slow only if it is slow then too.
- **A name on one of the two lists did not run.** The test was renamed, removed, disabled or skipped. Without this, a test could leave the quick selection and run nowhere.

**The check does not see a test of one to three seconds in Debug.** A lower limit would also flag tests that are within the budget. So measure a new suite in Debug yourself.

## When the check is red

The message names the tests.

- **"Slow quick tests":** make them faster, or copy the names from the message to `over_budget.txt`.
- **"Failed alone":** a slow test failed or was skipped when it ran by itself. It probably depends on another test; repair that first.
- **"Unknown tests in tools/quick":** correct the name in the list, or remove it when the test is gone.

On `main` a slow test gives only a warning, with the names in the summary of the run. One slow machine can push a test over the limit, and a red `main` would stop everybody's merges. Handle the names in the next pull request. A wrong name fails on `main` as well, because no slow machine can cause that.
