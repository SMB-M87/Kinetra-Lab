# How i4sim is tested

A traffic rule that is a little wrong does not crash. The factory just makes fewer products, or a mover gets stuck after an hour, with one seed out of thirty. So i4sim is tested at several levels, from a single rule that takes milliseconds to thousands of whole runs. This page tells what each level is for, how to run it, and how things stand.

## Table of contents

- [Four levels](#four-levels)
- [Running](#running)
- [Suites](#suites)
- [Experiments](#experiments)
- [Latest results](#latest-results)
- [Blueprint fuzzing](#blueprint-fuzzing)

[Parent guide](I4sim) · [Project overview](Project-overview) · [Documentation index](Home)

Subpages:

- Tests: [What the suites cover](I4sim-tests-suites) · [Runs pinned to one line](I4sim-tests-golden) · [Turned, moved and relabeled](I4sim-tests-metamorphic) · [Fuzzing](I4sim-tests-fuzzing)
- Experiments: [Running experiments](I4sim-tests-experiments) · [What a run measures](I4sim-tests-metrics) · [The standing checks](I4sim-tests-checks)

## Four levels

- **One rule at a time.** Two movers meet at a junction; one has to wait. Such a test tells you exactly what is broken.
- **One run, to the last bit.** A whole factory is reduced to a line of text that may not change. It notices everything, but does not say what is wrong. It is the safety net when you [restructure code](I4sim-tests-golden).
- **Two runs that belong together.** A turned factory should do the same as the original. That finds mistakes nobody thought of, without knowing the [right answer](I4sim-tests-metamorphic).
- **Many runs.** Does the factory get better or worse? Only an [experiment](I4sim-tests-experiments) over many seeds can tell.

Start with the first two. If you change how movers behave, also look at the last.

## Running

Build a release and run everything with i4sim in its name:

```sh
cmake --preset release && cmake --build --preset release
ctest --preset release -R '^kinetra_i4sim' --output-on-failure
```

Build everything, and not only the test programs, because some tests start the finished program and the experiment tool.

A single case you select by its name:

```sh
ctest --preset release -R 'kinetra_i4sim:a T-junction'
./build-release/kinetra_i4sim_tests --test-case='a T-junction*'
```

The tests that draw and the fuzzer have presets of their own:

```sh
cmake --workflow --preset graphics
cmake --workflow --preset fuzz
```

Use a release build. The large factories take minutes in Debug. The contact suite takes about a minute even in Release; it has the label `soak`, and the test preset `dev-fast` skips it.

## Suites

Nearly everything runs without a window, because nearly everything that decides is in a library without one:

```mermaid
flowchart TD
    Logic["The part that decides"] --> Sim["Rules, disruptions, snapshots"]
    Logic --> Golden["Golden, pressure,<br/>metamorphic"]
    Logic --> Contact["Contacts in long runs"]
    Logic --> Controller["Keys, comparison,<br/>agent channel"]
    Logic --> Bench["Experiments"]
    Logic --> Presentation["The part that draws"]
    Presentation --> Explain["Cards"]
    Presentation --> Graphics["Graphics"]
```

*Takeaway:* only the last suite needs OpenGL; all others also run on a computer without a screen.

| Suite in CTest | Guards |
| --- | --- |
| `kinetra_i4sim` | The loaders, the rules of the factory, disruptions and snapshots |
| `kinetra_i4sim_floor` | The edits, problems and text of [a floor you draw](I4sim-editor) |
| `kinetra_i4sim_floor_change`, `kinetra_i4sim_floor_change_soak` | A run that [goes on over a changed floor](I4sim-floor-change); the second with thousands of random edits (`soak`) |
| `kinetra_i4sim_golden`, `kinetra_i4sim_pressure` | Whole runs, [pinned to one line](I4sim-tests-golden) |
| `kinetra_i4sim_metamorphic` | Floors that are [turned, moved, relabeled and scaled](I4sim-tests-metamorphic) |
| `kinetra_i4sim_contact` | No contact in 100,000 ticks on any floor (`soak`) |
| `kinetra_i4sim_controller` | Keys, clicks, menu, and two runs side by side |
| `kinetra_i4sim_control` | A factory driven by a program |
| `kinetra_i4sim_explain` | Nothing on screen without a card; the editor, your floors and EDIT, by mouse, finger and keys |
| `kinetra_i4sim_feedback` | The rings around movers: when, where, and never a change to the run |
| `kinetra_i4sim_graphics` | What is drawn, and where (`graphics`) |
| `kinetra_i4sim_bench_adapter` | The experiments measure what they say they measure |
| `kinetra_i4sim_relocation` | The program still finds its floors after you move it |
| `kinetra_i4sim_arguments`, `kinetra_i4sim_control_*`, `kinetra_i4sim_inspector_trace` | The finished program: its options, its run log, recording and replaying |

[What the suites cover](I4sim-tests-suites) goes through them by subject. The sources are in [labs/i4sim/tests](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/i4sim/tests); the code they share, such as the pressure scenarios and the changes to a floor, is in its folder `include/i4sim/testing`.

Two files in the tests folder look like blueprints from the catalog and are not. `test-environment.json` comes from the original simulation and is used by most suites. `touching-start.json` is the same floor with two movers on top of each other, to check that the experiment tool notices.

`relocation_tests.cmake` runs a case of the simulation suite by its name. If you rename the case about the catalog, change it there as well.

## Experiments

An experiment runs every combination of a number of settings, floors and seeds, and compares the results:

```sh
./build-release/kinetra_bench run labs/i4sim/experiments/standard.json --output /tmp/bench-main
```

Three things decide which setting is better, in this order: how long movers would have touched, how many products were finished per hour, and how long movers waited. [What a run measures](I4sim-tests-metrics) explains the numbers, [running i4sim's experiments](I4sim-tests-experiments) lists the files.

## Latest results

| Question | Answer |
| --- | --- |
| Do movers touch with the safety stop on? | Not in any run measured so far |
| [Do smaller steps give the same factory?](I4sim-tests-checks#convergence-checks) | From 400 steps per second on, under improved steering yes; under reciprocal it cannot be decided yet |
| [Does guaranteed avoidance hold?](I4sim-tests-checks#guarantee-check) | Yes, at every step length, but movers wait much longer |
| [Would the check notice a broken guarantee?](I4sim-tests-checks#mutation-check) | Yes, both faults that were built in |
| [Is the departure check worth keeping?](I4sim-tests-checks#departure-check) | Yes: seldom needed, but it prevents the worst jams |
| [Is the planned new default good enough?](I4sim-tests-checks#default-check) | It meets every requirement and makes 8.7 % more products, but movers wait 30 % longer and it computes 42 % fewer ticks per second |
| [Does it help when movers plan together?](I4sim-planning#what-it-gives-so-far) | Yes: more products and far shorter standstills, but a few still last too long |
| [Does a turned or moved factory do the same?](I4sim-tests-metamorphic#whole-factories) | Yes on average; one floor makes 1.9 % less when turned |

How these figures came about, and what they were earlier, is in the [measurement history](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-i4sim-measurements).

## Blueprint fuzzing

A blueprint is a file that anyone may write, so the loader has to survive anything. A [fuzzer](I4sim-tests-fuzzing) makes up millions of broken files and looks whether one of them crashes it.
