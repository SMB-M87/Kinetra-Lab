# The experiment harness: is a change really better?

You changed how robots avoid each other. Is the factory better now? One run cannot tell you: with another random start the answer may turn around. The experiment harness plays the same rounds with the old and the new version, dozens of times, without a window and on every processor core. Then it says whether the difference is real.

## Table of contents

- [An example](#an-example)
- [What you can do with it](#what-you-can-do-with-it)
- [The words](#the-words)
- [The labs' adapters](#the-labs-adapters)
- [Use](#use)
- [The comparison](#the-comparison)
- [Gates](#gates)
- [Metamorphic relations](#metamorphic-relations)
- [Tuning](#tuning)
- [Results over time](#results-over-time)

[Documentation index](Home) · [Tools](Tools) · [Kinetra's runner](https://github.com/SMB-M87/Kinetra/wiki/Engine-experiment)

Subpages: [Running an experiment](Tools-bench-run) · [Comparing and the verdict](Tools-bench-compare) · [Gates](Tools-bench-gates) · [Metamorphic relations](Tools-bench-relations) · [Tuning a variant](Tools-bench-tuning) · [Changing the harness](Tools-bench-change) · [Experiment history](Tools-bench-history)

## An example

i4sim is a factory floor full of moving robots. They can avoid each other in more than one way: *Original* is the way of the first program, and *Reciprocal* lets both robots of a pair do half of the avoiding. Which one runs the factory better?

The experiment [original-reciprocal.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/original-reciprocal.json) asks exactly that. It plays both on five floors, with thirty random starts each, ten simulated minutes at a time. That is three hundred runs.

```sh
./build-release/kinetra_bench run labs/i4sim/experiments/original-reciprocal.json --output /tmp/known
```

Measured on 3 December 2026, Reciprocal made 4.8 % fewer products per hour. The true loss lies very likely between 4.4 % and 5.1 %, so this is no accident. But the verdict was already in before that. Robots have an emergency brake for when steering fails, and under Reciprocal it had to step in about fifteen times as much. i4sim ranks safety above production, so the harness says *worse*, and names the brake as the reason.

It also names the worst random start on each floor, with the command that plays that one run again. So the next step is to look, not to guess.

## What you can do with it

```mermaid
flowchart LR
    File["experiment file:<br/>scenarios, seeds, variants"] --> Run["play every combination"]
    Run --> Table["one line of results per run"]
    Table --> Same["Did anything change?"]
    Table --> Better["Is it better?"]
    Table --> Tune["Which values work best?"]
```

*Takeaway:* one table of runs answers three different questions.

- **Did anything change?** After restructuring code, every result must be exactly the same. The harness [compares with a recording](Tools-bench-run#proving-that-nothing-changed).
- **Is it better?** After an improvement, results differ, and the question is whether they differ for the better. The harness [gives a verdict](Tools-bench-compare).
- **Which values work best?** The harness [searches by itself](Tools-bench-tuning).

All of this needs runs that repeat. Every lab is *deterministic*: the same start gives the same run, to the last bit, on any machine.

## The words

- A **scenario** is what is played: a factory floor, a difficulty, a scene.
- A **variant** is what is compared: a set of settings with a name.
- A **seed** is the number all randomness of a run is drawn from. Another seed is another round.
- A **run** is one variant on one scenario with one seed.
- The **baseline** is the variant that the others, the *candidates*, are judged against.
- A **metric** is a number measured per run, such as products per hour, with a direction: higher or lower is better.

## The labs' adapters

The harness knows no lab. Each lab has a small *adapter* that says what the words mean there.

| | i4sim | Dotio | Demo |
| --- | --- | --- | --- |
| Scenario | A floor, by name or file | A difficulty, with a scripted player if you like, or the capture game | A scene, or `terrain-N` with N bodies |
| Variant | How robots avoid each other; it may also turn or shift the floor | How enemies wander, search and follow paths | Avoidance model, passing, wandering, ticks per second |
| Seed | The orders and the robots | The game, the player and the enemies | Where bodies start and roam; 0 is the scene as drawn |
| Normal verdict | Three measures in order | None; needs [gates](Tools-bench-gates) | Four measures in order |

The full lists are with the labs' experiments: [i4sim](I4sim-tests#experiments), [Dotio](Dotio-tests-experiments) and [Demo](Demo-tests#experiments). Evo's is on [a page of its own](Evo-tests-experiments): its scenarios are the eleven named worlds, its variants change the rules or what a world is founded with, and like Dotio it needs gates for a verdict. For long runs and stories of tribes it keeps [its own scripts](Tools-evo_observe). To add a lab, see [changing the harness](Tools-bench-change#adding-a-lab).

## Use

You need a release build and an experiment file. Each lab has a folder `experiments/` with ready ones; `smoke.json` is the smallest, `standard.json` the one that guards against unwanted change.

```sh
cmake --preset release
cmake --build --preset release --target kinetra_bench
./build-release/kinetra_bench run labs/dotio/experiments/smoke.json --output /tmp/smoke
```

[Running an experiment](Tools-bench-run) explains the file, the options, the output and the exit codes.

## The comparison

Both sides play the same scenario with the same seed, so that luck largely cancels out. From the differences the harness computes the range in which the true difference very likely lies. It calls a candidate *worse*, *better*, *equivalent* or *inconclusive* by where that range is.

You can compare two variants in one build, two outputs, or your branch with `main`:

```sh
tools/bench/compare_with_main.sh labs/i4sim/experiments/standard.json
```

[Comparing and the verdict](Tools-bench-compare) has the rule and the report.

### The verdict rule

A loss counts as soon as it is certain; a gain counts only when it is certainly larger than a margin. So bad news comes early, and luck does not pass for progress. [The rule in full](Tools-bench-compare#the-verdict-rule).

## Gates

For "this must change nothing" or "this may never happen", *better* and *worse* are the wrong words. An experiment can then name gates: exact conditions that all have to pass. [Gates](Tools-bench-gates) explains the four kinds and when to use which.

## Metamorphic relations

Nobody knows how many products a floor *should* make. But a floor turned by 90 degrees should make as many as before. The labs test such [relations between runs](Tools-bench-relations).

## Tuning

Give the harness a setting, a range and a measure, and it searches for the best value, then checks the winner on seeds it has not seen. [Tuning a variant](Tools-bench-tuning) shows a file and how to read the outcome.

## Results over time

After every merge, CI plays each lab's standard experiment and keeps the outcome. The [experiment history](Tools-bench-history) charts it, so that a merge that made a lab worse shows as a step in a line.
