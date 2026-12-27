# How i4sim's movers share their parking places

A mover comes home, and its neighbors stand parked in front of its place. A little further a place is empty, because its owner is away at a station. Why wait on the floor? This page tells how movers can share their places, how each chooses one, and what that gives.

> **On its way to `main`.** The switch `demandParking` is on the branch [`integration/planning-reservations`](https://github.com/SMB-M87/Kinetra-Lab/tree/integration/planning-reservations), which goes into `main` as [one train](Work-ci-gate#a-step-of-a-merge-train). It is off by default, and only an [experiment](I4sim-planning#the-switches) can turn it on.

## Table of contents

- [Swapping places](#swapping-places)
- [Which place a mover takes](#which-place-a-mover-takes)
- [When every place is shut](#when-every-place-is-shut)
- [What it gives](#what-it-gives)
- [Invariants and contracts](#invariants-and-contracts)
- [Known limits](#known-limits)
- [Tests](#tests)

[Parking and leaving](I4sim-parking) · [Driving by planned routes](I4sim-planning-routes) · [i4sim](I4sim) · [Documentation index](Home)

## Swapping places

With `demandParking` on, a mover takes the empty place, and the owner gets the mover's own in return. Only movers of the same size swap. The owner has to be away, and one that is on its way home keeps its place. So every mover has exactly one place at any moment, and no place is given out twice.

A mover chooses a place at three moments:

- when it finishes a product;
- when it has to wait with a product until its station is free;
- when it is on its way home without one and finds its place shut. It looks every half second.

It works with and without [planned routes](I4sim-planning-routes). The figures below are with them.

## Which place a mover takes

The one that costs least, counted in millimeters:

- the way there;
- the average distance to its next work: the station it waits for, or the stations where a product can begin;
- three mover lengths for each neighbor within 20 millimeters. Without this part the largest floor made fewer products than with own places.

An [enclosed place](I4sim-parking#shut-in-by-the-neighbors) comes last, and a mover with a product never takes one.

The chosen place can turn out to be no good for waiting, for example because it lies right beside the station. A mover with a product then goes to a [holding place](I4sim-parking#waiting-for-a-producer), as it would without the switch. Passing over such places from the start cost products.

With planned routes, a mover that waits parked with a product claims its place without an end once it has stood there for as long as [one claim](I4sim-planning-routes#how-long-a-mover-claims-its-way) lasts. Otherwise a neighbor it shuts in would keep expecting it to leave, and never look for another way.

## When every place is shut

Sometimes the only empty places lie behind parked movers. Then somebody moves up: the nearest parked mover without work that can drive into the shut place does so, and leaves its own to the one outside.

A closed aisle or a new wall can also cut a mover off from its place. It then looks for another even while it stands still, and goes on to its own when the way opens. Two movers cut off on each other's side exchange. A broken mover and one you sent somewhere do not look.

## What it gives

Measured on 27 December 2026 with `demand-parking.json`: five floors, thirty seeds of ten minutes, all with planned routes.

| Floor | Products per hour: own places, shared | Seconds waiting per goal hour: own, shared | Longest standstill: own, shared |
| --- | --- | --- | --- |
| `test-environment` | 288, 288 | 31.7, 34.3 | 1.2, 0.9 s |
| `1680x960+` | 294, 299 | 13.8, 7.1 | 1.1, 0.4 s |
| `3840x2400` | 1084, 1092 | 32.2, 32.6 | 4.4, 4.8 s |
| `4320x2400` | 1102, 1115 | 98.8, 88.9 | 10.4, 8.4 s |
| `8640x4800` | 2568, 2559 | 47.7, 48.8 | 90.8, 8.8 s |

With shared places no mover stood still for more than 10 seconds and no [ring of waiting movers](I4sim-planning#why-looking-ahead-alone-is-not-enough) lasted longer than 1 second, though one came to 0.94. There was no contact, no two plans met, and products stayed within the margin of 1 % on every floor. What it does to the speed of the factory is [with the planned routes](I4sim-planning-routes#what-it-gives-so-far).

In the two long runs in which a free mover once waited 89 and 150 seconds for its place (`planning-shut-in.json`), none stands still for more than 0.9 seconds.

**Whether waiting got worse is undecided on three floors.** The goal is no more waiting than with own places. `1680x960+` and `4320x2400` wait less. On the others the seeds differ too much to tell: on `8640x4800` it is +2.4 %, with an interval from -1.7 to +6.5 %.

## Invariants and contracts

- **The movers share out the places of the floor,** one each, at every moment. A snapshot in which they do not is refused.
- **`Mover::parking` changes during a run.** Build something per place from `start_place`, or a restored run may choose the other of two equal ways.
- **Switch it off, and every mover gets its start place back.**
- **On a [changed floor](I4sim-floor-change)** movers keep the places that are left, and the others share the rest. A wall on a start place is refused, whoever parks there.
- **A snapshot holds who has which place,** under [version 10](I4sim-changing#snapshots).

## Known limits

- **A mover can still be shut out.** No run above shows it for more than 10 seconds, but the rules leave two cases. A mover that drives to its place with a product looks for another only when it is cut off. And one without a product may find no other place within reach, while those in front carry a product, are broken, were sent there by hand or have another size.
- **On its way home a mover looks only at who stands in front of its place.** In an earlier version of the same day, one of 450 runs on other seeds had a mover that stood 11.1 seconds, because others were still on their way to the places beside its own.
- **At other speeds movers stand longer.** Of 50 runs of half an hour, 13 had a mover that stood over 10 seconds at 100 mm/s, 22 seconds at most, and 33 at 40 mm/s, 61.6 at most. A ring lasted up to 1.5 and 5.5 seconds there. At 40 mm/s a claim lasts ten times as long, so standing for 10 to 20 seconds is ordinary.

## Tests

`parking_tests.cpp` checks the rules on small halls and real floors, and `parking_by_demand_tests.cpp` adds goals by hand, breakdowns, closed aisles, new walls and restored runs. `demand-parking.json` gives the table above ([the files](I4sim-tests-experiments#the-files)).

```sh
ctest --preset dev -R '^kinetra_i4sim:'
```
