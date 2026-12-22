# Reversi: a board game against the computer

Reversi is a board game for two. You place a disc, and every enemy disc caught in a line between it and another of yours changes color. Here you play it against the computer, in a window, on a phone or in the browser. This page tells how a game goes, how the screen helps you follow a turn, what makes up a game, and which opponents you can choose.

![A game of Reversi: the board, and beside it the score, whose turn it is, the six opponents with your results, and three buttons](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/sketches/1304/built-desktop.png)

## Table of contents

- [Playing a game](#playing-a-game)
- [Whose turn it is](#whose-turn-it-is)
- [Following a turn](#following-a-turn)
- [A game is its seed and its moves](#a-game-is-its-seed-and-its-moves)
- [The opponent](#the-opponent)
- [The screen](#the-screen)
- [Invariants and contracts](#invariants-and-contracts)
- [Common changes](#common-changes)
- [Tests](#tests)

[Labs](Labs) · [Documentation index](Home)

Subpages: [The rules](Reversi-rules) · [The computer opponents](Reversi-opponents) · [The ladder](Reversi-ladder) · [Your games](Reversi-games) · [Looking inside the opponent](Reversi-look-inside)

## Playing a game

Choose REVERSI in [the launcher](Launcher) and pick an opponent, or start the lab on its own:

```sh
./build/kinetra_reversi
./build/kinetra_reversi --seed 1
```

At first you are Black and begin; PLAY WHITE gives you [the other color](Reversi-ladder#choosing-your-color). A ring marks every square where you may place a disc; click or tap one. The discs you enclosed turn over, a dot marks the disc placed last, and it is the opponent's turn. Whoever has the most discs when neither side can move wins, and the end screen gives the final count. The count halfway says little, because one move can turn a whole line back. A corner is different: no line can enclose a disc there, so it stays yours.

Do you wonder why the opponent played there, or what you should play? LOOK INSIDE and HINT [show you](Reversi-look-inside).

REMATCH on that screen starts the next game, with the same opponent and color. NEW GAME or R starts one at any moment, and GIVE UP ends a game you do not want to finish. Ctrl opens the settings, where OPPONENTS leads back to the choice of opponent.

Leave the lab halfway and that game is gone. Finished games stay: YOUR GAMES or G lets you [step through them again](Reversi-games). [The ladder](Reversi-ladder) beside the board shows your results for each opponent.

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
```

*Takeaway:* the board takes your press in one stage only, and a pass is a stage you can see.

The opponent waits until your discs have turned and then half a second more, so it never moves while you are still looking at your own move. You never have to wait: press an allowed square while the opponent's move still turns discs, and they jump to their end.

A side that cannot move has to pass. The screen says so for 1.8 seconds and then passes by itself, because a turn skipped without a word looks like a fault.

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

## A game is its seed and its moves

How do you store a game so that you can [play it again](Reversi-games#what-a-file-holds)? The lab keeps four things: a seed, the opponent, your color and the list of moves. Whether you gave up comes on top of that. That is a `Match` in [match.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/match.h), and the board follows from it.

An opponent that plays by chance needs a random draw each turn. Its number for a turn is computed from the game's seed and how many moves were played. No random generator runs along that would have to be saved too. The same seed and the same presses therefore give the same game, passes included.

Every new game adds one to the seed, and you can repeat any game with `--seed`. Only RANDOM and GREEDY use chance, so only they may choose differently in the new game. The others answer the same moves in the same way. The program prints the seed it starts with.

## The opponent

There are six, each with one idea more than the one before: RANDOM, GREEDY, MINIMAX 2, ALPHA-BETA 4, STRATEGIST and SOLVER. The first places a disc on any square it may. The last looks as far ahead as its budget allows, and plays the end of the game almost always perfectly. [The computer opponents](Reversi-opponents) explains how each one chooses and how much stronger it is than the one below.

Every opponent stands behind one function in [opponents.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/opponents.h): `answer` gets the opponent, the position and the number for this turn, and returns an `Answer` with the move and what the opponent saw. `opponent_cards` holds the name, the line of text and the `key` of each, in the order of the `Opponent` values. The launcher makes its cards from that list; the key is the name on the command line and in saved files.

## The screen

The board stands as near to the middle of the window as the rest allows. A wide window has a panel beside it. A tall one, such as a phone held upright, has the score above the board, and the buttons and the ladder below it. `layout_for` in [layout.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/presentation/layout.h) decides which, by asking where the board can be larger. The ladder and the numbers of LOOK INSIDE share one place, `Layout::insight`: you see one of them at a time. What gives way when the view needs more room is on [its own page](Reversi-look-inside#room-on-the-screen).

The lab has no statistics and no debug mode, so [its settings](Launcher-overlays#settings-policy) leave those rows out.

## Invariants and contracts

- **An illegal move throws and changes nothing.** `Match::play` passes on the `std::invalid_argument` of [the rules](Reversi-rules#invariants-and-contracts). `Table::place` is for presses: it returns `false` when it is not your turn or the square is not allowed.
- **Ask the opponent in its own turn only.** Otherwise `Match::opponent_answer` throws `std::logic_error`. `answer` returns a pass when there is no other move, and throws when the game is over.
- **One frame makes at most one move,** however long the frame took. So you see every move, also after a hitch.
- **An opponent may say "not yet".** `Table` makes one `Thought` per turn and asks it once per frame until it gives an answer. It may be spread over any number of frames, as long as the answer does not depend on how many.
- **Effects follow every change.** Call `Effects::follow` after each step that can move or start a game. Each `Moment` appears once, until the next `advance`; a new game starts without those of the game before.
- **A match knows no window and no clock.** `Match` and the opponents are in `kinetra_reversi_logic`; only `Table` and what draws are in `kinetra_reversi_presentation`.

## Common changes

**Add or change an opponent.** That is on the page of [the opponents](Reversi-opponents#common-changes).

**Put something new on the screen.** Give it an explain card in [cards.md](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/docs/cards.md) and [make the header again](Shared-cards#writing-a-card).

**Change a duration.** Do it in [pace.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/presentation/pace.h), or in [table.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/presentation/table.h) for the opponent's wait and the pass. The build fails if a pass leaves less than a second to read it on a still board.

**Change what is counted or saved.** Results and your color are on the page of [the ladder](Reversi-ladder#common-changes), whole games on [their own](Reversi-games#common-changes).

**Change the rules.** That is on the page of [the rules](Reversi-rules#common-changes).

## Tests

`kinetra_reversi_play` plays whole games through the real session without a window: by mouse in a desktop's size and by touch in a phone's, with seeds that hold passes for both sides. It also checks the stages, the layout in many window sizes, that every effect comes once, and that a game goes the same with and without them. `kinetra_reversi_graphics` draws the real screen. The tests of the match itself run with those of the rules.

```sh
ctest --preset dev -R '^kinetra_reversi'
ctest --preset graphics -R '^kinetra_reversi_graphics'
```

The first line includes three slow suites: the count of [the rules' tests](Reversi-rules#tests), and the tournaments and the spread-out search of [the opponents](Reversi-opponents#tests).
