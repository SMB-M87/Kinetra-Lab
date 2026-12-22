# Training the agent that plays Dotio

The [agent player](Dotio-agent) has sixteen numbers that decide how strongly it reacts to arrows, enemies and walls. Training looks for better numbers by trying: play many rounds with slightly different ones, keep what lasts longest, and try again around that. This page tells how to start it and how to put the result into the game.

## Table of contents

- [What training does](#what-training-does)
- [On GitHub](#on-github)
- [On your own computer](#on-your-own-computer)
- [Keeping the result](#keeping-the-result)

[An agent that plays Dotio](Dotio-agent) · [Dotio](Dotio) · [Documentation index](Home)

## What training does

The search is Kinetra's CMA-ES, a method that learns from each generation of attempts in which direction to look next. Its measure is simple: the mean time survived in sixteen mazes, with rounds of at most 300 seconds.

The result is judged in *other* mazes, 32 of them, with rounds of up to 1200 seconds. That matters. A player that has practised in the same sixteen mazes can get good at exactly those. On LEGENDARY the best single attempt survived 31.0 seconds in training, and 18.1 (median) in new mazes. For that reason training does not hand over its best attempt but the middle of its last generation, which survived a little longer in new mazes, 18.3 seconds. If even that is worse than what it began with, you get back the numbers you began with.

Each difficulty is trained separately. The outcome does not depend on how many processor cores you use.

## On GitHub

Training is not part of the normal checks. You start it by hand: open Actions, choose *Dotio agent*, press *Run workflow*. It asks for:

| Field | Normally | Meaning |
| --- | --- | --- |
| `difficulty` | `legendary` | One of the four, or `all` |
| `generations` | `60` | How many rounds of trying |
| `seeds` | `1-16` | The mazes to train in |
| `cap_seconds` | `300` | The longest a training round may last |
| `start` | `hand-set` | Begin with the numbers set by hand, or go on from the `committed` ones |

Afterwards the page of that run shows a table with the results, and a file to download with the new weights, the course of the training, and rounds to [watch](Dotio-agent#watching-a-round).

## On your own computer

```sh
cmake --preset headless
cmake --build --preset headless --target kinetra_dotio_agent_train kinetra_dotio_agent
build-headless/kinetra_dotio_agent_train --difficulty legendary --generations 60 --start hand-set --jobs 4 --out out
build-headless/kinetra_dotio_agent --weights out/weights-legendary.json --difficulty legendary --jobs 4 --out out/evaluation
```

The third line trains, the fourth plays the new weights in the 32 other mazes. On four cores LEGENDARY takes about 4 minutes and HARD about 12, both with 60 generations. MEDIUM takes about 14 with 20 generations, and EASY 8 with 5. The easier the difficulty, the longer the rounds last, and so the training.

The weights in the game were made with exactly these numbers of generations, starting from the ones set by hand. Doing that again should give the same weights. That is to be expected, but nobody has yet shown it with a run on GitHub.

## Keeping the result

1. Copy `weights-<difficulty>.json` to `labs/dotio/agent/`. The next build takes it into the program.
2. Record the check table again, because the player now plays differently:

```sh
build-dev/kinetra_dotio_agent_check --write > labs/dotio/agent/check.jsonl
```

The check table holds how four short rounds per difficulty ended. On Linux, on Windows and in the web version a test plays those rounds again and compares. If the table is out of date the test fails, and then you know that something changed the way the player plays.
