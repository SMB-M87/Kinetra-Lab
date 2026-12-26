# Does group hunting work in Dotio?

When enemies [hunt as a group](Dotio-pursuit), they think ahead and try to cut you off. It costs computing time, so it has to earn something. This page tells how that was measured, first in a small game of which the best outcome is known, and then in Dotio itself.

## Table of contents

- [A game with a known answer](#a-game-with-a-known-answer)
- [In the real game](#in-the-real-game)
- [Two enemies: level 2](#two-enemies-level-2)
- [Three and four: levels 3 and 4](#three-and-four-levels-3-and-4)
- [Why it is off by default](#why-it-is-off-by-default)
- [What it costs](#what-it-costs)

[Dotio tests](Dotio-tests) · [Dotio](Dotio) · [Documentation index](Home)

## A game with a known answer

A chase in the real game depends on a thousand things. To see whether the *thinking* is good, there is a smaller game: the capture game.

It takes a piece of 16 by 16 cells out of the maze, with one player who flees and one or two enemies. They move in turns and equally fast. A piece like that has about 170 free cells, few enough to compute the best move in every possible position in advance. For two enemies that is some 16 million positions, which takes a few seconds.

So we know exactly how many rounds it takes to catch the player when both sides play perfectly. The player uses that table and flees perfectly. The enemies use whatever we want to test. What counts is the *gap*: how many rounds more than perfect they need. Zero would be flawless, and nobody can get below that.

With three enemies there are too many positions for such a table. There the fleeing player searches ahead as well, and we count the rounds until it is caught.

## In the real game

The small game leaves out arrows, fear and everything else, so there is a second measurement: thirty mazes of three minutes, once with every enemy on its own (level 0) and once with the group search.

The [player is a program](Dotio-tests-experiments#who-plays): once the walker, and once the mixed player. The mixed player makes the numbers restless, because in one maze it fights and in the next it flees. Differences below about twenty percent are then hard to prove.

The search has to do its work without spoiling anything. On HARD chases must succeed as often as before (1 percent less at most) and may not take more than 10 percent longer. On EASY and MEDIUM they must stay about *equal*, since those difficulties are meant to stay as they are. In both, enemies must not get stuck more often or touch walls more.

For comparison, this is how level 0 did: on EASY 71 percent of the chases ended with the enemy finding the player, after 4 seconds on average; on HARD 99 percent, after 2.

## Two enemies: level 2

| Question | Change | Range | Verdict |
| --- | --- | --- | --- |
| Capture game: the gap | −48.9% | −75.7 to −26.4 | Better |
| HARD: length of a chase | −2.9% | −7.8 to +2.1 | Not worse |
| EASY and MEDIUM: length of a chase | −7.6% | −11.4 to −3.7 | Undecided |

In the capture game the search halves the gap. With one enemy it went from 3.50 rounds to 2.24, with two from 3.67 to 1.42. The thinking is good.

In the real game you notice much less of it. On HARD nearly every chase already succeeded within a few seconds, so there was little left to win. Nothing got worse either: chases succeed as often as before and enemies do not get stuck more.

On EASY and MEDIUM chases did become shorter, perhaps by more than was allowed there. A later run, with smoothed routes and other mazes, stayed within the limits.

## Three and four: levels 3 and 4

These levels let more enemies search together, and use another way of searching, Monte Carlo tree search, once there are three.

They were compared with level 2. In the capture game the gap became another 11.2 percent smaller at level 3 and 8.9 at level 4. In the real game chases took 2 to 3.4 percent *longer* than at level 2, measured over 120 mazes. So more enemies in the search do not make a better hunt there by themselves.

Is the other way of searching worth having? With three enemies it caught the player 3.8 percent sooner than alpha-beta did with the same number of positions, over 500 mazes. That is not much, but it is certain enough to use it from three enemies on.

## Why it is off by default

The search [judges a position](Dotio-pursuit#thinking-ahead) by three things: how much room you have left (`territory`), how many ways out are in it (`exits`), and how far away the enemies are (`distance`). In the game only the distance counts. Would other weights hunt better? The harness [searched for them](Tools-bench-tuning) and tried 120 sets at level 2. None made chases ten percent shorter, and the best was not shown to beat the game's own weights. So those stayed.

Then level 2 itself was judged, for everyone. The limits were fixed beforehand and two hundred new starts were played:

| Question | Limit | Result |
| --- | --- | --- |
| Capture game: the gap | Certainly more than 25 percent smaller | −43.7%, range −66.5 to −24.0: not certain enough |
| HARD: length of a chase, for each player | At most 5 percent longer | Passes |

The first one misses by a hair, and a miss is a miss: a limit that moves after the result proves nothing. So level 0 stays the default, and `verdict-capture.json` goes on failing as the record of it.

## What it costs

Measured on 5 December 2026:

| Level | Speed left on HARD, compared with level 0 |
| --- | --- |
| 2 | 75% |
| 3 | 63 to 72% |
| 4 | 57 to 64% |

An earlier measurement of level 2, on a computer that was doing other work as well, gave 56 to 65 percent. The slowest single decision took up to 20 milliseconds there, longer than a frame lasts, against at most 15 at level 0.

These shares say as much about the rest of the game as about the search. When the rest gets faster, the same search takes a larger part of a shorter run. That has happened: after the crates became much cheaper to update, level 4 kept only about 47 percent, while its search had not become slower.

So the [test](Dotio-tests#suites) that guards the cost does not look at the share. It takes the time a level adds to level 0 and compares it with a fixed piece of computing that contains no code of the game. Both are timed on the same machine, so a faster game does not move the result.

| Level | Most time it may add, as a share of the fixed work |
| --- | --- |
| 2 | 35% |
| 3 | 70% |
| 4 | 95% |

A computer that is busy for a second would spoil a single timing. So the test plays the same four mazes twelve times over, and takes the best time of each maze from anywhere in the run. One slow stretch then no longer decides the result.

A level that adds less than 5 percent fails too, because then it does not play as a level that searches. This bound does not show that the search does anything: one that returns at once still adds about 11 percent, for the work around it. That the search finds its moves is what [the other suites](Dotio-tests#suites) check. The test is a coarse guard in the other direction as well: a search that does half as much work again can still pass, and a slower level 0 goes unnoticed.

For each level the test prints the share it measured, and the lowest and highest share that one of the twelve repeats alone would have given. They [stay in the log](Work-ci-jobs#linux) of each run of `main` that builds the code, so you can look up when a share changed. To compare two versions on your own computer, run them in turns: on a busy machine the fixed work slows down more than the game, and the search then looks cheaper than it is.

The test is in [strength_speed.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/tests/strength_speed.cpp), and only a build with optimization measures anything.

All tables, with the date and the machine, are in the [measurement history](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-dotio-measurements#levels-3-and-4-2026-12-05). The experiments are listed under [the experiments](Dotio-tests-experiments#the-experiments).
