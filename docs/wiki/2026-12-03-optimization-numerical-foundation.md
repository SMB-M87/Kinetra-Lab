# Optimization 2: the numerical foundation, results that converge as the step shrinks

Status: accepted · Issue: [#244](https://github.com/SMB-M87/Kinetra-Lab/issues/244) · Related: [test foundation](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation) ([#243](https://github.com/SMB-M87/Kinetra-Lab/issues/243)), [convergence checks](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-convergence-checks), [step independence](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-step-independence), [#381](https://github.com/SMB-M87/Kinetra-Lab/issues/381), [#380](https://github.com/SMB-M87/Kinetra-Lab/issues/380), [#363](https://github.com/SMB-M87/Kinetra-Lab/issues/363), Kinetra's [power-of-two scaling](https://github.com/SMB-M87/Kinetra/blob/main/src/simulation/README.md#power-of-two-scaling)

A simulation whose results depend on its time step measures its step, not its rules. i4sim's Reciprocal waits half as long at its default step as at finer ones, and nobody can say which of the two is the factory. This document designs the numerical foundation of the optimization track: one stated integration scheme with a tick in defined phases, an exact time of impact for i4sim's SAFETY STOP, one tolerance policy in Kinetra, precision that does not depend on where a scene lies, and a convergence check per lab in the harness of #243 that fails when a step does not converge. It is the design step of #244 and changes no code. Every load-bearing choice was settled with the user on 2026-12-03 and is recorded under [Decisions](#decisions).

## Table of contents

- [Problem](#problem)
- [Goals and non-goals](#goals-and-non-goals)
- [Where the step dependence comes from](#where-the-step-dependence-comes-from)
- [Design](#design)
  - [What converges means](#what-converges-means)
  - [The integrator and the phases of a tick](#the-integrator-and-the-phases-of-a-tick)
  - [Time constants the step must resolve](#time-constants-the-step-must-resolve)
  - [Exact time of impact in SAFETY STOP](#exact-time-of-impact-in-safety-stop)
  - [One tolerance policy](#one-tolerance-policy)
  - [Precision far from the origin](#precision-far-from-the-origin)
  - [The convergence check per lab](#the-convergence-check-per-lab)
  - [Interactions with other issues](#interactions-with-other-issues)
- [Plan in pull requests](#plan-in-pull-requests)
- [Decisions](#decisions)
- [Affected areas](#affected-areas)
- [Test plan](#test-plan)
- [Review](#review)
- [Verification](#verification)
- [Open points](#open-points)

[Issues](https://github.com/SMB-M87/Kinetra-Lab/issues) · [Project overview](../../README.md) · [Documentation index](../README.md)

## Problem

**The default step is still the outlier, now measured with a verdict.** The convergence checks of 2026-11-30 found Reciprocal's movers waiting half as long at 200 steps per second as at 400 to 1600, from means over 30 runs ([convergence checks](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-convergence-checks#why-the-waiting-grows-under-reciprocal-the-movers-at-the-default-step)). On today's `main` (Lab `2abd81f`, Kinetra `5abbcf6`), with the harness of #243, each step against 1600 steps per second as the baseline, on the five standard floors, 10 seeds, 300 s with 60 s warm-up, Release, per run:

| Profile | Steps per second | Products per hour | Waiting, mover-s (by displacement) | Cuts above negligible, mover-s | Verdict against 1600 |
| --- | --- | --- | --- | --- | --- |
| Reciprocal | 200 | 880.5 | 47.9 | 0.49 | **worse** on tier 1 (+97 mover-ticks per run [83, 114]); waiting −37 % [−66, −12] |
| Reciprocal | 400 | 881.4 | 83.9 | 0 | inconclusive on throughput (+1.1 % [−1.0, +3.2]) |
| Reciprocal | 800 | 871.8 | 101.9 | 0 | inconclusive on throughput (−0.1 % [−2.1, +1.9]); waiting +18 % [−5, +42] |
| Reciprocal | 1600 | 864.3 | 99.7 | 0 | baseline |
| Improved | 200 | 907.5 | 12.0 | 1.66 | *better* on tier 1 (−69 % [−110, −34]); waiting +313 % [+156, +501] |
| Improved | 400 | 908.1 | 2.9 | 0.80 | *better* on tier 1 (−70 % [−105, −42]) |
| Improved | 800 | 900.3 | 4.9 | 1.73 | inconclusive on tier 1 (+31 % [−41, +106]) |
| Improved | 1600 | 909.0 | 3.8 | 0.66 | baseline |
| Original | 200 | 935.4 | 27.0 | 0.02 | **worse** on throughput (−1.0 % [−1.8, −0.3]) |
| Original | 400 | 937.8 | 29.3 | 0.02 | inconclusive on tier 1 |
| Original | 800 | 933.9 | 28.7 | 0.01 | inconclusive on tier 1 |
| Original | 1600 | 939.9 | 32.8 | 0.02 | baseline |

The means are per run; the verdict column is the harness's, whose tiers pool the floors with equal weight and count waiting per mover-hour with a goal, so its waiting change differs from the ratio of the means. Read with care: the comparison pairs runs at different steps, which decorrelate (the correlation within pairs of throughput ranges from −0.5 to 0.9 by floor), so pairing buys little, and 10 seeds give throughput intervals of about ±2 %. What the table shows:

- **Reciprocal waits half as long at the default step**, 47.9 against 83.9 to 101.9 mover-seconds per run: the acceptance's finding of 2026-11-30 holds on today's code and in the harness's own measure, which reads positions, not speeds. Unlike then, 400 also waits less than 800 and 1600 (−16 %), so the convergence is gradual rather than 200 alone.
- **At the default step Reciprocal's movers come too close.** SAFETY STOP cuts a move by more than its negligible length 97 mover-ticks per run at 200 steps per second and never at 400, 800 or 1600: a mover covers 2 mm, the whole clearance, in one default step, and the cut, made against neighbors where they stand, catches what the steering at finer steps avoids. Tier 1 decides the default step *worse* than the reference on its own.
- **Improved waits three to four times as long at the default step** (12.0 against 2.9 to 4.9 mover-seconds), a step dependence not seen before, small in absolute terms because Improved hardly waits.
- **Original's waiting by displacement is level** (27.0 to 32.8 mover-seconds), where its waiting by speed grows fivefold from 200 to 1600 steps per second (5.1 to 26.1): the measure of #243 already removed that artifact ([measure](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-convergence-checks#why-the-waiting-grows-under-original-the-measure)).
- **Throughput is nearly level**, as the convergence sweep found: every interval includes zero but Original's at 200, which loses 1.0 % [−1.8, −0.3] and so is decided *worse* by the objective's 1 % margin.
- **Tier 1 counts mover-ticks, which depend on the step themselves:** a cut that lasts as long counts eight times as many ticks at 1600 as at 200. Improved's cuts above the negligible length last 1.66, 0.80, 1.73 and 0.66 s per run at 200 to 1600: noisy and not ordered by the step. A convergence comparison counts tier 1 in mover-seconds ([plan, step 2](#plan-in-pull-requests)).

**Kinetra's tolerances are named but not sized.** R1–R7 (Kinetra#165–#171) made every world-unit threshold a parameter, and power-of-two scaling holds bit for bit with them scaled. But avoidance's `velocity_tolerance` is still an absolute 10^-6: at millimetre speeds, thousands of units per second, the rounding of a candidate on a disc exceeds it, so acceptance turns on rounding (Kinetra#164; #244). In i4sim, whose velocities are per step, the same tolerance is another one at every step.

**Far from the origin the simulation changes.** i4sim's movers 2^20 mm from the origin arrive up to 88 steps late in the pressure scenarios, Demo's scenes 32,768 units out 6 to 112 ticks late, because a float position there rounds by more than the gaps and slops that decide contacts (#381).

**Nothing fails.** The convergence experiments are reports ([i4sim's experiments](../../labs/i4sim/tests/README.md#experiments)); only the pressure suite's step cases fail, on five short scenarios. Demo has no step dimension at all.

## Goals and non-goals

Goals:

- Name every source of step dependence in the three labs and in Kinetra, with the measurement or the code that shows it.
- A stated integration scheme, the same in every lab, and a tick whose phases say which state each part reads.
- SAFETY STOP cut at the exact time of impact of two moving movers, independent of mover order.
- One tolerance policy in Kinetra, covering avoidance's tolerance at millimetre speeds and every world-unit threshold of R1–R7.
- Precision that does not depend on how far the scene lies from the origin (#381).
- A convergence check per lab in `kinetra_bench` that fails, with a verdict, when a coarser step is not equivalent to a fine reference.
- A plan in small pull requests in Kinetra and Lab, each with its acceptance measured by `kinetra_bench`, and when which recording changes.

Non-goals:

- Any code, test, experiment or recording change; this document is text only.
- Rotational time of impact for turning boxes and polygons, GJK and EPA, and avoidance that is collision-free by construction: #245. So is the passing side that depends on the floor's orientation (#380), with which this track interacts ([below](#interactions-with-other-issues)).
- Whether an arrival resets i4sim's no-progress count (#363): #246. This design keeps the order of `TrackProgress` and `Arrive`.
- Removing `waiting_for_progress()`: step 12 of #243, which follows this issue.
- Dotio's rules, which are per legacy update by design ([D9](#d9-which-labs-get-a-convergence-check)).

## Where the step dependence comes from

The step independence of 2026-11-30 converted every *rule* of i4sim to seconds ([step independence](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-step-independence)), and the pressure suite's step cases catch a rule that counts in ticks again. What remains is numerical: the model is converted, the way it is integrated is not. The inventory, from the code on `main`:

| # | Source | Where | Why it depends on the step | Evidence |
| --- | --- | --- | --- | --- |
| S1 | Time constants as short as the default step: seek closes its velocity gap within `response_seconds` (0.005 s) and an overlap is to be gone within `reaction_seconds` (0.005 s); both are one step at 200 steps per second | [simulation_constants.h](../../labs/i4sim/include/i4sim/simulation/detail/simulation_constants.h), passed as `Steering::response_time` and `AvoidanceSettings::overlap_horizon` | An explicit step of a relaxation with time constant τ errs by about `dt/τ`. At `dt = τ` it closes the whole gap in one step, where the continuous model closes 63 % in τ; at 1600 steps per second τ is eight steps and the step follows the continuous model. The default step does not resolve the model's own time constants | 200 differs and 400–1600 agree ([convergence checks](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-convergence-checks#why-the-waiting-grows-under-reciprocal-the-movers-at-the-default-step)); the acceleration limit, 24,000 mm/s², reaches the top speed in 0.017 s, 3.3 default steps |
| S2 | Reciprocal's preferred velocity one step on: `start.velocity + seek` with `dt = 1`, and the right-hand bias in proportion to it | [mover_steering.cpp](../../labs/i4sim/src/simulation/mover_steering.cpp) | For a mover at rest the bias is one step's acceleration: 120 mm/s at 200 steps per second, 15 mm/s at 1600. Kinetra's `reciprocal_steer` defaults to the velocity one *response time* on (`PreferredVelocity::response_time`), which Demo uses; i4sim computes the one-step form itself | The prototype with the bias one reaction time on: 1,883, 2,560, 2,898, 2,596 mover-seconds waiting at 200 to 1600, against 1,883, 3,454, 3,952, 3,983 (a part of the gap) |
| S3 | SAFETY STOP cuts a mover's move against its neighbors *where they stand now*: those earlier in fleet order at their new place, the later ones at their old | [safety_stop.cpp](../../labs/i4sim/src/simulation/safety_stop.cpp), run mover by mover in `MoveMovers` | Not a time of impact: a pair is judged on one mover's sweep against the other's endpoint, which depends on mover order and errs by up to one step's travel, 2 mm at the default step, which is the clearance. Steering already reads one snapshot for every mover; SAFETY STOP and the move do not | Pairs within the 2 mm clearance: 635, 1,335 and 1,194 pair-seconds at 200, 400 and 800, while pairs within 4 mm are level ([convergence checks](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-convergence-checks#why-the-waiting-grows-under-reciprocal-the-movers-at-the-default-step)) |
| S4 | Absolute tolerances on per-step quantities: i4sim's velocities are per step, so avoidance's `velocity_tolerance`, 10^-6 mm per step, is 0.0002 mm/s at 200 steps per second and 0.0016 mm/s at 1600 | `AvoidanceSettings`, and every tolerance i4sim passes in per-step units | An absolute tolerance on a per-step quantity is another physical tolerance at every step; and at large speeds it lies below the rounding of a candidate on a disc, so acceptance turns on rounding | Kinetra#164: a reciprocal crowd at ×¼ and ×8 differed from ×1 until the tolerance scaled with it (R2); the tolerance itself is still absolute |
| S5 | Demo's rules in ticks and its one-update escape: `passing_sample_ticks` (4), the passing progress per tick, and `overlap_horizon` left at its default, one update | [passing_adapter.cpp](../../labs/demo/src/world/passing_adapter.cpp), [tick.cpp](../../labs/demo/src/world/tick.cpp) | The same rule is another rule at another tick rate. Demo's response time (0.25 s, 30 ticks) is resolved | Not measured: Demo runs at 120 ticks per second only, and its adapter has no step |
| S6 | Float positions far from the origin | Every position in Kinetra and the labs (`Vec2` is `float`) | Not the step, but the same family: at 2^20 mm floats step by 1/8 mm, more than SAFETY STOP's 0.05 mm gap and the 0.001 mm border gap and flush, which their comments size to "the rounding of a position on the largest floor"; at 32,768 Demo units by 1/256, more than the 0.001 contact slop | #381: i4sim's movers 2^20 mm out arrive 13 to 88 steps late, Demo's scenes 6 to 112 ticks late |

What is already right, and stays: Kinetra's `World::step` sweeps every non-turning pair on one shared timeline, which is an exact time of impact ([physics update flow](https://github.com/SMB-M87/Kinetra/blob/main/docs/engine/math-physics.md#physics-update-flow)); `kinetra::advance` keeps what a slow move's sum drops (a compensated sum), so a mover at a fine step still arrives; and every rule of i4sim is in seconds.

## Design

### What converges means

A long run is chaotic: two steps give two trajectories after seconds, so no single run converges and only the distribution over seeds can ([convergence sweep](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-29-i4sim-convergence#decisions)). Converging therefore means three things, each with its own check:

| Level | Statement | Check |
| --- | --- | --- |
| A mechanism | A body under one Kinetra mechanism, integrated at `dt`, `dt/2` and `dt/4`, follows one trajectory with an error of order `dt`: the difference between successive halvings halves (an observed order of about 1) | Kinetra's `kinetra_convergence` suite, per mechanism ([test plan](#test-plan)) |
| A short scenario | The same passing plans, arrival times within 0.05 s, the closest approach within 2 mm at 200, 400, 800 and 1600 steps per second | i4sim's pressure suite step cases (exist); Demo's arranged scenes at 60 to 480 ticks per second (new) |
| A long run | Each coarser step *equivalent* to a fine reference on the lab's gated tiers, over paired seeds | A convergence experiment with gates in `kinetra_bench` ([below](#the-convergence-check-per-lab)); [D1](#d1-what-the-convergence-gate-asks) |

The reference is the finest step that is affordable for a standard experiment, 1600 steps per second for i4sim ([D2](#d2-the-default-step-and-the-reference)); the default step stays 200 if it passes.

### The integrator and the phases of a tick

**Today.** i4sim integrates by itself, in per-step units (`dt = 1`), mover by mover: `Accelerate` sets `v ← limited(v + a, speed)`, `SafetyStop` cuts `v`, `Advance` adds `v` to the position with a carry. Steering reads one snapshot taken before anyone moves, but SAFETY STOP and the move run mover after mover, so a mover sees some neighbors at their new place. Demo integrates through `World::step`: two substeps, each applying acceleration and gravity to the velocity and then sweeping the moves on a shared timeline. Kinetra's `integrate()` is semi-implicit Euler for one body. Both labs use the same scheme, semi-implicit (symplectic) Euler, without saying so, and i4sim's order within a tick is not one scheme at all for its constraint.

**Proposed** ([D3](#d3-the-integration-scheme)): semi-implicit Euler stays, as Kinetra's one stated scheme, and every tick that moves agents runs in the same phases, each reading the state the previous phase left for every agent:

```mermaid
flowchart LR
    S[Snapshot at t] --> F[Accelerations of all agents from the snapshot]
    F --> V["Velocities: v' = limited(v + a dt)"]
    V --> C[Constraint: cut every move at its time of impact]
    C --> X["Positions: x' = x + v' dt, with carry"]
    X --> E[Arrival, progress, events at t + dt]
```

*Takeaway:* nothing an agent does in a phase is seen by another agent in the same phase, so the tick depends on no agent order, and the only step-dependent error is the scheme's own, of order `dt`.

Why semi-implicit Euler and not a higher order: every steering function is evaluated once per step and returns a *clamped* acceleration (speed and force limits, SAFETY STOP's cut, contact events); a clamp makes the motion piecewise and caps any scheme at first order at the clamp, and a second evaluation per step (midpoint, Verlet with a velocity-dependent force) doubles steering's cost, which is most of a tick. Semi-implicit Euler is symplectic, cheap and already what both labs do; the work is to make it the same everywhere and to resolve the model's time constants with it ([next](#time-constants-the-step-must-resolve)).

In Kinetra this is a small, rule-free piece: `integrate_velocity(v, a, dt, speed_limit)` and the existing `advance(position, move, carry)` as the two halves, used by i4sim in place of its own `Accelerate` and `Advance` arithmetic. i4sim keeps its per-step units, in which `dt = 1`: the scheme is the same, and the units are a conversion that per-tick settings already make exact at the default step.

### Time constants the step must resolve

S1 is the probable main cause of the default step's outlier, and the one the acceptance names: with `response_seconds` and `reaction_seconds` at 0.005 s, the default step is as long as the model's fastest time constants. Three ways out, [D4](#d4-time-constants-at-the-step):

- **Exact relaxation.** A gap closed with time constant τ is integrated exactly over the step: the acceleration that `steer` returns becomes `(desired - v) · (1 - e^(-dt/τ)) / dt` instead of `(desired - v) / τ`, before the force limit, and the overlap escape of `avoid_collisions` the overlap times `(1 - e^(-dt/τ)) / dt` instead of over `overlap_horizon`. For `dt ≪ τ` it equals today's to first order; for `dt = τ` it closes 63 % instead of all, as the continuous model does at any step. It is one factor, in Kinetra, behind a setting whose default keeps today's results (Demo's τ is 30 ticks, where the two differ by 1.6 %).
- **Longer time constants.** 0.02 s instead of 0.005 s (four default steps): the default step resolves them, and the movers respond more softly at every step, a model change to be judged by the objective.
- **A finer default step.** 400 or 800 steps per second: two to four times the cost of every run and every test.

`kinetra::exp` already rounds the same on every C library, so the factor keeps the cross-platform determinism.

S2 is fixed by asking Kinetra's `reciprocal_steer` for the preferred velocity one response time on, as Demo does, instead of computing it one step on in i4sim ([D5](#d5-reciprocals-preferred-velocity)): the bias then grows with the velocity seek wants, not with one step's acceleration. That also removes i4sim's own copy of `reciprocal_steer`.

Which of S1 to S3 explains how much of the Reciprocal gap is measured first, with prototypes in a branch, as the convergence checks did ([plan, step 2](#plan-in-pull-requests)); the decisions D4 to D6 do not wait for it, but their order in the plan does.

### Exact time of impact in SAFETY STOP

SAFETY STOP keeps every mover 0.05 mm from every other and cuts a move that would come closer. Today it cuts mover `i`'s move against each neighbor's *current* box with `kinetra::clear_box_move`, mover after mover ([S3](#where-the-step-dependence-comes-from)). Proposed ([D6](#d6-safety-stop-at-the-time-of-impact)):

1. After the velocity phase every mover's wanted move over the step is known.
2. For each pair within reach, the time of impact of their **relative** move: two axis-aligned boxes moving linearly meet when the box of their Minkowski sum, grown by the gap, meets the relative move, a slab test that gives the exact fraction `t ∈ [0, 1]`. It is `clear_box_move` with the relative move instead of one mover's, a function Kinetra gets (`box_pair_time_of_impact`), since it is geometry.
3. Each mover's move is cut to the earliest fraction of its pairs (borders as fixed boxes). A cut changes that mover's move, so the pass repeats on the cut moves until nothing changes, at most four rounds as today, after which a mover still changing gets no move, which is always safe. Every round reads only the previous round's moves: no mover order.
4. Then every mover advances.

Both movers of a pair are cut, each to the shared time of impact, where today only the mover that comes later in fleet order is. A pair that closes at 400 mm/s therefore stops at the gap at every step, not 2 mm early at the default step and 0.25 mm early at 1600. The corner rule (of the cut move and each axis alone, the one that goes farthest wins) and the flush tolerance stay; the flush becomes a rounding guard of the [policy](#one-tolerance-policy).

A shared event timeline, as `World::step` uses, would also be exact; it needs an event budget and a resolution per event, and i4sim's movers never touch, so the cut needs no resolution. `ContactResolver`, which counts and resolves a contact that happens anyway (SAFETY STOP off), stays after the move.

### One tolerance policy

R1–R7 made every world-unit threshold of Kinetra a named parameter that a caller scales with its scene, and power-of-two scaling now holds bit for bit. That made the thresholds visible; it did not say what size they should have. The thresholds are of two kinds, and the policy treats them apart ([D7](#d7-the-tolerance-policy)):

- **A rounding guard** exists because floating point rounds: it decides whether two computed values are the same. Its right size is a few units in the last place of the values it compares, so it is **relative**: `k · ε · M`, with ε the precision of the type the comparison is made in and `M` the magnitude of the operands (speeds, extents, coordinates). Kinetra derives it from the inputs; the caller does not pass it, so it scales with the scene and, on per-step quantities, with the step, without anyone scaling it. `ContactSettings::sweep_length_floor` and `closing_speed_floor` are this pattern already (32 and 8 float epsilons times the largest of the scene's magnitudes and a floor); the floor goes, because a floor in world units is an absolute tolerance again.
- **A model threshold** is a choice about the simulated world: how deep an overlap is left, how fast a pair must close to bounce, how far a mover keeps from another. It stays an absolute, named parameter in world units, scaled by the caller, as R1–R7 left it. A model threshold must exceed the rounding at the scene's extent, or it decides nothing; Kinetra checks that where it can ([precision](#precision-far-from-the-origin)).

| Threshold | Kind | Under the policy |
| --- | --- | --- |
| `AvoidanceSettings::velocity_tolerance`, `disc_line_tolerance`, `feasibility_tolerance` | Rounding guards | Relative to the solver's speeds, `max(max_speed, max_acceleration · dt, |preferred|)`, and its square: the millimetre-speed finding of #244. The velocity tolerance also widens the discs, the half-plane test and the start of the infeasible bisection, so the solver's result depends on its size: its factor is 4, about the absolute default at i4sim's default step, since 2 made i4sim's Reciprocal take 18 % more cuts (step 4, [#394](https://github.com/SMB-M87/Kinetra-Lab/pull/394)) |
| `ContactSettings::coincident_distance`, `clip_depth`, `sweep_length_floor`, `closing_speed_floor` | Rounding guards | Relative to the pair's extents and coordinates, and to their speeds |
| `Steering::parallel_speed`, `min_avoidance_speed`; `TangentSteering::degenerate_distance` | Rounding guards | Relative to the speeds and lengths they compare |
| `ContactSettings::penetration_slop`, `bounce_speed`; `PrioritySteering::push_range`, `push_normal_distance`; `route_target`'s lookahead; `TangentSteering::push_gain`, `min_slow_radius` | Model thresholds | Parameters in world units, as now |
| i4sim: `flush_mm`; `same_point_mm` between two places (goals, holding, staging and parking places, a route's end); Reciprocal's border-correction guard | Rounding guards in Lab | The flush becomes Kinetra's relative guard of `clear_box_move`; the other two `rounding_guard`s of the coordinates (32 ε) and accelerations (128 ε) they compare, by the factor rule on the largest floor, 8640 mm, and at the default step (step 4, [#394](https://github.com/SMB-M87/Kinetra-Lab/pull/394)) |
| i4sim: `border_gap_mm` (0.001 mm, "twice the rounding of a position on the largest floor"); the wall proxy's 0.001 mm skin and the 0.0011 mm penetration the contact resolver counts; `same_point_mm` between a mover's position and its parking place | Model thresholds, though sized like guards | In millimetres, scaled by `length_scale`. Derived from the coordinates (½ ε, 0.0005 mm on 8640 mm) the border gap cost Improved 4 % of its products on `4320x2400` (−4.0 % [−7.0, −1.1]), where with it absolute every other guard relative leaves Improved's runs bit for bit; the skin and the counted penetration are sized with it. A mover whose snap onto its place was blocked stands up to `arrival_distance_mm` off it, and the 0.05 mm decides whether it counts as parked (step 4, [#394](https://github.com/SMB-M87/Kinetra-Lab/pull/394)) |
| i4sim: `safety_gap_mm`, `clearance_mm`, `arrival_distance_mm`, `waypoint_reach_mm`, `stop_speed_mm_s`, `negligible_cut_mm_s` | Model thresholds | In millimetres, scaled by `length_scale`, as now; the safety gap is checked against the rounding at the floor's extent |
| Demo: the arrival and passing distances, the deep-overlap tolerance | Model thresholds | As now |

The factor `k` of each guard is a named constant with a *why*-comment, not a parameter: a guard that a caller could tune is a model threshold in disguise. It is the largest power of two whose guard in the default scene stays within today's absolute value (step 3, decided by the coordinator under the user's delegation, since the smallest value that keeps the contract cases would give 0 for seven guards), except where a measurement shows the result depends on the guard's size, as for the avoidance velocity tolerance (step 4). A constant sized like a guard whose size changes results beyond rounding is a model threshold and stays absolute, as i4sim's border gap does. The scaling relation keeps holding without the guards scaled, which is the test that the guard is relative.

### Precision far from the origin

A float holds 24 bits: at a coordinate `x` positions round to `|x| · 2^-24`. That is 0.0005 mm at the 8,640 mm of the largest floor and 1/8 mm at 2^20 mm, where SAFETY STOP's 0.05 mm gap and every 0.001 mm guard are below the rounding and stop deciding anything (#381). A floor never lies there, but Demo's world is unbounded: its player can walk to 32,768 units, where the contact slop is below the rounding. Three ways, [D8](#d8-precision-far-from-the-origin):

- **A local origin.** Each scene is simulated in coordinates near its own origin, and only drawing and the outside world see the offset. i4sim simulates in floor coordinates: a floor moved by the metamorphic transform keeps its offset as the floor's origin instead of adding it to every position, so a moved floor runs bit for bit as the unmoved one (subtracting a multiple of the cell from a coordinate is exact). Demo rebases its world by whole chunks when the player is more than a set number of chunks from the origin (a floating origin): Kinetra's `World` gets `shift_origin(offset)`, which moves every body, the broad phase and the fixed index by an offset that is a multiple of the cell, exactly; `Navigation`, `ChunkCache` and the passing coordinator get the same. Plus the check of the next point.
- **Double positions.** Positions in `double`, everything else in `float`: 53 bits, enough everywhere. It changes every Kinetra signature that takes a position, the memory and the speed of every hot loop, and Lab's goldens throughout; its cost is unmeasured.
- **The precision envelope only.** Kinetra states, and checks in debug builds and in the harness's invariants, that every model threshold exceeds the rounding at the scene's extent (`length · 2^-24 · k < threshold`); a scene outside is refused or flagged. #381's cases stay `should_fail` as documented limits.

The recommendation is the local origin with the envelope as its check: it makes the far move an exact relation, costs nothing per tick, and makes the limit visible where a lab would cross it.

### The convergence check per lab

The harness has every part a convergence check needs but one: an experiment with variants per step, a baseline, paired seeds, and a gate that asks for equivalence. A gate names one tier; a convergence check must hold throughput *and* waiting, since the acceptance of #244 is about waiting. So `gate` becomes a list (`"gates": [{"metric": ..., "margin": ...}, ...]`), every gate must be *equivalent*, and the report says which failed.

| Lab | Experiment | Gates ([D1](#d1-what-the-convergence-gate-asks)) |
| --- | --- | --- |
| i4sim | `convergence.json` as a gated experiment: the standard floors, 30 seeds, 600 s with 60 s warm-up (D5 of #243); variants at 200, 400 and 800 steps per second against the baseline at 1600, for Improved and Reciprocal; `convergence-profiles.json` stays a report for the other profiles | Tier 1 in mover-seconds equivalent, products per hour within 1 %, waiting by displacement within 20 % |
| Demo | A `ticksPerSecond` variant field (60 to 480, default 120, the clock and every rule in seconds first); `convergence.json` over the showcases and terrain at 60, 120 and 240 against 480 | Deep overlaps and exhausted sweeps zero, contact within 20 %, legs per minute within 1 % |
| Dotio | None: its rules are per legacy update by design, as D13 left it out of scaling; its UPS row speeds play up, not the step | — |

Waiting and contact are heavy-tailed over seeds, which is why the metamorphic runs gate throughput alone ([gate](../../tools/bench/README.md#the-gate-of-long-metamorphic-runs)); the acceptance of #244 is a factor of two in waiting, which 30 seeds decide easily, so a wider margin on waiting gates what the issue asks without failing on its tail: 10 seeds measured ±23 % between 800 and 1600 steps per second, which 30 seeds narrow to about ±13 %. Tier 1 is compared in mover-seconds, since mover-ticks grow with the step ([Problem](#problem)).

The pressure suite's step cases stay as the short-scenario level, and Kinetra gets the mechanism level. The CI runs neither long experiment (D15 of #243): a pull request of this plan pastes the convergence report.

### Interactions with other issues

- **#380, the passing side by orientation.** A head-on pair's passing side turns with a quarter or half turn of the floor. The bias formula of [D5](#d5-reciprocals-preferred-velocity) and the cut of [D6](#d6-safety-stop-at-the-time-of-impact) touch the same code, and `clear_box_move` breaks a corner tie toward x, a world axis: candidates for the cause, not fixes. This plan keeps #380's `should_fail` cases, runs its convergence experiments on unturned floors, and records which #380 case changes with each pull request; #245 then makes the side follow the movers' frame on top of the formula this plan leaves.
- **#363, arrival and the no-progress count.** The phases keep `TrackProgress` before `Arrive`: both read the state at `t + dt`, after every move. No recorded line depends on the order today, and #246 decides it.
- **#381, far from the origin.** Part of this plan ([D8](#d8-precision-far-from-the-origin)); its `should_fail` cases are its acceptance.
- **#243, step 12.** `waiting_for_progress()` is removed after the last pull request of this plan, when waiting by displacement is level across steps; the convergence experiment is its evidence.
- **#245, geometry and avoidance.** SAFETY STOP becomes an assertion that never fires there; that needs a cut that depends on no mover order first, which [D6](#d6-safety-stop-at-the-time-of-impact) gives. Rotational time of impact stays with #245.

## Plan in pull requests

Each step is one pull request into `main`, Kinetra first where it has an engine part; a Lab pull request that takes a Kinetra change records Kinetra `main` after it merges. The behavior changes are recorded **once, at the end** ([D10](#d10-when-recordings-change)), and kept verifiable meanwhile by landing each one **switched off**:

- **Every behavior change lands behind a switch whose default is today's behavior.** In Kinetra a setting (as `PreferredVelocity` already is); in i4sim and Demo one `NumericsSettings` struct in the motion settings, one flag per step of this plan, read by the bench adapters from a variant's `numerics` object (`{"numerics": {"exactRelaxation": true}}`). It is not a blueprint or scenario field, so no data format changes, and it goes away with the final step.
- **So `main` stays green and every recording stays valid on every step.** A behavior pull request changes no golden and no recording; with its switch off it is a refactor, which the standard experiments prove: `kinetra_bench run labs/<lab>/experiments/standard.json --recorded labs/<lab>/experiments/standard.recording.csv` must end with *Every run equals the recording*, and every golden and pressure line passes unedited.
- **Each step is judged against the previous one in one build.** The lab's convergence experiment and its standard experiment run with two variants, the switches of the steps before on (baseline) and the same plus this step's switch on (candidate): the gain of this step alone, by the lab's objective, and how far the step dependence closed. Each experiment also carries the variant with every switch so far on against the reference step, so the stack's state toward the acceptance is visible at every step. The reports go into the pull request's *Verification* (D15 of #243).
- **The final step flips every switch on, removes the old paths and their switches, and re-records once:** the goldens, the pressure lines, the three standard recordings and Demo's characterizations, in a commit of its own. Its acceptance is that the switches-on variant of the step before and the new default give the same runs bit for bit, so the re-recording is the flip and nothing else.

No integration branch and no stale recordings: the stack lives on `main` as code that is off, which costs one flag per step in the code until the final step and a few `if`s in the tick.

| Step | Pull request | Switch | Acceptance, measured |
| --- | --- | --- | --- |
| 1 | This design, with its decisions settled with the user (docs) | — | The decisions recorded under [Decisions](#decisions) |
| 2 | Lab: gates as a list in `kinetra_bench`; tier 1 compared in mover-seconds in a convergence experiment; `convergence.json` (i4sim) as a gated experiment at D1's margins against 1600 steps per second; `NumericsSettings` and the adapters' `numerics` object (empty); the diagnosis of the Reciprocal gap with prototypes of S1, S2 and S3 in a branch that is not merged | — | The experiment fails on `main` as [Problem](#problem) measured (Reciprocal at 200 decided worse on tier 1 and better on waiting); an A/A at one step passes every gate; the share of the gap each prototype closes, in the pull request; standard experiments equal their recordings |
| 3 | Kinetra: rounding guards relative, behind a setting (`ToleranceMode::relative`; default `absolute`, today's), with contract tests at millimetre speeds; `clear_box_move`'s flush a guard | Kinetra setting | With the setting on, the power-of-two suites hold bit for bit **without** the guards scaled, and a reciprocal crowd at ×¼ and ×8 and at 200 and 1600 steps per second decides the same candidates; with it off, every existing case unchanged |
| 4 | Lab: the Kinetra pointer of step 3; `relativeGuards` in i4sim and Demo | `relativeGuards` | Standard experiments equal their recordings; with the switch on, i4sim's and Demo's standard experiments *equivalent* to off (a rounding change, not a model change) and the Lab scaling suites hold with the guards unscaled |
| 5 | Lab: i4sim's Reciprocal asks Kinetra's `reciprocal_steer` for the preferred velocity one response time on ([D5](#d5-reciprocals-preferred-velocity)) | `preferredResponse` | Reciprocal's convergence gates closer to passing, by the share measured in step 2; its standard experiment not *worse* than step 4's |
| 6 | Kinetra: `integrate_velocity` and the exact relaxation as a setting of `Steering` and `AvoidanceSettings` whose default keeps today's results ([D3](#d3-the-integration-scheme), [D4](#d4-time-constants-at-the-step)); the `kinetra_convergence` suite | Kinetra setting | Observed order of convergence about 1 for `steer`, `reciprocal_steer`, `avoid_collisions` and `priority_steer` with the setting on, and their error at `dt = τ` within a stated bound; defaults bit for bit unchanged |
| 7 | Lab: i4sim integrates through Kinetra's `integrate_velocity` and `advance` (a refactor, always on) and gets `exactRelaxation` | `exactRelaxation` | Standard experiment equal to its recording; with the switch on, Improved's convergence experiment passes its gates and the pressure suite's step cases pass at their tolerances; standard experiment not *worse* than step 5's |
| 8 | Kinetra: `box_pair_time_of_impact`, the exact time of impact of two moving boxes with a gap; Lab: SAFETY STOP as a phase on every mover's move ([D6](#d6-safety-stop-at-the-time-of-impact)) | `pairTimeOfImpact` | With every switch on: tier 1 at 200 steps per second *equivalent* to 1600, and i4sim's convergence experiment passes for Reciprocal — **the acceptance of #244**; the reverse-order relation of the pressure scenarios holds as before or better |
| 9 | Kinetra: `World::shift_origin` and the precision envelope check; Lab: i4sim simulates in floor coordinates, Demo's floating origin by whole chunks ([D8](#d8-precision-far-from-the-origin)) | `localOrigin` (Demo); i4sim's floor coordinates change no unmoved floor and need none | i4sim's #381 cases pass and lose their `should_fail` mark here, as floor coordinates change no recorded run; Demo's pass with the switch on and lose the mark in the final step; the far move is bit for bit in i4sim; the envelope check fails a scene constructed outside it |
| 10 | Demo: the passing sample and progress in seconds and `overlap_horizon` in seconds at 120 ticks per second (a refactor), then a `ticksPerSecond` variant and Demo's gated convergence experiment ([D9](#d9-which-labs-get-a-convergence-check)) | — (the refactor keeps 120's runs) | Demo's goldens unchanged at 120; Demo's convergence gates pass with every switch on, or each failing gate is a finding with its replay |
| 11 | Kinetra: the absolute tolerance mode and the old relaxation removed, the guards no longer parameters; Lab: the pointer, every switch on and removed, `waiting_for_progress()` removed (#243's step 12), and **the one re-recording** in a commit of its own | All removed | Step 10's every-switch-on variant and the new default give the same runs bit for bit (shown before the re-record); i4sim's and Demo's convergence experiments pass their gates; standard experiments against step 10's default reported; #381's marks dropped |

Steps 3–4 and 5 are independent of each other; 6–7 and 8 depend on the diagnosis of step 2 for their order (the largest share first); 9 and 10 can go at any time after 2. The pressure suite's 0.5 s for mover 0 of the lane stop is tightened when step 8 or 9 removes the hundredth-millimetre route decision ([open points](#open-points)), in the final step.

## Decisions

Every decision below was settled with the user on 2026-12-03: D1 to D9 as the design recommended them, D10 with the other option, which changed the [plan](#plan-in-pull-requests) to switches and one re-recording at the end. Per decision: the choice, why, and the options not chosen in one line.

### D1. What the convergence gate asks

- **Choice:** a coarser step against the 1600 reference, 30 seeds on the standard floors, 600 s with 60 s warm-up, passes when every tier is *equivalent*: tier 1 in mover-seconds (no margin), throughput within 1 %, waiting within 20 %. Settled with the user on 2026-12-03.
- **Why:** it holds the three things the objective judges and the acceptance's waiting; 20 % is what 30 seeds can show equivalent on a heavy-tailed metric (10 seeds measured ±23 % at 800 against 1600), and a factor of two still fails it.
- **Not chosen:** throughput alone with tiers 1 and 3 as findings (the acceptance judged by reading, not by the exit status); waiting at the objective's 5 % (a converged step comes out *inconclusive*).

### D2. The default step and the reference

- **Choice:** the default stays 200 steps per second, the reference is 1600, and the default must pass the gates. Settled with the user on 2026-12-03.
- **Why:** every run, test and session keeps its speed; the fixes of D4 to D6 must make 200 converge.
- **Not chosen:** a default of 400 (twice the cost, goldens re-recorded for the step alone); 800 (four times the cost).

### D3. The integration scheme

- **Choice:** semi-implicit Euler as Kinetra's stated scheme (`integrate_velocity` and `advance`), in phases that each read one state. Settled with the user on 2026-12-03.
- **Why:** what both labs already do, now the same and free of agent order; the clamps of speed, force and SAFETY STOP cap any scheme at first order anyway.
- **Not chosen:** a second-order midpoint or Verlet scheme (two steering evaluations per step, first order again at every clamp); Runge–Kutta 4 (four evaluations, the same loss of order).

### D4. Time constants at the step

- **Choice:** exact relaxation, the gap closed over a step as `1 - e^(-dt/τ)`, a setting in Kinetra that i4sim turns on. Settled with the user on 2026-12-03.
- **Why:** the continuous model at every step without a slower simulation; i4sim's motion at the default step moves toward what finer steps do, and Demo keeps its results unless it turns it on.
- **Not chosen:** longer time constants of 0.02 s (a model change, still `dt/τ = 1/4`); a finer default step (D2's cost); leaving them (the acceptance unreachable at 200).

### D5. Reciprocal's preferred velocity

- **Choice:** one response time on, through Kinetra's `reciprocal_steer` (`PreferredVelocity::response_time`, its default and Demo's). Settled with the user on 2026-12-03.
- **Why:** the right-hand bias grows with the velocity seek wants, the same at every step, and i4sim drops its own copy of the solver call.
- **Not chosen:** one reaction time on (the prototype of 2026-11-30; a time constant meant for the overlap escape); one step on (the bias eight times weaker at 1600 than at 200).

### D6. SAFETY STOP at the time of impact

- **Choice:** a phase after every velocity: each pair's exact time of impact of its relative move, both movers cut to it, rounds until nothing changes. Settled with the user on 2026-12-03.
- **Why:** order-free and exact to rounding at every step; both movers stop at the gap where today the later one stops alone.
- **Not chosen:** a shared event timeline as `World::step` (an event budget and a resolution per event for movers that never touch); the sequential cut of today (tier 1 stays step-dependent).

### D7. The tolerance policy

- **Choice:** two kinds: rounding guards relative to the magnitudes they compare, derived by Kinetra and no longer parameters; model thresholds named parameters in world units that the caller scales, as R1–R7 left them. Settled with the user on 2026-12-03.
- **Why:** guards that hold at every scale and step without a caller's help, and fewer parameters to scale; R2's avoidance parameters change meaning, and the recordings change once by rounding.
- **Not chosen:** every threshold an absolute parameter with a per-scene scale object (a guard stays mistunable, per-step quantities need the step in the scale); every threshold relative to one scene scale (a model threshold such as the bounce speed means something else in every scene).

### D8. Precision far from the origin

- **Choice:** a local origin: i4sim in floor coordinates, Demo's floating origin by whole chunks with Kinetra's `shift_origin`, and the precision envelope as a check. Settled with the user on 2026-12-03.
- **Why:** far moves become exact and cost nothing per tick; an unbounded consumer of Kinetra must rebase itself, which the check makes visible.
- **Not chosen:** double positions in Kinetra (every position signature, memory and hot loop changes, cost unmeasured); the envelope only (Demo's far terrain keeps its error).

### D9. Which labs get a convergence check

- **Choice:** i4sim and Demo; Dotio stays out, its rules being per legacy update. Settled with the user on 2026-12-03.
- **Why:** the two labs whose rules are in seconds; Demo first needs its tick rules in seconds and a `ticksPerSecond` variant.
- **Not chosen:** i4sim only (Demo's tick rules unmeasured); all three with Dotio converted to seconds (a large change to a port of an original game).

### D10. When recordings change

- **Choice:** the behavior changes stacked and recorded once, at the end. Settled with the user on 2026-12-03, departing from the design's recommendation (each pull request re-recording on its own). The plan keeps the stack verifiable by landing each change on `main` behind a switch that is off by default, judging each step against the previous one with the switches as variants, and flipping every switch and re-recording in the final pull request ([plan](#plan-in-pull-requests)).
- **Why:** one re-recording and one approval of recorded results, instead of up to six; the cost is a switch per step in the code until the end.
- **Not chosen:** a re-recording per behavior-changing pull request (each approved alone, up to six re-recordings in i4sim).

## Affected areas

When the plan is carried out, not in this pull request:

- Kinetra: `steering.h` and `avoidance.h` (the exact relaxation setting, relative guards), `physics.h` (`integrate_velocity`, `box_pair_time_of_impact`, `World::shift_origin`, `ContactSettings` without its guards), `clear_box_move`'s flush, `navigation.h` and `chunk_cache.h` (origin shift), the scaling suites, a new `kinetra_convergence` suite, the [power-of-two table](https://github.com/SMB-M87/Kinetra/blob/main/src/simulation/README.md#power-of-two-scaling) split into guards and model thresholds, and the contract pages.
- Lab: i4sim's motion step (`Accelerate`, `SafetyStop`, `Advance` as phases), `mover_steering.cpp`, `simulation_constants.h`, the metamorphic transform's move; Demo's `passing_adapter.cpp`, `tick.cpp`, its clock and adapter (`ticksPerSecond`), its floating origin; `tools/bench` (gates as a list); `labs/i4sim/experiments/convergence.json` and a Demo `convergence.json`; i4sim's and Demo's READMEs and test guides; the bench README.
- Recordings: none until the final step of the [plan](#plan-in-pull-requests), which re-records the goldens, the pressure lines, the three standard recordings and Demo's characterizations once, in a commit of its own ([D10](#d10-when-recordings-change)).
- Until then: a `NumericsSettings` switch per step in i4sim and Demo, read from a variant's `numerics` object, and the Kinetra settings that keep today's defaults; the final step removes them.

This pull request adds this page only.

## Test plan

| Goal | Check |
| --- | --- |
| The scheme converges per mechanism | `kinetra_convergence`: each steering and avoidance function, and `World::step`, integrated at `dt`, `dt/2`, `dt/4`, `dt/8`; the observed order `log2(|x_dt - x_dt/2| / |x_dt/2 - x_dt/4|)` between 0.8 and 1.2 on a smooth scenario |
| The relaxation is exact | A gap closed with τ = `dt`, `2 dt`, `8 dt`: the velocity after time `T` equals `desired + (v0 - desired) e^(-T/τ)` within a few float epsilons at every step, unclamped |
| The guards are relative | The scaling suites without the guards scaled; a constructed candidate at 4,000 units per second that rounds across today's absolute tolerance is decided the same at ×1, ×¼ and ×8 |
| Time of impact is exact and order-free | Two boxes closing head-on, obliquely and at a corner, at 200 and 1600 steps per second: they stop at the gap within rounding; the same scene with the movers in reverse order gives the same cuts bit for bit |
| Far from the origin | #381's cases without `should_fail`; a floor moved by 2^20 mm bit for bit; a Demo scene that rebases mid-run equal to one that does not need to, within the metamorphic tolerance |
| Long runs converge | The convergence experiments of i4sim (Improved, Reciprocal) and Demo pass their gates |
| Nothing else got worse | `compare_with_main.sh` on each lab's standard experiment, per behavior-changing pull request |
| The gate catches a regression | A mutation that converts `response_seconds` as one step again, or cuts SAFETY STOP against current positions again, fails the convergence experiment |

Level of this pull request: Docs.

## Review

- **The diagnosis is incomplete.** The prototypes of 2026-11-30 closed only part of Reciprocal's gap (S2); S1 and S3 are hypotheses with code and measurements behind them, not proven causes. Step 2 measures each before the plan commits to an order; if none closes the gap, D2 B is the fallback.
- **Exact relaxation changes the model at the default step.** At `dt = τ` the movers respond softer than today; the acceptance asks the default step to agree with finer ones, which is that. Throughput may move; the standard experiment against `main` shows by how much.
- **Both movers of a pair cut.** Today only the later mover in fleet order stops; with D6 both stop at the shared time of impact. That is the physically consistent rule, and it may raise the count of cuts at first (tier 1), which the objective counts.
- **The waiting margin is wide.** 20 % lets a real 15 % step dependence through. It is what 30 seeds afford on a heavy-tailed metric; a narrower one needs more seeds or a less noisy measure (waiting per mover-hour with a goal is already the normalized one).
- **Relative guards change Kinetra's contract for every consumer.** A consumer that passed its own `velocity_tolerance` loses the field; the change is in Kinetra's *Decisions* and contract pages, and Lab is the only known consumer.
- **Switches until the end.** Up to six flags live in the tick until the final step, and each combination is a run nobody records; only two are judged, the switches before a step and with it. A switch left on by accident in a default would show as a failed recording, which every step checks. The final step is large in recordings, small in code: the flips were each judged already.
- **A local origin is a duty of the consumer.** Kinetra cannot rebase a world it does not know is unbounded; the envelope check is what makes a consumer notice.

## Verification

Docs level: `python3 external/Kinetra/tools/check_docs.py`; the pull request records the result.

The measurement of [Problem](#problem) ran on Lab `2abd81f` with Kinetra `5abbcf6`, `kinetra_bench` built with the `release` preset (runtime off), GCC 13.3, on four threads, from three experiment files that are not committed, one per profile, each of this form (Original and Improved alike, without `profile` for Improved):

```json
{"lab": "i4sim", "seconds": 300, "warmupSeconds": 60,
 "scenarios": ["test-environment", "1680x960+", "3840x2400", "4320x2400", "8640x4800"],
 "seeds": {"from": 1, "count": 10}, "baseline": "s1600",
 "variants": {"s200": {"profile": "reciprocal", "stepsPerSecond": 200},
              "s400": {"profile": "reciprocal", "stepsPerSecond": 400},
              "s800": {"profile": "reciprocal", "stepsPerSecond": 800},
              "s1600": {"profile": "reciprocal", "stepsPerSecond": 1600}}}
```

`kinetra_bench run FILE --output DIR --jobs 4`; the table's means are per run from `runs.csv`, its verdicts and intervals from `report.md` and `comparison.csv`. Cuts above negligible in mover-seconds are `(safety_cuts - negligible_cuts) / stepsPerSecond`.

## Open points

- The share of Reciprocal's gap that each of S1, S2 and S3 explains is not measured; step 2 of the plan measures it.
- The lane-stop scenario's mover 0 decides its route a hundredth of a millimetre from a clearance boundary ([convergence checks](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-convergence-checks#review)) and keeps a 0.5 s tolerance; whether the time of impact or the local origin removes that decision is seen in steps 8 and 9.
- Tier 1 in mover-ticks moves with the step; the verdict of a convergence experiment needs it in mover-seconds, and the standard objective may want the same (a change to #243's objective, for the user when step 2 proposes it).
- Waiting under Improved at the default step (three to four times the finer steps') is new; step 2's diagnosis includes it.
- Demo's `World::step` uses two substeps per step and drops the travel of all bodies when its event budget runs out; whether either shows in Demo's convergence experiment is open until step 10.
