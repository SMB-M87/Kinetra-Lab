# An agent that plays Dotio

Dotio has a player that is a program. It sees where the enemies, the arrows and the nearest walls are, decides ten times per second where to walk and where to shoot, and plays hundreds of rounds without a screen. The aim is a program that survives twenty minutes on LEGENDARY. The usual player lasts about half a minute there. A slower one, which tries its moves in a copy of the round first, lasts minutes.

## Table of contents

- [Four ways to play](#four-ways-to-play)
- [Looking ahead](#looking-ahead)
- [Letting it play](#letting-it-play)
- [How far it gets](#how-far-it-gets)
- [Watching a round](#watching-a-round)

[Dotio](Dotio) · [Documentation index](Home)

Subpages: [Steering Dotio from a program](Dotio-agent-channel) · [Training the agent](Dotio-agent-training)

## Four ways to play

A way of playing is called a *policy*. There are four, from foolish to clever:

- **`idle`** does nothing. It shows how long you last without playing, so that there is something to compare with.
- **`flee`** walks away from the enemies it sees.
- **`rules`** weighs everything around it, and is what you get if you ask for nothing else.
- **`lookahead`** plays by the same rules, but tries other moves first, [in a copy of the round](#looking-ahead).

The `rules` player walks where it is pushed. An arrow that comes closer pushes it aside. Every enemy pushes it away, harder when it is nearer, and a kamikaze hardest. A wall close by pushes back too, so that it does not get stuck in a corner. Places that fewer enemies can see pull at it, more so when its mana is low, and a recovering enemy pulls when it is hurt. Before it goes, it compares that direction with standing still and with the open directions around it, and avoids those where an arrow would hit it.

It shoots with the [cost of a shot](Dotio-combat#what-a-hit-costs-and-earns) in mind. Firing at everything empties its mana in seconds, and only a kill pays something back. So it prefers an enemy that is already wounded, holds its fire at one far behind a wall, and keeps its last mana for a shot that kills. It aims at where the enemy will be.

How hard each of these things counts is a number: a *weight*. There are twenty-five. They could be guessed, but [training](Dotio-agent-training) finds better ones. Each difficulty has its own set, in the files `weights-<difficulty>.json` in [labs/dotio/agent](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/dotio/agent).

There is no neural network in it. You can read in the file why the player does what it does: if it never goes near a wall, `wall_push` is high. On EASY, MEDIUM and HARD the weights for wounded enemies, mana, cover, recovering enemies and the paths of arrows are zero, so there it plays without those rules.

## Looking ahead

The rules only judge the moment itself. They cannot see that a step to the left is safe now and a dead end half a second later. The `lookahead` player finds out by trying. Ten times per second it makes a copy of the round, makes a move there, and lets the `rules` player play on until one second has passed. Then it looks at how that ended, throws the copy away and tries the next move.

It tries about a dozen: what the rules would do, standing still, eight directions, holding fire, and a shot at each of the two enemies it can hit soonest. The best ending wins. Health counts most, then mana, and a kill a little; dying costs more than anything, and dying sooner costs more than dying later. These values are set by hand and not trained, in `LookAhead` in [agent.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/agent.h).

Two choices are worth knowing:

- **It cannot see the future.** Chance in the copy starts anew at every decision, so the player knows the rules of Dotio and not what will really happen. Its own chance comes from the seed, so the same seed still gives the same round.
- **One second is enough.** In small trials, looking two or three seconds ahead did worse, and so did trying whole sequences of moves.

All this takes work: about one second on a processor core for each second played, where `rules` plays 32 LEGENDARY rounds in about a second. How a copy of a round works for any game is told in Kinetra's [Looking ahead](https://github.com/SMB-M87/Kinetra/wiki/Engine-control-episodes#looking-ahead).

## Letting it play

```sh
kinetra_dotio_agent --out out
kinetra_dotio_agent --policy flee --difficulty easy --seeds 1-16 --cap-seconds 300 --jobs 4
kinetra_dotio_agent --policy lookahead --seeds 2005-2008 --jobs 4
```

The first line plays the `rules` player on LEGENDARY, in 32 different mazes. The second shows the options, and the third plays the one that looks ahead. A round is one life, and stops after twenty minutes at the latest.

The program plays through the same commands as any other: it asks what there is to see and sends back what it wants to do ([steering Dotio from a program](Dotio-agent-channel)). In the round itself it can do nothing that you cannot do with keys and a mouse.

For every round it prints one line: the seed, how long it lasted, the kills and how it ended. After that comes a summary with the median, the worst tenth, and the best and the worst round. With `--out` it also writes files: the results, a record of each round, and the best and the worst round as a replay you can watch.

## How far it gets

These are the seconds each player survived in the same 32 mazes, 1001 to 1032, at most 1200. The three numbers are the median, the worst tenth and the best round.

| Difficulty | `idle` | `flee` | `rules` |
| --- | --- | --- | --- |
| EASY | 13.5 / 9.2 / 35.1 | 20.5 / 14.5 / 37.8 | 1200 / 1200 / 1200 |
| MEDIUM | 8.6 / 7.3 / 19.8 | 14.3 / 10.7 / 27.6 | 1200 / 1200 / 1200 |
| HARD | 7.2 / 5.6 / 13.1 | 10.4 / 7.8 / 21.7 | 47.4 / 28.4 / 356.7 |
| LEGENDARY | 5.6 / 4.4 / 10.1 | 8.1 / 6.5 / 14.6 | 33.8 / 25.1 / 67.2 |

On EASY the program always reaches the limit, and on MEDIUM in 30 of the 32 rounds. On LEGENDARY it does not come close.

This table was measured with enemies that walked from cell to cell, which the player was trained against. Against enemies with [smoothed routes](Dotio-tests-paths) its median hardly moves, but its bad rounds get worse: the worst tenth falls to 24.1 seconds on HARD and 22.7 on LEGENDARY.

The maze also had no gifts, elites or [a hunter](Dotio-hunter), and the table has not been measured again with them. The player does not know any of the three: it takes a gift only when one lies in its way. With them it reaches ten minutes in about two of three rounds on MEDIUM (260 of 384), and on HARD it lasts 45.7 seconds (median of 128).

Most of what it reaches on LEGENDARY comes from better rules and not from better numbers. Watching its mana and the wounded enemies helped a little; avoiding the paths of arrows doubled the time. Training for longer after that gained nothing.

`lookahead` is not in the table, because it has not yet played these mazes. In fourteen others, 2001 to 2014, it lasted 332 seconds on LEGENDARY (median), against 42 for `rules` in the same fourteen. Its shortest round took 62 seconds, and one reached the limit of twenty minutes. That is promising, but fourteen rounds are few. The goal is one full round in the 32 mazes of the table, and that has still to be shown.

## Watching a round

Numbers do not tell you *why* it died. Watch the round:

1. Take a file named `rules-legendary-best-<seed>.txt` or `-worst-<seed>.txt`. It is in the folder you gave with `--out`. After a training run on GitHub it is in the `evaluation` folder of the files attached to that run.
2. Start Dotio, play a round and let it end.
3. Press REPLAYS and then OPEN A FILE, and choose it. [Dropping it on the window](Dotio-replay#sending-one-to-someone) works as well.

It opens in the same [studio](Dotio-replay#in-the-studio) as your own rounds. Press DEBUG to see [what every enemy was up to](Dotio-replay#what-an-enemy-was-up-to), slow it down, and look at the last few seconds.
