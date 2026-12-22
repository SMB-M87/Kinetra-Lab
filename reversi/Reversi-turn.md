# How a turn goes in Reversi, and how to take it back

In this board game one disc can turn many others, and the computer answers at once. Without some care you would lose track of who did what. This page tells which stages a turn has, what you see and hear in each, and how you take a move back to try another.

![A few turns of Reversi: discs turn one after the other, a disc beside the corner loses that corner, TAKE BACK is pressed, and another square is chosen](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/reversi-clip.gif)

## Table of contents

- [Whose turn it is](#whose-turn-it-is)
- [Following a turn](#following-a-turn)
- [Taking a move back](#taking-a-move-back)
- [Invariants and contracts](#invariants-and-contracts)
- [Common changes](#common-changes)
- [Tests](#tests)

[Reversi](Reversi) · [Documentation index](Home)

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
    Choosing --> Over: nobody has a move, or you give up
    Thinking --> Over: nobody has a move, or you give up
    Passing --> Over: you give up
    Thinking --> Choosing: you take a move back
    Passing --> Choosing: you take a move back
```

*Takeaway:* the board takes your press in one stage only, and a pass is a stage you can see.

The opponent waits until your discs have turned and then half a second more, so it never moves while you are still looking at your own move. You never have to wait: press an allowed square while the opponent's move still turns discs, and they jump to their end.

A side that cannot move has to pass. The screen says so for one second after the last discs have turned, and then passes by itself, because a turn skipped without a word looks like a fault.

A finger counts when it lifts, and by then the board may have changed. So a tap counts only in the turn in which the finger went down, and on a button only in that game. A press in the opponent's turn is not kept for later.

The game and its effects stand still while the settings or [your games](Reversi-games) are open, and also in [explain mode](Shared-cards): you can read about a square without placing a disc on it.

These stages are `Table` in [table.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/presentation/table.h). It counts time and holds the game, and draws nothing.

## Following a turn

One move can turn discs in several directions at once. If they all changed in the same instant, you would have to guess which line did what. So they turn over from the placed disc outward, one step further at a time.

| Moment | You see | You hear | In calm mode |
| --- | --- | --- | --- |
| A disc is placed | It glows and throws sparks | A knock | A steady glow, no sparks |
| Its lines turn | Each disc flips, the nearest first | A tone per step, each one higher | The discs change at once, with a ring around them for as long as the flips would take |
| A side passes | The line that says so | Two falling notes | The same |
| The game ends | Sparks from your discs if you won, and the end screen after 1.2 seconds | A tune for won, lost or drawn; giving up sounds as lost | No sparks |

*Takeaway:* calm mode shows the same facts for the same time, so the game cannot differ.

The end screen takes no press in its first half second. A hurried last move therefore does not start a new game.

The effects only watch. `Effects` in [effects.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/presentation/effects.h) looks at the last move of the `Table` and works out how each disc looks. It never changes the table, so a game with effects has the same moves as one without. What begins in a frame, such as a flip, is a `Moment`; sounds and sparks are made from those. The durations of a turn are in [pace.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/presentation/pace.h).

## Taking a move back

You give away a corner and see it one move too late. Press TAKE BACK or U, and the board is as it was before your last own disc. Everything played after that disc goes too: the opponent's answer, and any passes. Press again to go back another move, as far as your first disc.

It works in your turn, while the opponent thinks and during a pass. Once the game is over nothing can be taken back, because by then it is counted and saved. The button and the key also do nothing while the settings, your games or explain mode are open.

The same move gets the same answer, also from the opponents that play by chance, because [their draw depends on the turn](Reversi#a-game-is-its-seed-and-its-moves). So what changes after a take-back comes from your other move, never from luck.

After a press by mouse or finger, presses count for nothing during half a second. Otherwise a double tap would take back two moves. The U key has no such pause.

The game remembers how many times you did this. It [counts on the ladder](Reversi-ladder#which-games-count) like any other, and the end screen and [your games](Reversi-games) show the number.

## Invariants and contracts

- **One frame makes at most one move,** however long the frame took. So you see every move, also after a hitch.
- **Taking back plays the rest again.** `Match::take_back` in [match.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/match.h) shortens the list of moves and plays it from the start. It throws `std::logic_error` when `can_take_back` is false; `Table::take_back` is for presses and returns `false`.
- **Fewer moves with the same seed is not always a new game.** Whoever watches a match must compare `take_backs()` too, as `Effects` and `Insight` do. After a take-back and a new move, the number of moves can be the same as before.
- **Effects follow every change.** Call `Effects::follow` after each step that can move, take back or start a game. Each `Moment` appears once, until the next `advance`. After a take-back the discs lie still, and a new game starts without the moments of the one before.

## Common changes

**Change a duration.** Do it in [pace.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/presentation/pace.h), or in [table.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/presentation/table.h) for the opponent's wait. A pass lasts as long as the turn before it plus `pass_told_seconds`, so it follows by itself when discs turn slower.

**Add something that remembers a move.** Let it forget that move when it is taken back. `Table` does so with the opponent's answers, which it keeps with the turn they belong to.

## Tests

`kinetra_reversi` takes moves back at every turn of random games, over passes of both sides, and checks that the same move gets the same answer. `kinetra_reversi_play` presses TAKE BACK by mouse, tap and key in whole sessions, and checks the stages, the length of a pass and that every effect comes once.

```sh
ctest --preset dev -R '^kinetra_reversi(_play)?:'
```
