# Keeping i4sim's movers from touching

Steering avoids collisions most of the time. In a busy factory "most of the time" is not enough: two movers that brush against each other for an hour would make every other measurement worthless. So i4sim has a layer on top of the steering that makes contact impossible. There are two forms of it, and this page explains how each works and what it costs.

## Table of contents

- [The safety stop](#the-safety-stop)
- [Why all steps are shortened together](#why-all-steps-are-shortened-together)
- [What a stop tells you](#what-a-stop-tells-you)
- [Guaranteed avoidance](#guaranteed-avoidance)
- [Which one when](#which-one-when)

[i4sim](I4sim) · [Documentation index](Home)

## The safety stop

Every tick each mover has a step it wants to take. At full speed that is 2 millimeters. Before anyone moves, the *safety stop* checks all these steps. A step that would bring a mover within 0.05 millimeters of another, or across a wall, is shortened until it no longer does.

Only the part toward the obstacle is shortened. A mover that drives into a wall at an angle keeps its speed along the wall and slides on. One that heads straight for another mover stops at the gap.

The promise is: movers that do not touch at the start never touch. It is on by default, for every steering profile.

It is a brake and not a driver. It does not look for a way around, so two movers that stop in front of each other also stay there. Getting them loose is the job of the steering and of the rules for [when a mover gets stuck](I4sim-stalls).

## Why all steps are shortened together

It sounds simple: check each mover in turn and shorten its step. But suppose A and B drive toward each other. If A goes first, it sees B still standing far away and takes its whole step. B then finds A in front of its nose and stops entirely. Turn the list around and it is the other way. The order of the list, which means nothing, would decide who gets through.

So `SafetyStop::plan` handles all steps at once:

1. For each pair it computes the moment within the tick at which the two would meet. Two movers that approach each other are both shortened to that moment, by the same share.
2. A shortened step can cause a new conflict: whoever was driving behind now comes too close. So the check runs again on the shortened steps, in rounds, until nothing changes anymore.
3. A mover that still changes after 16 rounds stands still for that tick, and so does everyone it then blocks. In the runs measured so far that has not happened.

A mover that drives away in front of another keeps its whole step, and only the one behind is shortened. Otherwise a fast mover would brake the slower one it is following.

At a corner, where two walls or a wall and a mover meet, the same step can be shortened in two directions. The mover then takes the longest of what remains: the step shortened in both, or its movement along one of the two alone. That keeps a mover that slides along a wall from getting caught on the corner of the next piece of wall.

The gap to walls is 0.001 millimeters, much smaller than that between movers.

## What a stop tells you

Every time the safety stop has to act, the steering would have let two movers touch. So the stops are not only a rescue, they are also a measurement: the fewer, the better the steering.

There is a catch. A mover that stands flush against another is moved a hair toward it by rounding, tick after tick, and each time the stop cuts that hair off. Such cuts mean nothing. That is why i4sim counts two things: every cut (`safety_cuts()`), and the ones that take more than 2 millimeters per second off a mover's speed, the real stops (`safety_stops()`). The [experiments](I4sim-tests-metrics) judge the steering by the real ones.

The event log names for each stop what caused it. The strip at the bottom of the screen does not show the count; [the run report](I4sim-run-report) does.

Under reciprocal steering the safety stop costs no products and about 2 % of the computing speed. Under improved steering movers lock more often on narrow floors with it, because that profile used to get past parked neighbors by touching them. The [measurements](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-28-i4sim-no-contacts) are in the design.

## Guaranteed avoidance

The safety stop corrects the steering afterward. *Guaranteed avoidance* does it beforehand: the steering may choose only among speeds with which no contact can happen. Then there is nothing left to cut, and the safety stop switches off, whatever its own setting says.

It works only with reciprocal steering, because that already looks for a speed within limits. The guarantee adds *hard* limits to it, which are never given up:

- Two moving movers count on each other to brake.
- A parked, broken or waiting mover, and one that has [right of way](I4sim-stalls#right-of-way), counts as fixed. The other one does all the braking.
- A wall is a fixed box, and the whole of it counts, its ends and corners included. A mover keeps 2 millimeters from it, as from a neighbor.

The rules for walls and for the lines of the traffic policies shape the speed a mover would like. The hard limits have the last word, and nothing changes the speed after them.

**A trip beside a wall ends beside it.** Suppose a station's stop touches a wall. The hard limits keep the mover about 2 millimeters away, so it can never stand on the stop itself. Its trip therefore ends at the nearest spot in the same cell that the guarantee allows, and there it counts as arrived. That holds for every trip:

- A stop or a parking place keeps its own position; only the mover stands beside it. Code that asks whether a mover is at its place uses `Mover::away_from`, because comparing the two positions would say no.
- A goal set by hand moves to that spot itself. If its cell has none, the goal is refused with `GOAL REJECTED: NO ROOM FOR THE MOVER`.

The guarantee holds for movers that start far enough apart. A pair that begins closer than it allows is kept from getting closer still, and is counted in `unguarded_solves()`. A contact that happens all the same is counted and not cut, so a mistake in the guarantee shows in the numbers and is not covered up.

**Lowering FORCE under way breaks the promise.** A mover chose its speed while it could still brake hard. At 400 millimeters per second and a FORCE of 1 it needs 80 meters to stop, far more than it has. The run goes on, but movers can then touch walls and each other. The ordinary contact rules hold them there: in the runs measured they overlapped by about a millimeter at most.

It is off by default. There is no row for it in the debug menu. You turn it on as the B side of a [comparison](I4sim-comparison), or in an experiment with `"geometry": {"guaranteedAvoidance": true}`.

## Which one when

| | Safety stop | Guaranteed avoidance |
| --- | --- | --- |
| Works with | Every steering profile | Reciprocal only |
| Acts | After steering, by shortening the step | During steering, by excluding speeds |
| Default | On | Off |
| Products per hour | The reference | Not worse, a little more at most step lengths |
| Waiting | The reference | 1.5 to almost 2 times as long, because pairs brake earlier |

The figures and how they were measured are with the [guarantee check](I4sim-tests-checks#guarantee-check).

Neither promises that a mover arrives. Both keep movers from touching; a factory in which everyone stands safely still satisfies them perfectly.
