# The ladder of Reversi: your results and your color

Reversi has six opponents, each stronger than the one before. Beat one and you want to know that tomorrow too, and see which one comes next. This page tells what the ladder beside the board shows, how you choose your color, which games count, and what happens when a result cannot be saved.

![Reversi on a phone: under the board six buttons, and below them the six opponents with the games won, drawn and lost, three of them with a filled mark](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/reversi-phone.png)

## Table of contents

- [Reading the ladder](#reading-the-ladder)
- [Choosing your color](#choosing-your-color)
- [Which games count](#which-games-count)
- [What is saved](#what-is-saved)
- [When saving fails](#when-saving-fails)
- [Invariants and contracts](#invariants-and-contracts)
- [Common changes](#common-changes)
- [Tests](#tests)

[Reversi](Reversi) · [Documentation index](Home)

## Reading the ladder

The strongest opponent is on top. Behind each name are the games you won, drew and lost against it, in both colors together. A filled mark is an opponent you have beaten at least once, and the top line counts those. The line of the opponent you play now is highlighted.

In a small window the whole ladder would take too much from the board. On a small phone it folds into two columns, which still show all six opponents. Where even that would make the board clearly smaller, only the line of your opponent stays. While you [look inside the opponent](Reversi-look-inside) or ask for a hint, those numbers take the ladder's place.

You also meet the numbers in three other places: on the opponent's card in [the launcher](Launcher), once you have finished a game against it, on the end screen, and beside [your games](Reversi-games).

## Choosing your color

Black places the first disc. The button PLAY WHITE, or PLAY BLACK when you are White, starts a new game in the other color. Your next games keep that color, also after a restart.

The choice is a button in the game and not a page in the launcher, because such a page would stand between you and every game.

From the command line you choose both at once. `--color` is remembered like a press on the button:

```sh
./build/kinetra_reversi --opponent strategist --color white
```

The opponents are called `random`, `greedy`, `minimax-2`, `alpha-beta-4`, `strategist` and `solver` there. Without the options you play RANDOM, in the color you had last. The launcher takes [the same two](Launcher-options#which-lab-and-which-world).

## Which games count

| How a game ends | On the ladder |
| --- | --- |
| Neither side can move | Won, drawn or lost, by the number of discs |
| GIVE UP | Lost, whatever the board says |
| You leave it: NEW GAME, R, the color button, the menu, or closing the program | Nothing |

*Takeaway:* only a game that ends counts.

The last row means that you can walk away from a losing game without a loss. The program cannot tell a closed tab from a lost game, so leaving is treated the same everywhere.

A game counts in full when you asked for hints or [took moves back](Reversi-turn#taking-a-move-back). The ladder keeps no separate count for those; the number of moves taken back stays with the game, in [your games](Reversi-games).

GIVE UP works from your first disc on. Before that there is no game to lose.

## What is saved

Two small [documents](Shared-saved-data-documents) in the [data folder](Shared-saved-data#where-it-is), or in the browser's storage:

- `reversi/ladder.json` holds the three counts for each opponent you have a result against, under the names of the command line.
- `reversi/settings.json` holds the color.

A result is written as soon as the game ends. It is added to what the file says at that moment, so two windows over one folder do not erase each other's results.

The ladder holds only how games ended. The games themselves have [files of their own](Reversi-games#what-a-file-holds), and the oldest of those are removed in time; the counts stay.

## When saving fails

A full disk or a locked folder should cost you the saving, not the game. So a result that cannot be written still counts on the ladder until you leave for the menu, and the end screen tells you so. When a later result in the same visit can be written, the earlier ones go along.

A broken file is set aside as `.unreadable`, and counting starts again from zero. A file from a newer version is never written over: the ladder starts empty and its results last until you leave for the menu.

## Invariants and contracts

- **The rules know no file.** `Tally` and `Ladder` in [ladder.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/ladder.h) only count. Reading and writing is in [ladder_file.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/presentation/ladder_file.h).
- **A count is from 0 to `Ladder::most_games`.** `Ladder::set` throws `std::invalid_argument` outside it; `record` stops at the highest.
- **Saving never throws.** `keep_results` returns the ladder as it was written, or nothing when it was not. `load_ladder` always returns a ladder, with the way the reading ended. `save_color` returns `false` when it wrote nothing, also because that color was already saved.
- **A game is given up only while it is under way.** Otherwise `Match::give_up` throws `std::logic_error`; `Table::give_up` is for presses and returns `false`. A game that was given up takes no more moves.
- **`Match::result` is empty until the game is over,** and is seen from your side, not from Black's.
- **One game counts once.** `ReversiSession::keep_end` in [session.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/src/presentation/session.cpp) is the only place that records an end.

## Common changes

**Rename an opponent.** Change its `name` on its card in [opponents.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/reversi/include/reversi/opponents.h), never its `key`. The key is in people's files, and under another key their results would be lost.

**Save something more.** Reading ignores a field it does not know, but the next write drops it. Give data of another kind an entry of its own.

## Tests

`kinetra_reversi` holds the counting and giving up. `kinetra_reversi_play` plays games in both colors and reads the results back in a second session, with broken, newer and full stores and a folder that throws. `kinetra_menu` checks the results on the launcher's cards.

```sh
ctest --preset dev -R '^kinetra_reversi(_play)?:'
```
