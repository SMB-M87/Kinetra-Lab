# Racing the ghost of your best run in Dotio

A record is only a number until you play against it. Start the maze of your best run again, at the same difficulty, and that run plays beside you as a ghost. You see where it walked, when it shot, and whether you are ahead. This page tells when the ghost comes, how to read it, and why it can never change your round.

## Table of contents

- [When it comes](#when-it-comes)
- [What you see](#what-you-see)
- [How it keeps pace](#how-it-keeps-pace)
- [Invariants and contracts](#invariants-and-contracts)

[When you die in Dotio](Dotio-rounds) · [Dotio](Dotio) · [Documentation index](Home)

## When it comes

The ghost needs three things to be the same as in your best run: the seed, the difficulty and the version of the rules. The easiest way is PLAY AGAIN right after a new record. Later you can type the seed on the [end screen](Dotio-rounds#the-same-maze-or-another).

There must also be a replay of that record. A round that lasted longer than twenty minutes, or in which the debug menu was open, can be [a record without a replay](Dotio-replay#which-rounds-are-kept). Then there is no ghost, not even that of an older and shorter best.

When the rules of Dotio change, the old replay no longer plays. Your record stays, but you have to set a new best before you see a ghost again.

BEST RUN GHOST in SETTINGS switches it off, and Dotio remembers that. Switch it on in the middle of a round and the ghost stays out of sight until it has caught up.

## What you see

- **A faint dot** is the player of your best run at this moment of its round, with the time that run lasted.
- **A trail** shows where it walked in the last second and a half.
- **Its shots** fly along. They aim at the enemies of its own round. Those are not drawn, so a shot at nothing is normal.
- **A line of text** says how far you are, such as `3 KILLS AHEAD OF YOUR BEST`. With equal kills there is none.

The line makes way for short texts such as WAVE CLEARED, and for the warning that [a hunter](Dotio-hunter) is coming.

The ghost leaves where its run ended. From then on you are setting a new record.

## How it keeps pace

The ghost is no film. A replay holds only [the seed and the input](Dotio-replay#what-is-in-the-file), so Dotio plays the old round again, in a second world beside yours. It looks how many updates your round has had and computes the other up to the same number.

```mermaid
flowchart LR
    Live["Your round"] -->|"updates so far"| Ghost["Ghost: plays the replay<br/>up to the same update"]
    File["Replay of<br/>your best run"] --> Ghost
    Ghost --> Draw["Dot, trail, shots,<br/>kills ahead"]
    Live --> Draw
```

*Takeaway:* the ghost follows your clock, and nothing flows back from it to your round.

That is why a pause, slow motion and a single step hold for the ghost without a rule of their own. If your round goes back, the ghost starts again from its beginning and catches up, at most 16 recorded frames per picture, so that no picture takes long.

A replay [checks itself each second](Dotio-replay#when-the-game-has-changed). If it no longer matches its own record, the ghost stops and disappears, instead of showing something that never happened.

## Invariants and contracts

- **`Ghost`** ([ghost.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/ghost.h)) needs no window. Call `follow` once after each frame; it only reads the live round. A test compares the fingerprints of a round with and without a ghost.
- **`ReplaySnapshots::none`** is how it opens its `ReplayPlayer`. The snapshots every fifteen seconds serve the jump back in the studio, which a ghost does not have.
- **[ghost_view.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/presentation/ghost_view.h)** only draws it. What the ghost costs in a browser has not been measured.
- **One rare fault is open.** On a screen faster than 60 pictures a second, a shot in the first update after [the maze has shifted along](Dotio-maze#a-window-that-moves-along) can make a replay part from its record. The ghost then leaves too early, and the studio stops there.
