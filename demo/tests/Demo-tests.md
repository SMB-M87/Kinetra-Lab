# How Demo is tested

A crowd is hard to test. There is no right answer for where agent 17 should be after a minute, and yet you want to notice when a change makes the crowd worse. Demo therefore tests three things: rules that must always hold, runs that may not change unnoticed, and in experiments, whether the crowd as a whole gets better. This page tells what there is and how to run it.

## Table of contents

- [What must always hold](#what-must-always-hold)
- [Running](#running)
- [Suites](#suites)
- [Experiments](#experiments)
- [Latest results](#latest-results)

[Demo](Demo) · [Parent guide](Labs) · [Benchmark harness](Tools-bench) · [Documentation index](Home)

Subpages: [Turned, moved and reordered](Demo-tests-metamorphic) · [Running experiments](Demo-tests-experiments) · [Convergence, the guarantee and tuning](Demo-tests-checks) · [Smoother paths and shared routes](Demo-tests-paths)

## What must always hold

Whatever a crowd does, some things are always wrong. In the crowd tests these are checked in every frame:

- every position and speed is a real number;
- no two moving bodies overlap by more than 0.01 units;
- every agent has a body of its own;
- the physics did not have to give up on resolving all collisions.

On top of that, a number of runs are pinned to one line of text: some counts, and a *fingerprint* in which the movement of every body is summed up. If one body moves differently in one tick, the line changes. After restructuring, every line has to be the same. After a change of behavior you replace them and explain why ([how](Demo-changing#different-behavior)).

Tests about scripts and passing do not work with such lines. They check what should happen: who turns around when, who arrives where. So they keep working on every system and after every change that does not break anything.

## Running

Build a release, with everything in it, and run all tests with Demo in their name:

```sh
cmake --preset release
cmake --build --preset release
ctest --test-dir build-release -R '^kinetra_demo' -LE soak
```

Do not build only a few of the test programs: the expression after `-R` selects all suites, and the ones that were not built would fail.

`-LE soak` leaves out the long crowd runs. The tests that draw have a preset of their own:

```sh
cmake --workflow --preset graphics
```

How it feels to play, and whether it runs smoothly, no test can tell. Start Demo for that.

## Suites

All suites but the graphics one run without a window. The sources are in [labs/demo/tests](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/demo/tests).

**The world and the crowd**

| Suite in CTest | Guards |
| --- | --- |
| `kinetra_demo` | The frame, pause and slow motion, the debug menu, the scenes, the scripts, the waves and doors, and each part of the simulation by itself |
| `kinetra_demo_terrain` | [Streaming](Demo-streaming), waking and sleeping, strolling, trips, your own walk, and the ghost camera that only looks |
| `kinetra_demo_passing` | Agreements about passing, also under pressure and when they are cut short |
| `kinetra_demo_characterization` | Every scene but the crowds of Terrain, pinned to a line |
| `kinetra_demo_crowd_characterization` | Dense crowds, pinned to a line |
| `kinetra_demo_crowd` | Dense crowds for a minute, and runs of 100,000 ticks (label `soak`) |
| `kinetra_demo_metamorphic` | Scenes that are [turned, moved, reordered and scaled](Demo-tests-metamorphic) |

**Storing and driving**

| Suite in CTest | Guards |
| --- | --- |
| `kinetra_demo_snapshot` | Terrain, the ten showcases and scenes in the middle of a wave or with doors open and shut, stored and restored along the way, go on exactly as before |
| `kinetra_demo_scene_file` | Every scene survives a trip through a [file](Demo-scenes) without any change; a broken file gets all its problems listed |
| `kinetra_demo_control` | A program that plays: pause, step, inspect, walk |
| `kinetra_demo_bench_adapter`, `kinetra_demo_bench_smoke` | The experiments measure what they say they measure, on one thread and on several |

**The window and the finished program**

`kinetra_demo_explain` goes through every scene and requires that nothing on screen lacks a card. `kinetra_demo_effects` checks that rings, sparks and shaking come from your clicks, that the sparks and the shaking repeat with the seed and stay away in calm mode, and that the ring then stands still. `kinetra_demo_graphics` (label `graphics`) looks at the inspector, the arrows and routes, the ring in calm mode, and playing by touch.

The finished program is started as well: with wrong options (`kinetra_demo_arguments`), for the trace of one agent (`kinetra_demo_inspector_trace*`), and to record and replay a run (`kinetra_demo_control_*`). `kinetra_smoke:demo`, `kinetra_smoke:demo-scene` and `kinetra_smoke:demo-waves` start it for 120 frames, the last two with a scene from a file.

How bodies bounce off each other is not tested here but in Kinetra.

If you write a new test, use the helpers in [scenes.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/tests/include/demo/testing/scenes.h). When the simulation is reorganized, only those have to be adapted, and not every test.

## Experiments

An experiment runs scenes many times, with other seeds and other settings, and judges which setting is better. It asks four questions in this order: do agents go through each other, how often do they bump, how many trips are finished, and how long do they wait.

```sh
./build-release/kinetra_bench run labs/demo/experiments/avoidance.json --output /tmp/demo-avoidance
```

[Running Demo's experiments](Demo-tests-experiments) explains the settings, the numbers and the files.

## Latest results

| Question | Answer |
| --- | --- |
| [Is reciprocal avoidance better than legacy?](Demo-tests-experiments#the-comparison) | Yes: 2.30 bumps per run against 10.15 |
| [Does the length of a tick matter?](Demo-tests-checks#convergence) | Not at 240 per second; at the default 120 it takes a hundred seeds to show that |
| [Can contact be ruled out?](Demo-tests-checks#the-guarantee) | Yes, between agents, at the price of 4.9 % fewer trips; off by default |
| [Are there better values for the steering?](Demo-tests-checks#tuning) | Yes: 58.6 % fewer contacts; not the default yet |
| [Do smoother paths help?](Demo-tests-paths#smoother-paths) | Yes, on every requirement; off by default |
| [Do shared routes help?](Demo-tests-paths#flow-fields) | In Bottleneck; in Rally they cost trips |
| [Do agents keep formation better with assigned slots?](Demo-tests-paths#formation-slots) | Yes: 21.6 % closer to their place in Fleet, 56.6 % in Swarm; on by default |

The tables behind them are in the [measurement history](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-demo-measurements).
