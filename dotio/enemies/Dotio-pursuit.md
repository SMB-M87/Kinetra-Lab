# How Dotio's enemies hunt as a group

Normally every enemy that chases you takes the shortest way. That sounds clever, but it makes them end up behind each other, and one row of enemies is easy to outrun. Dotio can also let the nearest few think together: some follow you while another goes around to meet you. This is switched off by default; the row STRENGTH in the debug menu turns it on.

## Table of contents

- [An example](#an-example)
- [Thinking ahead](#thinking-ahead)
- [What happens at each decision](#what-happens-at-each-decision)
- [The levels](#the-levels)
- [Looking at it](#looking-at-it)

[Dotio](Dotio) · [Documentation index](Home)

## An example

You are in a corridor that runs around a block of wall, like a running track. Two enemies come after you.

At level 0 both take the shortest route. You run around the block, they run around the block, and as long as you are faster nothing happens. At level 2 they search together and find something better: one keeps chasing, the other turns around. Now you run into it. Neither enemy became faster. They only stopped doing the same thing.

## Thinking ahead

The enemies do what a chess program does. They see the chase as a game with turns: they move, you move, they move. They try out lines of play in their heads, look how good each ends for them, and pick the best. They always assume that you will flee as well as anyone could.

What counts as good is simple. Catching you is best, and sooner is better. If a line does not end in a catch, it is worth more the closer the enemies are to you. "Catching" here means seeing you, because that is the moment a chase ends and the shooting starts.

There are two ways to search, and Dotio uses both:

- **With one or two enemies: alpha-beta.** It goes through all moves, one round deeper each time, and skips whatever cannot change the outcome any more.
- **With three or four: Monte Carlo tree search.** There are then too many combinations to go through. It tries the promising lines more often than the others, and in the end plays the one it came back to most.

Both searches are part of Kinetra (`AlphaBetaSearch`, `MonteCarloSearch`). Dotio supplies the board and the rules.

A search stops after a fixed number of positions, never after a fixed time. With a time limit a slow computer would think less deeply than a fast one, and the same seed would no longer give the same round.

## What happens at each decision

Twenty times per second, before the enemies decide, the `PursuitPlanner` does this:

```mermaid
flowchart LR
    Window["The free cells within<br/>six cells of you"] --> Group["The nearest enemies<br/>that are chasing you"]
    Group --> Same{"Is the last plan<br/>still right?"}
    Same -->|yes| Goals["Each enemy walks<br/>to its own goal"]
    Same -->|no| Search["Search again"]
    Search --> Goals
```

*Takeaway:* the enemies near you share one plan, keep it as long as it is right, and each get a goal of their own.

**The board** is a square of 13 by 13 cells with you in the middle. Everything outside it is left out, which keeps the number of moves small.

**The group** is made up of the enemies on that board that are chasing you, the nearest first, up to the number the level allows. The others chase you as they always did. A kamikaze that has lost sight of you takes part too.

**The last plan is still right** when you stand in the same cell, the group is the same and everyone is on their way as planned. Most of the time that is so, and then nothing is searched.

**The goal** of an enemy is the cell where it stands three rounds further in the best line. Its route goes to that cell and from there on to you, so it does not slow down when it gets there.

The code is in [pursuit_search.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/ai/pursuit_search.h).

## The levels

| Level | Enemies in the search | Positions per search | Handicap |
| --- | --- | --- | --- |
| 0 | None: each takes its shortest route | | |
| 1 | 1 | 200 | Reacts a tenth of a second late, and misjudges a little |
| 2 | 2 | 1,000 | None |
| 3 | 3 | 2,000 | None |
| 4 | 4 | 3,000 | None |

Level 1 is made weaker on purpose. It sees you where you were a moment ago, and a little chance is added to its judgement of each first move.

[The hunter](Dotio-hunter#how-it-hunts) does not belong to the group. It searches by itself, at level 2 or at the group's level if that is higher, also when the group is at 0.

Level 0 costs the group nothing: each enemy takes its own shortest route. The other levels cost time. Levels 2 to 4 each have a limit on the time their search may add on HARD, and a test guards that: see [what it costs](Dotio-tests-search#what-it-costs). Whether the higher levels really hunt better has been measured: see [does group hunting work?](Dotio-tests-search)

## Looking at it

Open the debug menu with DEBUG, set STRENGTH to 2 or more, and switch on PLAN under LAYERS. As soon as a few enemies are chasing you, the game draws what they are thinking:

- **A rose ring** marks each enemy that belongs to the group.
- **A rose line** runs from each of them to its goal. The numbers on it are rounds, so equal numbers on two lines happen at the same time.
- **A dashed tan line** is the way they expect you to run.
- **Thin and dotted** is what the search expects after the goals are reached.

An enemy that already stands on its goal has a disc beside its ring. The layer works in 2D, 2.5D and 3D, and it only looks: the round goes on exactly the same with it on or off. Set STRENGTH to 3, break their sight, and see which corridors they close.

To follow one enemy, inspect it with Shift + right click while it is chasing you. Under SEARCH the inspector shows whether it belongs to the group, who else does, which cell it is heading for, and how deep the search went.
