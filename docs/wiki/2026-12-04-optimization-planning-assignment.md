# Optimization 4: planning and assignment in i4sim

Status: proposed · Issue: [#246](https://github.com/SMB-M87/Kinetra-Lab/issues/246) · Related: [geometry and avoidance with a guarantee](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-geometry-guarantee) ([#245](https://github.com/SMB-M87/Kinetra-Lab/issues/245)), [test foundation](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation) ([#243](https://github.com/SMB-M87/Kinetra-Lab/issues/243)), [#247](https://github.com/SMB-M87/Kinetra-Lab/issues/247)

i4sim's movers plan alone: each takes an A* route on a grid whose crowded cells the heatmap makes dearer, and finds out that another mover is in the way only when it stops making progress. Timers then fire remedies (replanning after 0.5 s, RIGHT OF WAY and route recovery after 0.6 s, MAKE WAY's stranded release after 1.2 s), and work and parking are handed out greedily, one product at a time, each mover back to the place it started at. This document designs planning in space and time instead: routes that reserve the cells they cross (safe-interval path planning with priorities, windowed conflict-based search where that pays), deadlocks found as cycles of a wait-for graph the tick they close, and work and parking assigned as one optimization each. It is the design step of #246 and changes no code. The open decisions are listed under [Decisions](#decisions) with a recommendation each; none is settled yet.

## Table of contents

- [What i4sim does now](#what-i4sim-does-now)
- [Goals and non-goals](#goals-and-non-goals)
- [Acceptance](#acceptance)
- [Design](#design)
  - [Reservations in space and time](#reservations-in-space-and-time)
  - [Conflict-based search in a window](#conflict-based-search-in-a-window)
  - [Deadlocks as cycles of a wait-for graph](#deadlocks-as-cycles-of-a-wait-for-graph)
  - [Work and parking as assignments](#work-and-parking-as-assignments)
  - [The heatmap](#the-heatmap)
- [Kinetra and Lab](#kinetra-and-lab)
- [Plan in pull requests](#plan-in-pull-requests)
- [Decisions](#decisions)
- [Test plan](#test-plan)
- [Review](#review)
- [Verification](#verification)
- [Open points](#open-points)

[Issues](https://github.com/SMB-M87/Kinetra-Lab/issues) · [Project overview](../../README.md) · [Documentation index](../README.md)

## What i4sim does now

| Where | What it does | Code |
| --- | --- | --- |
| Heatmap | Every 0.05 s (`heatmap_period_seconds`) each mover adds 4, 8 or 16 / 4 to the cells under its four corners, by its size against a cell, itself included; the weights replace the grid's (`FloorPlan::update_heatmap`). PLANNER → A* (`"heatmap": false`) zeroes them | [floor_plan.cpp](../../labs/i4sim/src/simulation/floor_plan.cpp), [README](../../labs/i4sim/README.md#steering-profiles) |
| Routes | Kinetra's `WeightedGrid::path`: eight-neighbor A* over 240 or 320 mm cells for the mover's footprint, an edge costing its length times 1 + the weight it enters. A departure or a mover without progress is refined around standing movers (`route_around_boxes`, 256 nodes) | [routing.cpp](../../labs/i4sim/src/simulation/routing.cpp), [weighted_grid.h](../../external/Kinetra/include/kinetra/simulation/weighted_grid.h) |
| Replanning and recovery | `follow_route` replans after 0.5 s without progress along the remaining route (`obstruction_seconds`, `replan_seconds`); route recovery, off by default, plans around every body after 0.6 s (`stall_seconds`), backing off 0.15 s per attempt | [motion_step.cpp](../../labs/i4sim/src/simulation/motion_step.cpp), [simulation_constants.h](../../labs/i4sim/include/i4sim/simulation/detail/simulation_constants.h) |
| Stalls and remedies | Kinetra's `StallDetector` calls 0.6 s without route progress a stall and diagnoses a reason; RIGHT OF WAY then grants a pushed or opposed mover a window of up to 2.4 s; MAKE WAY sends an idle parked blocker to a refuge and releases a yielding mover stranded for 1.2 s; corridor recovery retries after 0.6 s, passing gives up after 1.2 s, DEPARTURE CHECK waits at most 6 s | [stall_detector.cpp](../../labs/i4sim/src/simulation/stall_detector.cpp), [right_of_way_adapter.cpp](../../labs/i4sim/src/simulation/right_of_way_adapter.cpp), [make_way.cpp](../../labs/i4sim/src/simulation/make_way.cpp), [traffic policies](../../labs/i4sim/README.md#traffic-policies) |
| Work | Per open product, in product order: the supporting producer of least (3 + 5 · queue) · (1 + distance), then the nearest free automatic mover in a straight line, an enclosed one a mover length farther, the first with a departure route (`Production::schedule`, `allocate_mover`) | [production.cpp](../../labs/i4sim/src/simulation/production.cpp) |
| Parking | A mover's parking place is where it started (`Simulation`'s constructor) and it returns there after work; PARKING TRAFFIC stages a return that would seal another's route; a mover whose place is enclosed holds near its producer instead | [simulation.cpp](../../labs/i4sim/src/simulation/simulation.cpp), [waiting for a producer](../../labs/i4sim/README.md#waiting-for-a-producer) |

What that gives, as measured:

- **Heat A* against plain A*** was measured once, on `4320x2400` seed 42 in a clip window: under Reciprocal 1,007 waiting ticks with the heatmap against 5,006 without; under Improved 86 against 48 ([credible media clips](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-19-credible-media-clips#decisions)). No bench experiment compares them.
- **Timers find standstills late or not at all.** RIGHT OF WAY sees a first stall only after the first route recovery, because recovery resets the count at its threshold ([head-on standstills](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-29-i4sim-head-on-standstills#decisions)); a pair nose to nose stood 830 s before MAKE WAY's stranded rule ([MAKE WAY standstills](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-make-way-standstills#problem)); 60 of 72 long stalls under Reciprocal had the reason `unknown` ([stall remedies](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-27-stall-remedies-in-the-engine#verification)).
- **Fixed parking shuts movers in.** A circular wait in `test-environment`'s 4 × 2 parking block stopped production after about 110,000 ticks until enclosed places came ([enclosed parking](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-29-i4sim-enclosed-parking#problem)); a free mover whose enclosed place a parked neighbor blocks still waits in the aisle 150 and 89 s (seeds 107 and 93 at 1600 steps per second, [open points](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-make-way-standstills#open-points)).

## Goals and non-goals

Goals:

- Routes for moving movers planned in space and time against a reservation table, with priorities, so two planned routes never claim a cell at once; conflicts that priorities cannot solve searched jointly in a short window.
- Deadlocks found as cycles of a wait-for graph in the tick they close, and resolved then, in place of the timers that now trigger the remedies.
- Work (products to movers) and parking (movers to places) solved as assignment problems over all open products and free movers, parking places chosen by demand.
- The heatmap gone, or kept as a debug layer only if a cost still reads it.
- Each step measured against plain A* as the baseline, in small pull requests behind switches, with one re-recording at the end.

Non-goals:

- Any code, test or recording change; this document is text only.
- Steering and avoidance: Optimization 3's guaranteed reciprocal avoidance executes the plans; this design changes no velocity.
- Any-angle routes and path smoothing (#247); Demo and Dotio.
- The choice of producer for a product: its queue-weighted cost stays.
- Continuous-time planning on exact geometry: the plan is on the factory's grid, and steering covers the space between cells.

## Acceptance

Measured with `kinetra_bench` on i4sim's objective (#243) and convergence gates (#244), in a new `planning.json`: plain A* (`"heatmap": false`) as the baseline, today's heat A* and each step's variant, under the profile Optimization 3 makes the default (guaranteed Reciprocal), five standard floors, 30 seeds, 600 s with 60 s of warm-up.

| Gate | Pass |
| --- | --- |
| Tier 1, contacts | *Not worse* than the baseline (Optimization 3 keeps it at zero) |
| Tier 2, products per hour | *Better* than plain A* beyond the 1 % margin, and *not worse* than heat A* |
| Tier 3, waiting per goal-hour | *Better* than plain A* beyond its 5 % margin |
| Longest standstill: the longest time a mover with a goal waits by displacement, a new column | At most 10 s in every run; the shut-in replays (seeds 107 and 93 on `test-environment` at 1600 steps per second) included |
| Deadlocks: wait-for cycles, and the time from a cycle's closing to its first member's progress, new columns | Every cycle resolved within 1 s |
| Ticks per second | At least 75 % of plain A*'s on `8640x4800` ([D9](#d9-the-planning-budget)) |
| #244's convergence gates | Still pass |

## Design

### Reservations in space and time

A **reservation table** maps each grid cell to the intervals in which a mover has claimed it. A moving mover claims the cells its footprint touches, over the time its plan takes to cross them at its travel speed plus a margin for braking ([D1](#d1-what-a-reservation-claims)); a standing mover (parked, processing, held) claims its cells until it is planned to leave. A cell's free time is a list of **safe intervals**.

**SIPP** (safe-interval path planning) searches states (cell, safe interval) instead of (cell, tick): from each state it reaches a neighbor at the earliest time within one of the neighbor's safe intervals, waiting where it is as long as its own interval allows. It is A* with the grid's costs and an exact earliest-arrival rule, optimal for one mover against a fixed table, and as fast as A* on a sparse table.

**Priorities.** Movers are planned one at a time in priority order, each against the table the higher ones filled ([D3](#d3-priorities)). A replan removes the mover's own claims, plans, and claims again; it happens when its goal changes, when it falls behind its plan by more than an interval, or when a higher mover's new claim cuts through its own.

**Execution.** A plan sets targets; steering drives, as every traffic policy does today ([D2](#d2-how-a-plan-is-executed)): the mover follows its route's cells, and before a cell whose interval has not opened it gets a stop line, as junction traffic gives one. Steering keeps it clear of everything else.

### Conflict-based search in a window

Priorities fail where an order exists in which no mover finds a route, such as two movers swapping places in a corridor where each blocks the other's only way. **Conflict-based search** (CBS) plans those movers jointly: at the top level a tree of constraints ("mover a not in cell c at time t"), at the bottom SIPP per mover under its constraints, expanding the cheapest node until no two routes conflict. CBS is optimal but exponential in the worst case, so it runs only on the group whose prioritized search failed, over a window of a few seconds, with a node budget, after which the group falls back to its priorities ([D4](#d4-where-conflict-based-search-runs)). Step 2's baseline and a prototype decide whether it pays; if it does not, it is left out.

### Deadlocks as cycles of a wait-for graph

Every tick, after motion, a directed graph over the movers: an edge from a to b when a makes no progress because of b. That is when the cell a's plan enters next is claimed or occupied by b, when avoidance's result names b as the pair that bound a's velocity (Optimization 3 reports it), when b is the standing blocker on a's route, or when b holds the traffic gate a waits at. A producer's queue is no edge: waiting for a producer is no deadlock.

Tarjan's algorithm finds the strongly connected components in one pass, linear in movers and edges. A component of more than one mover is a **deadlock**; so is a chain that ends at a standing mover with no plan to leave, a **seal**. Both are known in the tick they close, with their members, so the remedy acts at once and on the right mover ([D5](#d5-deadlocks-and-the-timers)):

- A cycle of moving movers: the lowest-priority member is replanned with the others' claims fixed, and the group goes to CBS when that fails; RIGHT OF WAY, while it stays, grants its window to the highest-priority member.
- A seal: MAKE WAY moves the standing mover, or, with demand-based parking, the mover is given another place.

The timers stay as a last resort, and each firing of one is counted: with the graph they should not fire.

### Work and parking as assignments

**Work.** When products open or movers free up, the open products without a mover and the free movers form a cost matrix: the planned travel time of each mover to each product's producer, an enclosed mover a mover length farther as today, a mover without a departure route excluded. The **Hungarian method** finds the assignment of least total cost, rectangular when products and movers differ in number ([D6](#d6-assigning-work)). An assigned mover that has not departed may be reassigned at the next solve; one that has departed keeps its product, so a mover never turns back for a cheaper match.

**Parking.** The places are a pool: every mover's start place, as the blueprint gives them. A mover without work is assigned a free place, all at once with the other movers looking for one, at a cost of its travel time plus a penalty for a place far from expected demand (the producers of the next recipe steps of open and queued products) and for an enclosed place, which goes last ([D7](#d7-parking)). A place with a mover that has to leave it is free from the moment its plan leaves. One solver serves both: unit capacities make min-cost flow and the Hungarian method give the same assignment, and the Hungarian method is the smaller.

### The heatmap

The heatmap's congestion cost becomes redundant once routes reserve their cells: a reserved cell costs its wait, measured exactly, where the heatmap guessed it from where movers stand now. It goes with HEAT A* in the last step, and the HEATMAP layer becomes a RESERVATIONS layer that shows the table over the next seconds ([D8](#d8-the-heatmap)).

## Kinetra and Lab

| Part | Where | Why |
| --- | --- | --- |
| Reservation table of cells and safe intervals, SIPP on `WeightedGrid` with a footprint | Kinetra (navigation, a new `reservations.h`) | Engine mechanism, no game rule |
| Windowed CBS over SIPP, with a node budget | Kinetra (navigation) | The same |
| Strongly connected components (Tarjan) and a wait-for graph type | Kinetra (a new `graph.h`) | A general graph algorithm |
| Rectangular Hungarian assignment with excluded pairs and deterministic ties | Kinetra (a new `assignment.h`) | General; #247 assigns formation slots with it too |
| Priorities, what counts as waiting for whom, what a deadlock's remedy is | Lab (`motion_step.cpp`, `stall_detector.cpp`, `make_way.cpp`) | Factory rules |
| Costs of work and parking, demand, the place pool, when to solve | Lab (`production.cpp`, a parking component) | Factory rules |
| Switches, bench columns and gates, `planning.json`, the RESERVATIONS layer | Lab | Lab rules and tooling |

## Plan in pull requests

As in #244 and #245: each behavior change lands on `main` behind a switch that is off by default, in a `planning` object of a variant (`{"planning": {"waitForGraph": true}}`), so every recording stays valid; each step is judged against the previous one in one build; the last step turns every switch on, removes the old paths and re-records once. The Kinetra steps add API that nothing uses yet and need no switch. The Lab steps start after Optimization 3's i4sim steps, so they measure under the profile that stays.

| Step | Pull request | Switch | Acceptance |
| --- | --- | --- | --- |
| 1 | This design, with its decisions settled (docs) | — | The decisions recorded |
| 2 | Kinetra: strongly connected components and a wait-for graph | — | Against brute-force reachability on random graphs; linear time on 10^5 edges |
| 3 | Lab: the baseline. `planning.json` with plain A* and heat A*; columns for longest standstill, wait-for cycles and seals (observed, not acted on), timer firings by remedy; the shut-in replays as scenarios; the gates fail on `main` | — | Heat A* against plain A* on every tier; how much waiting cycles, seals and congestion explain |
| 4 | Lab: deadlocks from the wait-for graph trigger the remedies | `waitForGraph` | Every cycle resolved within 1 s; longest standstill *better*; tier 2 *not worse* |
| 5 | Kinetra: rectangular Hungarian assignment | — | Optimal against brute force on random matrices up to 8 × 8; 100 × 100 within 5 ms |
| 6 | Lab: work assigned by the Hungarian method | `assignment` | Empty travel per product *better*; tier 2 *not worse*, tier 3 reported |
| 7 | Lab: parking places by demand | `demandParking` | No free mover waits more than 10 s in the shut-in replays; tier 3 *not worse* |
| 8 | Kinetra: reservation table and SIPP | — | No two planned routes share a cell at a time; SIPP's cost equal to space-time A*'s on small grids |
| 9 | Lab: prioritized SIPP for moving movers | `reservations` | Tier 2 and tier 3 *better* than plain A*; ticks per second within [D9](#d9-the-planning-budget) |
| 10 | Kinetra: windowed CBS, only if step 9's prototype shows conflicts priorities leave | — | Optimal within its window against brute force; the node budget holds |
| 11 | Lab: CBS for the groups priorities fail | `conflictSearch` | *Better* than step 9 on tier 2 or the longest standstill, else not merged |
| 12 | Lab: every switch on and removed, HEAT A* and the timers that no longer fire removed, the RESERVATIONS layer, one re-recording in a commit of its own | All removed | The switches-on variant and the new default equal bit for bit; every gate of the [acceptance](#acceptance) passes |

Steps 2 to 4, 5 to 7 and 8 to 11 are independent tracks; step 3's baseline orders them by measured share, as #244's step 2 did.

## Decisions

None is settled yet. Per decision: the options, the recommendation and why.

### D1. What a reservation claims

- **A (recommended):** the factory's cells (240 or 320 mm) that the mover's footprint touches, for the time it crosses them plus its braking time; standing movers claim their cells. *Why:* the grid A* already plans on, a mover touches at most four cells, and steering covers what lies within a cell.
- **B:** a finer grid, half a cell, for tighter traffic in parking rows; four times the states.
- **C:** continuous space and time on exact boxes; no grid algorithm applies.

### D2. How a plan is executed

- **A (recommended):** the plan sets targets and stop lines before a cell whose interval has not opened; steering drives; a mover more than an interval behind is replanned. *Why:* the rule "policies set targets; steering drives" holds, and Optimization 3's guarantee stays the only thing that keeps movers apart.
- **B:** strict schedule tracking: each mover follows its plan's position over time, steering only as a safety layer.
- **C:** reservations only shape the route, their times are ignored (cooperative A* routes).

### D3. Priorities

- **A (recommended):** dynamic: a mover with a product before one without, then the older product, then mover order. *Why:* products finish sooner, and ties stay deterministic.
- **B:** fixed by mover order.
- **C:** priority-based search, which chooses the order lazily where conflicts arise; more search per replan.

### D4. Where conflict-based search runs

- **A (recommended):** only for a group whose prioritized search fails or that closes a wait-for cycle, over a window of a few seconds, with a node budget and fallback to priorities. *Why:* the issue's "where it pays off"; the cost stays bounded.
- **B:** for every replan of every mover, in a rolling window (bounded-suboptimal CBS).
- **C:** no CBS; priorities and the wait-for graph alone.

### D5. Deadlocks and the timers

- **A (recommended):** the wait-for graph triggers every remedy; the timers stay as a last resort that is counted, and go in step 12 when they no longer fire. *Why:* one trigger, found the tick a deadlock closes; the last resort keeps a gap in the graph from stopping a run.
- **B:** the graph beside the timers, whichever fires first.
- **C:** the graph alone; MAKE WAY and RIGHT OF WAY removed once reservations are on.

### D6. Assigning work

- **A (recommended):** the Hungarian method over open products and free movers, each time a product opens or a mover frees; a mover that has not departed may be reassigned. *Why:* the least total travel, with few solves.
- **B:** the same, but an assignment is final at once.
- **C:** today's greedy assignment with costs from planned travel time instead of straight-line distance.

### D7. Parking

- **A (recommended):** the start places as a pool, assigned by travel time and expected demand, enclosed places last. *Why:* it removes the shut-in standstills at their cause, and idle movers wait where the next work starts.
- **B:** every mover keeps its own place; only the order of returns is planned.
- **C:** no parking: idle movers hold at free cells near demand.

### D8. The heatmap

- **A (recommended):** removed with HEAT A*; the HEATMAP layer becomes a RESERVATIONS layer. *Why:* reservations price congestion exactly; the issue keeps the heatmap only if a cost reads it.
- **B:** kept as a debug layer of occupancy beside the reservations.
- **C:** HEAT A* kept as a planner option next to SIPP.

### D9. The planning budget

- **A (recommended):** ticks per second at least 75 % of plain A*'s on `8640x4800`, a gate. *Why:* the session must stay interactive on the largest floor; planning runs on events, not every tick.
- **B:** at least 50 %, a gate.
- **C:** reported, no gate.

## Test plan

| Goal | Check |
| --- | --- |
| Reservations hold | Kinetra: random grids and fleets, no two planned routes in one cell at once; SIPP's cost equal to space-time A*'s |
| Deadlocks are found | Kinetra: components against brute-force reachability; Lab: a head-on pair in a corridor and a sealed parking block, the cycle and the seal found in the tick they close |
| Assignments are optimal | Kinetra: Hungarian against brute force on all permutations up to 8 × 8, rectangular and with excluded pairs; ties broken alike on every platform |
| The shut-in standstills end | The replays of seeds 107 and 93 on `test-environment` at 1600 steps per second: no free mover waits more than 10 s |
| The factory gains | `planning.json` against plain A* on the [acceptance](#acceptance)'s gates |
| The gate catches a regression | A mutation that ignores the other movers' reservations fails tier 2 or the longest standstill |

Level of this pull request: Docs.

## Review

- **The plan depends on Optimization 3.** Its Lab steps measure under guaranteed Reciprocal; started earlier, each would be judged against a profile that goes.
- **Plans and steering can drift apart.** A mover that brakes for a neighbor falls behind its reservation; replanning on lag (D2) repairs it, and step 9 measures how often.
- **Parking rows are tighter than a cell.** Movers of 120 to 155 mm park two to a 240 mm cell; reservations by cell (D1) keep the approach to a place to steering and the refined route, as today.
- **Demand-based parking changes where movers stand.** Every recording and replay that names a mover's place changes at the re-recording; the place pool keeps the blueprint's places, so no blueprint field changes.
- **CBS may not pay.** Step 3's baseline and step 9 show whether cycles remain; step 10 only lands if they do.

## Verification

Docs level: `python3 external/Kinetra/tools/check_docs.py`. The figures of [What i4sim does now](#what-i4sim-does-now) are cited from the linked pages; this design ran no new measurement, which step 3 does.

## Open points

- Heat A* against plain A* has no bench measurement yet; step 3 makes it, and if plain A* wins, the heatmap goes in step 3's wake instead of step 12.
- The producer choice per product is a greedy cost too; whether it joins the assignment is left to a later issue.
- Which timers still fire with the graph on decides how much of MAKE WAY and RIGHT OF WAY step 12 can remove.
