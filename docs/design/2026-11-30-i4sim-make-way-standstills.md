# i4sim MAKE WAY standstills

Status: implemented · Branch: `ccr-86986365-vh4nhb` · Related: [roadmap item *Unlock i4sim MAKE WAY and parked standstills*](../roadmap.md), [head-on standstills, open points](2026-11-29-i4sim-head-on-standstills.md#open-points), [stranded movers](2026-11-28-i4sim-no-contacts.md#design), [making way in Kinetra](../../external/Kinetra/docs/engine/navigation.md#making-way)

A mover that made way stayed under MAKE WAY for good when, after its trip had ended, it locked with a neighbor while it drove: nobody observes a yielding mover's stall, and the rule that gives a stranded one back to the factory counted only movers that stand still. The rule now also counts a yielding mover whose route brings it no nearer. At the default step the standstills no longer showed; at 400, 800 and 1600 steps per second 8 of 366 `test-environment` runs of 1,500 seconds stopped producing or lost minutes, and none does now.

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

The roadmap item named two runs of `test-environment` that stopped producing under Reciprocal with every policy (`sweeps/head-on.json` with seeds 11 to 40): seed 20, a mover making way that waits for the mover it yields for, and seed 21, two movers behind parked ones that MAKE WAY cannot move. Since the step-independent steering of 2026-11-30 neither run stops any more, so the first step was to find the standstills again.

**The search**, on Lab `cf3bcd2` with Kinetra `afde943`, the head-on sweep's configuration for 1,500 seconds per run. A run falls behind when it completes fewer than 93% of the median products of its floor and step:

| Floors | Steps per second | Seeds | Runs | Runs that fall behind |
| --- | --- | --- | --- | --- |
| `test-environment`, `1680x960+`, `3840x2400`, `4320x2400` | 200 | 1 to 40, 42, 915839214 | 168 | None: every run completes products in its last 250 seconds |
| `test-environment` | 200 | 43 to 122 | 80 | None |
| `test-environment` | 400, 800, 1600 | 1 to 40, 42, 915839214, 43 to 122 | 366 | 8: six stop for good, two lose four and five minutes |
| `1680x960+` | 400, 800, 1600 | 1 to 40, 42, 915839214 | 126 | None |
| `3840x2400`, `4320x2400` | 400, 800 | 1 to 8, 42, 915839214 | 40 | None |

The eight, each with the mover that stayed under MAKE WAY:

| Steps per second | Seed | Products of about 108 | Yielding mover | Under MAKE WAY |
| --- | --- | --- | --- | --- |
| 400 | 92 | 26, the last at 381 s | 9 | From 335 s to the end |
| 800 | 4 | 50, the last at 710 s | 9 | From 666 s to the end |
| 800 | 72 | 34, the last at 499 s | 10 | From 456 s to the end |
| 800 | 95 | 44, the last at 662 s | 10 | From 623 s to the end |
| 1600 | 37 | 26, the last at 400 s | 10 | From 389 s to the end |
| 1600 | 54 | 23, the last at 382 s | 10 | From 360 s to the end |
| 1600 | 33 | 91 | 9 | 248 s, from 1,129 s |
| 1600 | 75 | 81 | 9 | 338 s, from 872 s |

**One cause.** In all eight a mover's make-way trip has ended, the mover still yields (`GoalKind::making_way`) and drives, and it gets no nearer:

- *Seed 4 at 800 steps per second.* Mover 9 makes way for mover 10 at 665.9 s; the request ends `cleared` at 670.5 s and mover 9 drives home along the south wall. Mover 8 follows it at full speed, one clearance behind, bound for its own parking place, the next one to the west. Mover 9 does not brake for its place with mover 8 on its tail: Reciprocal's avoidance drives it on at 395 mm/s, past its place, until it stands at mover 8's parking place and mover 8 at mover 9's, one second later: nose to nose, each bound for the place behind the other, for the remaining 830 seconds. Mover 9 carries the product whose turn it is at producer 0, so the queue behind it never moves.
- *Seed 37 at 1600.* Mover 10's trip times out while it is still on its way out, no checked route leads home, and it keeps driving at its refuge against mover 7, which is bound for a processing place.
- *Seed 33 at 1600.* A yielding mover on its way home and an ordinary mover creep along together at 1 mm/s for 248 seconds.

Three rules leave such a mover alone. The stall detector does not observe a yielding mover (`state()` in [stall_detector.cpp](../../labs/i4sim/src/simulation/stall_detector.cpp) calls it busy), so RIGHT OF WAY grants it nothing, and the mover it faces opposes nobody: its stall reads `unknown`, in episodes of 1.5 seconds with 0.6 seconds between them, 420 of them in seed 4. Route recovery and replanning skip a temporary route ([`follow_route`](../../labs/i4sim/src/simulation/motion_step.cpp)). And production skips the product of a yielding mover. The rule made for this, [`MakeWay::release_stranded`](../../labs/i4sim/src/simulation/make_way.cpp), gives a yielding mover back to the factory after it has stood still on its own for 1.2 seconds after its trip ended, and starts that count again while the mover drives ([design](2026-11-28-i4sim-no-contacts.md#design)): a mover that drives without getting anywhere is never stranded by it.

**Why only at finer steps.** At 200 steps per second Reciprocal's movers part sooner, for a reason only partly known ([roadmap](../roadmap.md), *Reciprocal's waiting at the default step*); the lock is the same at every step, and the default step gets out of it by that artifact.

**The parked kind** was not found again as a stop of production. Its milder form shows in two of the 366 runs: a free mover on its way to an enclosed parking place of `test-environment`'s block waits in the aisle below for the parked neighbor that shuts it in, for 150 and 89 seconds, with `make_way_unavailable` every two seconds, while production goes on at its usual pace ([open points](#open-points)).

## Goals and non-goals

Goals: a yielding mover whose trip has ended and that gets no nearer goes back to the factory, driving or standing; none of the eight runs found falls behind, and none of the search's other runs does, without a contact and with the products per run of every other floor and step within 0.5%; no change to any run without MAKE WAY; a reproduction that can be run again.

Non-goals: the stall detector's view of a yielding mover during its trip; MAKE WAY's default (off); the wait of a free mover for an enclosed parking place; the first route recovery at RIGHT OF WAY's threshold, measured again below and left as it is ([open points](#open-points)); why Reciprocal parts sooner at the default step.

## Decisions

The user handed the item over with push and merge rights; no decision needed the user.

| Decision | Choice | Why |
| --- | --- | --- |
| What ends the yielding of a mover that drives and gets no nearer | The stranded rule: after its trip ended, 1.2 seconds (`stranded_seconds`) without route progress give it back to the factory, as 1.2 seconds of standing still do | It is the case the rule was made for, and the factory has the remedies: production sends a mover whose product heads the queue to its producer, which unlocks every run found, and an automatic mover is observed, so route recovery, RIGHT OF WAY and MAKE WAY reach it |
| The measure of "no nearer" | `RouteProgress::no_progress`, the steps since the remaining route last shrank by a progress step, which `MotionStep` counts for every driving mover | The stall detector's own measure, so a yielding mover is stranded by what would be a stall of twice the stall time for any other; a new route starts it again, so a mover sent home is not stranded by its trip out |
| Not: observing a yielding mover as any other after its trip ended | Rejected | RIGHT OF WAY would grant one of the pair, but the mover would still drive home before its product's turn, and MAKE WAY could start a second request for a mover that still holds its first trip |
| Not: giving every mover back the moment its request ends | Rejected | The checked route home is what keeps a returning mover from driving into a row of parked neighbors; only the mover that gets nowhere loses it |
| A held mover | Never stranded, as before | The operator's hold explains its standing; its count starts when the hold ends |
| Where it lives | Lab's `MakeWay::release_stranded` | The rule already lives there; Kinetra's lifecycle forgets a trip whose mover no longer yields, so no engine change is needed ([ADR 0018](../../external/Kinetra/docs/decisions/0018-stall-remedies-in-the-engine.md)) |
| The reproduction | `labs/i4sim/sweeps/make-way.json`: `test-environment` at 400, 800 and 1600 steps per second, the eight seeds found | The head-on sweep runs at the default step, where the lock does not show |

## Design

```mermaid
flowchart LR
    End["make-way trip ended<br/>(cleared, timed out, obstructed, cancelled)"] --> Held{"held?"}
    Held -->|"yes"| Wait["count starts again"]
    Held -->|"no"| Drive{"driving?"}
    Drive -->|"no: 1.2 s standing on its own"| Back["back to the factory"]
    Drive -->|"yes: 1.2 s without route progress"| Back
    Back --> Product{"carries a product?"}
    Product -->|"yes"| Production["production resumes it"]
    Product -->|"no"| Parking["heads for its parking place"]
```

*Takeaway:* after its trip a yielding mover is stranded by standing still or by driving without getting nearer; only the second branch is new.

`MakeWay::release_stranded` runs every tick before the lifecycle steps. For a yielding mover whose trip ended (`ended_`, set by the lifecycle's `ended` event) it now reads, while the mover drives, `fleet.progress[i].no_progress` against `StepMotion::stranded`, where it used to start the standing count again and go on. The standing count still starts again while the mover drives, so a mover that stops afterwards stands for the full 1.2 seconds. What follows is unchanged: the goal becomes automatic, Kinetra's lifecycle forgets the trip in the same tick because the mover no longer yields, production resumes a product, and a mover without one gets its parking place as its goal.

`no_progress` counts for a yielding mover as for any other ([`MotionStep::integrate`](../../labs/i4sim/src/simulation/motion_step.cpp)); a temporary route only skips replanning and recovery. `Goals::set` zeroes it when the lifecycle assigns the route home, and a braking mover stops within a few steps and then stands.

## Affected areas

`labs/i4sim/src/simulation/make_way.cpp` (`release_stranded`), `include/i4sim/simulation/detail/make_way.h` and `simulation_constants.h` (contracts); tests `simulation_tests.cpp` (one case), `contact_tests.cpp` (one case, and the time a mover stays under MAKE WAY after its trip in every run), `sweep_tests.cpp` (the bundled files); `labs/i4sim/sweeps/make-way.json`; docs: i4sim README (make way, tests, open points), test guide, architecture page, roadmap, this document.

## Test plan

| Behavior | Test | Level |
| --- | --- | --- |
| A yielding mover that drives without route progress for the stranded time after its trip ended goes back to the factory, heading for its parking place, and the lifecycle forgets its trip | `kinetra_i4sim:a yielding mover that gets no nearer after its trip ended goes back to the factory` | Targeted |
| Not while its trip lasts, not while it makes progress, not while it is held | The same case, three subcases | Targeted |
| A stranded mover that stands still goes back as before | `kinetra_i4sim:a mover stranded after MAKE WAY returns to the factory` (existing) | Targeted |
| A recorded lock no longer stops production | `kinetra_i4sim_contact:test-environment's MAKE WAY standstill no longer stops production` (seed 92 at 400 steps per second, 500 s) | Targeted (soak) |
| No mover stays under MAKE WAY for more than 10 seconds after its trip, on every bundled factory | `kinetra_i4sim_contact`, every case under the fullest configuration | Targeted (soak) |
| The reproduction loads | `kinetra_i4sim_sweep:every bundled sweep file loads, ...` | Targeted |
| Whole runs: products, standstills, contacts; other floors, steps and modes | `make-way.json`, the search's 780 runs and the standard sweep, each against `main` | Targeted |

## Review

- **The goals' wording.** The first draft promised no loss on the other floors and no change to any run in which no yielding mover strands while it drives. The runs show a floor's mean moving by up to 0.3% either way (`4320x2400` at 800 steps per second: 385.9 → 384.7 over ten runs, at the default step 384.5 → 384.7 over 42), and only the runs without MAKE WAY can be checked for being equal; the goals now say that.
- **"Falls behind" and "stops producing".** Only the 168 runs at the default step were run twice, to 1,250 and 1,500 seconds, which shows that each completes products in its last 250 seconds. The other runs are judged by their products against the median of their floor and step; the search table names the measure.
- **The first version of the code** folded the two counts into one conditional expression; it is now two branches, each with its reason. `make-way.json`, the head-on sweep and the standard sweep with event logs equal the first version's run by run.
- **Would the cases fail without the rule?** Yes, both ([verification](#verification)). The unit case also fails for a rule that fires during a trip, for a mover that makes progress, or for a held mover, by its three subcases.
- **The time under MAKE WAY after a trip** is now checked in every run of the contact suite's fullest configuration, not only in the new case: the longest is 502 ticks (`8640x4800`), against a limit of 2,000.
- **Media.** No capture runs with MAKE WAY but the make-way showcase clip. `kinetra_i4sim --blueprint labs/i4sim/blueprints/showcase/make-way.json --ticks 40000 --output` writes the same `summary.json` byte for byte before and after, as it does for the corridor-recovery scene, so no capture changes.
- **Copies.** `check_copies.py` with the rule's wordings (`standing still on its own`, `stood still on its own`, `stranded`, `stop producing`, the item's title) and `git grep --recurse-submodules` for the same: the make-way section, the test table and the open point of the i4sim README, the test guide, the architecture page's `MakeWay` row, `make_way.h`, `simulation_constants.h` and the contact suite's header now say the same; the i4sim README's head-on paragraph says since when its two runs no longer stop.
- **The roadmap item's questions.** The make-way standstill: fixed. The parked standstill: not found again, its milder form recorded, with the parking item. The 80,000 ticks of `unknown` stalls in seed 4: the stalls of a mover that faces a yielding one read `unknown`, as here. RIGHT OF WAY's first stall: measured again, a roadmap item of its own.

## Verification

On 2026-11-30, `release` preset (GCC 13.3), cloud machine with four threads; `main` is Lab `cf3bcd2` with Kinetra `afde943`, which this branch does not move.

- `ctest --preset release -R '^kinetra_i4sim'` and `ctest --preset dev -R '^kinetra_i4sim'`: 259 of 259 each; the `dev` build reports no warning. `clang-format --dry-run --Werror` on the six changed C++ files, `check_docs.py` and `check_copies.py --base origin/main`.
- Failure evidence, with `make_way.cpp` as on `main`: the unit case fails twice (`yielding.goal == GoalKind::automatic`: the mover still yields); the contact case fails on its products (26, at least 32 required) and on the time under MAKE WAY after a trip (65,667 ticks, at most 4,000). With the change the run completes 36 products and the longest is 938 ticks.
- `make-way.json` (24 runs of 1,500 seconds, about 40 s), `main` → branch:

  | Steps per second | Products, mean (least) | Runs that fall behind | Waiting, mover-seconds per run | Movers stuck at the end |
  | --- | --- | --- | --- | --- |
  | 400 | 98.8 (26) → 109.0 (106) | 1 → 0 | 367 → 142 | 2 → 0 |
  | 800 | 83.2 (34) → 107.6 (102) | 3 → 0 | 874 → 154 | 8 → 0 |
  | 1600 | 81.1 (23) → 106.9 (105) | 4 → 0 | 773 → 134 | 4 → 0 |

  The eight runs found complete 105 to 109 products; the other sixteen equal `main` in their products, and fourteen in every column. No contact.
- The search's 780 runs, `main` → branch:

  | Floor | Steps per second | Runs | Products, mean | Least | Waiting, mover-seconds per run | Runs equal to `main` |
  | --- | --- | --- | --- | --- | --- | --- |
  | `test-environment` | 200 | 122 | 108.0 → 108.0 | 103 → 103 | 132 → 132 | 114 |
  | `test-environment` | 400 | 122 | 107.7 → 108.5 | 26 → 104 | 154 → 139 | 97 |
  | `test-environment` | 800 | 122 | 105.6 → 107.2 | 34 → 102 | 203 → 156 | 111 |
  | `test-environment` | 1600 | 122 | 105.6 → 107.3 | 23 → 102 | 182 → 139 | 100 |
  | `1680x960+` | 200 to 1600 | 168 | 118.1 → 118.1 | 117 → 117 | 9 to 19, unchanged | 168 |
  | `3840x2400` | 200 | 42 | 421.6 → 421.9 | 414 → 414 | 120 → 116 | 39 |
  | `3840x2400` | 400, 800 | 20 | 422.5 → 422.5 | 418 → 418 | 114 → 113 | 19 |
  | `4320x2400` | 200 | 42 | 384.5 → 384.7 | 373 → 375 | 1,144 → 1,146 | 14 |
  | `4320x2400` | 400, 800 | 20 | 384.1 → 383.7 | 372 → 374 | 1,201 → 1,189 | 13 |

  No run falls behind on the branch and none touches. A mover's stalls that follow each other within 5 seconds for a minute or more, over the 320 runs of seeds 43 to 122 with event logs: 11 on `main`, 7 of them in the five runs with a mover locked under MAKE WAY; 4 on the branch, as on `main`: the two waits for an enclosed parking place ([open points](#open-points)) and the two movers of one pair that stand off for 65 seconds near the end of a run.
- Standard sweep (400 runs of 250 seconds) with event logs, compared run by run with `main`: 398 runs equal in every column and in their event logs. The two that differ are of `reciprocal-relief`, the one mode with MAKE WAY: `4320x2400` seed 10 (51 → 49 products) and `8640x4800` seed 3 (114 → 111); the mode's mean goes from 51.0 to 50.9 products, its safety stops from 1,454 to 1,439. Wall time 95.5 s on `main`, 88.5 to 91.5 s on the branch.
- Head-on sweep (40 runs of 1,500 seconds, the default step), `main` → branch: 257.8 → 258.1 products per run, 33 runs equal; `test-environment`, `1680x960+` and `3840x2400` keep 108.9, 117.9 and 421.7, `4320x2400` goes from 382.6 to 383.9. No contact; movers stuck at the end 3 → 1.
- Not run: the graphics suite, the launcher and the capture tool, which the change does not reach; CI runs them.

## Pull request

**fix(i4sim): a yielding mover that gets no nearer goes back to the factory**, `ccr-86986365-vh4nhb` → `main`. Lab only; no Kinetra change.

```markdown
## Summary

The roadmap item *Unlock i4sim MAKE WAY and parked standstills*. Its standstills no longer showed at the default step, so the first step was to find them again: at 400, 800 and 1600 steps per second 8 of 366 test-environment runs of 1,500 seconds stop producing or lose minutes, all for one reason. A mover whose make-way trip has ended keeps driving without getting nearer, nose to nose with a mover bound for the place behind it, and stays under MAKE WAY for good with the product whose turn it is: no stall is observed for a yielding mover, its temporary route has no recovery, and the rule that gives a stranded mover back counted only standing still. It now also counts 1.2 seconds of driving without route progress. None of the runs falls behind any more.

## Changes

- **i4sim**: `MakeWay::release_stranded` gives a yielding mover back to the factory after its trip ended when it has stood still on its own for 1.2 seconds, as before, or driven as long without route progress.
- **Tests**: a unit case for the rule (not during a trip, not with progress, not while held); a soak case on the recorded seed 92 at 400 steps per second; every long run of the contact suite's fullest configuration now also limits the time a mover stays under MAKE WAY after its trip.
- **Sweep**: `labs/i4sim/sweeps/make-way.json`, the eight seeds at three steps.
- **Docs**: i4sim README (make way, tests, open points), test guide, architecture page, design document, roadmap (item removed, one follow-up, two items updated).

## Design

[i4sim MAKE WAY standstills](docs/design/2026-11-30-i4sim-make-way-standstills.md)

## Verification

- `ctest --preset release -R '^kinetra_i4sim'` and `--preset dev`: 259 of 259 each, no warning in `dev`; clang-format, `check_docs.py`, `check_copies.py`.
- Failure evidence without the change: the unit case fails on the mover's goal; the soak case on its products (26, at least 32 required) and on 65,667 ticks under MAKE WAY after a trip (at most 4,000).
- `make-way.json`, main → branch: 98.8 → 109.0, 83.2 → 107.6 and 81.1 → 106.9 products per run at 400, 800 and 1600 steps per second; the least 23 → 102.
- The search's 780 runs (four floors, 200 to 1600 steps per second): no run falls behind on the branch, none touches, and every other floor and step keeps its products per run within 0.5%.
- Standard sweep with event logs, run by run against main: 398 of 400 runs equal; the two that differ are of the one mode with MAKE WAY.
- The make-way showcase scene writes the same summary before and after, so no capture changes.
- CI runs Full.

## Review notes

The author's review narrowed two goals to what the runs can show, and split the rule's two counts into two branches; the sweeps equal the first version's run by run. The parked standstill of the roadmap item did not show again in 780 runs.

## Dependencies and merge order

None. The Kinetra pointer does not move.

## Follow-up

Roadmap: *Let RIGHT OF WAY see a mover's first stall* (new, with a first measurement); *Park i4sim movers near recipe demand* and *Reciprocal's waiting at the default step* each gain what this search found. *Next* is empty after this.
```

## Open points

- A free mover whose enclosed parking place is shut in by a parked neighbor waits in the aisle below until that neighbor leaves for a product: 150 and 89 seconds in two of 366 `test-environment` runs at finer steps (seeds 107 and 93 at 1600 steps per second), with `make_way_unavailable` every two seconds. Production does not wait for it. A parking policy would give it another place to wait ([roadmap](../roadmap.md), *Park i4sim movers near recipe demand*).
- The parked standstill of the roadmap item, two movers behind parked ones with production stopped, did not show in 780 runs; nothing here would end it if it comes back.
- RIGHT OF WAY still sees a mover's first stall only after its first route recovery. With this change, a recovery one step later no longer locks `1680x960+`: over the head-on sweep it keeps that floor at 117.9 products, takes `test-environment` from 108.9 to 107.7 and `4320x2400` from 383.9 to 387.7, with 37% fewer safety stops (2,155 → 1,364). Forty runs do not decide it ([roadmap](../roadmap.md), *Let RIGHT OF WAY see a mover's first stall*).
- The lock is still there for a pair of ordinary movers until RIGHT OF WAY or route recovery ends it, and Reciprocal's default step still gets out of standoffs that finer steps keep ([roadmap](../roadmap.md), *Reciprocal's waiting at the default step*).
