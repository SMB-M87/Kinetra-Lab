# How i4sim's movers plan together

Each mover finds its own way and steps around whoever it meets. That goes well until four movers wait for each other in a ring, and nobody is the one to give way. This page tells how the factory can look at all its movers at once: who waits for whom, who has to step aside, and which routes would never meet. All of it is off by default and still being weighed.

## Table of contents

- [Why looking ahead alone is not enough](#why-looking-ahead-alone-is-not-enough)
- [The switches](#the-switches)
- [Who waits for whom](#who-waits-for-whom)
- [Breaking a ring](#breaking-a-ring)
- [Opening a seal](#opening-a-seal)
- [A detour for the real shape](#a-detour-for-the-real-shape)
- [Routes planned in time](#routes-planned-in-time)
- [What it gives so far](#what-it-gives-so-far)
- [Invariants and contracts](#invariants-and-contracts)
- [Known limits](#known-limits)
- [Tests](#tests)

[Driving by planned routes](I4sim-planning-routes) · [When a mover gets stuck](I4sim-stalls) · [i4sim](I4sim) · [Documentation index](Home)

## Why looking ahead alone is not enough

With [guaranteed avoidance](I4sim-safety#guaranteed-avoidance) movers never touch, but they brake for each other early. Then a *cycle* can form: A waits for B, B for C, and C for A. Each of them looks like a mover that waits politely. The [older remedies](I4sim-stalls) act only when a timer runs out, and in the worst run measured a mover stood still for 332 seconds.

The other trap is a *seal*. A parked mover, with no reason to leave, shuts others in.

## The switches

You turn them on in the `planning` object of a variant in an [experiment](I4sim-tests-experiments#what-an-experiment-file-says). The debug menu has no row for them.

| Key | What it does | Default |
| --- | --- | --- |
| `waitForGraph` | Finds cycles and seals in every tick, and makes a mover step aside | `false` |
| `detourClearance` | Plans a detour for the mover's box, not for a circle | `false` |
| `assignment` | `"together"` divides [the work over all free movers at once](I4sim-production#all-orders-at-once) | `"nearest"` |
| `planOnly` | Computes [routes in space and time](#routes-planned-in-time) that nobody follows | `false` |
| `reservations` | Lets movers [drive by those routes](I4sim-planning-routes) | `false` |
| `demandParking` | Lets movers share [their parking places](I4sim-parking-demand) | `false` |

All but `planOnly` are `PlanningSettings` in [model.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/model.h). `planOnly` exists only in the experiment tool.

**Turn `reservations` on together with `demandParking`.** Alone it is not refused, but it is not supported: a mover can be [shut out of its parking place](I4sim-planning-routes#known-limits) for more than a minute. `shipped_settings_tests.cpp` checks that no default, bundled floor, scene, menu row or comparison turns it on alone. It does not try a press of STEP from 800 steps per second.

## Who waits for whom

A mover counts as waiting when it has a goal and stands still more than 10 mm from it. With planned routes it also counts closer by, if a mover sent by hand is in its way. `Simulation::wait_graph()` then draws an arrow from it to everyone who holds it up: the nearest mover on the next stretch of its route, a neighbor that its steering brakes for, the one that has the junction or corridor, or its partner in a passing.

Follow the arrows and you know what a wait is really about. They run in a ring, or they end at a mover that is being served, is on its way, or is parked. Kinetra's [`WaitForGraph`](https://github.com/SMB-M87/Kinetra/wiki/Engine-simulation-fleet#who-waits-for-whom) finds the rings. Asking for the graph changes nothing in the run, so every experiment uses it to [count the causes of waiting](I4sim-tests-metrics#what-a-wait-is-behind), with the switches off too.

## Breaking a ring

With `waitForGraph` on, one mover of the ring *yields* in the tick in which the ring closes. It drives to a free spot nearby, the *refuge*, lets the other pass, and goes on. Its goal and its product stay its own, so production notices nothing.

```mermaid
stateDiagram-v2
    [*] --> Open: the ring closes
    Open --> Yielding: a refuge is found
    Open --> Open: nothing found, wider search after 0.15 s
    Yielding --> Open: nobody got any further
    Yielding --> [*]: the movers drive on
    Open --> Resting: six remedies without progress
    Resting --> Open: 2.4 s, each time longer
```

*Takeaway:* a ring counts as solved when its movers get further, not when somebody has stepped aside.

Each round tries another kind of way, and from the third round on the refuge may lie anywhere on the floor. A mover looks at 32 ways per search at most and goes on in the next round, so that no tick takes long. The rest after six remedies, at most 38.4 seconds, gives the other policies a turn.

If the mover that is let pass meets yet another one, that one may yield to it as well. More than two at a time never do.

## Opening a seal

When the arrows end at a free mover that stands parked, the graph names it, and that mover [makes way](I4sim-stalls#make-way). This works with MAKE WAY off too. MAKE WAY by itself asks the nearest parked mover on the route, which is not always the one that holds the others.

With parking traffic on, the mover stays at its refuge as long as its parking place is taken. Otherwise it would drive straight back into the crowd it had just left.

## A detour for the real shape

[Route recovery](I4sim-stalls#route-recovery) plans a detour for a circle around the mover, while the check that sends it to the next point uses its real box. So a mover could stop halfway, at a corner it was not allowed to pass. `detourClearance` uses the box for both. It is meant to run together with the guarantee.

## Routes planned in time

Better than solving a ring is never getting into one. For that a route has to say *when* a mover is where. `Planning` makes such a plan for each mover, around the plans of the others, and claims the first seconds of it. `planOnly` runs it beside the factory, where nobody follows the plans, to measure whether they are sound and what they cost. With `reservations` the movers drive by them.

[How i4sim's movers drive by planned routes](I4sim-planning-routes) tells how a plan is made and followed, and what it gives.

## What it gives so far

Measured in December 2026 under the guarantee, on five floors with thirty seeds of ten minutes. There was no contact in any run.

| Added | Against | Products per hour | What else |
| --- | --- | --- | --- |
| `waitForGraph` and `detourClearance` | Every traffic policy | +0.6 % [+0.3, +1.0] | 39 % less waiting; longest standstill from 332 to 11.4 s |
| `assignment: "together"` | The row above | +2.8 % [+2.5, +3.1] | 7.5 % more products per kilometer driven empty |

The goals are a standstill of at most 10 seconds and a ring of at most 1 second, in *every* run. Both are just missed: with `waitForGraph` and `detourClearance` each in 2 of the 150 runs.

What driving by planned routes adds is [on its own page](I4sim-planning-routes#what-it-gives-so-far). Whether everything together can become the default is the question of the [default check](I4sim-tests-checks#default-check).

## Invariants and contracts

- **Off is off.** With every switch at its default a run equals one without this code, and so does its snapshot.
- **A yield is not a goal.** A yielding mover keeps `destination` and `goal_source`; where it drives is in `Fleet::yields`. Code that asks where a mover is heading has to look there too.
- **A mover held by the operator is never asked** and waits for nobody.
- **A yield ends when the mover gets a new goal,** when the aisle on its way closes, or when you switch `waitForGraph` off.
- **A changed floor starts anew.** Waits, yields and the last division of the work are dropped, and are found again in the next tick.
- **A snapshot holds all of it,** in a [version of its own](I4sim-changing#snapshots).
- **`PlanningMetrics` watches one simulation.** Call `start` first; another simulation, or a limit that is not positive, throws `std::invalid_argument`.

## Known limits

- On a very tight floor movers can still block each other for good.
- A mover that you sent to a place away from its parking place never makes way, so it can seal a lane.
- Why a few standstills last longer than 10 seconds with `together` is not known yet.

## Tests

`planning_tests.cpp` sets up pairs, rings and seals on small floors and requires that every mover reaches its own goal, also after a snapshot or a change of the floor halfway. `assignment_tests.cpp` compares the division of work with every other possible one.

```sh
ctest --preset dev -R '^kinetra_i4sim:'
```
