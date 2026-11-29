# i4sim: enclosed parking places and queue departures

Status: draft · Branch: `fix/i4sim-sealed-queue-head` · Related: [roadmap item *MAS stops producing in a long run*](../roadmap.md#later), [tick rates, step 1](2026-11-27-tick-rates.md#verification), [no contacts, open points](2026-11-28-i4sim-no-contacts.md#open-points)

In million-tick runs `MAS-demonstrator` stopped producing for good after about 110,000 ticks. A replay shows a circular wait, not a contact: the mover whose product heads Kuka's queue stands at an inner place of the parking block, and the neighbors around it, one of them the mover of the next product in that queue, close it in. This change keeps movers with a product out of enclosed parking places, sends outer movers first, and lets a queue head leave along a route around the movers that stand still.

## Table of contents

- [Problem](#problem)
- [Goals and non-goals](#goals-and-non-goals)
- [Decisions](#decisions)
- [Design](#design)
- [Affected areas](#affected-areas)
- [Test plan](#test-plan)
- [Review](#review)
- [Verification](#verification)
- [Pull request](#pull-request)
- [Open points](#open-points)

[Directory guide](README.md) · [Project overview](../../README.md) · [Documentation index](../README.md)

## Problem

Measured on Lab `ac73918` with Kinetra `54a9e81`, Release, `kinetra_i4sim_motion_benchmark --blueprint labs/i4sim/tests/test-environment.json --ticks 1000000`, default motion (Improved, heatmap A*, SAFETY STOP, no recovery or traffic policy): seed 42 completed 44 products, the last at tick 128,008; seed 915839214 completed 39, the last at tick 109,454. Both end in the same state:

- Mover 0 (`APM4220_1`) stands at its parking place (1021.5, 61.5), the top left place of the 4 × 2 parking block. The forbidden zone `A0-3` lies to its left and the floor's border above it; mover 1 stands 5 mm to its right and mover 4 5 mm below it. Its product heads Kuka's queue; it drives toward Kuka and makes no progress, its stall pushed back by mover 4.
- Mover 4 (`APM4220_5`) carries the queue's second product and waits at its own parking place, which `Goals::holding_position` prefers (`labs/i4sim/src/simulation/goals.cpp:30`), directly below mover 0.
- Kuka's queue holds the maximum of two products, so every new product waits for a producer and no free mover is ever allocated: movers 1 and 4 never move, and mover 0 never leaves.

A trace of movers 0 and 4 shows how it starts: a mover allocated to a product drives off toward Kuka, its product is not at the head, so `Production::approach` sends it to its holding place one tick later, its own parking place, and it parks again. With every other mover in the policy matrix the same floor locks too (1,000,000 ticks, products of seeds 42 and 915839214): `--recovery` 15 and 10, `--departure-check` 15 and 18, Reciprocal 10 and 16, `--make-way` 240 and 39.

Prototyping a remedy found two more ways the same pocket stops the factory:

- With `--recovery`, mover 0 heads the queue while movers 1 and 4 are parked without a product; nothing moves them, because the full queue stops allocation.
- A queue head at an outer place, mover 5, leaves its parking place on the plain grid route, diagonally toward the producer. It steers into the corner of mover 4 beside it, and SAFETY STOP cuts each move short, so it never slides past. A newly allocated mover leaves on a route refined around stationary movers (`plan_route` with `require_departure`); a queue head does so only with DEPARTURE CHECK.

## Goals and non-goals

Goals:

- `MAS-demonstrator` keeps producing to the end of a million-tick run with both seeds, under the default motion and under each single policy the benchmark offers.
- No mode of the standard sweep produces fewer products or touches where it did not; long runs on the four smaller floors produce at least as much.

Non-goals:

- Head-on standstills at a producer, between the mover that leaves its processing place and the one that arrives: [*Unlock i4sim head-on standstills*](../roadmap.md#next), which another branch handles in Kinetra.
- The experimental RVO profile on `MAS-demonstrator`, which completes 2 products in a million ticks before and after this change.
- Parking by recipe demand ([*Park i4sim movers near recipe demand*](../roadmap.md#later)).

## Decisions

| Decision | Choice | Why |
| --- | --- | --- |
| Scope | Fix the lock of the roadmap item; deploy outer movers first, and let a mover with a product wait toward its producer instead of at an enclosed parking place (the user, 2026-11-29) | The user chose the smallest scope, with the remark that enclosed movers should not be deployed and that a deployed mover should not wait in its parking place |
| The queue hand-over the user chose | Left out: measured redundant | A stalled head that hands its turn to a waiting neighbor fixed the observed lock, but once the three rules below were in place it changed no result on `MAS-demonstrator` in any configuration. Unrestricted it cost 2 to 6% on the large floors; restricted to touching neighbors, 12% on `3840x2400` in 500,000-tick runs under Improved |
| Outer movers first | Soft: an enclosed mover counts one mover length (`mover_max_extent`) farther | Strictly last cost 7% of the products on `8640x4800` under Reciprocal with traffic, where outer movers stood much farther away; at 120 to 480 mm the floor gained and `MAS-demonstrator` kept the benefit |
| Where an enclosed mover with a product waits | The cell search of `holding_position`, which already keeps clear of movers, their goals and processing cells, and now also of the producer's processing goal | The nearest free cell stood on the arriving head's last metres (cell (3,2) under Kuka's goal); two mover lengths beyond touching brought RVO on `1680x960+` from 94 to 140 products against 152 on `main`, where 10 mm left 94 |
| Departure route of a queue head | A route refined around stationary movers whenever one exists, with or without DEPARTURE CHECK; the plain route otherwise | DEPARTURE CHECK already does this, with a wait; without the wait it changes nothing when no refined route exists, and the long sweep gained 7 to 135% per floor |

## Design

```mermaid
flowchart TD
    Start["Simulation construction"] --> Enclosed["Fleet::enclosed per mover:<br/>no clearance route to any processing goal<br/>with every other mover parked"]
    Enclosed --> Allocate["allocate_mover: an enclosed mover<br/>counts one mover length farther"]
    Enclosed --> Hold["holding_position: a mover with a product<br/>never waits at an enclosed parking place,<br/>and waits clear of the processing goal"]
    Head["approach: the product heads the queue"] --> Depart["departure_route: a route refined around<br/>stationary movers when one exists"]
```

*Takeaway:* the parking block itself decides which places are enclosed, once; the two production rules keep a mover with a product out of them, and a mover that leaves a parking row steers around its parked neighbors.

- **Enclosed parking places.** `enclosed()` in `routing.cpp` asks `clearance_route` for a route from the mover's position to each producer's processing goal, around every other mover where it stands. At construction every mover stands at its parking place, so `SimulationCore` records the answer in `Fleet::enclosed`. On `MAS-demonstrator` movers 0, 1 and 2, the top row but its right end, are enclosed. A floor without producers has none.
- **Allocation.** `Production::allocate_mover` adds `mover_max_extent` to the distance of an enclosed candidate. An outer mover goes first unless an enclosed one stands more than a mover length nearer; the rest of the scan, the nearest first with a departure route, is unchanged.
- **Holding.** `Goals::holding_position` skips the own parking place of a mover that carries a product and parks at an enclosed place, and for a mover with a product keeps every candidate cell clear of `target`, the producer's processing goal, by `length(half_extents + max_half) + 2 * mover_max_extent`. A mover without a product, as for parking traffic's staging places, holds as before.
- **Departure.** `Production::departure_route` gives an idle queue head the refined route of `plan_route(..., true)` also without DEPARTURE CHECK; when that is empty, the caller plans the plain route at once. With the check nothing changes.

## Affected areas

- `labs/i4sim/include/i4sim/simulation/detail/fleet.h`, `routing.h`, `goals.h`, `production.h`; `labs/i4sim/src/simulation/routing.cpp`, `simulation_core.cpp`, `goals.cpp`, `production.cpp`.
- `labs/i4sim/include/i4sim/simulation/simulation.h`: the contract of `MotionSettings::departure_check`.
- Tests: `labs/i4sim/tests/simulation_tests.cpp`, the recorded lines of `golden_tests.cpp` and `pressure_tests.cpp` where the runs change, `labs/i4sim/tests/README.md`.
- Docs: `labs/i4sim/README.md`, `docs/roadmap.md`.

## Test plan

| Goal or risk | Check |
| --- | --- |
| Enclosed places are the ones the floor shuts in | New case: on `test-environment` movers 0, 1 and 2 are enclosed and the other eight are not; no mover of a floor without producers is |
| A mover with a product does not wait at an enclosed parking place | New case: a queued second product's mover at an enclosed place is sent to a cell clear of the processing goal; an outer mover still waits at its own parking place |
| Outer movers first | New case: with an outer and an enclosed free mover at about the same distance, the outer one is allocated |
| A queue head leaves on a refined route without DEPARTURE CHECK | New case: a parked head beside a parked neighbor gets the refined departure, not the plain route |
| Production does not stop on `MAS-demonstrator` | New case in the contact suite (label `soak`): both seeds keep completing products between tick 150,000 and 200,000 |
| Existing behavior | The i4sim suites; golden and pressure lines that change are recorded again, with the reason in the commit |
| Throughput and contacts on every floor | The standard sweep against `main`, and a 500,000-tick sweep of five modes on four floors |

The level is Targeted for the logic (`kinetra_i4sim_*`), and Full for the pull request.

## Review

Not yet.

## Verification

Not yet run on the final implementation.

## Pull request

Not yet written.

## Open points

- Head-on standstills at a producer remain: with `--recovery` seed 915839214 stops at 143 products after tick 380,573, movers 8 and 10 nose to nose at Kuka (*Unlock i4sim head-on standstills*).
