# How i4sim's movers drive by planned routes

Two movers have to cross the same spot. On the floor both routes are fine; they are only not fine at the same moment. If a route also says *when* a mover is where, one can leave a second later and neither has to brake. This page tells how i4sim makes such plans, how a mover follows one, and what happens when it cannot.

> **On its way to `main`.** Movers that drive by their plans, the switch `reservations` and snapshot version 9 are on the branch [`integration/planning-reservations`](https://github.com/SMB-M87/Kinetra-Lab/tree/integration/planning-reservations), which goes into `main` as [one train](Work-ci-gate#a-step-of-a-merge-train). On `main` only `planOnly` exists: it computes plans that nobody follows.

## Table of contents

- [Switching it on](#switching-it-on)
- [What happens in a tick](#what-happens-in-a-tick)
- [How long a mover claims its way](#how-long-a-mover-claims-its-way)
- [How a plan steers](#how-a-plan-steers)
- [When a plan is made again](#when-a-plan-is-made-again)
- [Without a plan](#without-a-plan)
- [What it gives so far](#what-it-gives-so-far)
- [Can the check fail?](#can-the-check-fail)
- [Invariants and contracts](#invariants-and-contracts)
- [Known limits](#known-limits)
- [Tests](#tests)

[How i4sim's movers plan together](I4sim-planning) · [i4sim](I4sim) · [Documentation index](Home)

## Switching it on

Only a variant in an [experiment](I4sim-tests-experiments#what-an-experiment-file-says) can do it; the debug menu has no row:

```json
{"profile": "reciprocal", "geometry": {"guaranteedAvoidance": true}, "heatmap": false,
 "planning": {"waitForGraph": true, "reservations": true}}
```

Path planning, the [wait-for graph](I4sim-planning#who-waits-for-whom) and [guaranteed avoidance](I4sim-safety#guaranteed-avoidance) have to be on. Without one of them the file is refused, and `configure_motion` throws. `planOnly` cannot go with it.

The older rules that would stop or push a mover on its reserved way rest meanwhile, whatever their own switches say: route recovery, junction and corridor traffic, predictive passing, right of way, and the timer that plans a route again. Make way and parking traffic go on.

## What happens in a tick

`Planning` ([planning.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/planning.h)) does its work just before the movers move, with Kinetra's [reservations in space and time](https://github.com/SMB-M87/Kinetra/wiki/Engine-simulation-reservations).

```mermaid
flowchart TD
    Look["Who needs a plan?"] --> First["Take the most important one"]
    First --> Plan["Plan around what the others have claimed"]
    Plan --> Claim["Claim the first seconds of the way"]
    Claim -->|"in the way of a less important mover"| First
    Claim -->|"nobody left"| Drive["The movers take a step"]
```

*Takeaway:* a mover may take the way of a less important one, which is then planned again in the same tick.

Movers with a product go first, the oldest product before the others. The planner looks for the earliest arrival over a map of the floor's cells, with extra roads around a mover at a station and straight out of a parking place.

## How long a mover claims its way

A plan runs to the goal, but claiming all of it would block everyone for a future that will change anyway. So a mover claims the next 4 seconds, up to a place where it can wait, and that place for 2.1 seconds longer. Every 2 seconds it claims anew. The claim is as wide as the mover and its braking distance, 6.7 millimeters at 400 mm/s.

A claim takes whole roads between two places. A slow mover needs more than 4 seconds for a long road, could never claim it, and would never leave. The times therefore grow together, by one factor, until the longest road a floor can have fits in. At 400 mm/s and above that factor is 1 on the five floors measured.

## How a plan steers

Through two things only: the mover gets the plan's route, and it stops at the next place where the plan waits. The avoidance keeps the last word. A wrong plan therefore costs time and never a contact.

A mover that waits for its planned departure does not wait for anybody, so it gets no arrow in the wait-for graph. A ring that closes all the same is [broken as always](I4sim-planning#breaking-a-ring).

## When a plan is made again

| Why | Column in `runs.csv` |
| --- | --- |
| The mover has a new goal | `plans_new_goal` |
| Its claim runs out, or it waits and may be able to leave sooner | `plans_extended` |
| A more important mover claimed its way, or an aisle on it closed | `plans_displaced` |
| It is half a second of driving away from where its plan has it: 200 mm at 400 mm/s | `plans_left` |
| Something else gave it another route: make way, or a heatmap switch | `plans_rerouted` |
| It had no plan, and a place came free | `plans_retried` |

The fifth is checked in every tick, for whoever changed the route. A route along the same way leaves the plan alone. Otherwise make way, which sends a mover into its parking place 2 millimeters beside the planned line, would have it planned back again and again.

## Without a plan

Sometimes there is no way. If a claim cannot be renewed, the mover keeps the part it has, up to an aisle that closed. It never drives by its plan into time it has not claimed.

A mover without any plan drives on by its ordinary route, and the avoidance keeps it off the others. Letting it stand costs waiting and gives no products.

## What it gives so far

Measured in December 2026 on five floors with thirty seeds of ten minutes, all under the guarantee. The runs with plans also had `detourClearance`, `assignment: "together"`, make way, parking traffic and the departure check. *Plain A\** is the shortest route, *HEAT A\** the default, which avoids busy places.

| Floor | Products per hour: plain A\*, HEAT A\*, plans | Seconds waiting per goal hour: plain A\*, plans | Longest standstill with plans |
| --- | --- | --- | --- |
| `test-environment` | 249, 268, 288 | 467, 32 | 1.2 s |
| `1680x960+` | 289, 282, 294 | 122, 14 | 1.1 s |
| `3840x2400` | 1033, 1005, 1085 | 112, 34 | 4.8 s |
| `4320x2400` | 285, 918, 1103 | 2506, 103 | 15.9 s |
| `8640x4800` | 2040, 2070, 2578 | 230, 53 | 24.4 s |

No run had a contact or two plans that meet, and no ring lasted longer than 0.7 seconds. One goal is missed: in 3 of the 150 runs a mover stands still for more than 10 seconds. With plain A\* that happens in 80.

On the largest floor the factory runs at 94 % of the speed it has with plain A\*, where 75 % is the goal. Over the first two minutes it is 78 %, because plain A\* slows down only when its floor fills up. The planner on `main`, which `planOnly` uses there, is slower: about 60 % over two minutes.

At 40 to 800 mm/s there was no contact and no conflict either. Waiting got worse in one place: on `test-environment` at 800 mm/s movers reach the stations sooner than those can work, and queue there.

## Can the check fail?

`planned_conflicts` counts plans that come too close to each other, and has to be 0. To show that it notices a fault, `"reservationMutation": "ignore_others"` lets the planner ignore what others have claimed. Then every run has thousands of conflicts, and movers wait far longer. They still never touch, because the avoidance holds. CTest runs a small version, `kinetra_bench_reservations_mutation`.

## Invariants and contracts

- **No two plans meet,** in place and time, except with the fault switched on.
- **A mover drives another route than its plan's for one tick at most.**
- **Plans depend on speed, acceleration and step length.** Change one of these, or the switch, and all plans are dropped and made anew in the next tick. A changed floor starts without plans too.
- **A snapshot holds the plans,** under [version 9](I4sim-changing#snapshots), so a restored run goes on exactly as the first. Only a run with the switch on is stored that way.
- **Dividing the work skips a taken station.** With `assignment: "together"`, a mover is not sent to a station where another one still stands.

## Known limits

- A mover on its way home can find its parking place shut in by parked neighbors, and waits until one leaves. Two of the three long standstills are this.
- The third is a mover with a product between two parked neighbors, with a fourth waiting right before them. There is room to turn out, but the planner has no road there.
- At 40 and 100 mm/s, in 3 of 100 runs of half an hour a ring lasted longer than a second, 5.7 at most.

## Tests

`reservation_tests.cpp` checks that movers follow their plans, that claims never overlap while aisles close, movers break down and goals change, and that a stored run goes on the same. `plan_only_tests.cpp` checks the plans themselves. `reservations.json` and `reservations-heat.json` give the table above ([the files](I4sim-tests-experiments#the-files)).

```sh
ctest --preset dev -R '^kinetra_(i4sim:|bench_reservations)'
```
