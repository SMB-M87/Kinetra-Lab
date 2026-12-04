# Optimization 3: geometry and avoidance with a guarantee

Status: accepted · Issue: [#245](https://github.com/SMB-M87/Kinetra-Lab/issues/245) · Related: [numerical foundation](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-numerical-foundation) ([#244](https://github.com/SMB-M87/Kinetra-Lab/issues/244)), [test foundation](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation) ([#243](https://github.com/SMB-M87/Kinetra-Lab/issues/243)), [#380](https://github.com/SMB-M87/Kinetra-Lab/issues/380)

Today no steering profile keeps movers apart on its own: i4sim's SAFETY STOP cuts the moves that steering would let touch, and Demo's agents touch about twice per run. This document designs avoidance that is collision-free by construction, on geometry that is exact where it decides: a distance and time-of-impact core (GJK and EPA) for every convex shape, exact orientation predicates, a broad phase that misses no pair a step can reach, and reciprocal avoidance whose hard constraints always leave a feasible velocity. SAFETY STOP then goes: a contact the guarantee misses is counted, not cut, and i4sim needs fewer steering profiles. It is the design step of #245 and changes no code. Every load-bearing choice was settled with the user on 2026-12-04 and is recorded under [Decisions](#decisions).

## Table of contents

- [What the labs do now](#what-the-labs-do-now)
- [Goals and non-goals](#goals-and-non-goals)
- [Acceptance](#acceptance)
- [Design](#design)
  - [Where the guarantee breaks today](#where-the-guarantee-breaks-today)
  - [Guaranteed reciprocal avoidance](#guaranteed-reciprocal-avoidance)
  - [The geometry core: GJK, EPA and time of impact](#the-geometry-core-gjk-epa-and-time-of-impact)
  - [Exact predicates](#exact-predicates)
  - [The broad phase](#the-broad-phase)
  - [Contacts counted instead of SAFETY STOP](#contacts-counted-instead-of-safety-stop)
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
| Kinetra, contacts | `collide()` finds circle, oriented box and convex polygon contacts by the separating axis test (SAT) and clips the incident edge for a manifold; its rounding guards are relative since #244 | [physics.cpp](../../external/Kinetra/src/simulation/physics.cpp), [physics.h](../../external/Kinetra/include/kinetra/simulation/physics.h) |
| Kinetra, sweeps | `World::step` runs two substeps, each a swept event loop with a budget of 8 events per moving body and 6 correction passes; only bodies that do not turn are swept (`sweep_supported`): a turning box or polygon can tunnel. `sweep_translation` sweeps any convex shape at a fixed angle | [physics.cpp](../../external/Kinetra/src/simulation/physics.cpp) |
| Kinetra, boxes | `clear_box_move` and `box_pair_time_of_impact` cut axis-aligned box moves at the exact time of impact of a pair, with a gap; only axis-aligned and not turning | [physics.h](../../external/Kinetra/include/kinetra/simulation/physics.h) |
| Kinetra, avoidance | `avoid_collisions` and `reciprocal_steer`: ORCA-style half-planes over the Minkowski sum of each pair (circles; rectangles, an octagon when they turn apart; mixed pairs as circles or rounded rectangles), with speed and acceleration limits. Infeasible constraints fall back to a bounded minimax relaxation and report `feasible = false`; its header says it is "not a general collision-free guarantee" | [avoidance.h](../../external/Kinetra/include/kinetra/simulation/avoidance.h), [avoidance.cpp](../../external/Kinetra/src/simulation/avoidance.cpp) |
| Kinetra, broad phase | `OverlapSweep` (sweep and prune on x, exact against a test of every pair), `BoundsCache`, `WideQuery`, `SpatialGrid` and `CollisionGrid`; `World` keeps its own grid | [broad_phase.h](../../external/Kinetra/include/kinetra/simulation/broad_phase.h) |
| i4sim, movers | Axis-aligned boxes that never turn; four profiles: Improved (priority steering, then seek-and-avoid), Original (priority steering alone), RVO experiment (tangent steering) and Reciprocal (Kinetra's reciprocal avoidance, 2 mm clearance, parked and held movers do not cooperate) | [mover_steering.cpp](../../labs/i4sim/src/simulation/mover_steering.cpp), [README](../../labs/i4sim/README.md#steering-profiles) |
| i4sim, SAFETY STOP | Cuts every move that would come within 0.05 mm of a neighbor or a border, at the pair's time of impact since #244 (`pairTimeOfImpact`); every cut above 2 mm/s counts in tier 1 of the objective; `ContactResolver` pushes touching movers apart | [safety_stop.cpp](../../labs/i4sim/src/simulation/safety_stop.cpp), [contact_resolver.cpp](../../labs/i4sim/src/simulation/contact_resolver.cpp), [README](../../labs/i4sim/README.md#safety-stop) |
| Demo | Agents are circles, boxes and polygons (`population.cpp`), steered by `reciprocal_steer` with `MixedPairs::shapes`, the player steered by its input, terrain as noncooperative walls; `World::step` resolves what avoidance lets touch | [tick.cpp](../../labs/demo/src/world/tick.cpp), [README](../../labs/demo/README.md#a-tick) |

What that gives, as measured:

- **i4sim relies on SAFETY STOP.** On #244's measurement (Lab `2abd81f`), Improved cuts above the negligible length at every step (0.66 to 1.73 mover-seconds per run), Reciprocal at the default step (0.49) and Original hardly (0.02); with the exact relaxation Reciprocal at the default step still cuts 0.076 mover-seconds per run where 1600 steps per second cut none ([i4sim's convergence checks](../../labs/i4sim/tests/README.md#convergence-checks)). Throughput ranks Original (935 products per hour) over Improved (908) over Reciprocal (880) at the default step ([#244, Problem](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-numerical-foundation#problem)); [original-reciprocal.json](../../labs/i4sim/experiments/original-reciprocal.json) finds Reciprocal *worse* than Original on every tier.
- **Demo's agents touch.** Its standard experiment, after #244, has no deep overlap and no exhausted sweep (tier 1 zero) and 2.16 contact episodes per run (tier 2); legacy steering 10.15 ([Demo's comparison](../../labs/demo/README.md#the-comparison)). Which pairs touch (agent with agent, with the player, with a prop) is not counted.

## Goals and non-goals

Goals:

- Reciprocal avoidance in Kinetra that keeps every pair of cooperating bodies, and each against fixed obstacles and bodies that keep their velocity over the step, at least the clearance apart at every step, for circles, boxes (axis-aligned or turned) and convex polygons, at every step size.
- A geometry core in Kinetra for convex shapes: distance and closest points (GJK), penetration depth (EPA), and the time of impact of moving and turning bodies, so `World::step` sweeps turning bodies too.
- Exact orientation predicates where a sign decides topology: the avoidance solver's half-plane tests, polygon convexity, segment crossings in navigation.
- A broad phase that, for the guarantee, provably lists every pair a step can bring within the clearance.
- SAFETY STOP removed: what it cuts today becomes a count of contacts, tier 1 of the objective, which the guarantee keeps at zero.
- Fewer steering profiles in i4sim ([D5](#d5-i4sims-steering-profiles)).
- A plan in small pull requests behind switches, each with a measured gain of its own.

Non-goals:

- Any code, test or recording change; this document is text only.
- Path planning around turning bodies, and a guarantee against bodies that do not cooperate and change their velocity within a step: the player, pushed props ([D1](#d1-who-the-guarantee-covers)).
- Physics response (impulses, friction): `World::step`'s contacts stay as they are, for what is not avoided.
- The passing side by the floor's orientation (#380), which this plan touches but does not decide.

## Acceptance

Measured with `kinetra_bench` on each lab's objective (#243) and convergence gates (#244), 30 seeds:

| Lab | Gate | Pass |
| --- | --- | --- |
| i4sim | Tier 1, contacts between movers and with borders (in mover-seconds, as SAFETY STOP's cuts are counted today), under Reciprocal with the guarantee and without SAFETY STOP, standard floors, at 200, 400, 800 and 1600 steps per second | Zero in every run |
| i4sim | Throughput of guaranteed Reciprocal against Reciprocal without it, and against the profile it replaces ([D5](#d5-i4sims-steering-profiles)) | *Not worse* within 1 % |
| i4sim | Waiting per mover-hour with a goal | Reported; *worse* beyond 20 % is a finding with its replay |
| i4sim | #244's convergence gates | Still pass |
| Demo | Contact episodes between agents (a new column of `runs.csv`) | Zero in every run |
| Demo | Tier 2, every contact episode | *Better* than without the guarantee |
| Demo | Tier 3, legs per minute | *Not worse* within 1 % |
| Kinetra | Contract and property suites ([test plan](#test-plan)) | No overlap below the clearance in 10^6 randomized steps; GJK and EPA against SAT within rounding |

## Design

### Where the guarantee breaks today

A step is collision-free when the velocity each body takes keeps every pair apart until the step ends, and the position update moves the body by exactly that velocity. Today four things break that chain:

1. **An infeasible solve.** When the half-planes leave no velocity within the speed and acceleration limits, the minimax relaxation picks the least violation: a pair may then close. Acceleration limits make this common: a body closing fast cannot brake in one step to the velocity a short horizon asks.
2. **Inexact envelopes.** Mixed pairs as circles, and an octagon where a turned rectangle meets another, over- or under-approximate the Minkowski sum; an under-approximation lets a pair touch.
3. **Rounding at the decisions.** Which side of a half-plane a candidate lies on is decided in float with relative guards; a wrong sign near a boundary picks a velocity that crosses it.
4. **Missed neighbors.** Neighbors are queried by a range around the body; a pair that a step can bring together but whose bounds do not meet the range is never constrained.

The design closes each: hard constraints that always admit a feasible velocity (1), exact Minkowski sums by support functions (2), exact predicates (3), swept bounds in the broad phase (4).

### Guaranteed reciprocal avoidance

Two layers of constraints per pair, both half-planes in velocity space:

- **Hard constraints** over one step: the velocity set that keeps the pair at least the clearance apart until the end of the step *and* lets it still stop before contact under the maximum deceleration ([D2](#d2-acceleration-limits-and-the-guarantee)). Each body takes half of the change against a cooperating neighbor and all of it against a fixed obstacle or a noncooperating body that keeps its velocity. These constraints are built around the velocity that brakes at the maximum deceleration, which satisfies every hard constraint of every pair by induction: if every pair could stop before contact at the start of the step, each still can at its end. So the hard set is never empty, and no relaxation is needed.
- **Soft constraints**, today's ORCA half-planes over the horizon, which shape the motion; where they conflict with the hard ones, the solver relaxes the soft ones only (minimax over the soft set within the hard set).

The result reports which pair bound it and whether a soft constraint was relaxed (today's `feasible`), so Demo's `avoidance_limited_agent_s` keeps its meaning. A start that already violates the invariant (bodies placed touching, a teleport, a noncooperating body that changed its velocity) cannot be guaranteed; the solver then separates as today's `overlap_horizon` does and reports it; a contact that follows counts in tier 1 ([below](#contacts-counted-instead-of-safety-stop)).

The envelope is the exact Minkowski sum of both shapes grown by the clearance: for two axis-aligned boxes a box, for turned boxes and polygons the polygon of the summed support points, for a circle and a convex shape the shape rounded by the radius. The half-plane of a pair is the tangent at the sum's point nearest to the relative position, found by GJK on the sum ([geometry core](#the-geometry-core-gjk-epa-and-time-of-impact)); the step-based hard constraint uses the time of impact of the pair's relative move, which for non-turning pairs is the exact sweep Kinetra has and for turning ones conservative advancement.

### The geometry core: GJK, EPA and time of impact

- **GJK** gives the distance and the closest points of two convex shapes from their support functions alone, so one routine serves circles, boxes at any angle, polygons, their Minkowski sums and their rounded forms.
- **EPA** gives the penetration depth and normal of overlapping convex shapes, where GJK only says they overlap: the separation that the hard constraint's fallback and `collide()` for rounded shapes need.
- **Time of impact by conservative advancement:** advance both bodies by the largest time over which their distance (GJK) cannot reach zero given their linear and angular speeds, repeat until within a tolerance. It sweeps turning boxes and polygons, which `World::step` cannot today.
- **SAT stays for manifolds** of boxes and polygons, where it is exact and gives the clipped contact points a manifold needs; GJK and EPA run beside it ([D3](#d3-gjk-and-epa-beside-sat)).

### Exact predicates

A predicate whose sign decides what happens next is evaluated exactly: the orientation of three points (which side of a half-plane, convexity, crossing segments) and the comparison of two times of impact. The fast path evaluates in float with a static error bound; only inputs inside the bound fall to an exact evaluation (adaptive, after Shewchuk), so the common case costs a comparison more. Measured quantities (distances, depths, velocities) stay float with #244's relative guards; only signs become exact ([D4](#d4-exact-predicates)).

### The broad phase

Kinetra already has the parts: `OverlapSweep` (sweep and prune, exact against a test of every pair), `SpatialGrid` and `World`'s grid. The guarantee adds one requirement: a body's neighbors are queried with its **swept bounds** over the step, grown by its braking distance and the clearance, against the others' swept bounds, so no pair a step can bring within the clearance is missing from its constraints. That is a query on the existing structures, not a new one; a bounding volume hierarchy is not planned unless the bench shows the query cost (both labs' scenes are of uniform density, where a grid or sweep and prune does as well).

### Contacts counted instead of SAFETY STOP

SAFETY STOP goes in the step that turns the guarantee on ([D6](#d6-safety-stop)), behind the same switch until the final step removes its code:

- Where it cuts today, a count takes its place: a contact between two movers or a mover and a border, as `ContactResolver` finds it, in mover-seconds, as tier 1 of i4sim's objective, which today counts cuts above the negligible length. Contact episodes, as Demo counts them, are reported beside it.
- The guarantee keeps that count at zero; a contact it misses shows in tier 1 of the standard and convergence experiments and fails the guarantee gate, with its replay.
- `ContactResolver` still pushes touching movers apart, so a missed contact does not leave movers stuck inside each other.
- Original, which stays as the reference ([D5](#d5-i4sims-steering-profiles)), has no guarantee: without SAFETY STOP its contacts are counted, which is what the reference of the original factory shows.

## Kinetra and Lab

| Part | Where | Why |
| --- | --- | --- |
| GJK, EPA, conservative advancement, support functions of every shape and Minkowski sum | Kinetra (`physics.h`, or a new `geometry.h`) | Engine mechanism, no game rule |
| Exact orientation and time-of-impact predicates | Kinetra (`math.h`) | Used by avoidance, physics and navigation |
| Hard and soft constraints, the stop-admissible construction, the result's report | Kinetra (`avoidance.h`) | `avoid_collisions` and `reciprocal_steer` are Kinetra's |
| Swept-bounds neighbor query | Kinetra (`broad_phase.h`) | Shared by `World` and the labs' snapshots |
| `World::step` sweeping turning bodies | Kinetra | Demo's props and rotated agents |
| Which bodies cooperate, the clearance and deceleration per lab, which profiles remain | Lab (i4sim's `mover_steering.cpp`, Demo's `tick.cpp`) | Game rules |
| SAFETY STOP's removal, contacts as tier 1, the bench's guarantee gates, Demo's contact column by pair kind | Lab (`safety_stop.cpp`, the motion step, the bench adapters) | Lab rules and tooling |

## Plan in pull requests

As in #244: each behavior change lands on `main` behind a switch that is off by default (a Kinetra setting; in the labs a `geometry` object of a variant, `{"geometry": {"guaranteedAvoidance": true}}`), so every recording stays valid; each step is judged against the previous one in one build; the last step turns every switch on, removes the old paths and re-records once.

| Step | Pull request | Switch | Measured gain |
| --- | --- | --- | --- |
| 1 | This design, with its decisions settled (docs) | — | The decisions recorded |
| 2 | Lab: the baseline. Demo's `runs.csv` counts contact episodes by pair kind; i4sim reports cuts by cause (pair, border, which profile) and avoidance's infeasible solves; `guarantee.json` per lab with the [acceptance](#acceptance) as gates; it fails on `main` | — | The baseline per cause: how many contacts and cuts each of the four breaks of the [chain](#where-the-guarantee-breaks-today) explains, with prototypes in an unmerged branch |
| 3 | Kinetra: exact orientation predicates, used by avoidance's half-plane tests and polygon validation | `Predicates::exact` | Adversarial near-degenerate cases decided right; the scaling suites hold; cost within 2 % on the avoidance benchmark. Lab (pointer, `exactPredicates`): negligible cuts in i4sim fewer, the rest *equivalent* |
| 4 | Kinetra: GJK, EPA and conservative advancement; `World::step` sweeps turning bodies with it | `RotationalSweep::on` | GJK and EPA equal SAT's depth and normal within rounding on 10^5 random pairs; no tunnelling of a turning box at any speed. Demo (`rotationalSweep`): contact episodes involving props fewer, tier 1 stays zero |
| 5 | Kinetra: guaranteed reciprocal avoidance (hard and soft constraints, exact envelopes, swept-bounds neighbors) | `AvoidanceGuarantee::hard` | Property suite: no pair below the clearance in 10^6 randomized steps of cooperating crowds with fixed walls, at four step sizes and scales |
| 6 | Lab i4sim: contacts as tier 1 in place of SAFETY STOP's cuts; Reciprocal with the guarantee, which also switches SAFETY STOP off ([D6](#d6-safety-stop)) | `guaranteedAvoidance` | Tier 1, contacts, zero in every run at every step; throughput *not worse* than step 5's Reciprocal with SAFETY STOP; waiting reported |
| 7 | Lab Demo: agents with the guarantee | `guaranteedAvoidance` | Agent–agent contact episodes zero; tier 2 *better*; legs per minute *not worse* |
| 8 | Lab i4sim: the profiles ([D5](#d5-i4sims-steering-profiles)) | — (a removal) | The remaining profiles' standard experiment equal to its recording |
| 9 | Lab: a mutation check of the guarantee gate | — | A mutation that drops a hard constraint, or reverts to the minimax relaxation, makes tier 1 nonzero and fails the guarantee gate |
| 10 | Kinetra and Lab: every switch on and removed, old paths and SAFETY STOP's code removed, one re-recording in a commit of its own | All removed | Step 9's switches-on variant and the new default equal bit for bit; every gate of the [acceptance](#acceptance) passes |

Steps 3 and 4 are independent of each other and of 5's design; 5 needs both. Step 2's baseline orders them by measured share, as #244's step 2 did.

## Decisions

Every decision below was settled with the user on 2026-12-04: D1 to D5 as the design recommended them, D6 with another option than recommended, which changed the [acceptance](#acceptance) and the [plan](#plan-in-pull-requests) to contacts counted in place of SAFETY STOP. Per decision: the choice, why, and the options not chosen in one line.

### D1. Who the guarantee covers

- **Choice:** cooperating bodies among themselves, and each against fixed obstacles and bodies that keep their velocity over the step (the player and pushed props for the step they are in). Settled with the user on 2026-12-04.
- **Why:** it covers what avoidance can know at the start of a step, and every i4sim mover (parked and held movers stand still).
- **Not chosen:** only among cooperating bodies (fixed walls and predictable bodies left soft); every moving body under a bound on how fast a noncooperating one changes its velocity (a bound on the player's input that Demo does not have, and agents shy of the player).

### D2. Acceleration limits and the guarantee

- **Choice:** braking-aware hard constraints: a pair must be able to stop before contact at the maximum deceleration, so braking is always feasible. Settled with the user on 2026-12-04.
- **Why:** the only option that guarantees within the limits each lab sets; it costs some speed in dense traffic, which the throughput gate measures.
- **Not chosen:** an emergency brake beyond the acceleration limit, counted (breaks the movers' physical limits); hard constraints over one step without braking (no guarantee where a solve is infeasible).

### D3. GJK and EPA beside SAT

- **Choice:** GJK and EPA beside SAT: for distance, the depth of rounded shapes and the time of impact; SAT and clipping stay for box and polygon manifolds. Settled with the user on 2026-12-04.
- **Why:** SAT is exact and measured for manifolds today; GJK adds what SAT cannot do, sweeping turning bodies.
- **Not chosen:** GJK and EPA instead of SAT (every contact changes for no gain the acceptance asks for); no GJK, SAT extended to sums and swept (cannot sweep turning bodies).

### D4. Exact predicates

- **Choice:** adaptive exact orientation, a float filter with an exact fallback, for the predicates that decide a sign. Settled with the user on 2026-12-04.
- **Why:** the guarantee needs signs that are right, not likely right; the filter makes the common case cost a comparison.
- **Not chosen:** double with an error bound and a symbolic tie-break (still wrong inside its bound for coordinates far apart in magnitude); float with #244's relative guards (break 3 stays open).

### D5. i4sim's steering profiles

- **Choice:** guaranteed Reciprocal becomes the default; Original stays as the reference of the original factory; Improved and the RVO experiment are removed once guaranteed Reciprocal is *not worse* than Improved on throughput. Settled with the user on 2026-12-04.
- **Why:** fewer profiles, as the issue asks, with the comparison to the original kept. If guaranteed Reciprocal stays *worse* than Improved, Improved stays until it is not.
- **Not chosen:** all four kept behind a safety filter (four profiles to maintain and measure); guaranteed Reciprocal only (the reference the lab compares against lost).

### D6. SAFETY STOP

- **Choice:** SAFETY STOP is removed, in the step that turns the guarantee on; contacts are counted as tier 1 where it cuts today. Settled with the user on 2026-12-04, departing from the design's recommendation (SAFETY STOP kept as an assertion that fails tests and bench runs and still cuts in the application).
- **Why:** one mechanism keeps movers apart, the guarantee, and what it misses is measured where it happens instead of hidden by a cut; the guarantee gate's zero contacts is the same requirement as an assertion that never fires.
- **Not chosen:** SAFETY STOP as an assertion that cuts and logs in the application (two mechanisms to maintain); a hard assertion that throws everywhere (a session ends on a rounding case).

## Test plan

| Goal | Check |
| --- | --- |
| The guarantee holds | Kinetra property suite: random crowds of circles, boxes, turned boxes and polygons with fixed walls, cooperating, at four step sizes and power-of-two scales, 10^6 steps: no pair below the clearance unless it started there; every hard set nonempty |
| GJK and EPA are right | Against SAT's depth and normal on random overlapping pairs, within rounding; distance against brute force on polygons |
| Time of impact sweeps turning bodies | A thin turning box at high angular speed against a wall: no tunnelling at any step |
| Signs are exact | Near-degenerate orientation cases (collinear within an ulp, far from the origin) decided as exact arithmetic decides them |
| No neighbor is missed | A pair placed so that only swept bounds meet: constrained |
| Long runs | `guarantee.json` per lab and #244's convergence experiments pass their gates |
| The gate catches a regression | A mutation that drops one hard constraint, or reverts to the minimax relaxation, fails the guarantee gate |

Level of this pull request: Docs.

## Review

- **Braking-aware constraints cost throughput.** A safety distance that grows with the closing speed slows dense traffic; Reciprocal is already *worse* than Original. The throughput gate and step 2's baseline decide whether D2 A is affordable; if not, a lower deceleration assumption is the lever, not dropping the guarantee.
- **The guarantee is conditional.** It holds from a valid start and against bodies that keep their velocity over the step (D1). A run that places bodies touching, or the player's input, is outside it, and the tests say so.
- **Without SAFETY STOP a miss is a contact.** A movers' contact the guarantee misses is no longer cut but counted and resolved by `ContactResolver` (D6); Original, the reference, touches without anything to stop it. Tier 1 and the guarantee gate are what make a miss visible.
- **Exact predicates touch Kinetra's hot loops.** The filter keeps the common case fast; step 3's benchmark measures it before anything else depends on it.
- **The plan stacks on #244's step 11.** i4sim's numerics switches must be on and gone before step 6 measures against them, or each step is judged against a moving baseline.

## Verification

Docs level: `python3 external/Kinetra/tools/check_docs.py`. The figures of [What the labs do now](#what-the-labs-do-now) are cited from the linked pages and #244's design; this design ran no new measurement, which step 2 does.

## Open points

- Which pairs Demo's 2.16 contact episodes per run are (agent with agent, the player, props) is not counted; step 2 counts it, and the acceptance's zero applies to agent pairs only.
- Whether the negligible cuts in i4sim are all rounding, and so removed by exact predicates, is step 3's measurement.
- How the passing side (#380) interacts with exact envelopes: a turned floor turns the Minkowski sums with it, which may remove the tie toward a world axis; each step records which #380 case changes.
