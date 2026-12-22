# Where a Reversi game was lost: SOLVER looks back

You lost this board game by thirty discs, but which move did it? The count of discs does not tell, because it jumps until the end. So the strongest computer opponent, SOLVER, goes through your finished game and says for each move whether another was better, and by how much. This page tells how to read its judgement, how far you can trust it, and how it is made without holding up the screen.

![YOUR GAMES at move 50 of a game lost 30 to 34: a dot on the disc placed on g7, a frame around a7, the line "a7 was better by 26 discs", and a chart with a bar for each move and a line at the costliest one](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/reversi-games.png)

## Table of contents

- [Finding the move](#finding-the-move)
- [What a move cost](#what-a-move-cost)
- [Exact or about](#exact-or-about)
- [Looking back without a wait](#looking-back-without-a-wait)
- [Invariants and contracts](#invariants-and-contracts)
- [Common changes](#common-changes)
- [Tests](#tests)

[Reversi](Reversi) · [Documentation index](Home)

## Finding the move

Open [YOUR GAMES](Reversi-games) and pick a game. SOLVER starts by itself, whoever you played against, and the block under the board counts how many moves it has looked at. After a few seconds that line changes into, for example, "LOST AT MOVE 50, 26 discs". Press the block, or M, to go to that move. In a game you won or drew, it says "COSTLIEST" instead of "LOST AT".

That is the move of yours that gave away the most. When two cost the same, it is the first. A game in which no move cost you a disc has none.

The costliest move need not be the one after which you were behind. In the picture you play White and lose by 4 discs in the end. Yet at move 50 you could have won by 38 with a7, and after g7 still by 12. The smaller bars after it took the rest.

You can also step through the game and read the judgement of each move, the opponent's too:

- **Under the board** stands the better square and what it was worth, such as "a7 was better by 26 discs".
- **On the board** a frame marks that square. You see the board after the move, with a dot on the disc that was placed.
- **In the chart** each bar is what one move cost: yours go down from the middle, the opponent's go up. A bar reaches the edge at 16 discs. The line with a dot on top is your costliest move.

## What a move cost

Suppose you could reach a win by 6 with one move and played another, after which you lose by 4 if both sides play their best. Then your move cost 10 discs. The cost is the value of the best move less the value of the move played, from one search of the same board.

So it says nothing about how the game really went on. If the opponent then made a mistake as well, you may have won all the same, and its mistake has a bar of its own.

A move without a choice costs nothing: a pass, or the only square there was.

## Exact or about

In the last twelve empty squares SOLVER [calculates to the end](Reversi-opponents#work-is-counted-not-timed). The cost is then exact: it is what the move gives away when both sides play perfectly after it.

Before that it is an estimate, and the screen says "about", as in "b5 looked better by about 12 discs". SOLVER's estimate counts points for [mobility, corners and more](Reversi-opponents#what-makes-a-position-good), not discs. About 100 points go with one disc at the end of a game; measured over a hundred games it was 60 to 127, depending on how full the board is. Take such a number as large or small, not as a count.

It also looks less far than when it plays: 20,000 positions a move instead of 400,000. That keeps the wait short. In 13 of 16 games it named the same costliest move as with ten times as many positions.

## Looking back without a wait

A game has about sixty moves, and searching them all at once would stop the picture. So SOLVER does a part per frame, [as when it plays](Reversi-opponents#thinking-without-holding-the-picture). A whole game takes about 200 frames, some four seconds.

It goes from the last move to the first. The exact part, where games are often decided, is therefore there first. If you pick another game halfway, it goes on with that one and keeps what it found about the first. When you leave YOUR GAMES all of it is forgotten, and the next visit works it out again. Nothing of it is in [the saved file](Reversi-games#what-a-file-holds).

## Invariants and contracts

`Review` in [review.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/review.h) does the work. It belongs to the logic and knows no window.

- **The slices do not matter.** `advance` looks at no more positions than you allow, and the judgements are the same however you divide the work. `rest` drops the search under way, not what was found.
- **Steps count from 1,** as in `Replay`: `of_move(1)` is the first move. It is empty until that move is judged, and throws `std::out_of_range` outside the game.
- **`costliest` looks at your moves only,** and at those judged so far. Show it only when `done()` is true.
- **`Judgement::lost` is in whole discs and never below 0.** At 0, `best` is the move that was played.
- **Only `exact` may be shown without "about".** `forced` means there was one move, so nothing was searched.
- **`discs_between` compares two values of the same side.** When one is a sure end and the other an estimate, the estimate counts for at most a full board, and the better move costs at least 1 disc.

## Common changes

**Look deeper.** Raise `review_node_budget`. The wait grows with it, so measure a whole game in the web build.

**Change an estimate of SOLVER.** Then `points_per_disc` may no longer fit. Compare the estimates with how games ended, and set it again.

**Judge a game elsewhere.** Make a `Review` from a finished `Match` and call `advance` once per frame, as `GamesScreen::look_back` does in [games_screen.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/src/presentation/games_screen.cpp).

## Tests

`kinetra_reversi` divides the work in different ways and compares the results, and checks the last squares against a full search. `kinetra_reversi_play` finds the costliest move by mouse, tap and key in several window sizes. `kinetra_reversi_graphics` looks for the mark in the chart and the frame on the board.

```sh
ctest --preset dev -R '^kinetra_reversi(_play)?:'
ctest --preset graphics -R '^kinetra_reversi_graphics'
```
