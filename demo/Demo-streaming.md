# Demo's endless world, made around you as you walk

Demo's terrain has no edge. You can walk in one direction for as long as you like, and there is always more: rocks, walls, and others who live there. No computer can hold an endless world, so Demo makes only the part around you, and forgets what you leave behind. This page explains how, and why you find the same rocks when you come back.

## Table of contents

- [Pieces of terrain](#pieces-of-terrain)
- [Two areas around you](#two-areas-around-you)
- [Every frame, five steps](#every-frame-five-steps)
- [Who lives there](#who-lives-there)
- [Walking very far](#walking-very-far)

[Demo](Demo) · [Documentation index](Home)

## Pieces of terrain

The world is cut into squares of 32 by 32 units, called *chunks*. For comparison: you are 1.3 by 0.8 units, an agent about 0.64.

What is in a chunk follows from two things only: the seed of the world and the place of the chunk. From those Demo computes at most nine circles and rotated boxes that do not overlap within the chunk. So nothing needs to be saved. If you come back later, the same calculation gives the same rocks.

Around the starting point a piece is kept free, so you never begin inside a rock. There is no guarantee that every place can be reached: rocks may happen to form a closed ring.

## Two areas around you

Demo keeps two rectangles around the player:

- In the smaller one, the *active area*, everything lives. Agents walk, plan and react.
- In the larger one, the *resident area*, things exist but sleep. Terrain is there, and agents stand still as fixed objects.

Outside both there is nothing.

The active area is 1.75 times as wide as what you see in normal play, so nobody wakes up while you watch. The resident area is 1.25 times what you can see when you zoom out completely in debug mode.

Both follow *you* and depend on the size of your window, but not on the zoom or the ghost camera. That is important. If zooming out woke up more of the world, looking at the simulation would change it. If you fly away with the ghost camera, you see terrain there, but only as a drawing.

The same goes for 2.5D and 3D, which show more floor than [2D](Shared-views). Terrain beyond the resident area is drawn, up to 1,000 units from the camera, and a click on a wall there means that wall. But no agents live there. So in 3D the far part of the picture is empty land, until you walk towards it. A click that far away can also answer that no route leads there.

## Every frame, five steps

`Simulation::stream` runs in every frame. Most of the time it finds nothing to do.

```mermaid
flowchart LR
    Evict["1. Remove who is<br/>too far away"] --> Chunks["2. Forget old chunks,<br/>make new ones"]
    Chunks --> Populate["3. Put agents in<br/>new active chunks"]
    Populate --> Load["4. Place the terrain,<br/>plan routes again"]
    Load --> Wake["5. Wake up or<br/>put to sleep"]
```

*Takeaway:* the order goes from old to new: first make room, then build, and only then let anyone move.

1. **Remove.** Agents and shapes outside the resident area disappear. You never do. Passing agreements end first, because one of the two may be gone.
2. **Forget and make.** A chunk that is left behind is forgotten completely, including that it had inhabitants. If you return, it gets new ones.
3. **Populate.** A chunk that becomes active for the first time gets its agents, as the next section tells.
4. **Place.** If anything changed, the new rocks go into the world and the old ones out. The net of points for planning routes is built again, and everybody who is under way plans anew.
5. **Wake.** Whoever is in the active area wakes up, and whoever is outside falls asleep. A sleeper keeps its goal but loses its route, and plans a new one when it wakes.

Kinetra's `ChunkCache` keeps track of which chunks there are. It never loads more than a fixed number at once, so a very large window cannot use up all memory.

## Who lives there

A new chunk gets up to twelve agents. Demo tries at most 160 random spots for them, and skips a spot closer than 1.5 units to somebody else or inside a rock. The whole world never has more than 1,200.

These random spots, too, come from the seed and the place of the chunk. It does not matter whether you explore the north or the east first; each chunk gets the same inhabitants.

The first agents, 48 by default, are placed around the starting point. If one of them finds no free spot in a thousand attempts, Demo does not start and says why. Better that than a crowd smaller than you asked for.

The size of the window does matter for a run as a whole. A wider window has a wider active area, so more of the world is awake. The same seed therefore gives the same run only with the same window size.

## Walking very far

A computer stores a position as a `float`, a number with a fixed number of digits. Close to zero its steps are extremely small. The further away you get, the coarser they become, and at some point agents would visibly jerk, or arrive too late because they can no longer move by small steps.

So Demo moves zero. As soon as you are more than 16 chunks (512 units) away from it on one axis, the chunk where you are becomes the new origin (`Simulation::rebase`). Everything the simulation remembers moves along by the same distance: bodies, homes, goals, routes, agreements and the camera. You notice nothing of it. The numbers are small again.

Chunks themselves are still counted in the whole world, because their number decides what is in them. The terrain translates between the two, in `TerrainStreamer::local()`.

One thing follows from it. A position that is moved can be rounded once, at the last digit. From that moment a run differs from one in which the origin had not moved, in the same way as after any tiny change. Far away, where both have forgotten everything of before, they are exactly equal again, and a [test](Demo-tests-metamorphic) checks that.

If you write code that remembers a position in the world, make sure it moves along. Otherwise it points to the wrong place as soon as the origin has moved.
