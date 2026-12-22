# The computer opponents of Reversi

Reversi is a board game in which you turn the discs you enclose. The computer can play it in six ways, from placing discs at random to calculating the end of the game exactly. Each opponent has one idea more than the one below it, so by climbing the ladder you see what every idea is worth. This page explains those ideas, what an opponent tells about its choice, and how to change one.

## Table of contents

- [Six opponents, one idea each](#six-opponents-one-idea-each)
- [How much stronger each one is](#how-much-stronger-each-one-is)
- [What makes a position good](#what-makes-a-position-good)
- [Work is counted, not timed](#work-is-counted-not-timed)
- [Thinking without holding the picture](#thinking-without-holding-the-picture)
- [What an answer tells](#what-an-answer-tells)
- [Invariants and contracts](#invariants-and-contracts)
- [Common changes](#common-changes)
- [Tests](#tests)

[Reversi](Reversi) · [Documentation index](Home)

## Six opponents, one idea each

| Opponent | Looks ahead | Its idea |
| --- | --- | --- |
| RANDOM | Not at all | Any allowed square |
| GREEDY | Its own move | Turn as many discs as possible now |
| MINIMAX 2 | 2 moves | Expect your best answer, and count discs after it |
| ALPHA-BETA 4 | 4 moves | Skip what cannot matter, and know good squares |
| STRATEGIST | 6 moves | Judge by what matters in this phase of the game |
| SOLVER | As far as its budget reaches | Judge as the Strategist does, look deeper, and calculate the end |

The last four use [Kinetra's game search](https://github.com/SMB-M87/Kinetra/wiki/Engine-simulation-game-search), which explains how looking ahead and skipping work. MINIMAX 2 has the skipping turned off: it tries everything.

The Solver differs from the Strategist only in how far it looks. What it wins against the Strategist, it wins by searching deeper.

Chance plays a part in the lowest two only: in every move of RANDOM, and in GREEDY's choice between moves that turn equally many discs. The other four always play the same move in the same position.

## How much stronger each one is

Each opponent played the one below it from random openings of eight moves, every opening once with each color. A draw counts as half a point.

| Opponent | Against | Games | Points | Mean lead in discs |
| --- | --- | ---: | ---: | ---: |
| GREEDY | RANDOM | 2000 | 62% | 6.5 |
| MINIMAX 2 | GREEDY | 2000 | 71% | 10.6 |
| ALPHA-BETA 4 | MINIMAX 2 | 200 | 100% | 42.6 |
| STRATEGIST | ALPHA-BETA 4 | 200 | 97% | 39.4 |
| SOLVER | STRATEGIST | 114 | 86% | 23.7 |

*Takeaway:* the steps are uneven. The largest is the one where an opponent stops judging by discs alone.

## What makes a position good

Whoever has the most discs halfway can still lose them all. A search that stops before the end therefore needs a better estimate than counting. The estimates are three functions in [evaluation.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/evaluation.h). Each returns an `Evaluation`: a number per reason, and their sum as `total()`. Every number compares both sides.

- **Mobility:** how many moves each side has. Someone with few moves is soon forced to make a bad one.
- **Corners:** nobody can take a corner back. For the Strategist, a disc next to a corner that is still empty counts against its owner, because it helps the other side get there.
- **Stability:** discs that can never turn again.
- **Parity:** who places the last disc if nobody passes.
- **Discs:** the plain difference.
- **Squares:** a fixed value for each square of the board, high in the corners and low beside them.

MINIMAX 2 uses `count_discs`, only the discs. ALPHA-BETA 4 uses `weigh_squares`, everything but parity, with the same weights all game. The Strategist and the Solver use `weigh_strategy`. It has no table of squares, and its weights change when fewer than 40 and fewer than 16 squares are empty. Discs and parity count only in that last phase, when there is little time left to turn them back.

## Work is counted, not timed

A slow computer must play the same game as a fast one. The search therefore has a limit on the positions it visits, never on time. The opponents with a fixed depth stay far below theirs. The Solver has no fixed depth and uses its budget: 400,000 positions a move, and 1,200,000 once twelve squares or fewer are empty.

Before that point it looks one move deeper each time, as long as its budget lasts. In the last twelve squares that would mean searching nearly the same endgame again at every depth. So there it looks four moves ahead (`solver_endgame_glance` in [search.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/search.h)) and from those boards goes straight to the end. It first tries the moves that leave the other side the fewest answers, because those take the least work to search.

The larger budget is enough for that in every position tried so far: of 36,000 random ones with twelve empty squares, the hardest took 877,000. Its move is then perfect. Should the budget run out after all, the Solver plays the best move of its short look ahead and does not claim a proof.

## Thinking without holding the picture

In one go, 400,000 positions take about 0.15 seconds in a release build on the computer that measured it, and the larger budget of the endgame three times as long. For all that time the picture would stand still, and longer in a browser on a phone.

So the search does a part of its work in each frame: 8,000 positions (`nodes_per_frame` in [table.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/presentation/table.h)), after which the picture is drawn. The part too is counted and not timed, and [a search in parts](https://github.com/SMB-M87/Kinetra/wiki/Engine-simulation-game-search-slices) finds the same move as one in one go. It starts as soon as the turn does, while your discs still turn.

The Solver's usual budget takes 50 frames, less than a second, so you seldom notice it. Near the end it can take longer: its larger budget is 150 frames, 2.5 seconds at 60 frames per second. The hardest endgame known takes 1.8 seconds, and most need far less. RANDOM and GREEDY do not search and answer at once.

## What an answer tells

`answer` in [opponents.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/opponents.h) returns an `Answer`. Besides the `move` it holds what the opponent saw: the value of every allowed move, the line of play it expects (`principal_variation`), how deep it looked, and how much work it did and skipped. RANDOM looks at nothing, so it fills in only the move. In the game you see all of this with [LOOK INSIDE](Reversi-look-inside).

`answer` searches in one go. The game itself uses `think_in_slices`, which spreads the same search over frames, and `look_in_slices` does so for any position. To run a search yourself, take the three parts that both use from [search.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/search.h): `search_plan` gives an opponent's estimate and settings, `EvaluatedGame` is the game as that plan wants it searched, and `answer_from` turns the result into an `Answer`.

## Invariants and contracts

- **Every value is from Black's view,** whoever moves: high is good for Black. A White opponent therefore picks the lowest.
- **`proven` means calculated to the end.** Only then is `value` divided by `final_disc_value` the exact difference in discs. Otherwise it is an estimate, and estimates of different opponents have different scales.
- **The move, its value and the line belong together:** a line starts with the move. RANDOM gives no value and no line.
- **The line of a proven answer may stop before the end of the game.** The search forgets some boards it has seen, so in a few endgames the last moves are missing. The move and its value are still exact.
- **`search_plan` is empty for RANDOM and GREEDY,** which do not search. The Solver's plan depends on the position, so ask for it every turn, and give `EvaluatedGame` and the search the same one.
- **`answer` and `answer_from` throw `std::invalid_argument` when the game is over.** `answer` returns a pass when that is the only move.
- **An estimate treats both colors alike:** swap the colors and every part changes sign.

## Common changes

**Add an opponent.** Add a value to `Opponent`, its card to `opponent_cards`, with a `key` that [never changes afterwards](Reversi-ladder#common-changes), and its case to `search_plan`, or to `answer` if it does not search. Then make the picture for its card in the launcher ([cards and their pictures](Launcher-code#cards-and-their-pictures)); `kinetra_menu` fails without it.

**Change a weight or an estimate.** The weights are in [evaluation.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/src/evaluation.cpp). Keep every estimate [well below a real win](Reversi-rules#invariants-and-contracts), and play the ladder again: each opponent must still beat the one below. Another choice of moves also means other games in the pictures on these pages, so [record them again](Tools-capture-change#tests).

**Make an opponent think harder.** A costlier estimate makes each position take longer. Measure the longest frame of the web build again, and lower `nodes_per_frame` if it passes 50 milliseconds on a slow device.

**Measure strength.** `tournament` in [tournament.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/tests/include/reversi/testing/tournament.h) plays two opponents against each other from seeded openings. Use a release build: the `dev` build is many times slower.

## Tests

`kinetra_reversi` checks each opponent on whole games, compares the shallow searches with trying everything, and the Solver's endgame too. It also plays the tournaments of the lower opponents. Those of the Strategist and the Solver are in `kinetra_reversi_ladder`, with a wide position of twelve empty squares that the Solver has to prove. That suite takes minutes and is labelled `soak`, so CI runs it only on `main`. `kinetra_reversi_play` checks that thinking in parts gives the same answer as thinking in one go, and `kinetra_reversi_thinking` does so for whole games of the Solver. That suite also holds the hardest endgames known, which must be proven within two seconds of frames.

```sh
ctest --preset dev -R '^kinetra_reversi:'
ctest --preset dev -R '^kinetra_reversi_ladder:'
ctest --preset dev -R '^kinetra_reversi_thinking:'
```
