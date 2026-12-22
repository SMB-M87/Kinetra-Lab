# Your games in Reversi: stepping back through them

You lost by thirty discs, and halfway you were still ahead. Where did it turn? Reversi keeps the games you finish, so you can walk through them again, move by move, with a chart of both sides' discs. This page tells how to look back at a game, which games are kept, and what a file with a game holds.

![The screen YOUR GAMES: on the left six finished games with a small final board each, in the middle the board after move 50 with a frame around a7, on the right the judgement, the chart, four buttons to step and the ladder](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/reversi-games.png)

## Table of contents

- [Looking back at a game](#looking-back-at-a-game)
- [Which games are kept](#which-games-are-kept)
- [What a file holds](#what-a-file-holds)
- [When a file cannot be used](#when-a-file-cannot-be-used)
- [Invariants and contracts](#invariants-and-contracts)
- [Common changes](#common-changes)
- [Tests](#tests)

[Reversi](Reversi) · [Documentation index](Home)

## Looking back at a game

Press YOUR GAMES at the top right of the board, or G. The end screen has the same button, and there it opens the game that just ended. The game you are in stands still meanwhile; TO THE GAME, G or Escape brings you back to it.

The list has the newest game on top. Each line tells how the game ended, against whom, in which color and on which day (in UTC), with the final board in small. A game in which you [took moves back](Reversi-turn#taking-a-move-back) says so: "WON 40 to 24, 2 undone". Click or tap a game, or walk through the list with the up and down keys.

A game opens at its last move. From there you go through it in three ways:

- **The buttons:** START, `<`, `>` and END.
- **The left and right keys,** one move at a time.
- **The chart:** press it and drag. The board follows, so you can slide back to the move where the lines cross.

The violet line is the number of your discs, the orange one your opponent's. Their names and counts at the chosen move stand above the chart, so you never need the colors alone. The thin line across the middle is 32 discs, half the board. Do not read too much into an early lead: [one move can turn a whole line back](Reversi#playing-a-game). A pass is a step too, in which the board stays the same.

Meanwhile SOLVER, the strongest opponent, judges every move of the game you picked. The line under the board tells whether another move was better, and the bars in the chart show what each one cost. M goes to the move that cost you most. [Where a game was lost](Reversi-look-back) explains how to read that.

The button beside TO THE GAME goes from all opponents to each one you have a kept game against. The list and the line with your totals follow it. A wide window also shows [the ladder](Reversi-ladder).

Opening or closing the screen by mouse or finger ignores presses for half a second. Otherwise a double tap would also press what appears under your finger. Keys work at once.

## Which games are kept

A game is kept when it counts on the ladder: you played it to the end or gave it up. A game you [walk away from](Reversi-ladder#which-games-count) is not.

The newest 200 stay, together at most 1 MB; after that the oldest goes first. The totals come from the ladder, which has a file of its own. They therefore also count games that are no longer in the list.

## What a file holds

Each game is a small [document](Shared-saved-data-documents) under `reversi/games/`, named after the time it ended and its seed, such as `20261222-141530-4.json`. Its data looks like this, for a game given up after four moves:

```json
{ "seed": 4, "opponent": "strategist", "color": "black",
  "moves": "d3c3c4c5", "given_up": true, "taken_back": 0, "date": "2026-12-22" }
```

Every move is the name of its square, and `--` is a pass. Moves you took back are not in the list; `taken_back` only counts how often you did. A file from before that field was there counts as 0. There is no board in the file. The program plays the moves again by [the rules](Reversi-rules), which gives every board in between. That keeps the file small, and it is a check as well: a file with an illegal move, or a game that is not over, is refused.

## When a file cannot be used

One bad file should never cost you the others. What happens depends on what is wrong:

| The file | What happens |
| --- | --- |
| Broken, or no legal and finished game | It is set aside as `.unreadable` |
| From a newer version | It stays as it is, and is not in the list |
| Not a `.json`, or larger than 16 KB | It is no game file: not read, not counted and never removed |

*Takeaway:* the list shows only games that can be replayed, and nothing you had is overwritten.

When the disk is full, a game still appears in the list until you leave for the menu. The end screen tells you so. If a later game in the same visit can be saved, the waiting ones go along.

## Invariants and contracts

- **Replaying knows no file and no window.** `Replay` in [replay.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/replay.h) belongs to the logic. `positions()` has the board after every step, with the start at 0, so one more than there are moves. `go_to` stops at the last step.
- **`replayed` gives a finished match or throws** `std::invalid_argument`. `moves_from` throws the same for text that is no list of moves; whether the moves are legal is for `replayed`. The count of moves taken back cannot be worked out from the moves, so `replayed` gets it as an argument.
- **Two functions know the fields of a file:** `game_data` writes them and `game_from` reads them, in [game_files.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/presentation/game_files.h).
- **Saving and loading never throw.** `keep_game` returns `false` when the game was not written. `load_games` leaves out what it cannot read. `History` adds the games that still wait to be saved, and `History::keep` returns whether none is left waiting.
- **The screen acts in the input pass only.** A frame is built twice, once to read input and once to draw, and both see the same key presses. `GamesScreen::frame` therefore changes something only when `live` is true. `pointed` is false while presses are ignored; keys still work then.

## Common changes

**Save one more thing about a game.** Add the field to `game_data` and `game_from`, and give `game_format` a [migration](Shared-saved-data-documents#documents) that fills it in for older games, as was done for `taken_back`. Without the migration, every game people already have would be set aside as broken.

**Keep more games.** The numbers are with those of the other labs, in `kinetra_lab::budgets` ([large entries](Shared-saved-data-documents#large-entries)). Opening the screen reads and replays every kept game in one frame, so measure that too.

**Mark moves on the chart.** `draw_disc_chart` in [games_screen.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/presentation/games_screen.h) draws it here and on the end screen. It gets everything it shows in a `DiscChart`; with a `review` in it, it draws the cost of each move.

## Tests

`kinetra_reversi` plays random games again from their text and compares the final boards. `kinetra_reversi_play` reads broken, newer and foreign files, fills the store past its limit, and uses the screen by mouse and touch in several window sizes. `kinetra_reversi_graphics` looks at the drawn board and both lines.

```sh
ctest --preset dev -R '^kinetra_reversi(_play)?:'
ctest --preset graphics -R '^kinetra_reversi_graphics'
```
