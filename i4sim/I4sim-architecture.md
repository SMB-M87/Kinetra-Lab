# Factory simulation architecture

The factory application lives in Lab and consumes reusable simulation capabilities from the editable Kinetra submodule. This page holds the contracts: who owns what against the C# reference and the engine, how the simulation is composed, and the exact rules and limits of parking, junction and corridor traffic and of predictive passing. Make way, the departure check and right of way are explained in the application guide's [traffic policies](I4sim#traffic-policies). The [application guide](I4sim) explains how the module is built, how a frame and a tick run, and how the algorithms work.

## Table of contents

- [Ownership](#ownership)
- [Simulation structure](#simulation-structure)
- [Execution](#execution)
  - [The tick](#the-tick)
  - [Occupancy and steering](#occupancy-and-steering)
  - [Parking traffic](#parking-traffic)
  - [Junction traffic](#junction-traffic)
  - [Corridor traffic](#corridor-traffic)
  - [Corridor recovery](#corridor-recovery)
  - [Routing and departures](#routing-and-departures)
  - [Stall diagnosis](#stall-diagnosis)
  - [Route recovery](#route-recovery)
  - [The loader](#the-loader)
- [Compatibility and fidelity](#compatibility-and-fidelity)
- [Predictive passing](#predictive-passing)
- [Verification](#verification)

[Directory guide](Home) · [Project overview](Project-overview) · [Application guide](I4sim)

## Ownership

| C# reference component | C++ owner / implementation |
| --- | --- |
| Blueprint, MoverGroup, ProducerGroup, model tables | [Lab blueprint loader](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/src/blueprint/blueprint.cpp) |
| BasicSteering, BorderRepulsionRect, CollisionDetection, CollisionAvoidance, SeekAndArrival | [Kinetra priority steering](https://github.com/SMB-M87/Kinetra/blob/main/src/simulation/priority_steering.cpp) |
| AStarHeatmap / graph topology and congestion | [Kinetra WeightedGrid](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/simulation/weighted_grid.h); Lab chooses occupancy and replan timing |
| Rectangle geometry, neighborhood queries | Existing Kinetra Body/contact and SpatialGrid APIs |
| Blocked route recovery | Existing Kinetra Navigation with a snapshot of blocked grid cells and neighboring bodies |
| Dummy product actors, allocation managers, producer queues | [Lab production](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/src/simulation/production.cpp) in the [deterministic simulation](#simulation-structure) |
| Parking and producer approach policy | Lab reservations, staging and queue ownership |
| LoadingScreen / rendering / interaction | Lab [controller](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/controller.h) (headless: input to commands, over [BlueprintSession, ViewControl and ControllerMenu](I4sim#a-frame-of-the-session)) and [session](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/src/presentation/session.cpp) with its blueprint screen, world view and HUD ([structure](I4sim#structure)); shared Kinetra LaunchMenu, Runtime and bitmap text |
| Tick / render cycles | Kinetra's RunClock and session loop; Lab chooses UPS, up to 1,000,000 |
| Dumps / metrics | Lab summary export |
| MQTT / actor framework / Windows platform | Excluded |

```mermaid
flowchart TD
    Launcher["Lab launcher"] --> Session["Lab session<br/>blueprint screen, HUD, overlays"]
    Session --> Blueprint["Lab loader<br/>JSON validation, group expansion"]
    Blueprint --> Simulation["Lab simulation<br/>products, movers, producers, tick order"]
    Simulation --> Grid["Kinetra weighted grid,<br/>spatial grid, box routes"]
    Simulation --> Steering["Kinetra steering: priority,<br/>seek-and-avoid, tangent, reciprocal"]
    Simulation --> Coordinators["Kinetra coordinators: traffic gate, passing,<br/>right of way, making way, stall detection"]
    Simulation --> Recovery["Kinetra Navigation"]
    Simulation --> Physics["Kinetra contacts, time of impact"]
    Simulation --> Summary["Lab summary.json"]
    Session --> Runtime["Kinetra Runtime, LaunchMenu"]
```

*Takeaway:* i4sim's own code is the loader, the simulation's choices and the session; every mechanism it calls (the right-hand nodes) is Kinetra's, used with i4sim's values.

Kinetra never imports factory models or Lab headers. Priority steering is a separate engine mode next to `steer` and `Navigation`, so Demo keeps its own tuning. The controller reads the engine's right-button input state, and the blueprint screen draws its list with `LaunchMenu`'s optional heading, and its message in `LaunchMenu`'s error panel.

## Simulation structure

`Simulation` ([simulation.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/simulation.h)) holds one instance of each component below as a value and runs the tick. Callers read a component through its view, a const reference with the component's own queries: `fleet()`, `floor_plan()`, `production()`, `traffic()`, `passing()`, `motion()`, `stalls()`, `event_log()` and `shuttle()`. Every change goes through the simulation's commands (`configure_motion`, `move_to`, `toggle_mover`, `tick`, ...), so no caller can bypass the order of a tick or a goal change. The data model, the motion settings and the mover, producer and product types, is in [model.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/model.h), which the component headers include. The component headers stay in `detail/`: a caller reaches a component only through its view and never builds one; only the component tests build them directly. A copy of a simulation is deep; the tests copy a running simulation to branch off a replay.

| Component | File | Owns | Responsibility |
| --- | --- | --- | --- |
| `FloorPlan` | [floor_plan.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/floor_plan.h) | Weighted grid, borders, zone geometry, processing cells | Topology built once from the blueprint; heatmap weights; the presence count of each cell, one per mover per tick, for the [run report](I4sim#the-run-report) |
| `Fleet` | [fleet.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/fleet.h) | Movers, progress counters, per-tick controls and stop lines | Shared mover data that the components pass to each other; the counts of waiting movers |
| Routing | [routing.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/routing.h) | Nothing | Grid routes refined around stationary movers; Navigation recovery routes; the waypoint rule `PassWithinReach`, the target policy of each mover's `kinetra::RouteFollower` |
| `Traffic` | [traffic.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/traffic.h) | Gates, exit reservations, corridor recoveries | Junction and corridor admission, exit pockets, corridor recovery |
| `PredictivePassing` | [predictive_passing.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/predictive_passing.h) | Kinetra's `PassingCoordinator`, which holds plans, retry ticks and plan ids | [Predictive passing](#predictive-passing) |
| `Goals` | [goals.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/goals.h) | Nothing (a view built per call) | Setting a goal and cancelling what depended on the old one; holding places; parking interlock |
| `Production` | [production.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/production.h) | Producers, products, workload generator | Scheduling, queues, processing, recipes |
| `MotionStep` | [motion_step.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/motion_step.h) | The pipeline of a motion tick, whose systems hold RIGHT OF WAY's grants, the snapshot's storage, the steering's aids, SAFETY STOP's counters and the contact tracker with its counters | Orders the systems of a motion tick and the steps of each mover's move ([a motion tick](I4sim#a-motion-tick)): RIGHT OF WAY, route following, the snapshot, coordination, steering, SAFETY STOP, integration, arrival, contacts |
| `MakeWay` | [make_way.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/make_way.h) | Kinetra's request lifecycle, the factory route adapter, and when each yielding mover's trip ended | Checked parking relief after stall observation, including outward withdrawal from newly protected space; gives a yielding mover that is stranded after its trip, standing still or driving without getting nearer, back to the factory |
| `EventLog` | [event_log.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/event_log.h) | Recording flag, events | Opt-in passing, contact, stall, make-way and safety-stop events; Kinetra's [`EventLog`](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/simulation/events.h) over i4sim's event type, which a simulation stops at construction |
| `Shuttle` | [shuttle.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/shuttle.h) | Shuttling movers, their two ends, the tick they all arrived | When shuttling movers turn together (`Simulation::shuttle`); decides only, `Simulation` sends the legs |
| `StallDetector` | [stall_detector.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/stall_detector.h) | Kinetra's [`StallDetector`](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation#stall-detection), which holds the observations and the active episode's onset diagnosis | Tell the detector each mover's state and route progress after motion, production and shuttle updates. Supply the inspector and record episode transitions. Keep a record of each stall (start, end, mover, reason, blocker, place), at most the 64 longest, and a count of all, for the [run report](I4sim#the-run-report) |

```mermaid
flowchart TD
    S[Simulation: tick order] --> P[Production]
    S --> M[MotionStep]
    S --> G[Goals]
    S --> SD[StallDetector]
    S --> MW[MakeWay]
    P --> G
    M --> G
    M -->|Check live reservations| MW
    M -->|Travelled distance| P
    G --> T[Traffic]
    G --> PP[PredictivePassing]
    G --> R[Routing]
    PP --> R
    T --> F[FloorPlan and Fleet]
    PP --> F
    R --> F
    PP --> E[EventLog]
    M --> E
    SD -->|Fleet only| F
    SD --> E
    MW --> SD
    MW --> G
    MW --> R
    MW --> E
    MW -->|Shuttling movers are no blockers| Sh[Shuttle]
```

*Takeaway:* dependencies point down to the floor and the fleet, without a cycle. Only `Goals` gives a mover a new goal, so a new goal always ends the mover's corridor recovery and passing plans. `MotionStep` reaches traffic and passing through the same `Goals` view, which the context of its pipeline carries to every system of a motion tick. Components store no references to each other: `Simulation` passes what each call needs, so copying a simulation cannot leave a reference into the original.

**Tick order.** `Simulation::tick` runs, in this order:

1. Count the tick and remember every mover's position for drawing.
2. Open a random product while the workload is on and fewer products than movers are open.
3. Refresh the heatmap on the first tick of every period of 0.05 s (ten ticks at the default step).
4. Run the parking interlock (`Goals::coordinate_parking`).
5. Move (`MotionStep::run`, a `kinetra::Pipeline` of six systems): grant and end rights of way and find the way a head-on holder's neighbor clears its leg (`RightOfWayAdapter`), prepare routes (`PrepareRoutes`), snapshot the bodies (`SnapshotBodies`), then corridor recovery, predictive passing and zone admission (`CoordinateTraffic`), then move each mover in turn (`MoveMovers`, a second pipeline of eight steps per mover): steer it against the snapshot and integrate it, with its move cut short where it would touch a neighbor where that one stands now, or cross a border (SAFETY STOP), and finally count and resolve contacts (`ContactResolver`). The systems and steps are listed under [a motion tick](I4sim#a-motion-tick).
6. Advance production and drop completed products.
7. Turn the shuttle: once every shuttling mover has stood still for `shuttle_pause_seconds` (2 s, 400 ticks at the default step), send each one to its other end through the checks of `move_to`.
8. Observe stall episodes, count each mover in its floor cell (`FloorPlan::count_presence`), give stranded yielding movers back to the factory, then advance MAKE WAY trips.
9. Update waiting counters.
10. At the tick whose step reaches the blueprint's time cap, change to `RunState::finished`; the window then opens the [run report](I4sim#the-run-report).

**Rules in seconds.** Every rule with a time or a length is named once in [simulation_constants.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/simulation_constants.h) and converted to steps in `per_tick_settings()`, at least one step each. The ones a reader meets most:

| Rule | Value | Where it acts |
| --- | --- | --- |
| `stall_seconds` | 0.6 s | A mover without route progress counts as stalled; corridor recovery and passing retry after as long |
| `obstruction_seconds`, `replan_seconds` | 0.5 s | A route is refined around standing movers, or planned again |
| `right_of_way_seconds`, `stranded_seconds` | 2.4 s, 1.2 s | The longest right of way; a yielding mover stranded after its trip goes back to the factory |
| `departure_wait_seconds`, `make_way_timeout_seconds` | 6 s each | DEPARTURE CHECK's longest wait; a MAKE WAY trip that cleared nothing ends |
| `passing_timeout_seconds`, `passing_resume_seconds` | 1.2 s, 0.1 s | A passing plan without progress, or waiting for a mover in its lane, ends; a lane clear this long resumes |
| `heatmap_period_seconds`, `generation_seconds` | 0.05 s, 0.005 s | The heatmap refresh; at most one new product per period |
| `processing_seconds` | 5 s | One interaction of a recipe |
| `clearance_mm`, `same_point_mm`, `arrival_distance_mm` | 2 mm, 0.05 mm, 0.1 mm | The gap of footprint checks and avoidance; two places that count as one; the distance of an arrival snap |
| `stop_speed_mm_s`, `negligible_cut_mm_s` | 10 mm/s, 2 mm/s | Below it a mover stands; a SAFETY STOP cut no larger is not a stop |

Lengths are multiplied by the blueprint's `length_scale`; times are not.

**Mover state.** Each axis of a mover's state is one value. The lifecycle:

```mermaid
stateDiagram-v2
    [*] --> idle
    idle --> moving: goal with a route
    idle --> unreachable: goal without a route
    moving --> idle: arrival at the destination
    moving --> unreachable: replanning finds no route
    unreachable --> moving: new goal with a route
    moving --> moving: new goal with a route
```

The goal kind says who chose the goal: `automatic` (production, parking), `manual` (an operator command or a shuttle leg, kept until arrival), `parking_staging` (waiting outside another mover's route), or `making_way` (temporarily leaving a parking place and returning on a checked route). Both temporary goal kinds survive arrival at their refuge. The operator hold (`operator_held`) is independent of both. `Coordination` holds what traffic, passing and the right of way decided in the last tick; several of its flags can be true at once. `mover_status` reduces this to the HUD's status. The stall detector observes completed ticks and exposes episodes through `Simulation::stalls().details()` for the [inspector](I4sim#controls). MAKE WAY also uses active episodes to decide when to check a route.

## Execution

### The tick

A fixed tick generates bounded local workload, refreshes occupancy, moves agents using a consistent neighbor snapshot, and advances products through their states; no network services participate.

```mermaid
stateDiagram-v2
    [*] --> waiting: opened, at most one per 0.005 s, fewer open than movers
    waiting --> transporting: a producer of its next step and a mover found
    transporting --> queued: its mover arrived, at the processing place or a holding place
    queued --> transporting: head of the queue, its mover leaves the holding place
    queued --> processing: head of the queue at the processing place
    processing --> processing: the next step at the same producer
    processing --> waiting: the next step at another producer
    queued --> waiting: producer blocked, the mover heads home
    transporting --> waiting: producer blocked
    processing --> completed: recipe done
    completed --> [*]: leaves the open products at the end of the tick
```

*Takeaway:* a product keeps its mover from its first transport to its completion; only the head of a queue holds the processing place.

- **Choosing a producer.** The cheapest producer that supports the step, weighing its queue against the transport distance; a producer reserves a bounded queue slot (`producerMaxQueue`) before transport starts. A product that found every supporting producer blocked or full is not searched for again until a queue or a block changes (`Production`'s availability count), and is then scheduled in the tick after.
- **Choosing a mover.** The nearest free automatic mover that can depart toward the producer, the first by index among equally near ones; movers are tried nearest first, and the first with a departure route wins. A mover at an enclosed parking place counts one mover length farther, so an outer mover goes first.
- **At the producer.** Consecutive interactions at the same station keep its reservation; any other completed interaction releases the processor and clears its approach. Each interaction takes 5 s. A blocked producer pauses its processing and takes no product; a held mover keeps its product, and both resume.

### Occupancy and steering

Grid occupancy uses the original four-corner contributions of 4/8/16 per mover according to its size relative to a cell. The occupancy includes the querying mover itself, so high local weight alone does not trigger replanning. After 0.5 s without progress, weighted A* reconsiders the route; progress is measured along the remaining polyline rather than straight-line distance to the destination. With `MotionSettings::path_planning` off, the grid route only decides whether a goal is reachable; the route a mover follows is the destination alone, and local steering with the wall constraints carries it there. Optional route recovery uses the existing finer geometric planner around actual bodies; it is disabled by default. Steering profiles never switch automatically. Improved prediction, original priority steering, experimental tangent/spring steering and experimental Reciprocal avoidance are selected explicitly. The local priority is overlap safety, predictive avoidance, then seek/arrival, followed by wall-normal velocity constraints; acceleration and speed are capped at `MotionSettings::speed` and `acceleration_limit`, given in mm/s and mm/s² and converted to the step (2 mm and 0.6 mm per tick at the default 200 steps per second). Lab's default lookahead is 0.16 s, 32 steps. Improved steering opts into exact rectangular clearance for axis-aligned mover pairs; the engine's conservative circular envelope remains the default for existing consumers. Parked/processing movers have zero prediction velocity and are fixed during mover-pair contact correction, so passing traffic cannot displace their reservations.

Reciprocal adapts the shared [avoidance controller](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/simulation/avoidance.h) in millimeters per step with `dt = 1`, and gives an overlapping pair 0.005 seconds to come apart at every step (`overlap_horizon`). It reads an immutable snapshot; parked and blocked neighbors are noncooperative. Pairs use exact fixed axis-aligned rectangular envelopes with 2 mm clearance per axis; mixed shapes in the shared controller retain enclosing circles. Improved remains the default while factory throughput and contact behavior are evaluated. The last movement tick's `AVOID LIMIT` counter includes infeasible constraints and subsequent contact/border overrides. Existing wall constraints and rectangular contact correction still apply; reciprocal feasibility alone does not certify the final command or guarantee progress.

### Parking traffic

Optional `MotionSettings::parking_traffic` is application-owned parking coordination,
independent of the steering profile and disabled by default. Before movement, an
automatic return whose parking footprint intersects an active non-parking route
is redirected to a free staging cell outside protected routes. Deferred movers
retain their own parking reservation and cannot be allocated to a new product.
The original parking goal resumes when the conflict clears. New production or
manual goals cancel deferral; blocked departures stop protecting their route.
Disabling the option restores deferred parking goals without teleporting bodies.
Staging changes goals, while the existing steering and contact paths still govern
all movement. Decisions use stable mover order and are retried each tick; waiting
counts are exposed as `PARK WAIT`. Already parked, blocked and manually commanded
movers are not relocated. If no staging cell is available, the existing goal and
local avoidance remain active. This is a parking interlock, not intersection
reservation, corridor scheduling or a guarantee against starvation/deadlock.

### Junction traffic

```mermaid
stateDiagram-v2
    [*] --> Approaching
    Approaching --> Requesting: next zone within the route lookahead
    Requesting --> Waiting: exit pocket not clear, or an older request
    Waiting --> Requesting: next tick
    Requesting --> Admitted: oldest eligible request, exit pocket reserved
    Admitted --> [*]: left the zone and stopped requesting
```

*Takeaway:* a waiting mover stops at a stop line outside the zone; an admitted one keeps its exit reserved until it has left.

Optional `MotionSettings::junction_traffic` detects isolated T/+ cells whose open
cardinal neighbors are degree-two corridor cells. It uses the shared
[`TrafficGate`](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/simulation/traffic.h), with one gate per
junction and spatially indexed candidate queries. Movers request their next zone
within a bounded route lookahead. A braking-travel check retains approaching
requests after goal changes until coasting can no longer enter the zone. Complete physical-occupancy snapshots include
parked and blocked movers. Non-admitted approaches get temporary stop lines enforced
by the existing acceleration-bounded border controller; they appear noncooperative
to reciprocal avoidance. Occupants may always exit. Goals are preserved and all
routes are prepared before the admission snapshot when junction coordination is
active. With no detected junctions, route preparation retains its original order.

The option is off by default. `CROSS WAIT` exposes waiting movers and detected zone
count. `EXIT` counts requests/approaches held for exit space. The boundary layer
outlines junctions in cyan and admitted exit pockets in lime. Disabling clears
logical gates, reservations and waits without moving bodies. A stopped occupant
continues blocking admission; there is no expiry timer.

Before a new grant, i4sim follows the route to the first fully clear exit and
reserves its swept rectangular footprint plus a bounded braking pocket (clipped
to the next waypoint). Static geometry, other bodies, their braking travel and
existing exit reservations must leave this pocket clear. A goal ending inside the
junction supplies no exit and is ineligible for a new grant. A MAKE WAY mover contributes physical
occupancy and may withdraw from a newly enabled zone. Its temporary trip makes no
new admission or exit request. The oldest eligible
request may pass a blocked request, whose FIFO ticket remains intact. An admitted
exit stays reserved while that agent still requests or physically occupies the
zone, including after a goal change; it is not revoked by later readiness changes.
Other approaches get bounded stop-line constraints outside that pocket. Bodies
already inside a pocket or junction may leave freely; a mover that braked before a
pocket rests flush against its edge and is not inside, which takes more than 0.01 mm. Physical queries reuse the
movement snapshot's spatial index.

This reserves space to clear the junction, not the entire outbound route. Existing
intrusions, infeasible braking after late activation, opposing single-lane traffic,
adjacent intersection complexes and permanently occupied zones still require
additional policy; this is not a general liveness or collision-free guarantee.

### Corridor traffic

Optional `MotionSettings::corridor_traffic` applies the same gate/exit machinery to
whole straight single-cell corridors. The detector collects maximal horizontal or
vertical runs bounded on both sides by blocked cells, up to 256 cells long. Both
ends must open into a free three-cell-wide, two-cell-deep room. Dead ends, bends,
complex branches and longer runs are excluded. Zones store their actual rectangular
bounds and axis; existing junction APIs keep their original indexing.

Corridor admission is exclusive for the entire run. Waiting approaches stop far
enough into the entrance rooms to leave a full mover-length exit pocket plus
braking space free at either end, including when a parked occupant has no departure
route yet. The holder's actual exit is reserved and protected through the existing
readiness checks and bounded stop-line controller. After it fully clears the
corridor, the next request may enter; local reciprocal avoidance handles passing
in the wider room. Manual destinations and original parking reservations stay
intact. The application reuses the existing shared `TrafficGate` without an engine
API extension.

The option is disabled by default and lives under DEBUG → TRAFFIC → CORRIDOR TRAFFIC,
with the other traffic policies. Blue outlines identify controlled corridors, lime outlines their reserved
exits, and `LANE WAIT` reports waiting movers/detected corridor count. Admission and
reservation state are cleared only for disabled policy types.

### Corridor recovery

```mermaid
stateDiagram-v2
    [*] --> Stalled: two opposing occupants, 0.6 s without progress
    Stalled --> Checking: at most four retreat candidates
    Checking --> Stalled: none valid, retry after 0.6 s
    Checking --> Retreating: shortest valid path to a refuge
    Retreating --> Waiting: settled in the refuge
    Waiting --> [*]: the passing mover cleared the corridor
```

*Takeaway:* only the yielding mover moves; both keep their destinations, and a new goal cancels the recovery.

With exactly two active, unblocked opposing occupants, recovery may start after
both have at least 0.6 s without route progress and speed at most 10 mm/s.
At most four candidates are checked: either mover reversing to either side of its
entrance room. Static footprint-aware routing and 2 mm peer/reservation clearance
must validate the complete retreat path and refuge against the current snapshot,
leg by leg with Kinetra's swept box tests (`swept_box_overlaps`, `swept_path_overlaps`
in [physics.h](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/simulation/physics.h)).
Refuges account for the mover's full rectangular footprint, including bodies longer
than a cell. The shortest valid path wins; equal costs prefer the higher stable ID.
Unsuccessful checks retry no more often than every 0.6 s.

The passing mover holds its initial position while the yielding mover follows a
private temporary route. Once settled in the refuge, the yielding mover waits until
the other fully clears the corridor. Both then resume ordinary control. Temporary
control targets retain original destinations, manual flags, task state and parking
reservations; movement still uses normal avoidance, border constraints and bounded
acceleration. Temporary targets cannot complete a production arrival. A new goal
cancels the affected recovery immediately; configuration rebuilds its routes, and
disabling corridor traffic clears recovery without moving bodies. Blocking a
participant suspends its motion and can be resumed. `RETREAT` counts active
recoveries, and mauve path arrows show the current temporary steering target.

The mechanism does not relocate permanent blockers, handle three or more opposing
occupants, coordinate branched networks, or guarantee starvation freedom. A refuge
is checked when the manoeuvre is selected; later intrusions can still delay it via
local avoidance. Without a clear path/refuge, logical admission stays protected
and no forced escape or teleportation is attempted.

### Routing and departures

Weighted routes validate the mover's rectangular footprint on every swept link,
including exact start and destination coordinates. Contiguous wall segments are
merged so raster seams do not create artificial corners. Wall constraints bound
approach speed and penetration recovery without replacing steering along a wall;
all profiles retain their goal braking. The BORDER arrow of FORCES shows the applied
acceleration correction. Final arrival requires position error below 0.1 mm,
speed below 10 mm/s and a clear snap to the reserved destination.

Parking routes whose cell-center approach crosses a stationary mover are refined
with a bounded visibility graph using the original grid waypoints and expanded
rectangular mover corners: Kinetra's `route_around_boxes`
([box_route.h](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/simulation/box_route.h)) with
i4sim's 2 mm clearance, corners 3 mm beyond touching and at most 256 nodes. The same refinement runs after sustained lack of
progress, including movers that have stalled for at least 0.5 s. This supplies
safe aisle approaches without a circular envelope excluding a tight parking slot.
Initial transport allocation requires a clear departure route around stationary or
stalled bodies. If refinement finds no connection or exceeds its 256-node budget,
allocation skips that mover. Ordinary routing can use the weighted route in those
cases. When a product already has a mover and reaches the front of the producer's
queue, a mover waiting at its holding place departs along the same refined route when
there is one, and along ordinary routing otherwise. The [stall detection replay](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-26-i4sim-stall-detection#problem)
shows how ordinary routing can leave a mover with an obstructed first leg. With DEPARTURE
CHECK on, that departure needs the refined route; without one the mover keeps
waiting at its holding place for at most 6 s, then departs as before
([departure check](I4sim#traffic-policies)). A mover whose parking
place is enclosed by its parked neighbors is allocated after the outer ones and, while
its product waits, holds elsewhere ([waiting for a producer](I4sim#waiting-for-a-producer)).
Other moving traffic still uses local avoidance. Optional geometric recovery is a separate policy.

### Stall diagnosis

`StallDetector` observes, after every tick, each mover on its own route outside any coordination; a mover under another control (a traffic wait, a corridor retreat, a passing plan, a MAKE WAY trip) moves unobserved, and one that stands still is a stationary blocker to the others. At an episode's onset it names a reason with Kinetra's [stall detection](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation#stall-detection): a stationary blocker on the leg within braking reach, an opposing mover (legs more than about 143 degrees apart), a neighbor pushing the mover back (within 1.6 times the two half diagonals and about 78 degrees of the leg), oscillation (two reversals of more than 2 mm, larger than the small adjustments of stationary steering), or none found. The inspector shows it, the event log carries it, and MAKE WAY and RIGHT OF WAY act on it.

### Route recovery

Route recovery plans in millimeters, with `kinetra::Navigation` at a resolution of a quarter of the smaller factory cell dimension and the mover's clearance as its radius. Navigation measures its departure, tolerances and obstacle index in grid steps ([navigation](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation-planning#scale-and-limits)), so a factory in millimeters needs no conversion to stay within the index's limits.

### The loader

The loader accepts case-insensitive property names and string/numeric IDs, expands original groups, checks model names, nonnegative integer fields, finite dimensions, queue bounds and duplicate model-qualified IDs. Inputs are limited to 8 MiB, 10000 movers/producers and one million grid cells. Error messages include the source path. JSON may nest to any depth: property names are lowered without recursion. A libFuzzer target checks that no input crashes the loaders ([blueprint fuzzing](I4sim-tests#blueprint-fuzzing)). H/Madrid stations intentionally extend beyond the navigable world; their processing rectangles remain inside it.

## Compatibility and fidelity

The [application guide](I4sim#provenance-and-differences) is authoritative for intentional differences. This is a local C++ implementation of the case, not a binary-compatible replacement for actor/MQTT contracts. Numerical trajectories and asynchronous task ordering differ. Neither bit-for-bit behavioral parity nor identical throughput is established by the tests.

## Predictive passing

Kinetra supplies the [conflict prediction, lane candidates and guard](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation#predictive-passing)
and the `PassingCoordinator` that owns plan state, priority, waiting and retries
([ADR 0018](https://github.com/SMB-M87/Kinetra/wiki/2026-11-27-decision-0018-stall-remedies-in-the-engine)).
i4sim tells it what each mover is (free, under another control, or standing), checks
each lane against its floor and traffic zones, restores routes after a plan, and logs
the plan's events with the factory's end reasons.

[Lab coordination](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/src/simulation/predictive_passing.cpp) is an opt-in policy
for Improved and Reciprocal. It predicts conflicting, approximately opposite route
headings using preferred speed and a footprint-dependent lookahead. Detection uses
an immutable spatial snapshot; sorted encounter times and mover IDs make pairing
deterministic. Each mover can join one pair. Original destinations, product ownership
and manual commands remain intact; this policy overrides the current steering target.

Pairs commit to two stages: both reach stationary entry points in separate lateral
lanes, then both reach exit points beyond the encounter before replanning to their
original goals. Formation requires longitudinal separation of at least twice the
combined projected half extents plus 32 mm. Lane offsets use each rectangular
footprint plus 8 mm; two side choices and three shared lateral translations allow
passing near a wall. Temporary points use intermediate-waypoint braking. Both
participants must be within 0.1 mm and below 10 mm/s before a stage completes.

Every formation/crossing sweep checks static grid clearance with 2 mm footprint
inflation, all other mover footprints in the snapshot, detected traffic zones, and
the swept envelopes of existing pairs. Detected narrow passages are excluded even
when their optional admission policy is off. Corridor recovery has precedence, and a mover with a checked MAKE WAY route stays out of new passing plans.
If no candidate fits, ordinary steering keeps its existing route.

Every tick a guard rechecks each participant's remaining legs against the current
bodies. A stationary mover (idle, unreachable or held) on a remaining leg, or a mover
driving toward the participant along its lane, ends the plan as `obstructed`. A mover
predicted, along its current velocity, to enter the lane the participant reaches within
the steering horizon plus its braking distance makes the participant stop at its braking
point; it resumes once that lane has been clear for 0.1 s, and a 1.2-second wait ends
the plan as `obstructed`. Participants yield to movers outside every plan and to older
plans, and ignore movers behind them.

Disabling the feature, blocking a participant or issuing a new goal releases the
pair and rebuilds the original routes. A pair also releases after 1.2 s without
measurable progress. After a plan that did not complete, both participants wait 0.6
s before retrying; after a completed one, or one that a new goal or switching the
feature off ended, they may pair again from the next tick. Body positions
are never snapped by this policy. Existing local avoidance and contact correction
remain active. The guard predicts along current velocities; this is not a general
collision-free or starvation-free scheduler.

Each plan has an id. With the event log on (`Simulation::record_events`), the
simulation records the plan's formation with both entry and exit targets, the start
of crossing, and its end with the first reason that applied, in the order the policy
checks them: disabled, participant stopped, participant held, corridor recovery took a
participant, obstructed, no progress, completed, or a new goal. Contact starts are recorded
with tick and participants, flagged when a participant was in a plan. Recording never
changes a decision. The [pressure scenarios](I4sim-tests#golden-and-pressure-lines)
require contact-free arrival in situations a formation check alone does not cover.
The [regression and benchmark guide](I4sim-tests) describes coverage.

## Verification

See [i4sim tests](I4sim-tests), [Lab integration commands](Project-overview#tests-and-resources) and [independent engine checks](https://github.com/SMB-M87/Kinetra/wiki/Work-development). Validation must include all original blueprints, complete recipes, a loaded factory under local workload, existing applications, graphics input, and the public engine consumer.

Contact episodes are counted per unordered mover pair or mover-boundary segment before physical correction. Pair/segment duration is tracked separately in ticks. The 0.001 mm artificial thickness of wall collision proxies is excluded; touching a wall without physical penetration is not a contact. Forces use a shared pre-step snapshot; contacts use the integrated snapshot and are resolved once per pair. Manual goals reserve free movers until arrival without interrupting other assignments; a manual goal near a wall or a blocked cell moves to the nearest point of its cell where the mover fits (Kinetra's `fitting_point`).
