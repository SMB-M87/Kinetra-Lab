# Optimization 5: paths, path smoothing and fields

Status: accepted · Issue: [#247](https://github.com/SMB-M87/Kinetra-Lab/issues/247) · Related: [planning and assignment in i4sim](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-planning-assignment) ([#246](https://github.com/SMB-M87/Kinetra-Lab/issues/246)), [geometry and avoidance with a guarantee](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-geometry-guarantee) ([#245](https://github.com/SMB-M87/Kinetra-Lab/issues/245)), [test foundation](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation) ([#243](https://github.com/SMB-M87/Kinetra-Lab/issues/243))

Agents in all three labs follow grid routes: eight-neighbor A* over cells or grid points, followed waypoint by waypoint. They turn sharply at cell corners, zigzag along diagonals that are not a multiple of 45°, and in Dotio and i4sim visibly steer to each waypoint in turn. Fleet's formations hold their slots by a fixed index and a leg to a point ahead. This document designs smoother and more believable motion: route smoothing as an option of route following, on by default (a taut path in the corridor, then a centripetal Catmull-Rom curve, checked against obstacles), any-angle routes (Theta*) in all three labs, flow fields from fast marching for Demo's crowds towards one goal, and Fleet's slots assigned optimally and tracked by their velocity. It is the design step of #247 and changes no code. The load-bearing choices were settled with the user on 2026-12-04 in #247; the rest follows from them and is recorded under [Decisions](#decisions).

## Table of contents

- [What the labs do now](#what-the-labs-do-now)
- [Goals and non-goals](#goals-and-non-goals)
- [Acceptance](#acceptance)
- [Design](#design)
  - [Smoothing as a planner adaptor](#smoothing-as-a-planner-adaptor)
  - [The algorithms](#the-algorithms)
  - [Any-angle routes](#any-angle-routes)
  - [i4sim: smoothing within the lanes](#i4sim-smoothing-within-the-lanes)
  - [Flow fields for crowds](#flow-fields-for-crowds)
  - [Fleet's slots](#fleets-slots)
- [Kinetra and Lab](#kinetra-and-lab)
- [Plan in pull requests](#plan-in-pull-requests)
- [Decisions](#decisions)
- [Test plan](#test-plan)
- [Review](#review)
- [Verification](#verification)
- [Open points](#open-points)

[Issues](https://github.com/SMB-M87/Kinetra-Lab/issues) · [Project overview](../../README.md) · [Documentation index](../README.md)

## What the labs do now

| Where | What it does | Code |
| --- | --- | --- |
| Kinetra's follower | `RouteFollower` keeps a trip's goal, waypoints and replan time; the caller gives it a planner (`RoutePlanner`) and a target policy (`RouteTargetPolicy`). `route_target` over a `Navigation` or a `WeightedGrid` skips waypoints in sight and looks a distance ahead: line-of-sight shortcutting at follow time, the only smoothing there is | [route_follower.h](../../external/Kinetra/include/kinetra/simulation/route_follower.h), [navigation.h](../../external/Kinetra/include/kinetra/simulation/navigation.h), [weighted_grid.h](../../external/Kinetra/include/kinetra/simulation/weighted_grid.h) |
| Demo's agents and player | `Navigation::path`, eight-neighbor A* over grid points with swept circular clearance; `visible_route_target` with a look-ahead of 2 units times `length_scale` | [route.h](../../labs/demo/include/demo/world/route.h), [agent.cpp](../../labs/demo/src/world/agent.cpp), [player_walker.cpp](../../labs/demo/src/world/player_walker.cpp) |
| Demo's Fleet and Swarm | `FollowScript`: agent *i* owns slot *i* for the whole run; every 0.25 s (`follow_interval`) it gets a leg to its slot 0.5 s ahead on the lure (`follow_lead`). `formation_error` is measured but decides nothing | [showcase_scripts.cpp](../../labs/demo/src/world/showcase_scripts.cpp), [scenarios.cpp](../../labs/demo/src/world/scenarios.cpp) |
| Demo's crowds | Every agent plans its own route; no scenario sends a crowd to one point | [scenarios.cpp](../../labs/demo/src/world/scenarios.cpp) |
| Dotio's pursuers | `WeightedGrid::path` over the maze's cells (`plan_route`); `PassWithin` passes a waypoint within `reach` and never skips one in sight, so an enemy follows its route cell by cell (*Smoother pursuit*) | [route.h](../../labs/dotio/include/dotio/navigation/route.h), [route.cpp](../../labs/dotio/src/navigation/route.cpp), [state.cpp](../../labs/dotio/src/ai/state.cpp) |
| i4sim's movers | `WeightedGrid::path` over 240 or 320 mm cells for the footprint, refined around standing movers; `PassWithinReach` passes a waypoint only within `waypoint_reach_mm` (3 mm) and with a clear leg beyond, never one in sight | [routing.h](../../labs/i4sim/include/i4sim/simulation/detail/routing.h), [routing.cpp](../../labs/i4sim/src/simulation/routing.cpp), [model.h](../../labs/i4sim/include/i4sim/simulation/model.h) |

No bench column measures how a path looks: there is no turn, curvature or path-length metric in any lab's `runs.csv`.

## Goals and non-goals

Goals:

- Smoothing as an option of every route a `RouteFollower` follows in the three labs, on by default: no sharp turn at a cell corner, no zigzag along a diagonal, no stop-and-turn at each waypoint.
- Several algorithms, selectable per lab and per bench variant (`"pathSmoothing"`), compared on the objective.
- Any-angle routes (Theta*) in all three labs, so smoothing only rounds what is left; in i4sim also on #246's roadmap, so SIPP and Theta* give the same routes.
- Flow fields from fast marching for Demo's crowds towards one goal.
- Fleet's slots assigned optimally and tracked by the slot's velocity.
- Generic parts in Kinetra next to `RouteFollower`; choices and defaults in each lab; small pull requests behind switches, one re-recording at the end.

Non-goals:

- Any code, test or recording change; this document is text only.
- SIPP and its reservations: #246 designs them; this design only adds any-angle links to its roadmap ([D5](#d5-any-angle-routes)) and smooths what a planner returns.
- Steering and avoidance (#245): a smoothed path only moves the targets.
- Turning bodies: i4sim's movers stay axis-aligned boxes; a curve moves their center.

## Acceptance

Measured with `kinetra_bench` per lab in a new `paths.json`: today's paths as the baseline, each step's variant, Demo's showcases and `terrain-24`, Dotio's three difficulties, i4sim's five standard floors, 30 seeds, under the default profile of #245. Three new columns in each lab's `runs.csv` ([D9](#d9-acceptance-gates)):

- **Turning per metre:** the sum of the absolute changes of an agent's velocity heading, divided by the distance it travels, over ticks above a tenth of its top speed (zigzag and corners).
- **Peak curvature:** the 95th percentile of |Δheading| / |Δposition| per tick, over the same ticks.
- **Path length per leg:** distance travelled per completed leg, trip or product, against the straight line.

| Gate | Pass |
| --- | --- |
| Turning per metre | *Better* beyond a 10 % margin, pooled per lab |
| Peak curvature | *Better* beyond a 10 % margin, pooled per lab |
| Path length per leg | *Not worse* (1 % margin) |
| Each lab's tier 1 (contacts, cuts, deep overlaps) | *Not worse*: no extra contacts |
| Each lab's throughput tier (legs per minute, Dotio's pursuits, products per hour) | *Not worse* |
| Smoothing fallbacks, a new column: spans that failed the obstacle check | Reported; never a sample inside an obstacle |
| Fleet and Swarm's formation error | *Better* beyond 10 % with [slot assignment](#fleets-slots) |
| Ticks per second | At least 90 % of the baseline's per lab |
| #244's convergence gates | Still pass |

## Design

### Smoothing as a planner adaptor

Smoothing sits between a planner and the `RouteFollower`, not inside it ([D3](#d3-where-smoothing-sits)): `smoothed(planner, clear, settings)` is itself a `RoutePlanner`. It calls the planner, smooths the waypoints from the start, and returns them as a polyline sampled at `settings.spacing`. `RouteFollower`, its replanning, `translate()` and every lab's target policy stay as they are; a sampled polyline is what they already follow.

`clear(a, b)` is the lab's own clearance test (`Navigation::clear`, or `WeightedGrid::clear` with the footprint). The result is checked span by span: a span is the curve between two kept corners, every sampled segment of it must be clear, and a span that is not falls back to the unsmoothed segment between its corners ([D4](#d4-the-obstacle-check)). So no smoothed path is less clear than the route it came from. Lengths scale with the route, ties are broken by order, and tolerances are relative, so a route scaled by a power of two smooths to the same route scaled, bit for bit, as the rest of Kinetra.

### The algorithms

`PathSmoothing` names one method per variant; the default is `funnel_catmull_rom` ([D1](#d1-the-default), [D2](#d2-selectable-methods)).

| Method | What it does |
| --- | --- |
| `none` | The planner's waypoints unchanged: today's behavior |
| `shortcut` | Line-of-sight shortcutting (string pulling): drops every waypoint the next-but-one is visible from, by `clear` |
| `funnel` | The funnel algorithm over the corridor of cells the route crosses: the shortest path inside the corridor, taut around its corners. Portals are the shared edges of consecutive cells, narrowed by a small margin so the taut path does not touch the clearance it is checked against |
| `chaikin` | A few rounds (default 3) of Chaikin corner cutting on the shortcut path; stays inside the convex hull of each corner |
| `catmull_rom` | A centripetal Catmull-Rom spline (α = ½) through the shortcut path's corners: through every kept corner, no cusps or self-intersections |
| `funnel_catmull_rom` | The funnel's taut path, then the centripetal spline through its corners. **The default** |
| `fillet` | A circular or cubic Bézier fillet at each corner, its radius at least v² / a_lat for the agent's top speed and lateral acceleration, capped by the shorter leg's half |

Follower side, `pursuit` is a target policy: a pure-pursuit look-ahead that steers towards the point a distance ahead along the polyline, without a visibility test, selectable per lab beside its own policy (`"pathFollowing": "pursuit"`). Each lab's current policy stays the default: on a sampled curve, Demo's look-ahead and the waypoint rules of Dotio and i4sim already follow it smoothly.

### Any-angle routes

Theta* replaces A* where a route may run at any angle ([D5](#d5-any-angle-routes)): like A*, but a node's parent becomes its parent's parent when the line between them is clear, so a route's legs leave the grid's eight directions. It is added to `WeightedGrid` (Dotio and i4sim) and to `Navigation` (Demo), with the same clearance, goal replacement and departure rules as `path()`. On a `WeightedGrid`, a straight leg costs its length in each cell times one plus that cell's weight, so weights still price a route. Theta* is not exactly taut, so the default funnel still tightens what is left over the cells the route crosses, and the spline rounds the corners.

### i4sim: smoothing within the lanes

i4sim smooths, but lane-aware ([D6](#d6-i4sim-lane-aware)): a curve may round a corner only within free cells and never cut along a process place.

- The corridor is the route's own cells, each clear for the footprint; the funnel and the spline stay inside it, and `clear` tests the footprint on the grid, so no curve enters a cell the route did not.
- The first and last legs, from and to a parking place, processing goal or holding place, stay as planned: a place's approach is never smoothed, and no curve enters a cell next to a place that the route only passed.
- Every waypoint traffic fixes is a hard knot that the curve passes through with the planned direction: stop lines at junctions, the waypoints of a passing plan, the corners of a route refined around standing movers. Smoothing works between knots.
- i4sim plans with Theta* too, lane-aware: a leg is in sight only when it is clear for the footprint and enters no cell beside a place it does not end at, so an any-angle leg never cuts along a process place.
- **Consequence for #246.** Optimization 4's roadmap gets any-angle links: besides the eight neighbors of a cell and the links from each place, a straight free line between two nodes in sight of each other, by the same lane-aware test as Theta*, so SIPP and Theta* give the same routes where no reservation is in the way. Its reservations claim the sampled polyline's straight segments as they claim any route. The links are pruned to those Theta* could take (to nodes at a corner of a blocked cell), so the roadmap stays a few links per node.

### Flow fields for crowds

When several agents head for one goal, one field serves them all instead of a route each ([D7](#d7-flow-fields)). Fast marching solves the eikonal equation |∇T| = 1 / speed on `Navigation`'s grid points from the goal outwards: the travel time *T* to the goal from every reachable point, first-order upwind, points settled in order of time with ties by index. An agent steers along −∇*T*, bilinear between grid points, with the same look-ahead as a route; within its arrival distance it switches to a route of its own for the last metre.

Demo keeps one field per goal shared by at least two agents (`flowFieldAgents`, default 2), built when the second agent takes the goal and dropped when the last arrives, and rebuilt with `Navigation`. A new showcase, **Rally**, sends 40 agents between pillars to one point and back to their homes, the case the fields are for; the Bottleneck's exit is a second.

### Fleet's slots

Each command, the agents of a formation are assigned to its slots by Kinetra's rectangular Hungarian method from #246 step 5 (`assignment.h`), at the cost of the squared distance from an agent to a slot ([D8](#d8-fleets-slots)). A new assignment replaces the old one only when it lowers the total cost by more than 10 %, so agents do not swap for a hair. An assigned agent tracks its slot by velocity: the slot's own velocity, from the lure's speed and turn, plus a gain times its offset from the slot, capped at the top speed; the leg to a point 0.5 s ahead goes. Swarm uses the same.

## Kinetra and Lab

| Part | Where | Why |
| --- | --- | --- |
| Shortcutting, funnel over a corridor of cells, Chaikin, centripetal Catmull-Rom, fillets, sampling, the span check with its fallback, `smoothed()` as a `RoutePlanner` and the `pursuit` target policy | Kinetra (a new `path_smoothing.h`, next to `route_follower.h`) | Geometry without a game rule; no mathematics in Lab |
| Theta* on `WeightedGrid` and `Navigation` | Kinetra (`weighted_grid.h`, `navigation.h`) | The same |
| Any-angle links on #246's roadmap, by a caller's sight test | Kinetra (navigation, #246 step 8) | The roadmap is Kinetra's |
| Fast marching and a distance field with its gradient | Kinetra (a new `distance_field.h`) | The same |
| Velocity tracking of a moving slot | Kinetra (`steering.h`) | A steering law |
| Rectangular Hungarian assignment | Kinetra (`assignment.h`, #246 step 5) | Already planned there |
| The method and spacing per lab, the clearance, which waypoints are knots, which places are not smoothed | Lab (`route.h` of Demo and Dotio, `routing.cpp` of i4sim) | Each lab's rules |
| Which goals get a field, Rally, Fleet's cost and hysteresis | Lab (Demo's `world/`) | Demo's rules |
| Switches, columns, gates, `paths.json`, debug rows | Lab | Lab tooling |

## Plan in pull requests

As in #244 to #246: each behavior change lands on `main` behind a switch that is off by default, in a `paths` object of a variant (`{"paths": {"pathSmoothing": "funnel_catmull_rom"}}`), so every recording stays valid; each step is judged against the previous one in one build; the last step turns every switch on, removes the old paths and re-records once. The Kinetra steps add API that nothing uses yet and need no switch. The i4sim steps start after #245's and #246's i4sim steps that are in flight.

| Step | Pull request | Switch | Acceptance |
| --- | --- | --- | --- |
| 1 | This design (docs) | — | The decisions recorded |
| 2 | Kinetra: shortcutting, funnel, centripetal Catmull-Rom, sampling, span check with fallback, `smoothed()` | — | No sample of a smoothed path is blocked, on random grids; the funnel's path equal to the shortest path in the corridor by brute force on small corridors; a route scaled by 2^k smooths bit for bit to the scaled result |
| 3 | Kinetra: Chaikin, fillets, the `pursuit` target policy | — | The same checks; a fillet's radius at least v² / a_lat |
| 4 | Lab: the baseline. `paths.json` per lab; columns turning per metre, peak curvature, path length per leg, fallbacks; the gates fail on `main` | — | Today's figures per lab |
| 5 | Lab Demo: smoothing on every route trip and the player's walk | `pathSmoothing` | The [acceptance](#acceptance)'s gates in Demo; every method reported |
| 6 | Lab Dotio: smoothing for pursuers and recovery (*Smoother pursuit*) | `pathSmoothing` | The gates in Dotio; Dotio's metamorphic relations still hold |
| 7 | Lab i4sim: lane-aware smoothing | `pathSmoothing` | The gates in i4sim; no curve outside the route's cells or near a place it only passed |
| 8 | Kinetra: Theta* on `WeightedGrid` and `Navigation` | — | Paths no longer than A*'s and every leg clear, on random grids; equal to A* where every leg is a grid move |
| 9 | Lab: Theta* in all three labs, lane-aware in i4sim; #246's roadmap gets the any-angle links in its step 8 | `routes` | Path length per leg *better*, turning per metre *not worse* than steps 5 to 7; in i4sim no leg along a place it does not end at |
| 10 | Kinetra: fast marching and its gradient; slot velocity tracking | — | Travel times against Dijkstra on the eight-neighbor grid within the first-order error, exact along axes; descent reaches the goal on random grids |
| 11 | Lab Demo: flow fields and the Rally showcase | `flowFields` | In Rally and Bottleneck, legs per minute and tier 1 *not worse*, planning time per tick *better* |
| 12 | Lab Demo: Fleet and Swarm by assigned slots and slot velocity (after #246 step 5) | `slotAssignment` | Formation error *better* beyond 10 %; tier 1 *not worse* |
| 13 | Lab: every switch on and removed, the old paths removed, one re-recording in a commit of its own | All removed | The switches-on variant and the new default equal bit for bit; every gate of the [acceptance](#acceptance) passes |

Steps 2 to 7, 8 and 9, 10 and 11, and 12 are independent tracks; step 12 waits for #246 step 5.

## Decisions

The user settled D1, D2, D6's principle, D7's fast marching, D8's Hungarian assignment and slot velocity, and D10 on 2026-12-04 in #247, and D5 on 2026-12-04 on this design, with another option than it recommended. The rest follows from them and the design's recommendations. Per decision: the choice, why, and the options not chosen in one line.

### D1. The default

- **Choice:** the funnel's taut path inside the corridor, then a centripetal Catmull-Rom spline through its corners (`funnel_catmull_rom`). Settled with the user.
- **Why:** the funnel removes the grid's zigzag and leaves the shortest path in the corridor; the centripetal spline rounds what is left without cusps or loops, through every kept corner.
- **Not chosen:** shortcutting alone (corners stay sharp); Chaikin as the default (cuts corners towards obstacles); fillets as the default (a speed and lateral acceleration per agent that Demo and Dotio do not have).

### D2. Selectable methods

- **Choice:** `none`, `shortcut`, `funnel`, `chaikin`, `catmull_rom`, `funnel_catmull_rom`, `fillet`, and the `pursuit` follower, per lab and per bench variant. Settled with the user.
- **Why:** the objective compares them, and a lab can pick another where it measures better.
- **Not chosen:** one fixed method (no comparison).

### D3. Where smoothing sits

- **Choice:** an adaptor that is itself a `RoutePlanner` and returns a sampled polyline; `RouteFollower` and every target policy stay unchanged.
- **Why:** the follower's contract, its `translate()` and its tests hold as they are; a lab opts in by wrapping its planner; every replan is smoothed alike.
- **Not chosen:** a curve inside `RouteFollower` (its value type, translation and target policies all change); smoothing in each lab's planner (the same mathematics three times, in Lab).

### D4. The obstacle check

- **Choice:** every sampled segment of a span is tested with the lab's own `clear`; a span that fails falls back to the unsmoothed segment between its corners. Settled with the user (the fallback); the span as the unit is this design's.
- **Why:** a smoothed path is never less clear than its route, with the same test planning and following use.
- **Not chosen:** a curve made safe by construction (bounds per method, and still a check for Catmull-Rom's overshoot); a fallback for the whole path (one tight corner would unsmooth it all).

### D5. Any-angle routes

- **Choice:** Theta* instead of A* in all three labs, by default; in i4sim with a lane-aware sight test, and #246's roadmap gets any-angle links so SIPP and Theta* give the same routes. Settled with the user on 2026-12-04, departing from the design's recommendation (Theta* selectable in i4sim, not the default).
- **Why:** Theta*'s legs leave the eight directions, so smoothing only rounds corners, in the factory as elsewhere; one kind of route for planning alone and planning with reservations; the lane-aware sight test keeps legs off process places.
- **Not chosen:** Theta* in i4sim selectable but not the default (the recommendation: #246's roadmap of grid moves and lane-aware smoothing were to give the taut path within the route's cells); Lazy Theta* (fewer clearance tests, but its first version is the plain one, measured first).

### D6. i4sim: lane-aware

- **Choice:** smoothing on in i4sim, only within the route's own free cells; the approach to and departure from a place, and every waypoint traffic fixes, stay as planned. Settled with the user (the principle); the knots are this design's.
- **Why:** curves where a factory has room, and no mover cutting across a process place or a stop line.
- **Not chosen:** the same smoothing as Demo (cuts along places); no smoothing in i4sim (zigzag along diagonals stays).

### D7. Flow fields

- **Choice:** fast marching on `Navigation`'s grid, one field per goal shared by at least two agents, a route for the last metre, and a Rally showcase that sends 40 agents to one point. Fast marching settled with the user; the threshold and the showcase are this design's.
- **Why:** one field instead of a route per agent, and a smooth descent with no waypoints at all; Demo has no scenario yet whose crowd shares a goal.
- **Not chosen:** a Dijkstra field on the eight-neighbor grid (its directions are the grid's, the zigzag again); fields for every goal (a field per agent costs more than its route).

### D8. Fleet's slots

- **Choice:** the rectangular Hungarian method (#246 step 5) at each command on squared distance, replaced only when it lowers the total cost by more than 10 %, and a slot tracked by its velocity plus a gain times the offset. The Hungarian method and slot velocity settled with the user; the cost, hysteresis and tracking law are this design's.
- **Why:** after a head-on meeting or a pillar, agents take the nearest free slot instead of crossing the formation to their own; tracking the slot's velocity removes the lag of a leg to a point ahead.
- **Not chosen:** reassigning at every command without hysteresis (agents swap back and forth); a greedy nearest-slot rule (not optimal, order-dependent).

### D9. Acceptance gates

- **Choice:** turning per metre and peak curvature *better* beyond 10 %, path length *not worse* within 1 %, each lab's tier 1 and throughput *not worse*, ticks per second at least 90 %.
- **Why:** the issue asks for clearly lower turning and curvature with length, time to goal and contact not worse; smoothing is cheap, so its budget is tight.
- **Not chosen:** a threshold on absolute curvature (differs per lab and scale); time to goal as its own gate (each lab's throughput tier already measures it).

### D10. On by default, one re-recording

- **Choice:** smoothing on by default in every lab, from the last step, which re-records once. Settled with the user.
- **Why:** every recording stays valid until then, and every step is judged against the one before it.
- **Not chosen:** turning each lab on in its own step (three re-recordings).

## Test plan

| Goal | Check |
| --- | --- |
| A smoothed path is clear | Kinetra: random grids and routes for every method, no sampled segment blocked; a corner too tight for the spline falls back to the taut segment |
| The funnel is taut | Kinetra: equal to the shortest path inside the corridor by a visibility graph on small corridors |
| Determinism and scale | Kinetra: the same route twice gives the same path; a route scaled by 2^k gives the scaled path bit for bit |
| Theta* | Kinetra: no longer than A*, every leg clear, on random grids; goal replacement and departure as `path()` |
| Fast marching | Kinetra: travel times within the first-order error of Dijkstra's, exact along an axis; descent reaches the goal |
| Lanes in i4sim | Lab: a route past a producer, the curve leaves no cell of the route and enters no cell beside the place; stop lines and passing waypoints are passed through |
| The labs gain | `paths.json` against the baseline on the [acceptance](#acceptance)'s gates |
| The gate catches a regression | A mutation that skips the span check fails tier 1 or the fallback column |

Level of this pull request: Docs.

## Review

- **Catmull-Rom overshoots.** Through a taut corner the curve swings outwards, so a corner next to a second obstacle can fail the check and fall back; step 5 reports the fallbacks per scenario, and a lab where they are frequent picks `fillet` instead.
- **Sampled paths have many waypoints.** A route of a few corners becomes tens of samples; replanning and drawing cost more, which the 90 % budget catches. Demo's look-ahead skips samples in sight anyway.
- **i4sim's roadmap grows (#246).** Any-angle links add edges per node and time-of-impact tests per expansion; pruned to the links Theta* could take, they stay a few per node, and #246's D9 gate on ticks per second still holds. A sampled curve is a sequence of straight segments, so SIPP claims it like any route.
- **Dotio's grid and its metamorphic relations.** A smoothed path turned by a quarter turn is the turned path only if ties in the funnel and Theta* are by position, not by index; step 6 keeps the relations as they are, within their 3 legacy pixels.
- **Flow fields and avoidance.** Agents descending one field converge; avoidance (#245) keeps them apart, and Rally's tier 1 measures it.

## Verification

Docs level: `python3 external/Kinetra/tools/check_docs.py`. This design ran no measurement; step 4 makes the baseline.

## Open points

- Which method each lab ends with is measured in steps 5 to 7; `funnel_catmull_rom` stays the default unless another wins on the gates.
- Flow fields for Dotio's pursuers, who all head for the player, are a candidate after step 11.
