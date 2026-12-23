# How a mover in i4sim moves

A mover in i4sim does two things at the same time. It follows a route through the factory, planned before it left, and on the way it avoids whatever happens to be there. This page follows one mover from its order to its arrival, and then opens the 5 milliseconds in which a single step is computed.

## Table of contents

- [From goal to arrival](#from-goal-to-arrival)
- [Planning the route](#planning-the-route)
- [Steering profiles](#steering-profiles)
- [A motion tick](#a-motion-tick)
- [Eight steps per mover](#eight-steps-per-mover)
- [Switching a system off](#switching-a-system-off)

[i4sim](I4sim) · [Documentation index](Home)

## From goal to arrival

Production tells a mover to fetch something at a station. The mover gets a goal and a route to it: a list of points around the walls, the *waypoints*. It heads for the first point, and as soon as it is within 3 millimeters and can see that the way beyond is clear, it turns to the next.

Halfway another mover comes from the left. The route knows nothing of that, because the other was not there when it was planned. Now the *steering* takes over: it slows the mover down or bends its path, and then brings it back to the route.

Near the goal it brakes. It has arrived when it is within 0.1 millimeters, almost stands still (under 10 millimeters per second), and nobody is in the way of the last bit. Then it snaps onto the exact spot.

A mover drives at most 400 millimeters per second and accelerates with at most 24,000 millimeters per second squared. That is strong: from full speed it stops within about 3.3 millimeters. SPEED and FORCE in the debug menu change both.

## Planning the route

The floor is divided into cells, and Kinetra's A* looks for the cheapest way through them on a [weighted grid](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation). Cheapest is not always shortest. Every mover makes the cells it covers more expensive, and that map, the *heatmap*, is refreshed every 0.05 seconds. New routes therefore bend around crowded places by themselves. A route is checked for the mover's full rectangle, not only for its center, so it never leads through a gap that is too narrow. Between two routes that cost the same, the numbering of the cells decides, unless a switch for experiments lets [the direction of travel](I4sim-tests-metamorphic#ties-by-the-direction-of-travel) do so.

A mover that gets no further for half a second plans its route again. Progress is measured along the route that remains, not as the crow flies, because a detour that moves away from the goal is progress too. Being in a crowded cell is no reason to plan again: a mover makes its own cell expensive as well.

With PLANNER on OFF a mover heads straight for its goal, and the grid only decides whether the goal can be reached. That works on an open floor. A mover that drives into a dead end stays there, because steering cannot find a way out of a pocket.

## Steering profiles

How do you avoid someone who is avoiding you? i4sim offers four answers, so that you can compare them:

| Profile | How a mover avoids others |
| --- | --- |
| Improved (the default) | First pushes away what is too close, then looks ahead and steers around, with the exact rectangles of both movers |
| Original | Only pushes away, as the factory simulation did from which i4sim was ported |
| RVO experiment | Steers along the edge of a predicted conflict |
| Reciprocal | Both movers assume that the other does half of the work, and keep 2 millimeters apart |

The profiles look ahead 0.16 seconds by default, which at full speed is 64 millimeters. HORIZON changes it. A profile never changes by itself while the factory runs.

None of the four promises that movers never touch. Reciprocal avoidance can end up between three movers with no speed that suits them all; the strip counts those moments as `Avoid limit`. What does prevent contact is a separate layer on top, on [keeping movers apart](I4sim-safety).

Walls are handled alike under every profile: near a wall only the part of the speed toward it is reduced, so a mover slides along. A parked mover, or one at a station, counts as a fixed object. It does not step aside and is not pushed away. The algorithms themselves are Kinetra's, explained in [navigation and steering](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation).

## A motion tick

Every tick, 200 times per simulated second by default, all movers move one step. If they did so one by one, each looking at where the others are *now*, then the first would see an old world and the last a new one, and the order of the list would decide who gives way. So first a picture is taken of the whole floor, and everyone steers by that same picture.

```mermaid
flowchart TD
    RoW["Right of way:<br/>who may ignore the others for a moment"] --> Prep["Prepare routes"]
    Prep --> Snap["Take the picture:<br/>where every body is"]
    Snap --> Coord["Coordinate traffic:<br/>corridors, passing, zones"]
    Coord --> Move["Move every mover"]
    Move --> Contact["Count contacts<br/>and push touching bodies apart"]
```

*Takeaway:* six systems, always in this order; only the fifth moves anything, and contacts are counted after everyone has moved.

The [traffic policies](I4sim-traffic) sit in the fourth system. They never move a mover themselves. They draw a line that it may not cross, or give it a temporary target, and the steering does the rest. Such a line only brakes. It never pushes a mover sideways into a neighbor.

In the code this is a `kinetra::Pipeline`, a list of types in [motion_step.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/motion_step.h). The order of the types is the order of the tick. What one system hands to the next lives in a small context that is gone after the tick. What must survive is a member of the system itself, so a copy of a simulation carries it along.

## Eight steps per mover

Inside the fifth system every mover that is on its way goes through eight steps:

```mermaid
flowchart LR
    NQ["Who is<br/>near?"] --> CT["Where to?"] --> MS["Steer by<br/>the profile"] --> Acc["Accelerate,<br/>up to the limit"]
    Acc --> SS["Safety stop:<br/>cut the step"] --> Adv["Move"] --> TP["Measure<br/>progress"] --> Arr["Arrive"]
```

*Takeaway:* steering proposes a speed, the safety stop may shorten the step, and only then does the mover move.

With the safety stop on, which is the default, the movers go through these steps together: all of them up to "accelerate", then one plan that shortens all steps at once, then all of them move, and only then does anyone arrive. That makes the result independent of the order of the movers. With the safety stop off, each mover goes through all eight steps in its turn.

A mover that is parked or broken takes no steps. A position is stored as a `float`, which cannot hold every tiny movement. The remainder is kept and added to the next step, so a slow mover does not stand still because of rounding.

Between two ticks the screen draws a mover on the line between its last two positions. That keeps the picture smooth when the screen shows 60 frames per second and the factory computes 200 ticks.

## Switching a system off

The SYSTEMS section of the debug menu can switch two systems off, to see what they are good for. It is a tool for looking and not a setting of the factory:

- **PREPARE ROUTES** off: each mover follows its route in its own turn instead of all at once before the picture is taken.
- **RESOLVE CONTACTS** off: contacts are neither counted nor pushed apart.

The other systems have no such row, because later steps read what they produce and would work with old data. Right of way and the safety stop have their own switches.

The switches survive a restart. RESET PARAMETERS turns every system on again, and so does loading another blueprint. While one is off, the summary of the session says so. [Switching systems off](Launcher-overlays#switching-systems-off) explains the idea for all labs.
