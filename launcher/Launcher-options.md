# Launcher options

The launcher needs no options: start it and choose with the mouse. Options are for when you want to skip the menu, get the same world twice, or run it from a script. This page lists them all, with what happens when you leave one out.

## Table of contents

- [Some examples](#some-examples)
- [Which lab and which world](#which-lab-and-which-world)
- [The run itself](#the-run-itself)
- [When something is wrong](#when-something-is-wrong)

[Bundled launcher](Launcher) · [Documentation index](Home)

## Some examples

```sh
./build/kinetra --variant evo
./build/kinetra --scenario doorway --seed 42
./build/kinetra --variant dotio --difficulty legendary --data memory
./build/kinetra --scene my-maze.json
```

The first starts Evo with its default world. The second starts one scene of Demo with a fixed seed, so the same agents appear every time. The third plays Dotio without keeping a record. The last starts a scene file you wrote.

## Which lab and which world

| Option | Values | Left out |
| --- | --- | --- |
| `--variant` | `demo`, `dotio`, `i4sim`, `evo`, `reversi`, `skatepark` | The menu |
| `--scenario` | `terrain`, `gravity`, `maze`, `doorway`, `corridor`, `crossing`, `circle`, `bottleneck`, `chaos`, `fleet`, `swarm`, `rally`, `rush-hour` | `terrain` for Demo |
| `--difficulty` | `easy`, `medium`, `hard`, `legendary` | The last one you played, else `medium` |
| `--habitat` | `one-line`, `maze`, `rift`, `river`: a [start in Evo](Evo-habitats-regions#four-starts); `release-world`: OPEN WORLD | `one-line` for Evo |
| `--start` | `meadow`, `maze`, `rift`, `river`: the same choice by the name of the place | |
| `--after` | 1 to 3600 simulated seconds that Evo's world has already lived when you first open it | 0 |
| `--opponent` | `random`, `greedy`, `minimax-2`, `alpha-beta-4`, `strategist`, `solver` | `random` for Reversi |
| `--color` | `black`, `white`: your color in Reversi | [The last one you had](Reversi-ladder#choosing-your-color), else `black` |
| `--agents` | 0 to 300, for Demo's Terrain | 48 |
| `--scene` | A scene file of Demo | None |

`--scenario`, `--habitat`, `--start`, `--after`, `--opponent` and `--color` start their lab by themselves; you do not have to add `--variant`. `--difficulty` does not: it only says which difficulty counts when Dotio starts. Names of Evo's older worlds, such as `open-world` or `settlers`, still work and start at the place that fits best. So `open-world` starts ONE LINE; the card OPEN WORLD is `release-world`. The older worlds themselves are only in `kinetra_evo` ([Evo](Evo)).

`--start` and `--habitat` do not go together. `--after` is meant for measuring: the program computes all that time before its first picture, which takes seconds in a browser. It counts only for the card you named, and only the first time; after that the card starts fresh.

`--scene` is a choice of its own and cannot be combined with `--variant`, `--scenario`, `--difficulty`, `--habitat`, `--opponent` or `--color`.

## The run itself

| Option | Values | Left out |
| --- | --- | --- |
| `--seed` | 0 to 4294967295 | A random one, printed at the start |
| `--frames` | 1 to 100000 pictures, then stop | No limit |
| `--data` | A folder, or `memory` to keep nothing | The normal [data folder](Shared-saved-data#where-it-is) |
| `--log` | A folder, or `data` for the data folder's `logs` | No log file |
| `--log-level` | `debug`, or `CATEGORY=LEVEL` | `info` |

The seed fixes the world, not what you do in it. It counts for every world you start during this run. A seed plus the same input gives the same run ([determinism](Labs#determinism)). The two log options are explained in [run log](Shared-diagnostics-log).

The labs' own programs take `--seed`, `--data` and the log options too, and add their own.

## When something is wrong

An option the program does not know, or a value outside its range, stops it before a window opens, with a message that says what is allowed. A misspelled `--habitat` lists all worlds.

A broken scene file prints every mistake it contains, each with its place in the file, and ends with exit code 2 instead of 1. A script can thus tell a bad file from a bad command. [Scene files](Shared-saved-data-scenes) explains how to read those messages.
