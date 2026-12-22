# The rules of Reversi

Reversi is a board game for two: you place a disc, and every enemy disc caught in a line between it and another of yours changes color. When neither side can place a disc, whoever has the most wins. A computer that wants to play well has to try millions of positions. This page explains how the rules are stored so that it can, and what you may rely on.

## Table of contents

- [One move, step by step](#one-move-step-by-step)
- [The board as two numbers](#the-board-as-two-numbers)
- [Passing and the end](#passing-and-the-end)
- [A game the engine can search](#a-game-the-engine-can-search)
- [Invariants and contracts](#invariants-and-contracts)
- [Common changes](#common-changes)
- [Tests](#tests)

[Reversi](Reversi) · [Documentation index](Home)

## One move, step by step

Black begins, with two discs of each color crosswise in the middle. Suppose black places a disc on d3. White's disc on d4 now lies between it and black's disc on d5, so it turns black. Black has four discs and white one. All eight directions count, and one move can turn discs in several of them at once.

A move that turns nothing is not allowed. That one rule decides everything else: where you may place a disc, when you have to pass, and when the game is over.

## The board as two numbers

A computer that looks ahead copies and scans the board millions of times, so the board has to be small. There are 64 squares, and a 64-bit number has 64 bits. One number therefore holds all black discs, and a second all white ones. Such a number is called a *bitboard*. Together with whose turn it is, they form a `Position`.

Square a1 is bit 0, h1 is bit 7 and a8 is bit 56. The next column is one bit further and the next row eight. So "one step to the right" is a shift of the whole number by one bit, for all discs at the same time. A disc in the last column must not reappear in the first column of the next row, and so each direction leaves out the column that would fall off the board.

The rules are functions in [board.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/board.h) that take a position and never change it:

- `placements` gives every square where a side may place a disc, as a bitboard.
- `flips` gives the discs that one placement would turn.
- `legal` tells whether a move is allowed, and `play` returns the position after it.
- `finished`, `outcome` and `disc_difference` tell whether the game is over, who won, and how far black is ahead.
- `stable_discs` gives discs of a side that can never turn again, such as one in a corner.

## Passing and the end

Sometimes you cannot place a disc while your opponent still can. You then have to pass.

```mermaid
flowchart TD
    Turn{"Can the side to move<br/>place a disc?"} -->|yes| Place["It must place one"]
    Turn -->|no| Other{"Can the other side?"}
    Other -->|yes| Pass["It must pass"]
    Other -->|no| End["The game is over"]
    Place -->|"the turn changes"| Turn
    Pass -->|"the turn changes"| Turn
```

*Takeaway:* there is never a choice between placing and passing, and the discs alone tell when the game is over.

A pass is a move of its own, `pass_move`: a `Move` without a square. The engine's search needs that, because it expects at least one move in every position that is not finished.

The end is worked out from the discs, and not by counting two passes in a row. The same discs with the same side to move are therefore always the same position, however the game got there. The search remembers positions, and it relies on this.

## A game the engine can search

`Game` in [game.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/game.h) describes Reversi in the form that [Kinetra's game search](https://github.com/SMB-M87/Kinetra/wiki/Engine-simulation-game-search) asks for. Black wants a high value, white a low one.

- **A finished game** is worth the disc difference times `final_disc_value`, a million. Black winning by 10 discs is worth 10,000,000. Every real win thus beats every estimate, and dividing by a million gives the exact result back.
- **An unfinished game** is estimated by the plain disc difference. That is a weak guess, because discs turn back easily. The stronger opponents therefore bring [an estimate of their own](Reversi-opponents#what-makes-a-position-good).
- **The hash** of a position is computed from the discs and the turn each time it is asked for. The position stores no copy that could go out of date.

## Invariants and contracts

- **An illegal move throws.** `play` throws `std::invalid_argument` for a square that turns nothing, and for a pass while a disc can be placed or the game is over. A faulty opponent is noticed at once. Ask `legal` first when a move comes from outside.
- **`outcome` is empty until the game is over.** For the lead during a game, use `disc_difference`: above zero, black is ahead.
- **`stable_discs` may miss some, but never names a disc that can still turn.** Use it as a safe lower bound, not as a count.
- **Moves come in square order,** a1 first. Of equally good moves the search takes the first, so another order can change which move it picks.
- **An estimate stays well below `final_disc_value`,** on both sides of zero. Otherwise it could outrank a win.
- **The rules know no window and no file.** They are part of the library `kinetra_reversi_logic`, which links what [every lab's logic](Shared-architecture-targets#the-layers-of-one-lab) links.

## Common changes

**Give the search a better estimate.** Write a function that returns an `Evaluation` and give it to `EvaluatedGame` ([the opponents](Reversi-opponents#common-changes)). Keep the rules in `board.h` as the only ones.

**Change the rules or make them faster.** Run the tests below, the slow one included. A fault in one rare corner changes the counts.

**Write a test.** [positions.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/tests/include/reversi/testing/positions.h) lets you name a square, `sq("d3")`, and draw a board as rows of text with `diagram`. Link `kinetra_reversi_testing` for it.

## Tests

How do you know that rules are right in positions nobody thought of? Count them. *Perft* plays every possible line of moves up to a depth and counts where they end: 4 after one move, 12 after two, 3,005,288 after nine. These counts are known, and a single wrong flip changes them.

Other tests compare the bitboards with a plain walk from square to square in 200 random games, and compare the search with trying everything near the end of a game.

```sh
ctest --preset dev -R '^kinetra_reversi(_perft)?:'
```

This includes the count at depth nine, `kinetra_reversi_perft`. It is labelled `slow`, so CI runs it only on `main`.
