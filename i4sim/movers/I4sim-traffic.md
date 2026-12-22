# i4sim's traffic policies for narrow corridors

Two movers enter a corridor that is one mover wide, each from its own end. In the middle they meet, and there they stay. No steering can solve that, because there is no room to steer. It has to be prevented before they go in, by a traffic rule. i4sim has seven such rules, called *policies*. This page lists them and explains the ones for narrow places.

## Table of contents

- [The policies](#the-policies)
- [Junction traffic](#junction-traffic)
- [Corridor traffic](#corridor-traffic)
- [Corridor recovery](#corridor-recovery)
- [What they do not promise](#what-they-do-not-promise)

[i4sim](I4sim) · [Documentation index](Home)

## The policies

All seven are off by default. You turn them on in the debug menu under TRAFFIC, so you can compare a floor with and without. Each solves one situation:

| Policy | The situation it solves |
| --- | --- |
| Junction traffic | Two movers enter a narrow crossing at once and block each other |
| Corridor traffic | Two movers enter a one-lane corridor from both ends |
| [Predictive passing](I4sim-passing) | Two movers meet head-on on an open floor and brake in front of each other |
| [Parking traffic](I4sim-parking#parking-traffic) | A mover parks in the way of one that is about to leave |
| [Departure check](I4sim-parking#departure-check) | A mover leaves along a route that runs through a parked neighbor |
| [Make way](I4sim-stalls#make-way) | A parked mover stands in the only way through |
| [Right of way](I4sim-stalls#right-of-way) | Two movers stand nose to nose and both give way |

They share one principle: a policy decides *whether* a mover may go on, and the steering decides *how*. A policy draws a line to stop at, or names a temporary target. It never moves a mover itself, and switching a policy off never makes one jump.

A policy also leaves the task alone. The mover keeps its destination, its product and its parking place, and carries on afterward.

## Junction traffic

A *junction* here is a crossing of one-lane passages: a single cell in the shape of a T or a plus. i4sim finds them by itself when it loads a floor. At each stands a gatekeeper that lets in one mover at a time. It is Kinetra's [`TrafficGate`](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation).

```mermaid
stateDiagram-v2
    [*] --> Approaching
    Approaching --> Requesting: the junction is near on its route
    Requesting --> Waiting: no room behind it, or someone was first
    Waiting --> Requesting: next tick
    Requesting --> Admitted: oldest request with room to leave
    Admitted --> [*]: has left the junction
```

*Takeaway:* a mover gets in only when it can also get out.

**First come, first served** is the basic rule. But being first is not enough. Suppose a mover is let in, and right behind the junction another stands still. It would then block the crossing for everyone. So before anyone is let in, the *exit pocket* is checked: the space behind the junction that the mover needs to clear it completely, plus the distance it needs to brake. If that is not free, the mover waits, and the next in line may go first if its own exit is free. The first keeps its place in the line.

Once let in, a mover has that space reserved until it has left the junction, even if it gets a new goal along the way. Everyone else stops at a line in front of the zone and outside the reserved pocket. Whoever is already inside may always leave.

A mover whose goal lies in the junction itself is not let in, because it has no exit.

On screen the layer TRAFFIC ZONES outlines junctions in cyan and reserved exits in lime. `Cross wait` on the strip counts the movers that wait and the junctions that were found, `Exit` those that wait for room behind one.

## Corridor traffic

A corridor is the same idea for a longer place: a straight passage one cell wide, up to 256 cells long. The whole passage is for one mover at a time.

Not everything narrow counts. Both ends must open into free space at least three cells wide and two deep, because there a mover has to be able to wait while another comes out. Dead ends, bends and passages with side branches are left out. On the three floors of the [motion benchmark](I4sim-tests-experiments#the-motion-benchmark) that leaves no zone at all, so there these two policies change nothing. The [showcase scenes](I4sim-blueprints#showcase-scenes) are built to show them.

A waiting mover stops far enough from the entrance that the one inside can get out completely, at either end. That space is also kept free if the mover inside does not know yet where it will go.

Corridors are outlined in blue. `Lane wait` counts the waiting movers and the corridors found.

## Corridor recovery

What if two movers already face each other inside, for example because you turned the policy on too late? Then one has to go back. Corridor traffic takes care of that as well:

```mermaid
stateDiagram-v2
    [*] --> Stalled: two face each other for 0.6 s
    Stalled --> Checking: up to four ways back
    Checking --> Stalled: none is free, try again 0.6 s later
    Checking --> Retreating: the shortest free one
    Retreating --> Waiting: out of the way
    Waiting --> [*]: the other one is through
```

*Takeaway:* one mover backs out and waits, the other drives through, and both keep their goal.

There are at most four ways to do it: either mover can back out, to either side of the space in front of its entrance. Each is checked over its full length for the whole rectangle of the mover, with 2 millimeters to spare. The shortest wins; if two are equally short, the mover with the higher number goes back.

The mover that passes waits until the other has left. The one that backed out waits until the corridor is empty. If one of them gets a new goal, the recovery ends at once.

`Retreat` on the strip counts these recoveries, and the layer RETREAT TARGETS shows where the mover is backing to.

## What they do not promise

- **A mover that stands still inside a zone blocks it.** There is no time limit after which the gatekeeper lets someone else in, because then two would be inside.
- **Recovery is for exactly two movers.** With three or more facing each other nothing is tried.
- **The exit is reserved, not the road beyond.** A mover can leave a junction and get stuck one cell further on.
- **A place to retreat to is checked when it is chosen.** Someone who drives into it afterward still causes a delay.

So these policies make a deadlock at narrow places much rarer. They do not prove that every mover arrives.

The code is in [traffic.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/traffic.h), the zones themselves are found in [floor_plan.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/floor_plan.h).
