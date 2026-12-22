# An agent that plays Dotio

Dotio has a player that is a program. It sees where the enemies, the arrows and the nearest walls are, decides ten times per second where to walk and where to shoot, and plays hundreds of rounds without a screen. The aim is a program that survives twenty minutes on LEGENDARY. It is still far from that.

## Table of contents

- [Three ways to play](#three-ways-to-play)
- [Letting it play](#letting-it-play)
- [How far it gets](#how-far-it-gets)
- [Watching a round](#watching-a-round)

[Dotio](Dotio) · [Documentation index](Home)

Subpages: [Steering Dotio from a program](Dotio-agent-channel) · [Training the agent](Dotio-agent-training)

## Three ways to play

A way of playing is called a *policy*. There are three, from foolish to reasonable:

- **`idle`** does nothing. It shows how long you last without playing, so that there is something to compare with.
- **`flee`** walks away from the enemies it sees.
- **`rules`** weighs everything around it. An arrow that comes closer pushes it out of its path. Every enemy pushes it away, harder when it is nearer, and a kamikaze hardest. A wall close by pushes back too, so that it does not get stuck in a corner. All these pushes together give the direction to walk in. Meanwhile it shoots at the enemy it can hit soonest, aimed at where that enemy will be.

How hard each of these pushes is, is a number: a *weight*. There are sixteen. They could be guessed, but [training](Dotio-agent-training) finds better ones. Each difficulty has its own set, in the files `weights-<difficulty>.json` in [labs/dotio/agent](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/dotio/agent).

There is no neural network in it. You can read in the file why the player does what it does: if it never goes near a wall, `wall_push` is high.

## Letting it play

```sh
kinetra_dotio_agent --out out
kinetra_dotio_agent --policy flee --difficulty easy --seeds 1-16 --cap-seconds 300 --jobs 4
```

The first line plays the `rules` player on LEGENDARY, in 32 different mazes. The second shows the options. A round is one life, and stops after twenty minutes at the latest.

The program plays through the same commands as any other: it asks what there is to see and sends back what it wants to do ([steering Dotio from a program](Dotio-agent-channel)). It can do nothing that you cannot do with keys and a mouse.

For every round it prints one line: the seed, how long it lasted, the kills and how it ended. After that comes a summary with the median, the worst tenth, and the best and the worst round. With `--out` it also writes files: the results, a record of each round, and the best and the worst round as a replay you can watch.

## How far it gets

These are the seconds each player survived in the same 32 mazes, at most 1200. The three numbers are the median, the worst tenth and the best round.

| Difficulty | `idle` | `flee` | `rules`, weights by hand | `rules`, trained |
| --- | --- | --- | --- | --- |
| EASY | 13.5 / 9.2 / 35.1 | 20.5 / 14.5 / 37.8 | 1200 / 1200 / 1200 | The same weights |
| MEDIUM | 8.6 / 7.3 / 19.8 | 14.3 / 10.7 / 27.6 | 149.0 / 54.9 / 1200 | 1200 / 1200 / 1200 |
| HARD | 7.2 / 5.6 / 13.1 | 10.4 / 7.8 / 21.7 | 25.1 / 20.1 / 38.7 | 47.4 / 28.4 / 356.7 |
| LEGENDARY | 5.6 / 4.4 / 10.1 | 8.1 / 6.5 / 14.6 | 17.0 / 12.4 / 25.2 | 18.3 / 13.2 / 26.7 |

On EASY the program always reaches the limit, and on MEDIUM in 30 of the 32 rounds once it is trained. On HARD training nearly doubles the median. On LEGENDARY it hardly helps: the best round lasts 26.7 seconds.

So the goal, one LEGENDARY round of twenty minutes, is not reached. Better weights alone do not seem to be the way. Not tried yet are training on more mazes, letting the program see more, and a player that learns its own rules.

## Watching a round

Numbers do not tell you *why* it died. Watch the round:

1. Take a file named `rules-legendary-best-<seed>.txt` or `-worst-<seed>.txt`. It is in the folder you gave with `--out`. After a training run on GitHub it is in the `evaluation` folder of the files attached to that run.
2. Start Dotio, play a round and let it end.
3. Press REPLAYS and then OPEN A FILE, and choose it. [Dropping it on the window](Dotio-replay#sending-one-to-someone) works as well.

It opens in the same [studio](Dotio-replay#in-the-studio) as your own rounds. Press DEBUG to see [what every enemy was up to](Dotio-replay#what-an-enemy-was-up-to), slow it down, and look at the last few seconds.
