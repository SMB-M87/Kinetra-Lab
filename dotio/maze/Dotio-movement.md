# Moving through Dotio's maze

Everything that moves in Dotio is a circle that gets pushed: you, the enemies, the crates. This page tells how a push becomes speed, how bodies and shots keep out of walls and each other, and how an enemy finds its way from one place to another.

## Table of contents

- [A push and some friction](#a-push-and-some-friction)
- [Keeping out of walls and each other](#keeping-out-of-walls-and-each-other)
- [Shots that never skip a wall](#shots-that-never-skip-a-wall)
- [Following a route](#following-a-route)
- [Wandering without a plan](#wandering-without-a-plan)
- [Stepping aside](#stepping-aside)

[Dotio](Dotio) · [Documentation index](Home)

## A push and some friction

The game computes 60 steps per second. In each step a body gets a push in the direction it wants to go, and then friction takes away a fifth of its speed. Push steadily and the speed settles where the two balance: at four times the push. That is the body's top speed, and nobody had to write it down.

You push yourself with 1. A chasing enemy pushes with 0.85, one that flees to reload with 1.1 and a kamikaze with 1.3, and the [difficulty](Dotio-combat#the-four-difficulties) multiplies the enemies' numbers. So a kamikaze is faster than you on every difficulty. Walking diagonally is not faster than walking straight.

Close to its goal an enemy pushes less and less. Without that it would shoot past, turn around, and circle its goal forever.

## Keeping out of walls and each other

A body moves first. If it then overlaps a wall, it is pushed out through the nearest side. That has one weakness: a body that is already more than halfway into a wall comes out on the *other* side. So there is a limit on how hard an enemy may push, `validate` in the difficulty settings, which keeps its top speed below half a cell per step. The limit exists for this reason alone.

Enemies also push each other apart. After its own move, each enemy is moved out of every other one it overlaps, one after the other, and both sides give way. The order is that of their slots in memory, always the same, so that a round can be repeated exactly.

Comparing every enemy with every other would be slow. `Neighbors` first sorts them into squares the size of an enemy, so each looks only at its own surroundings.

## Shots that never skip a wall

A fast shot moves a good part of a cell in one step. If the game only looked at where it is after the step, it could jump over the corner of a wall, or hit an enemy that stands behind one.

Instead it looks at the whole line the shot has travelled in that step, and takes the first thing on it. This is called a *sweep*. For your shots it also counts how far the enemy itself moved during the step, so running across your line of fire does not make it slip through.

## Following a route

An enemy that chases you or runs for cover plans a route over the cells of the maze, in eight directions and without cutting corners. From cell to cell, that is a line with sharp corners, and walking it looks like a chess piece. So the route is smoothed first: every corner becomes an arc of a circle, as wide as the enemy can turn (a *fillet*). Where an arc would come too near a wall, the original corner stays.

The enemy then does not walk from point to point either. It aims at a spot one cell ahead on the route, and that spot runs on in front of it (*pursuit*). A point of the route is dropped only when the way on is clear. Without that rule an enemy beside a wall forgot the point that led around it, and pushed against the wall for seconds.

A chasing enemy plans again only when you have left the cell its route leads to. If no route is found it keeps the old one. The planning is in [route.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/navigation/route.h); Kinetra's `RouteFollower` keeps the list and never plans by itself. So an enemy is on its way exactly as long as there is a point left.

[An experiment](Dotio-tests-paths) shows what the smoothing changes, and how to switch it off to compare.

## Wandering without a plan

A wandering enemy has no goal, so it plans nothing. Its direction drifts a little at each decision. Three *feelers*, short lines ahead and to both sides, test for walls. When the one ahead touches a wall, the enemy tries a fan of directions and takes the first that is free, beginning on the side it prefers. In a dead end it simply turns around. All of this is in [wander.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/ai/wander.h).

The original game did this differently: there an enemy picked a free cell nearby and walked a route to it. The debug menu can still switch to that, with the row WANDER.

## Stepping aside

Two enemies that meet head-on in a corridor push against each other until one gives way. With PASSING on in the debug menu they see it coming: they agree who goes on which side, step aside, and pick up their routes again. Kinetra's `PassingCoordinator` arranges this ([how it works](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation#predictive-passing)); Dotio tells it who may take part. Enemies that are attacking, or that have turned kamikaze, do not step aside.

It is off by default, because enemies that chase you all go the same way and rarely meet. It has one known weakness as well: when a whole column has to pass, the enemy behind walks into the space the first two had agreed on, and the plan fails.
