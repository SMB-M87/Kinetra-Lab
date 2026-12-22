# Reversi: a board game against the computer

Reversi is a board game for two. You place a disc, and every enemy disc caught in a line between it and another of yours changes color. Here you play it against the computer, in a window, on a phone or in the browser. This page tells how a game goes, how the lab keeps one, and which opponents you can choose.

![A game of Reversi: the board, and beside it the score and whose turn it is](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/sketches/1303/built-desktop.png)

## Table of contents

- [Playing a game](#playing-a-game)
- [Whose turn it is](#whose-turn-it-is)
- [A game is its seed and its moves](#a-game-is-its-seed-and-its-moves)
- [The opponent](#the-opponent)
- [The screen](#the-screen)
- [Invariants and contracts](#invariants-and-contracts)
- [Common changes](#common-changes)
- [Tests](#tests)

[Labs](Labs) · [Documentation index](Home)

Subpages: [The rules](Reversi-rules) · [The computer opponents](Reversi-opponents)

## Playing a game

Choose REVERSI in [the launcher](Launcher) and pick an opponent, or start the lab on its own:

```sh
./build/kinetra_reversi
./build/kinetra_reversi --seed 1
```

You are Black and begin. A ring marks every square where you may place a disc; click or tap one. The discs you enclosed turn over, a dot marks the disc placed last, and it is the opponent's turn. Whoever has the most discs when neither side can move wins. The count halfway says little, because one move can turn a whole line back. A corner is different: no line can enclose a disc there, so it stays yours.

NEW GAME or R clears the board. Ctrl opens the settings, where OPPONENTS leads back to the choice of opponent. Leave the lab and the game is gone.

## Whose turn it is

```mermaid
stateDiagram-v2
    direction LR
    [*] --> Choosing
    Choosing --> Thinking: you place a disc
    Thinking --> Choosing: it places a disc
    Choosing --> Passing: the next side has no move
    Thinking --> Passing: the next side has no move
    Passing --> Choosing: your turn
    Passing --> Thinking: its turn
    Choosing --> Over: nobody has a move
    Thinking --> Over: nobody has a move
```

*Takeaway:* the board takes your press in one stage only, and a pass is a stage you can see.

The opponent waits half a second before it moves, so that you can follow what happens. A side that cannot move has to pass. The screen says so for 1.8 seconds and then passes by itself, because a turn skipped without a word looks like a fault.

The game stands still while the settings are open, and also in [explain mode](Shared-cards): you can read about a square without placing a disc on it.

These stages are `Table` in [table.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/presentation/table.h). It counts time and holds the game, and draws nothing.

## A game is its seed and its moves

How do you store a game so that you can play it again? The lab keeps four things: a seed, the opponent, your color and the list of moves. That is a `Match` in [match.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/match.h), and the board follows from it.

An opponent that plays by chance needs a random draw each turn. Its number for a turn is computed from the game's seed and how many moves were played. No random generator runs along that would have to be saved too. The same seed and the same presses therefore give the same game, passes included.

NEW GAME adds one to the seed, and you can repeat any game with `--seed`. Only RANDOM and GREEDY use chance, so only they may choose differently in the new game. The others answer the same moves in the same way. The program prints the seed it starts with.

## The opponent

There are six, each with one idea more than the one before: RANDOM, GREEDY, MINIMAX 2, ALPHA-BETA 4, STRATEGIST and SOLVER. The first places a disc on any square it may. The last looks as far ahead as its budget allows, and plays the end of the game almost always perfectly. [The computer opponents](Reversi-opponents) explains how each one chooses and how much stronger it is than the one below.

Every opponent stands behind one function in [opponents.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/opponents.h): `answer` gets the opponent, the position and the number for this turn, and returns an `Answer` with the move and what the opponent saw. `opponent_cards` holds the name and the line of text of each, in the order of the `Opponent` values. The launcher makes its cards from that list.

## The screen

A wide window has the board with a panel beside it. A tall one, such as a phone held upright, has the score above the board and the button below it. `layout_for` in [layout.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/presentation/layout.h) decides which, by asking where the board can be larger. It also keeps an area free, `Layout::insight`, for showing what an opponent considers.

The lab has no statistics and no debug mode, so [its settings](Launcher-overlays#settings-policy) leave those rows out.

## Invariants and contracts

- **An illegal move throws and changes nothing.** `Match::play` passes on the `std::invalid_argument` of [the rules](Reversi-rules#invariants-and-contracts). `Table::place` is for presses: it returns `false` when it is not your turn or the square is not allowed.
- **Ask the opponent in its own turn only.** Otherwise `Match::opponent_answer` throws `std::logic_error`. `answer` returns a pass when there is no other move, and throws when the game is over.
- **One frame makes at most one move,** however long the frame took. So you see every move, also after a hitch.
- **A match knows no window and no clock.** `Match` and the opponents are in `kinetra_reversi_logic`; only `Table` and what draws are in `kinetra_reversi_presentation`.

## Common changes

**Add or change an opponent.** That is on the page of [the opponents](Reversi-opponents#common-changes).

**Put something new on the screen.** Give it an explain card in [cards.md](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/docs/cards.md) and [make the header again](Shared-cards#writing-a-card).

**Change the rules.** That is on the page of [the rules](Reversi-rules#common-changes).

## Tests

`kinetra_reversi_play` plays whole games through the real session without a window: by mouse in a desktop's size and by touch in a phone's, with seeds that hold passes for both sides. It also checks the stages and the layout in many window sizes. `kinetra_reversi_graphics` draws the real screen. The tests of the match itself run with those of the rules.

```sh
ctest --preset dev -R '^kinetra_reversi'
ctest --preset graphics -R '^kinetra_reversi_graphics'
```

The first line includes two slow suites: the count of [the rules' tests](Reversi-rules#tests) and the tournaments of [the strongest opponents](Reversi-opponents#tests).
