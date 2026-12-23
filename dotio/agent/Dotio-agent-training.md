# Training the agent that plays Dotio

The [agent player](Dotio-agent) has twenty-five numbers that decide how strongly it reacts to arrows, enemies, walls and its own mana. Training looks for better numbers by trying: play many rounds with slightly different ones, keep what lasts longest, and try again around that. This page tells how to start it and how to put the result into the game.

## Table of contents

- [What training does](#what-training-does)
- [On GitHub](#on-github)
- [On your own computer](#on-your-own-computer)
- [Keeping the result](#keeping-the-result)

[An agent that plays Dotio](Dotio-agent) · [Dotio](Dotio) · [Documentation index](Home)

## What training does

The search is Kinetra's CMA-ES, a method that learns from each generation of attempts in which direction to look next. Its measure is simple: the mean time survived in a set of mazes, normally sixteen, with rounds of at most 300 seconds.

The result is judged in *other* mazes, 32 of them, with rounds of up to 1200 seconds. That matters. A player that has practised in the same mazes can get good at exactly those. The LEGENDARY weights survived 54.5 seconds on average in the mazes they were trained in, and 37.4 in new ones. The best single attempt of a training also had luck with its mazes, so training hands over the middle of its last generation instead. If even that is worse than what it began with, you get back the numbers you began with.

Only the `rules` player is trained. The one that [looks ahead](Dotio-agent#looking-ahead) uses the same weights. Each difficulty is trained separately. The outcome does not depend on how many processor cores you use.

## On GitHub

Training is not part of the normal checks. You start it by hand: open Actions, choose *Dotio agent*, press *Run workflow*. It asks for:

| Field | Normally | Meaning |
| --- | --- | --- |
| `player` | `rules` | `rules` trains and then judges. `lookahead` trains nothing: it only plays the player that looks ahead, with the weights in the game |
| `difficulty` | `legendary` | One of the four, or `all`. With `lookahead`, `all` plays only LEGENDARY |
| `generations` | `60` | How many rounds of trying |
| `seeds` | `1-16` | The mazes to train in |
| `evaluation_seeds` | `1001-1032` | The mazes to judge in |
| `cap_seconds` | `300` | The longest a training round may last |
| `start` | `hand-set` | Begin with the numbers set by hand, or go on from the `committed` ones |

Afterwards the page of that run shows a table with the results, and a file to download with the new weights, the course of the training, and rounds to [watch](Dotio-agent#watching-a-round). The scores and the weights are also on the page itself, as notices.

Mazes 1001 to 1032 give the [scores that count](Dotio-agent#how-far-it-gets). If you use them to choose between two versions, you end up with the one that happens to suit them. So choose with other mazes, such as `2001-2032`, and play the real ones only when the choice is made.

With `lookahead` the mazes are divided over eight machines, because one round of twenty minutes takes about twenty minutes to compute. There is no table then: each round is a notice, and each machine has its own file to download.

## On your own computer

```sh
cmake --preset headless
cmake --build --preset headless --target kinetra_dotio_agent_train kinetra_dotio_agent
build-headless/kinetra_dotio_agent_train --difficulty legendary --generations 60 --start hand-set --jobs 4 --out out
build-headless/kinetra_dotio_agent --weights out/weights-legendary.json --difficulty legendary --jobs 4 --out out/evaluation
```

The third line trains, the fourth plays the new weights in the 32 other mazes. The better the player gets, the longer its rounds last, and so the training. The same holds for an easier difficulty.

The LEGENDARY weights in the game come from a run on GitHub: 60 generations in mazes 1 to 32 (`--seeds 1-32`), starting from the ones set by hand. The training took 28 minutes. Those of HARD, MEDIUM and EASY are older. They were trained when the player had only sixteen weights; the [newer ones](Dotio-agent#four-ways-to-play) that would change how it plays are zero in their files. Training them again therefore gives other weights. On HARD even the untrained ones set by hand do better than the file: 57 seconds against 47 (median).

## Keeping the result

1. Copy `weights-<difficulty>.json` to `labs/dotio/agent/`. The next build takes it into the program.
2. Record the check table again, because the player now plays differently:

```sh
build-dev/kinetra_dotio_agent_check --write > labs/dotio/agent/check.jsonl
```

The check table holds how four short rounds per difficulty ended, and five seconds of the player that looks ahead. On Linux, on Windows and in the web version a test plays those rounds again and compares. If the table is out of date the test fails, and then you know that something changed the way the player plays.
