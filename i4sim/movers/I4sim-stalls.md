# When a mover in i4sim gets stuck

However good the rules, sooner or later a mover stands still while it wants to go somewhere. Then two things matter: noticing it, with the right reason, and getting it loose without starting the next jam. This page explains how i4sim diagnoses a standstill, and the three remedies you can turn on.

## Table of contents

- [Noticing a stall](#noticing-a-stall)
- [Route recovery](#route-recovery)
- [Right of way](#right-of-way)
- [Make way](#make-way)
- [Which remedy for what](#which-remedy-for-what)

[i4sim](I4sim) · [Traffic policies](I4sim-traffic) · [Documentation index](Home)

## Noticing a stall

Standing still is not yet a problem. A mover may be waiting for its turn at a junction, or in a queue. A *stall* is something else: a mover that is on its own route, that nobody told to wait, and that has made no progress for 0.6 seconds.

After every tick the *stall detector* looks at each mover. At the start of a stall it looks for the reason, in this order of thinking:

- somebody **stands still in the way**, close enough to brake for;
- somebody comes from the **opposite direction**;
- a neighbor **pushes it back**;
- it moves **back and forth** without getting further;
- or **none** of these.

The detector only watches. It changes nothing in the factory. You see its finding in the inspector, the event log records it, and the [run report](I4sim-run-report) lists the longest stalls. Make way and right of way use it to decide when to act.

The mechanism is Kinetra's [stall detection](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation#stall-detection). i4sim tells it which movers are on their own route and which are under the control of a policy. A mover that a policy holds is not watched, but it can be the reason that another one stalls.

## Route recovery

The ordinary route goes from cell to cell. In a crowd that is coarse: there may be room to get past a neighbor that the cells do not show.

With RECOVERY on, a mover without progress gets a second route, planned with a finer net of points, a quarter of a cell apart, around the movers that stand there at that moment. That planner is Kinetra's `Navigation`, the same one Demo uses. The mover follows the detour and then goes on to its goal.

It is off by default.

## Right of way

Two movers stand nose to nose. Both are polite and give way; both see that the other gives way and come back. With reciprocal steering this can go on forever, because the two do exactly the same.

RIGHT OF WAY breaks the tie. A mover that makes no progress for 0.6 seconds, because a neighbor pushes it back or drives straight at it, gets the right of way for at most 2.4 seconds. During that time the others see it as a fixed object. They have to go around it, and the one in front steps aside.

It works with the improved and the reciprocal profile. The original steering and the RVO experiment cannot use it. Off by default: it solves the standstills, but costs a few products. Kinetra's [`RightOfWay`](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation) hands it out, and the [design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-29-i4sim-head-on-standstills) shows the standstills it was made for.

## Make way

A parked mover stands in the only way through. It has no reason to leave, and the other has no way around.

MAKE WAY solves that in two steps. First it looks for a route around the parked mover after all; if there is one, the stalled mover takes it. Only otherwise does the parked mover have to go. It drives to a free spot nearby, waits until the other is past, and returns to its place.

A few rules keep the remedy from becoming a new problem:

- The whole trip is checked beforehand, both ways, at the exact size of the mover.
- Only a mover without a task of its own is asked. It keeps its parking place while it is away.
- While it is away it takes no part in other agreements, such as passing.
- A trip that has cleared nothing after six seconds is ended.
- If the mover that stepped aside gets stuck itself, it goes back to being an ordinary mover after 1.2 seconds, and production can give it work again.

The course of such a request is Kinetra's [making way](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation); the routes and the choice of the mover are i4sim's, in [make_way.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/make_way.h). You can watch it in the showcase scene *make-way*, where a mover has to pass a parked one in a one-lane passage, again and again, there and back.

Not every exit can be opened. If there is no free spot nearby, or the way to it runs through a [closed aisle](I4sim-disruptions#a-closed-aisle), make way reports that it cannot help, and the mover waits.

## Which remedy for what

| Reason of the stall | What helps |
| --- | --- |
| A mover stands still, and there is room around it | Route recovery, make way |
| A parked mover fills the only way through | Make way |
| Two movers face each other on an open floor | Right of way, or [predictive passing](I4sim-passing) beforehand |
| Two movers face each other in a corridor | [Corridor recovery](I4sim-traffic#corridor-recovery) |
| A mover cannot leave its parking place | [Departure check](I4sim-parking#departure-check), make way |
| Movers wait for each other in a ring | [The wait-for graph](I4sim-planning#breaking-a-ring), in experiments only |

The remedies can be on together. If a mover still stands still, select it and read in the inspector what the detector found. One limit is known: right of way sees a first stall only after a route recovery has been tried. The [design of the standstills](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-make-way-standstills) describes the cases that remain.
