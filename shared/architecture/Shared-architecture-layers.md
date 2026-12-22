# Reading the debug layers of a lab

Turn on debug mode in a lab and the screen fills with lines, arrows and circles. They tell what each body is about to do and why. The marks mean the same in Demo, Dotio and i4sim, so this page explains them once. Evo has [overlays of its own](Evo-reference).

## Table of contents

- [Routes](#routes)
- [Debug arrows](#debug-arrows)
- [Why does it step aside](#why-does-it-step-aside)
- [Following one body](#following-one-body)
- [What lies on top of what](#what-lies-on-top-of-what)

[System architecture](Shared-architecture) · [Documentation index](Home)

## Routes

The PATHS layer draws the way a body plans to go. In a crowd that is a tangle of lines, and the question is always whose line you are looking at. So every route is drawn *under* the bodies, except its first bit: from the middle of its own body to the edge, it lies on top. Where a line starts on a body, that is the owner.

Every route is 2.5 pixels wide, in every lab and at every zoom. A route is information, not a thing in the world, so it does not shrink when you zoom out.

## Debug arrows

Two layers draw arrows from a body:

- **VELOCITY** shows where it is moving now.
- **FORCES** shows what is about to change that: one arrow for each reason, such as the pull toward its goal or the push away from a neighbor. The white one, RESULT, is what remains after all of them are added and limited. It is drawn first and widest. If one reason decides alone, you see its color inside a white edge.

```mermaid
flowchart LR
    Parts["The reasons:<br/>goal, neighbors, walls"] --> Sum["Added up"]
    Sum --> Limit["Cut off at the body's limit"]
    Limit --> Result["RESULT, the white arrow"]
    Result --> Next["Changes VELOCITY<br/>in the next tick"]
```

*Takeaway:* the colored arrows are wishes, the white one is what really happens.

The length says how much of its own limit the body uses. At the limit an arrow is one *reference length* long, at half the limit half as long. Nothing is stretched to be visible or cut off to be neat. A colored arrow longer than the reference length therefore tells you something: this wish asked for more than the body can do. While an arrow layer is on, a ring around the selected body shows that length.

| Lab | Limit for VELOCITY | Limit for FORCES | Reasons shown | Reference length |
| --- | --- | --- | --- | --- |
| Demo | MAX SPEED | ACCELERATION | SEEK, AVOIDANCE, SEPARATION | 1.5 units |
| Dotio | The speed its steering settles at; the player's own for the player | The steering limit of the enemy's state | STATE, PASSING, SEPARATION | 2.4 units, three times a body's radius |
| i4sim | SPEED | FORCE | SEEK, COLLISION, BORDER, PREDICTIVE | The size of the largest mover on the floor |

A crate in Dotio has no limit of its own, so it is measured against the player's. SEPARATION in Demo exists only with the older way of steering.

Arrows belong to the world: zoom out and they become as small as the bodies, though never thinner than a pixel. i4sim's *target* arrows are an exception in meaning. They have no share of a limit to show; they simply end at the target.

## Why does it step aside

A body that leaves its straight line usually has a neighbor in mind. AIDS shows which one, for the selected body, or for all with ALL BODIES:

- **ENCOUNTER** draws the neighbor it reacts to, both bodies at the place where they would touch, and the seconds until then.
- **WANTED** is the speed it would like without neighbors. Compare it with VELOCITY: the difference is what the others cost it.
- **TRAIL** is where it was drawn during the last three simulated seconds.
- **SENSING** shows what its steering took into account at all: the area it searched, with a ring around each body it found.

These are recorded from the real decision, not computed again for the picture. That matters, since a second calculation could disagree with the first. Recording changes no motion, and happens only for the bodies that are shown.

What a lab can show depends on how it steers. Dotio's ENCOUNTER names the partner of a planned pass but no time, because Dotio does not predict contacts. Demo and i4sim offer several ways of steering, and each reports the neighbor it chose; i4sim's experimental RVO reports none. SENSING shows squares in Demo, the neighboring cells in Dotio, and in i4sim a square for movers with a circle for borders. The code that records is `SteeringRecord::aids()` in Demo, `Enemy::aided` in Dotio and `Simulation::motion().aids()` in i4sim.

## Following one body

Click a body and the inspector shows its numbers. Its check LOCKED keeps the camera centered on that body as it moves. You can then watch one agent in a crowd without chasing it.

In Demo and Dotio the ghost camera, which flies free, wins over the lock. In i4sim you release it by moving the camera, by F or by FRAME SCENE.

## What lies on top of what

If you add a layer, keep this order, from bottom to top:

1. the fixed world: Demo's terrain, Dotio's walls, i4sim's floor and machines;
2. routes, i4sim's target arrows and its detection ranges;
3. the moving bodies, each with the first bit of its own route on top;
4. the arrows of VELOCITY, FORCES and WANTED;
5. outlines of collisions and contacts, selection marks and labels.

Why do routes go under and arrows over? An arrow is short. If its tip vanished under a neighbor, you could not see how long it is, and the length is the message. A route is long and loses little when a body covers part of it. A detection range reaches far past its body anyway, so it needs no visible start.

The drawing itself is shared: `kinetra_lab::draw_route` in [route.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/route.h) for routes, and Kinetra's `debug_shapes.h` for arrows. Dotio counts in old pixels and i4sim has its vertical axis pointing down, so `draw_route` takes a function that turns a lab's own coordinates into the engine's.
