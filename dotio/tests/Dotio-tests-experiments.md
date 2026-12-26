# Dotio's experiments

If you change how enemies walk, does the game get better or worse? One round will not tell you, because every round is different. An experiment plays dozens of rounds without a screen, with a player that is a program, and puts the numbers side by side.

## Table of contents

- [Running one](#running-one)
- [Who plays](#who-plays)
- [What is compared](#what-is-compared)
- [The experiments](#the-experiments)
- [Checking that nothing changed](#checking-that-nothing-changed)

[Dotio tests](Dotio-tests) · [Dotio](Dotio) · [Documentation index](Home)

## Running one

```sh
cmake --preset release
cmake --build --preset release --target kinetra_bench
./build-release/kinetra_bench run labs/dotio/experiments/wander.json --output /tmp/dotio-wander
```

This plays the rounds, on several processor cores at once, and prints a table. The program is the same for all labs; [the experiment harness](Tools-bench) tells how it compares and when it calls something better. What Dotio adds to it is a small adapter, [bench_adapter.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/tests/include/dotio/testing/bench_adapter.h), which knows how to play one round and what to count.

## Who plays

A person cannot play the same round a hundred times, so a program does. It is not meant to be good. It has to put the enemies to work in the same way every time.

- **The walker** is the ordinary one. It walks to random places and shoots at the nearest enemy it sees.
- **The evader** never shoots. It looks at the enemies it saw in the last two seconds and goes where it keeps the most room.
- **The kiter** keeps the nearest enemy just within range, and shoots.
- **The mixed player** is one of these three, drawn for each maze. It is there so that enemies do not get good against just one habit.

## What is compared

An experiment is a small JSON file with three things in it.

**The scenarios:** in which game. That is a difficulty, `easy`, `medium`, `hard` or `legendary`, played by the walker. Put another player behind a colon: `hard:mixed`. The [capture game](Dotio-tests-search#a-game-with-a-known-answer) is a scenario as well: `capture-1` to `capture-3`.

**The variants:** which ways of playing. `{}` is the game as it is. Otherwise you name what is different about the enemies:

- `"wander": "path"` lets them [wander](Dotio-movement#wandering-without-a-plan) along routes;
- `"strength": 2` lets them [hunt as a group](Dotio-pursuit), at that level;
- `"weights"` says what a position is worth in that search: `territory`, `exits` and `distance`;
- `"presets"` changes the `movement` and `pursuitCycles` of a difficulty;
- `"paths"` chooses [how their routes are smoothed](Dotio-tests-paths), or not at all;
- `"forces"` changes how hard they push in each state.

**The seeds:** in which mazes. Every variant plays the same ones, so a difficult maze is difficult for all.

Of each round, one line goes into `runs.csv`: how often enemies saw the player, how many chases succeeded and how long they took, kills and deaths, how long enemies were stuck or overlapped a wall, how smoothly they walked, and the time the computer needed. With `--events` you also get a list of what happened to which enemy in which update. That is the place to look when a number surprises you.

## The experiments

They are in [labs/dotio/experiments](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/dotio/experiments).

- `standard.json`: twelve mazes of three minutes on all four difficulties. The reference for every change.
- `wander.json`: wandering by drifting against wandering along routes, on EASY, MEDIUM and HARD.
- `smoke.json`: two mazes of ten seconds. It only shows that experiments work, and runs along with the ordinary tests.
- `soak.json`: one maze for almost half an hour of game time, to see that a long round holds.
- `paths.json`, `paths-methods.json` and `verdict-routes*.json`: [do smoothed routes look better?](Dotio-tests-paths)
- `game-hard.json`, `game-band.json` and `capture.json`: [does group hunting work?](Dotio-tests-search)
- `strength-hard.json`, `strength-capture.json` and `search-methods.json`: the same question for its two highest levels.
- `search-tuning.json`, the files in `tuning/` and the other `verdict-*.json`: [can the search be tuned, and is level 2 good enough for everyone?](Dotio-tests-search#why-it-is-off-by-default)
- `presets-sweep.json`: other values for EASY and MEDIUM at level 2. It has not been run.

Some of them have *gates*: limits that decide whether the new way passes. Dotio has no single number that says how good a game is, so such an experiment sets a limit for each thing that matters. The description in a `verdict-*.json` file says when it was run and what came out. Its mazes are then used up: a new verdict needs seeds that nothing has been chosen on.

## Checking that nothing changed

Sometimes you want the opposite: tidy up the code *without* changing the game. Then compare with the recording of the standard experiment:

```sh
./build-release/kinetra_bench run labs/dotio/experiments/standard.json --output /tmp/dotio-refactor --events \
    --recorded labs/dotio/experiments/standard.recording.csv
```

It has to end with `Every run equals the recording`. If one enemy in one round goes one step differently, it says so. The recording is the same on Linux and Windows, because the players and the game compute angles with Kinetra's own functions and not with those of the operating system.

One thing the experiments do not measure is an enemy that is cornered and keeps [looking in vain for a place to hide](Dotio-enemies#finding-a-place-to-hide). For that there is a program of its own, `kinetra_dotio_cornered_benchmark`.
