# Looking inside Reversi's opponent

The computer places a disc and you wonder why there. Reversi can show you: what every other move was worth to it, which moves it expects next, and how much work that took. It can judge your own moves the same way, or tell you the best one. This page explains how to read that view, where its numbers come from, and how the screen makes room for it.

![Reversi with your moves judged: a value on each square you may choose, numbered see-through discs for the expected moves, a frame around the hint on g1, and beside the board the counts and the bars](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/reversi-look-inside.png)

## Table of contents

- [Two buttons](#two-buttons)
- [Reading the board](#reading-the-board)
- [Reading the panel](#reading-the-panel)
- [Where the numbers come from](#where-the-numbers-come-from)
- [Room on the screen](#room-on-the-screen)
- [Invariants and contracts](#invariants-and-contracts)
- [Common changes](#common-changes)
- [Tests](#tests)

[Reversi](Reversi) · [Documentation index](Home)

## Two buttons

LOOK INSIDE shows the opponent's last move. The button always names what the next press does, and the V key does the same:

```mermaid
stateDiagram-v2
    direction LR
    state "Closed: the ladder" as Closed
    state "The opponent's last move" as Its
    state "Your moves" as Yours
    [*] --> Closed
    Closed --> Its: LOOK INSIDE
    Its --> Yours: YOUR MOVES
    Yours --> Closed: CLOSE VIEW
```

*Takeaway:* one button goes round; the view stays open from turn to turn until you close it.

Your moves are judged by the opponent you play, with its own search. RANDOM looks at nothing, so it has nothing to show, and the panel says so.

HINT, or the H key, asks SOLVER, the strongest opponent, for your best move, whoever you play against. A frame marks that square. It works only in your turn, and also with the view closed: then the panel shows SOLVER's numbers and the board only the frame. In the view of your moves, SOLVER's values replace the opponent's until you move. A game with hints counts on [the ladder](Reversi-ladder) like any other.

## Reading the board

In the picture above, the square g1 says -720 and h2 says -2080. Both are bad for you, but g1 is the better choice. **Plus is always good for you,** whichever color you play. So you pick the highest value and the opponent the lowest. That is the whole idea of [minimax](https://github.com/SMB-M87/Kinetra/wiki/Engine-simulation-game-search), the search behind these numbers.

A value that ends the game is written out: "win 12" or "lose 12", with the lead in discs. "Draw" appears only when the search has calculated the game to its end.

The see-through discs are the line the opponent expects. Their numbers give the order: its best move, the best answer to that, and so on. The value of the move is the value of the board at the end of that line.

These marks belong to one position, so they disappear with the next move. The panel keeps the numbers of the opponent's last move until it moves again.

## Reading the panel

| Count | What it tells |
| --- | --- |
| DEPTH | How many moves ahead it looked, yours and its own together |
| POSITIONS | How many boards it looked at |
| CUT OFF | How many branches it skipped because they could not change the choice |
| SEEN BEFORE | How often it met a board it had already searched |

*Takeaway:* the counts show what each opponent's idea adds. MINIMAX 2 cuts nothing off.

Below the counts, bars show what the value is made of: mobility, corners and the other [reasons why a position is good](Reversi-opponents#what-makes-a-position-good). Each bar starts in the middle and goes to the right when that reason is good for you. Together they add up to the value.

There are no bars when the expected line ends the game, because then the discs are counted and nothing is estimated. GREEDY has none either: its value is simply your lead in discs right after the move.

## Where the numbers come from

Nothing is made up for the view. The opponent already returned [an answer with all it saw](Reversi-opponents#what-an-answer-tells) when it moved, and `Table::newest_answer` keeps that answer together with its position. `seen_by` in [insight.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/insight.h) adds the parts of the estimate. It plays the expected line to its end and asks the opponent's own estimate about that board. If the parts do not add up to the value the search returned, it leaves them out: no bars are better than wrong ones.

Your moves and the hint need a search of their own. It runs [a part per frame](Reversi-opponents#thinking-without-holding-the-picture), one at a time and only in your turn, so it never competes with the opponent's search. Late in the game a hint can take as long as [SOLVER's own move](Reversi-opponents#thinking-without-holding-the-picture), about two seconds at most; the screen says meanwhile that it is looking. Looking changes no move: the same game with and without the view goes the same way.

`Insight` in [presentation/insight.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/presentation/insight.h) holds which view is open and what was found. Drawing it is in [insight_view.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/presentation/insight_view.h).

## Room on the screen

A board that moves while you are about to press it makes you place the wrong disc. So the board keeps its place and size when the view opens, and other things give way first:

- **The ladder** always does: the numbers take its place.
- **NEW GAME, PLAY WHITE and GIVE UP** disappear on small phones and beside a low board, such as on a phone held sideways. HINT and the button of the view stay, and so does TAKE BACK where three buttons fit in a row; the U key always works. CLOSE VIEW brings the others back.
- **The board** moves or shrinks only in nearly square windows, where nothing else is left to give. Presses then count for nothing during half a second, and neither does a finger that was already down.

A hint with the view closed moves nothing at all.

In a nearly square window of at most about 540 by 500 pixels there is no room for the bars, and sometimes none for the counts. The values on the board are still there.

## Invariants and contracts

- **An `Answer` counts from Black's view, the screen from yours.** `value_for` turns the sign. Use it, or `value_text`, for everything you show.
- **`Seen::parts` is empty or adds up exactly** to the value of the answer.
- **A view belongs to one moment of one game.** `Insight` drops your moves and the hint as soon as a move is played or taken back, a game starts or you give up.
- **`newest_answer` never belongs to a turn that is gone.** `Table` keeps every answer of the game with its turn, and a take-back drops those after it. The view then shows the answer before that. It is a null pointer when the opponent has not moved yet.
- **`Insight::ask_hint` is for presses.** It returns `false` when it is not your turn or a hint was already asked for this move.

## Common changes

**Show another number.** Take it from the `Answer`, add it to `insight_counts` or the panel in [insight_view.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/src/presentation/insight_view.cpp), and give it [an explain card](Shared-cards#writing-a-card).

**Add a reason to an estimate.** Give it a bar in `all_parts` in the same file. Without one, the bars you see no longer add up to the value.

**Search a position yourself.** `look_in_slices` in [table.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/presentation/table.h) gives any opponent any position, a part per frame.

## Tests

`kinetra_reversi` checks that the parts add up to the value. `kinetra_reversi_play` compares every number on the screen with a search of its own, plays the same game with and without the view, and checks in many window sizes that the panel fits and that no press lands on a board that just moved.

```sh
ctest --preset dev -R '^kinetra_reversi(_play)?:'
```
