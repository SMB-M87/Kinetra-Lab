# How Dotio's endless maze is made

You can walk in one direction for an hour and never meet an edge. The maze is not stored anywhere and is not made in advance. It is computed, piece by piece, just ahead of you, and always the same way for the same seed.

## Table of contents

- [Carving a piece](#carving-a-piece)
- [A window that moves along](#a-window-that-moves-along)
- [What is awake around you](#what-is-awake-around-you)
- [Crates](#crates)
- [One set of walls](#one-set-of-walls)

[Dotio](Dotio) · [Documentation index](Home)

## Carving a piece

The maze consists of square pieces of 32 by 32 cells, called *districts*. Dotio carves a district out of solid wall:

1. It puts 8 by 8 points in the square, each moved a little at random so that the corridors do not look like graph paper.
2. It walks from point to point, always to a neighbor it has not visited yet, and steps back when it is stuck. This is a *depth-first search*. It gives a maze in which every point can be reached in exactly one way.
3. It cuts some extra passages and a few rooms. Without them you would keep running into dead ends with an enemy behind you.

Two neighboring districts must agree on where the openings between them are, although each is made without looking at the other. The trick is that an opening belongs to the *edge*. Both sides compute it from the same edge, so both get the same answer.

All the chance in this comes from the seed and the district's place in the world. Walk away and come back an hour later, and the same corridors are there without anyone having remembered them. Type the same seed on another computer and you walk in the same maze. That is also why the carving (`Grid::terrain_cell`) uses the raw numbers of its generator and not the ready-made distributions of the C++ library: those differ from one compiler to the next.

## A window that moves along

Of this endless maze only a square of 155 by 155 cells exists in memory, with you somewhere near the middle. When you come within 48 cells of its edge, the square moves along in steps of 16 cells. The part that you leave behind is forgotten and the part ahead is carved.

```mermaid
flowchart LR
    Walk["You walk too far<br/>from the middle"] --> Shift["The square shifts<br/>by 16 cells"]
    Shift --> Carve["New strip is carved,<br/>old strip forgotten"]
    Shift --> Move["You, enemies, arrows,<br/>crates and camera<br/>shift back with it"]
    Move --> Same["On screen<br/>nothing moved"]
```

*Takeaway:* the world is endless, but the numbers in it stay small, because everything is always measured from a square near you.

The last part matters. Computers store large decimal numbers less precisely, so a player a million cells from the start would begin to stutter. Because everything shifts back together, that never happens. `Simulation::world_offset()` tells how far the square has travelled in all. Whoever needs a place in the whole world, such as the [map](Dotio-map), adds it.

The one thing that is lost in a shift are the enemies' routes. They plan again at their next decision.

## What is awake around you

There are a few nested areas around you:

- **What you see in 2D**, plus a small margin: no enemy ever appears here. The other [views](Shared-views) show more, so there you may see [one arrive](Dotio-combat#where-new-enemies-come-from).
- **The active area**, much larger: enemies here look, think and move.
- **The outer ring:** enemies here stand frozen. They go on when you come closer, unless they had to [make room](#when-every-place-is-taken) for new ones.
- **Beyond that** an enemy is taken out of the game.

These sizes depend on the size of your window, but not on how far you have zoomed, which view is on or where the Ghost camera flies. So you cannot freeze an enemy by zooming in. A larger window does give another round than a small one, which matters if you [let a program play](Dotio-agent-channel#fix-the-view-first).

There is room for 666 enemies, 666 arrows and 20 of your shots. These are fixed slots that are used again and again, so the game never has to ask for memory in the middle of a round.

### When every place is taken

If you stay around one place, more and more enemies end up frozen in the outer ring. They do nothing there, but each keeps its slot. After about ten minutes on LEGENDARY, or fifteen on MEDIUM, all 666 are taken. Without a rule for this no new enemy could come in, and the game would grow emptier the longer you lasted.

So the frozen enemies farthest from you leave the game to make room (`Simulation::make_room_for_spawn`). An enemy in the active area never has to go. The rule starts when a new enemy is due and finds no free slot, and it holds until the round ends: each time one is due, enough frozen enemies leave to have eight slots free. It takes eight because the game tries up to eight random spots for a new enemy, each with a slot of its own, and most spots turn out to be a wall, in your view or beside another enemy. New enemies therefore keep coming at the [pace of the difficulty](Dotio-combat#where-new-enemies-come-from). If you keep moving, you leave the frozen ones behind and the slots never run out.

## Crates

Here and there stands a crate, one to a room. It is a loose thing that does nothing by itself: you and the enemies push it, and a shot gives it a knock. It stops arrows, so you can push one into a corridor and hide behind it. One of three shows cracks: two of your shots break it, and [a gift](Dotio-gifts#where-gifts-come-from) lies there.

A crate is only remembered while it is near. Leave it far behind and it is gone, and when you return it stands in its old place again. The same holds for everything that is not wall, with one exception: what you broke, opened or took stays gone until the next round.

## One set of walls

Walls are used for four things: you bump into them, they stop arrows, they block sight, and routes go around them. If each kept its own list, an enemy could one day plan a route through a wall.

So there is one owner, `Grid`. It holds the cells once for bumping and seeing (Kinetra's `OccupancyRaster`) and once in the form the route planner wants (`WeightedGrid`), and it changes both in the same function, `set_cell`. Nobody else may touch them.
