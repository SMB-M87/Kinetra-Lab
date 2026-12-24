# How Dotio is tested

Dotio's tests play small pieces of the game, and sometimes whole rounds, and check that they come out as they should. Nearly all of them run without a window. Whether a change makes the game *better* is something a test cannot say; for that there are experiments, which play many rounds and compare.

## Table of contents

- [Running](#running)
- [Suites](#suites)
- [Metamorphic relations](#metamorphic-relations)
- [Experiments](#experiments)

[Dotio](Dotio) · [Labs](Labs) · [Documentation index](Home)

Subpages: [Dotio's experiments](Dotio-tests-experiments) · [Do smoothed routes look better?](Dotio-tests-paths) · [Does group hunting work?](Dotio-tests-search)

## Running

Changed something in the rules? This builds and runs the main suite, without a window:

```sh
cmake --preset headless
cmake --build --preset headless --target kinetra_dotio_tests
ctest --preset headless -R '^kinetra_dotio:'
```

For everything that needs no window, build a release and let CTest pick all tests with Dotio in their name:

```sh
cmake --preset release
cmake --build --preset release
ctest --test-dir build-release -R dotio -LE 'graphics|soak'
```

The tests with the label `soak` take minutes; leave that word out to run them too. The tests that draw need a graphics driver and have a preset of their own: `cmake --workflow --preset graphics`.

## Suites

A *suite* is a group of tests with one name in CTest. The name in the second column is what you give to `ctest -R`; the sources are in [labs/dotio/tests](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/dotio/tests).

**The rules of the game**

| What it guards | Suite |
| --- | --- |
| The maze, routes, hiding, enemies, elites, the hunter, gifts, cages, the ally, combat, difficulty, the end of a round, the group hunt, stepping aside, and recorded rounds that must stay the same | `kinetra_dotio` |
| An enemy hunts the same when the world is turned or moved ([below](#metamorphic-relations)) | `kinetra_dotio_metamorphic` |
| Which round becomes a record | `kinetra_dotio_record` |

**Going back and playing again**

| What it guards | Suite |
| --- | --- |
| A stored round goes on exactly as the original, and so does the killcam | `kinetra_dotio_snapshot` |
| A replay comes out as the round it was made from, also the one kept in the repository | `kinetra_dotio_replay` |
| The [ghost](Dotio-ghost) stays in step with the round and never changes it; when it comes and goes in a session | `kinetra_dotio_ghost`, `kinetra_dotio_ghost_session` |

**What you see and what is saved**

| What it guards | Suite |
| --- | --- |
| The end screen: its words, its buttons and its fit on many screen sizes | `kinetra_dotio_end_screen` |
| The [rings, shakes and texts](Dotio-playing#hits-rings-and-cleared-waves): when they come, what counts as a wave, calm mode, and never a change to the round | `kinetra_dotio_feedback` |
| Everything on screen has a help card; the map and moving the bars | `kinetra_dotio_explain` |
| Everything that has to be drawn for real, with touch included; needs a graphics driver | `kinetra_dotio_graphics` |
| The saved files: record, difficulty, the ghost's switch, places on screen and replays, also when a file is damaged | `kinetra_dotio_record_file`, `kinetra_dotio_settings_file`, `kinetra_dotio_hud_file`, `kinetra_dotio_replay_file` |

**Programs that play**

| What it guards | Suite |
| --- | --- |
| The commands a program sends, and their answers | `kinetra_dotio_control` |
| The agent player and its training | `kinetra_dotio_agent` |
| The committed weights still play as recorded | `kinetra_dotio_agent_check` |
| The experiments measure what they say they measure | `kinetra_dotio_bench_adapter` |

**The finished program**

| What it guards | Suite |
| --- | --- |
| It starts, runs 120 frames and stops, on MEDIUM and on LEGENDARY | `kinetra_smoke:dotio` |
| Wrong options are refused with a reason | `kinetra_dotio_arguments` |
| A round played over the command channel can be recorded and repeated | `kinetra_dotio_control_record_session` |
| The trace of one enemy agrees with the game itself | `kinetra_dotio_inspector_trace` |

**Slow, with the label `soak`**

| What it guards | Suite |
| --- | --- |
| Standard rounds come out the same on every system, number for number | `kinetra_dotio_bench_standard` |
| A round of more than 100,000 updates runs to its end | `kinetra_dotio_bench_soak` |
| Group hunting [stays within its limit of computing time](Dotio-tests-search#what-it-costs) | `kinetra_dotio_strength_speed` |

If the main suite fails with a *fingerprint*, the game now goes otherwise than when it was recorded. [One seed, one run](Dotio-ticks#a-fingerprint-and-a-snapshot) tells what that means and what to do.

The tests reach an enemy's state only through a few shared helpers, in [worlds.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/tests/include/dotio/testing/worlds.h). When a class of Dotio changes, you adapt those helpers and not a hundred tests.

## Metamorphic relations

For many situations nobody can say what the right outcome is. Where exactly should an enemy be after forty updates? But you can say this: turn the whole maze a quarter, and the enemy must do the same, only turned. A test of that kind is called *metamorphic*. It compares two runs with each other instead of one with a known answer.

The tests build small arenas: one enemy that has to go around two corners, two in a row, and two that come from both ends of a corridor. Each is played as it is, and then again:

- **turned** a quarter, a half and three quarters;
- **moved** by the same steps as the [maze shifts along](Dotio-maze#a-window-that-moves-along) with the player;
- **with the enemies in reverse order** in memory.

Every time the enemies must see you at almost the same moment and take almost the same path. They do: turned or moved, they stay within three hundredths of a cell, and in reverse order the difference is too small to matter.

There is one known exception. Enemies that wander along routes aim at a random point near their goal, and that area is wider than it is high. Turn the arena and they walk differently. That rule comes from the original game. The test for it is marked as one that must fail, so if somebody changes the rule, you will hear about it.

Whole rounds are not tested this way. The endless maze is computed for each cell from its place, so it cannot be turned without becoming another maze.

## Experiments

An experiment plays the same mazes twice, once with the old way and once with the new, and compares the numbers. [Dotio's experiments](Dotio-tests-experiments) tells how to run one. Two questions were large enough for a page of their own:

- [Do smoothed routes look better?](Dotio-tests-paths) Yes: enemies turn about a third less, and find you just as well.
- [Does group hunting work?](Dotio-tests-search) Yes in a small arena, where two enemies catch a fleeing player sooner. In the real game the difference is small.
