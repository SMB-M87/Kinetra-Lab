# i4sim: enclosed parking places and queue departures

Status: implemented · Branch: `fix/i4sim-sealed-queue-head` · Related: roadmap items *MAS stops producing in a long run* and *Improved beside parked neighbors under SAFETY STOP*, both closed here; [tick rates, step 1](2026-11-27-tick-rates.md#verification), [no contacts, open points](2026-11-28-i4sim-no-contacts.md#open-points)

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

Measured on Lab `ac73918` with Kinetra `54a9e81`, Release, `kinetra_i4sim_motion_benchmark --blueprint labs/i4sim/tests/test-environment.json --ticks 1000000`, default motion (Improved, heatmap A*, SAFETY STOP, no recovery or traffic policy). Seed 42 completed 44 products, the last at tick 128,008. Seed 915839214 completed 39, the last at tick 109,454. Both end in the same state:

- Mover 0 (`APM4220_1`) stands at its parking place (1021.5, 61.5), the top left place of the 4 × 2 parking block. The forbidden zone `A0-3` lies to its west and the floor's border to its north; mover 1 stands 5 mm to its east and mover 4 5 mm to its south. Its product heads Kuka's queue. It drives toward Kuka and makes no progress; its stall is `pushed_back` by mover 4.
- Mover 4 (`APM4220_5`) carries the queue's second product and waits at its own parking place, directly below mover 0, because `Goals::holding_position` prefers that place (`labs/i4sim/src/simulation/goals.cpp:30`).
- Kuka's queue holds its maximum of two products. Every new product therefore waits for a producer, and no free mover is ever allocated: movers 1 and 4 never move, and mover 0 never leaves.

A trace of movers 0 and 4 shows how it starts. A mover allocated to a product drives off toward Kuka. Its product is not at the head, so one tick later `Production::approach` sends it to its holding place, its own parking place, and it parks again. Each single policy of the benchmark locks the same floor too (1,000,000 ticks, products for seeds 42 and 915839214): `--recovery` 15 and 10, `--departure-check` 15 and 18, Reciprocal 10 and 16, `--make-way` 240 and 39.

Prototyping a remedy found two more ways the same pocket stops the factory:

- With `--recovery`, mover 0 heads the queue while movers 1 and 4 are parked without a product. Nothing moves them, because the full queue stops allocation.
- A queue head at an outer place, mover 5, leaves its parking place on the plain grid route, diagonally toward the producer. It steers into the corner of mover 4 beside it, and SAFETY STOP cuts each move short, so it never slides past (seed 915839214, from tick 184,466). A newly allocated mover leaves on a route refined around stationary movers (`plan_route` with `require_departure`). Until now a queue head did so only with DEPARTURE CHECK.

## Goals and non-goals

Goals:

- `MAS-demonstrator` keeps producing to the end of a million-tick run with both seeds, under the default motion and under each single policy the benchmark offers.
- No mode of the standard sweep produces fewer products, or touches where it did not; long runs on the four smaller floors produce at least as much.

Non-goals:

- Head-on standstills at a producer between the mover that leaves its processing place and the one that arrives. Under Reciprocal, Lab #190 gives one of them RIGHT OF WAY; the case under Improved with recovery is an [open point](#open-points).
- The experimental RVO profile on `MAS-demonstrator`, which completes 2 products in a million ticks before and after this change.
- Parking by recipe demand ([*Park i4sim movers near recipe demand*](../roadmap.md#later)).

## Decisions

| Decision | Choice | Why |
| --- | --- | --- |
| Scope | Fix the lock of the roadmap item. Deploy outer movers first, and let a mover with a product wait toward its producer instead of at an enclosed parking place (the user, 2026-11-29) | The user chose the smallest scope, with the remark that enclosed movers should not be deployed and that a deployed mover should not wait in its parking place |
| The queue hand-over the user chose | Left out, because it measured redundant | A stalled head that handed its turn to a waiting neighbor fixed the observed lock. With the three rules below in place, it changed no result on `MAS-demonstrator` in any configuration. Unrestricted, it cost 2 to 6% on the large floors. Restricted to touching neighbors, it cost 12% on `3840x2400` in 500,000-tick runs under Improved |
| Outer movers first | Soft: an enclosed mover counts one mover length (`mover_max_extent`) farther | Strictly last cost 7% of the products on `8640x4800` under Reciprocal with traffic, where the outer movers stood much farther away. At 120 to 480 mm that floor gained, and `MAS-demonstrator` kept the benefit |
| Where an enclosed mover with a product waits | The cell search of `holding_position`, which already keeps clear of movers, their goals and processing cells. It now also keeps clear of the producer's processing goal | The nearest free cell stood on the arriving head's last metres (cell (3,2) under Kuka's goal). Two mover lengths beyond touching brought RVO on `1680x960+` from 94 to 140 products, against 152 on `main`; 10 mm left it at 94 |
| Departure route of a queue head | A route refined around stationary movers whenever one exists, with or without DEPARTURE CHECK; the plain route otherwise | DEPARTURE CHECK already does this, with a wait. Without the wait, nothing changes when no refined route exists, and the long sweep gained 7 to 123% per floor. Without this rule, seed 915839214 locks at tick 184,466 (66 products) |

## Design

```mermaid
flowchart TD
    Start["Simulation construction"] --> Enclosed["Fleet::enclosed per mover:<br/>no clearance route to any processing goal<br/>with every other mover parked"]
    Enclosed --> Allocate["allocate_mover: an enclosed mover<br/>counts one mover length farther"]
    Enclosed --> Hold["holding_position: a mover with a product<br/>never waits at an enclosed parking place,<br/>and waits clear of the processing goal"]
    Head["approach: the product heads the queue"] --> Depart["departure_route: a route refined around<br/>stationary movers when one exists"]
```

*Takeaway:* the parking block itself decides, once, which places are enclosed. The two production rules keep a mover with a product out of them, and a mover that leaves a parking row steers around its parked neighbors.

- **Enclosed parking places.** `enclosed()` in `routing.cpp` asks `clearance_route` for a route from the mover's position to each producer's processing goal, around every other mover where it stands. At construction every mover stands at its parking place, so `SimulationCore` records the answer in `Fleet::enclosed`; `Fleet::parks_enclosed()` reads it, false for a fleet a test assembles without it. On `MAS-demonstrator` movers 0, 1 and 2, the top row but its east end, are enclosed. A floor without producers has no enclosed place.
- **Allocation.** `Production::allocate_mover` adds `mover_max_extent` to the distance of an enclosed candidate. An outer mover goes first unless an enclosed one stands more than a mover length nearer. The rest of the scan (nearest first, with a departure route) is unchanged.
- **Holding.** `Goals::holding_position` skips the own parking place when the mover carries a product and parks at an enclosed place. For a mover with a product, every candidate cell also keeps clear of `target`, the producer's processing goal, by `length(half_extents + max_half) + 2 * mover_max_extent`. A mover without a product holds as before, as at parking traffic's staging places.
- **Departure.** `Production::departure_route` gives an idle queue head the refined route of `plan_route(..., true)` also without DEPARTURE CHECK. When that route is empty, the caller plans the plain route at once. With the check, nothing changes.

## Affected areas

- `labs/i4sim/include/i4sim/simulation/detail/fleet.h`, `routing.h`, `goals.h`, `production.h`; `labs/i4sim/src/simulation/routing.cpp`, `simulation_core.cpp`, `goals.cpp`, `production.cpp`.
- `labs/i4sim/include/i4sim/simulation/simulation.h`: the contract of `MotionSettings::departure_check`.
- Tests: `labs/i4sim/tests/simulation_tests.cpp`, `contact_tests.cpp`, the recorded lines of `golden_tests.cpp`.
- Docs: `labs/i4sim/README.md` (*Waiting for a producer*, *Departure check*), `labs/i4sim/tests/README.md`, `docs/factory-simulation-architecture.md`, `docs/roadmap.md`.

## Test plan

| Goal or risk | Check |
| --- | --- |
| Enclosed places are the ones the floor shuts in | New case: on `test-environment` movers 0, 1 and 2 are enclosed and the other eight are not; without goals none is |
| A mover with a product does not wait at an enclosed parking place | New case: the enclosed mover 0 with a product holds at a cell clear of Kuka's goal and of processing cells; the outer mover 4 with a product, and both without one, hold at their parking places |
| Outer movers first | New case: an enclosed free mover about 100 mm nearer loses to an outer one; about 230 mm nearer, it wins |
| A queue head leaves on a refined route without DEPARTURE CHECK | The long-run case below, which fails with the rule removed (mutation); the recorded `1680x960+` departure now touches in none of its four runs |
| Production does not stop on `MAS-demonstrator` | New case in the contact suite (label `soak`): both seeds complete at least 60 products by tick 200,000 and at least 10 more by tick 250,000 |
| Existing behavior | The i4sim suites. Golden lines that change are recorded again, and the replays of recorded situations that this change removes move to runs that still show them, with the reason in each case |
| Throughput and contacts on every floor | The standard sweep against `main`, a 2,500-second sweep of five modes on four floors, and `sweeps/head-on.json` |

The level is Targeted for the logic (`kinetra_i4sim_*`), and Full for the pull request.

## Review

The author's review of the branch diff against `origin/main`, with the [workflow checklist](../../external/Kinetra/docs/workflow.md#6-review):

- **A test that proved nothing.** A fixture with a mover leaving a parking corner past one parked neighbor passed on `main` as well, in three layouts: the plain route did not run into the neighbor there. It was removed, and the rule is covered by the long-run case, which fails when the rule is removed.
- **Replays of situations that no longer occur.** Five cases replayed seeded situations that the new rules remove: a squeezed departure, a pushed-back stall, two make-way trips and default motion touching on `test-environment`. Each moved to a run that still shows its situation, found by a search over seeds, and says so in its comment. The pushed-back stall ends in 284 ticks under RIGHT OF WAY, against 200 for the old recording, so the case now requires one right-of-way window, 480 ticks.
- **A lower threshold.** Parking traffic on `test-environment`, seed 42, completes 14 products by its 50,000-tick checkpoint instead of 15; the case accepts 14. Over the standard sweep, Reciprocal with traffic gains 2.9%.
- **A fleet without the flag.** Tests assemble `detail::Fleet` by hand. `Fleet::parks_enclosed()` treats a missing entry as not enclosed, so those fleets keep their old behavior and read no memory out of range.
- **Conflicts with the work of other sessions.** Lab #189 (the physical time step) and #190 (head-on standstills, with Kinetra#92) merged while this branch was open. `main` was merged in, with conflicts in `production.cpp`, `simulation_core.cpp`, `simulation.h` and three pages, and everything was measured again on the merged head.

## Verification

On Lab `7e4609c` and later (main `4b30ab5` merged in, Kinetra `f216745`), Release on the cloud machine, against a build of `origin/main` `4b30ab5`:

- `kinetra_i4sim_motion_benchmark --blueprint labs/i4sim/tests/test-environment.json --ticks 1000000`, products and movers stuck at the end, seeds 42 and 915839214:

  | Policy | `main` | Branch |
  | --- | --- | --- |
  | default | 44 (1), 39 (1) | 377 (0), 380 (0) |
  | `--recovery` | 15 (1), 10 (1) | 374 (0), 143 (2) |
  | `--profile reciprocal` | 10 (1), 16 (1) | 363 (0), 359 (0) |
  | `--departure-check` | 15 (1), 18 (1) | 379 (0), 381 (0) |
  | `--make-way` | 240 (1), 39 (1) | 377 (0), 380 (1) |
  | `--profile original` | | 384 (0), 383 (0) |
  | `--predictive-passing` | | 383 (0), 376 (0) |

  `--recovery` with seed 915839214 stops at tick 380,573 in a head-on standstill at Kuka ([open points](#open-points)).
- Standard sweep, `kinetra_i4sim_sweep labs/i4sim/sweeps/standard.json` (400 runs of 250 s): products per mode +2.4% (Reciprocal with recovery, MAKE WAY and RIGHT OF WAY) to +8.9% (Improved), every mode up; per floor +1.5% (`3840x2400`) to +15.1% (`test-environment`). Movers stuck at the end 195 → 133. No contact in any mode with SAFETY STOP. Without SAFETY STOP, contacts 7,415 → 7,439 in all, shifted between the floors (`test-environment` 918 → 75, `1680x960+` 1,214 → 3, `8640x4800` 5,060 → 7,006). Two runs fell below 80% of `main`: RVO on `1680x960+`, seeds 7 and 8, 17 → 11 and 16 → 11.
- Long sweep: five modes (Improved, Improved with passing, Reciprocal, Reciprocal with traffic, Reciprocal with recovery, MAKE WAY and RIGHT OF WAY) on `test-environment`, `1680x960+`, `3840x2400` and `4320x2400`, seeds 1 to 10, 2,500 s (500,000 steps) each, 200 runs: products per floor +123% (`test-environment`, 4,094 → 9,116), +63% (`1680x960+`), +6.5% (`3840x2400`), +6.6% (`4320x2400`); movers stuck at the end 101 → 27; no contact. Under Improved the tight floors went from 27.0 to 192.0 products per run (`1680x960+`) and from 24.7 to 187.2 (`test-environment`). One run fell below 80%: Reciprocal with recovery, MAKE WAY and RIGHT OF WAY on `test-environment`, seed 10, 183 → 146.
- Improved with and without SAFETY STOP, 1,500 s on the two tight floors, seeds 1 to 10 (the measurement of *Improved beside parked neighbors under SAFETY STOP*): `main` 27.0 against 41.3 products per run on `1680x960+` and 24.7 against 34.6 on `test-environment`; the branch 114.6 against 114.9 and 111.5 against 112.2. With the stop, Improved no longer produces less than without it, so this branch also closes that item.
- `sweeps/head-on.json` (Reciprocal with every policy, the contact suite's configuration, 1,500 s, four floors, ten seeds, 40 runs): products 10,176 → 10,312 (+1.3%; per floor −0.9% on `1680x960+` to +4.0% on `4320x2400`), movers stuck at the end 7 → 2, no contact, no run below 80% of `main`.
- `ctest --preset release -R '^kinetra_i4sim'`: 239 of 239 passed, the soak cases included.
- The long-run case fails on `main`: seed 42 stays at 44 products from tick 200,000 to 250,000, seed 915839214 at 39. With the queue head's refined departure removed, it fails on seed 915839214 (66 products, none added). The three new cases on enclosed places use the new `Fleet::enclosed` and cannot run on `main`.
- `clang-format --dry-run --Werror` on every changed C++ file: clean.

## Pull request

Title: `fix(i4sim): keep movers with a product out of enclosed parking places`

Body: in the pull request; it follows this document's Problem, Design, Verification and Review.

## Open points

- **A head-on standstill at a producer under Improved with recovery.** With `--recovery` (Improved), seed 915839214 stops at 143 products after tick 380,573: movers 8 and 10 stand nose to nose at Kuka, one leaving its processing place and one arriving. Lab #190 handles this pair under Reciprocal with RIGHT OF WAY, which this run does not enable.
- **MAKE WAY and DEPARTURE CHECK now see far fewer stalls.** Queue heads leave around their parked neighbors, so the departure stalls that both policies were measured on mostly no longer occur. In 50,000-tick runs of `4320x2400` MAKE WAY cleared a departure only in seeds 1 and 2, and the measurements in the [departure check](../../labs/i4sim/README.md#departure-check) section date from before this change. What each policy still adds is unmeasured.
- **RVO on `test-environment`** completes 2 products in a million ticks, before and after this change.
