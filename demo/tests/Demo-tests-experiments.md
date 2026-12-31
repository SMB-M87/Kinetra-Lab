# Running Demo's experiments

Is the new way of avoiding better than the old one? If you watch the doorway for a minute you will have an opinion. Whether it is true you know only after many runs of many scenes. This page shows how to do that with Demo, what is measured in each run, and how two variants are compared.

## Table of contents

- [Running one](#running-one)
- [What you can vary](#what-you-can-vary)
- [Different runs of one scene](#different-runs-of-one-scene)
- [What is measured](#what-is-measured)
- [The comparison](#the-comparison)
- [The files](#the-files)
- [The recording](#the-recording)

[Demo's tests](Demo-tests) · [Demo](Demo) · [Documentation index](Home)

## Running one

```sh
cmake --build --preset release --target kinetra_bench
./build-release/kinetra_bench run labs/demo/experiments/avoidance.json --output /tmp/demo-avoidance
```

This compares the two ways of avoiding in every scene. The verdict is printed and explained in `report.md`; the numbers of each run are in `runs.csv`. The tool, [`kinetra_bench`](Tools-bench), is the same for all labs.

Demo runs without a window here, but in every other respect as you see it: the camera follows the player, the world streams, and there is one tick per frame. A test checks that it gives exactly the same movement as the real program. The player stands still. So three things are not measured: walking and clicking, values changed in the debug menu during a run, and a crowd that appears while you walk.

## What you can vary

An experiment is a list of scenes, a list of seeds, and one or more *variants*. A scene goes by its name, such as `doorway`. `terrain-48` is Terrain with 48 agents at the start; you may ask for up to 300. Gravity has no agents and Rush Hour none at the start, so those two cannot be used.

An empty variant, `{}`, is Demo with its default settings. These fields change something:

| Field | Values | Default |
| --- | --- | --- |
| `avoidance` | `"legacy"`, or leave it out | Reciprocal |
| `passing` | `true` | Off |
| `wander` | `"route"` | By steering |
| `ticksPerSecond` | 60 to 480 | 120 |
| `motion` | Values of the avoidance: `responseTime`, `lookahead`, `clearance`, `separationRadius`, `separationWeight`, `horizon`, `passingBias` | Those of Demo |
| `geometry` | `guaranteedAvoidance`, `exactPredicates`, `rotationalSweep` ([switches](Demo-tick#switches-for-experiments)) | All off |
| `paths` | `pathSmoothing`, `pathFollowing`, `flowFields`: [smoother paths and shared routes](Demo-tests-paths) | Off |
| `paths` | `slotAssignment`: [formation slots](Demo-tests-paths#formation-slots) | On |

## Different runs of one scene

A showcase has no chance in it, apart from the points in Chaos. Thirty seeds would give thirty equal runs, and you would learn as much as from one.

So every agent of a showcase begins slightly beside its place: at most 0.1 units, in a direction that comes from the seed. A place where it would touch somebody is drawn again. After eight attempts the agent keeps its own place.

You therefore measure scenes that lie close to the one on your screen. Seed 0 is an exception: it moves nobody and gives the scene itself. Terrain is never shifted, because its seed already makes another world.

## What is measured

Four things decide which variant is better; they are in [the comparison](#the-comparison). These columns of `runs.csv` belong to them:

| Column | Meaning |
| --- | --- |
| `deep_overlaps` | Ticks in which a pair overlaps by more than 0.01 units |
| `sweep_exhausted` | Ticks in which the physics had to give up on resolving all collisions |
| `contact_episodes` | How many times a pair began to touch |
| `legs`, `legs_per_min` | Trips that ended with an arrival |
| `waiting_agent_s` | Seconds in which an agent on its way got nowhere: at most 0.01 units in a tenth of a second |

The others help to understand a result.

**Who touched whom.** `agent_contact_episodes`, `player_contact_episodes` and `prop_contact_episodes` split the contacts. `contact_pair_s` is how long they lasted, and `deepest_overlap` how deep the worst one was. `clearance_shortfall` looks at agents that come too close, touching or not: the most, in units, that the gap between two of them fell short of the clearance ([what it is for](Demo-tests-checks#does-the-check-itself-work)).

**How trips went.** `legs_timed_out` counts those that did not arrive within 20 seconds. `formation_error` and `slot_error` tell how far the agents of Fleet and Swarm are from their place. `turning_per_unit`, `peak_curvature`, `path_length_ratio` with its count `measured_legs`, and `smoothing_fallbacks` describe [how smooth the paths are](Demo-tests-paths#smoother-paths).

**How much work it was.** `route_plans_per_min` and `field_builds` count the planning. `avoidance_limited_agent_s` is the time in which an agent found no speed that suits everybody.

**The whole run in one number.** `fingerprint` contains the position and speed of every body after every tick. If two runs have the same one, they were the same.

`agents` and `awake_agent_s` tell how many there were. With `--events` each run also gets a file with a line for every arrival, every trip that failed and every deep overlap.

A stroller counts as waiting when it stands still. It has no goal of its own, so its distance to home is used.

## The comparison

Four questions are asked one after the other. If the first shows a difference, the others no longer matter:

| Order | Question | Column | Margin |
| --- | --- | --- | --- |
| 1 | Do agents go through each other? | `deep_overlaps` and `sweep_exhausted` together | None |
| 2 | How often do they bump? | `contact_episodes` | 5 % |
| 3 | How many trips are finished? | `legs_per_min` | 1 % |
| 4 | How long do they wait? | `waiting_agent_s` | 5 % |

Contacts are counted by the number of times they begin, and not in seconds. Nearly every contact in Demo is a touch that lasts a single tick. With ticks half as long it would last half as many seconds, and look better without being so.

Trips per minute differ enormously between scenes. So the *ratio* between two variants is taken per scene, and each scene weighs the same. Terrain has no trips and does not count here. In Fleet and Swarm the number says nothing: an agent there [drives along with its place](Demo-tests-paths#formation-slots) and makes hardly any trips.

The error in the formations decides nothing, because only two scenes have one. The [verdict rule](Tools-bench#the-verdict-rule) says when a difference is real.

**Latest result.** Legacy avoidance is *worse* than reciprocal, on the second question: 10.15 bumps per run against 2.30. That was measured with [formation slots](Demo-tests-paths#formation-slots) off.

## The files

| File | What it runs |
| --- | --- |
| `standard.json` | Every showcase and `terrain-48`, 30 seeds of 60 s; the benchmark |
| `avoidance.json` | The same with both ways of avoiding |
| `convergence.json` | 60, 120 and 240 ticks per second against 480 ([convergence](Demo-tests-checks#convergence)) |
| `guarantee.json`, `guarantee-mutation.json` | [The guarantee](Demo-tests-checks#the-guarantee), and the same with faults built in |
| `motion-tuning.json`, `tuning/motion.json` | Values [found by searching](Demo-tests-checks#tuning), against today's |
| `paths.json`, `paths-methods.json` | [Smoother paths](Demo-tests-paths#smoother-paths): the choice, and all methods |
| `verdict-motion*.json`, `motion-paths-tuning.json`, `tuning/motion-paths.json` | [Smoother paths and slots together](Demo-tests-paths#smoother-paths) as a new default, and the search for values to go with them |
| `flow-fields-all.json`, `flow-fields-rally.json`, `flow-fields-bottleneck.json` | [Shared routes](Demo-tests-paths#flow-fields) |
| `formation-slots.json` | [Formation slots](Demo-tests-paths#formation-slots), on against off |

They are in [labs/demo/experiments](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/demo/experiments). Files with `smoke` in the name are small versions that CTest runs.

## The recording

If you restructure code, the outcome may not change. The results of the standard experiment are therefore kept in the repository, and this compares yours with them:

```sh
./build-release/kinetra_bench run labs/demo/experiments/standard.json --output /tmp/demo-refactor --events \
    --recorded labs/demo/experiments/standard.recording.csv
```

It has to end with `Every run equals the recording`. The recording was made on Linux with GCC. If you changed behavior on purpose, replace the file by the new `recording.csv` from the output folder, and say why in the pull request.
