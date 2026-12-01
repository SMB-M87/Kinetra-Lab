# i4sim head-on standstills

Status: implemented · Branch: `ccr-dcbb67f3-iguyi8`, with Kinetra `feat/right-of-way-head-on` · Related: [roadmap item *Unlock i4sim head-on standstills*](../roadmap.md), [movers that never touch, open points](2026-11-28-i4sim-no-contacts.md#open-points), [right of way in Kinetra](../../external/Kinetra/docs/engine/navigation.md#right-of-way)

Under Reciprocal two movers that stand nose to nose, each heading for the place behind the other, locked for good. RIGHT OF WAY now grants one of such a pair the right of way, and the other steps aside and back off the holder's leg until it no longer blocks it. On `test-environment`, the floor where the locks stopped production, products over 300,000 ticks rise from 87 to 106 on average, and the runs that stop producing for good fall from 7 to 2 of 40 seeds.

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

The fullest configuration of the [contact suite](../../labs/i4sim/tests/contact_tests.cpp) (Reciprocal on plain A*, recovery and every traffic policy, SAFETY STOP on) over 300,000 ticks, seeds 1 to 8, 42 and 915839214, on Lab `ac73918` with Kinetra `54a9e81`: `test-environment` completed 87 products on average (19 to 108), and seeds 2, 4 and 5 ended with two to four movers stuck. Seed 5 stopped after 19 products at tick 105,438, seed 2 after 55 at tick 155,239.

The event log of seed 5 shows the cause the [no-contacts design](2026-11-28-i4sim-no-contacts.md#problem) named (cause 5): 708 of its 1,306 stall episodes are `opposing_mover`. Two movers stand nose to nose; Reciprocal's avoidance takes from each preferred velocity exactly the part that drives into the other, so neither moves. RIGHT OF WAY grants only a mover that a neighbor pushes back ([`RightOfWay::step`](../../external/Kinetra/src/simulation/right_of_way.cpp)), and neither is pushed. Route recovery plans the same route again, since it treats the other as a fixed obstacle in a lane only one mover wide.

The roadmap item also names a second gap: a mover's first route recovery, at 120 ticks without progress (0.6 seconds since the physical time step) ([`follow_route`](../../labs/i4sim/src/simulation/motion_step.cpp)), resets the count at exactly RIGHT OF WAY's threshold, so RIGHT OF WAY reads at most 119 for a first stall and only grants after the second.

## Goals and non-goals

Goals: one of a head-on pair gets the right of way under RIGHT OF WAY, and the pair gets out of the lock; fewer runs that stop producing on `test-environment` in the 300,000-tick sweep, without a contact and without a loss on the other floors; no change to any run without RIGHT OF WAY; a measured answer to the recovery-threshold question.

Non-goals: RIGHT OF WAY's default (off) and window; Improved's locks beside parked neighbors under SAFETY STOP, which the roadmap item also mentioned but which have another cause ([open points](#open-points)); locks of other causes that the sweep still shows.

## Decisions

The user handed the item over with push and merge rights; no decision needed the user.

| Decision | Choice | Why |
| --- | --- | --- |
| Who gets the right of way | The first of the pair to reach the threshold, the first in mover order when both do in one step; the head-on test only for a mover no neighbor pushes | The pair is symmetric, so any deterministic choice works; the push keeps its priority, so every pushed-back grant stays as it was |
| What the neighbor does | It steers at a point `speed × horizon` ahead in `clearing_direction()`: across the holder's leg to the side it lies on, and back along the leg as much, while the right of way lasts and it blocks the holder's leg within reach | A grant alone, which makes the holder a fixed body to it, only stops it: avoiding a fixed body nose to nose leaves no motion. Measured: the grant alone gave `test-environment` 94 products but left six of ten runs with stuck movers; a step straight across stopped against a wall or a third mover (seed 4: 11 products); aside and back gave 106 |
| Side on the leg's axis | The neighbor's right as it faces the holder (`perpendicular()` of the holder's heading) | The side on which `avoid_collisions()` passes, so the clearing step and the avoidance agree |
| After a window | A head-on pair takes turns: the holder gets none in the step its window passes, so the neighbor can get the next | Without it, mover order decided whether the right of way stayed or switched; the turns make the contract the same for both orders. The sweep gave the same products with and without it |
| Where it lives | The grant rule, the head-on test (`opposing_neighbor()`) and `clearing_direction()` in Kinetra; steering the neighbor in Lab's `MotionStep` | They hold no factory rules and share the detector's legs and tests ([ADR 0018](../../external/Kinetra/docs/decisions/0018-stall-remedies-in-the-engine.md)); how a mover follows a direction is the caller's steering. No new ADR: the boundary stays where ADR 0018 put it |
| Events | `RightOfWayEvent::pusher` becomes `neighbor`, with a `reason`; `RightOfWay::grant()` returns both | A grant now names a neighbor that need not push |
| Recovery threshold | Unchanged: the first route recovery still fires at the threshold | Recovery one tick past it, so that RIGHT OF WAY sees a first stall, locked `1680x960+` in four of ten seeds (119 → 98 products), each with a stall of reason `unknown` ([verification](#verification)) |

## Design

```mermaid
flowchart LR
    Stall["observed mover,<br/>120 ticks without progress"] --> Push{"pushed back?"}
    Push -->|"yes"| Grant["right of way<br/>(pushed_back)"]
    Push -->|"no"| Opp{"head-on neighbor?"}
    Opp -->|"yes"| GrantH["right of way<br/>(opposing_mover)"]
    GrantH --> Clear["neighbor steers along<br/>clearing_direction()"]
    Clear -->|"off the holder's leg"| Route["neighbor follows its route"]
```

*Takeaway:* a pushed-back grant works as before; a head-on grant also moves the neighbor out of the holder's way.

1. **Kinetra: the grant.** `RightOfWay::step` takes, for an observed mover at the threshold that no neighbor pushes, the first observed neighbor that `opposing_neighbor()` finds: the test of the detector's `opposing_mover` reason, now shared (`opposes()` and `opposing()` in `stall_detector.cpp`). The `named` rule extends from the pusher to that neighbor, so it gets none while the holder has one. A head-on holder whose window passes is named for that step: the pair takes turns.
2. **Kinetra: the way out.** `clearing_direction(movers, holder, yielder, observation)` returns `normalized(aside + heading)`, where `heading` is the holder's leg and `aside` its perpendicular toward the yielder's side; nothing once the yielder no longer blocks the leg within reach (`blocks_leg`, as for `opposing_mover`), for a holder at its target, or for one mover given twice.
3. **Lab: steering.** `MotionStep::update_right_of_way` stores, per mover, the clearing direction of a head-on holder that names it (`clearing_`), from the movers of the tick's start. In `run`, a mover with a direction and no traffic control or make-way stop steers at `position + direction × speed × horizon`, without arrival braking; Reciprocal's avoidance, the border constraint and SAFETY STOP apply as for any target. Ending the right of way (the policy off or a profile without it) clears the directions.

## Affected areas

Kinetra: `include/kinetra/simulation/right_of_way.h` (`RightOfWayGrant`, `RightOfWay::grant()`, `RightOfWayEvent::neighbor` and `reason`), `stall_detector.h` (`opposing_neighbor()`, `clearing_direction()`), `src/simulation/right_of_way.cpp`, `stall_detector.cpp`, `tests/right_of_way_tests.cpp`; docs: navigation page, simulation README, tests README, testing table.

Lab: `labs/i4sim/include/i4sim/simulation/detail/motion_step.h`, `labs/i4sim/src/simulation/motion_step.cpp`; tests `simulation_tests.cpp` (one case), `contact_tests.cpp` (one case); `labs/i4sim/sweeps/head-on.json`; docs: i4sim README (right of way, open points), test guide, roadmap, this document.

## Test plan

| Behavior | Test | Level |
| --- | --- | --- |
| One of a head-on pair gets the right of way, the first in mover order; the neighbor never | `kinetra_right_of_way:one of two movers stalled head-on gets the right of way, the first in mover order` | Targeted (Kinetra) |
| The first to reach the threshold gets it, then the pair takes turns | `...the first to reach the threshold gets the right of way, then they take turns` | Targeted (Kinetra) |
| No grant with headway, legs not opposed, apart, or a neighbor not observed | `no right of way for a head-on pair that makes headway, turns aside or is not observed` | Targeted (Kinetra) |
| A push before a head-on neighbor | `a push comes before a head-on neighbor` | Targeted (Kinetra) |
| The head-on test is the detector's | `the head-on test is the stall detector's opposing_mover reason` | Targeted (Kinetra) |
| The clearing direction on either side, on the axis, for either holder; nothing off the leg or at the target | `a head-on holder's neighbor clears its leg aside and back until it no longer blocks it` | Targeted (Kinetra) |
| Every existing right-of-way and detector case | `^kinetra_(stall_detector\|right_of_way)`, at two world scales | Targeted (Kinetra) |
| The corridor fixture's head-on standstill ends with both movers at their goals, without contact | `kinetra_i4sim:right of way unlocks the corridor fixture's head-on standstill` | Targeted |
| A recorded lock no longer stops production | `kinetra_i4sim_contact:test-environment's head-on standstill no longer stops production` (seed 5, 100,000 ticks) | Targeted (soak) |
| Whole runs: products, stuck movers, contacts; other modes unchanged | `head-on.json` and wider sweeps against `main`; the standard sweep compared run by run | Targeted |

## Review

- The first version let the right of way of a head-on pair stay or switch after a window by mover order. A test that swapped the order found it; the pair now takes turns.
- `opposing_neighbor()` validates inside the grant loop, after the ends. It validates the input `pushing_neighbors()` accepted at the top of the step, so the step still throws only before it changes anything ([Kinetra review lesson](../../external/Kinetra/docs/wiki/Review-lessons.md)); a comment says so.
- The recovery-threshold fix the roadmap item proposed made `1680x960+` worse, so it is not part of the change; see the decision.

## Verification

On 2026-11-29, `release` preset (GCC 13.3), cloud machine with four threads; `main` is Lab `ac73918` with Kinetra `54a9e81`, the branch Kinetra `f216745`.

- Kinetra `ctest --preset dev`: 402 of 402. Failure evidence: with the head-on lookup in `RightOfWay::step` removed, the two head-on grant cases fail; without the turns, the turns case fails.
- Lab `ctest --preset release -R '^kinetra_i4sim'` and `ctest --preset dev -R '^kinetra_i4sim'`: 226 of 226 each before the merge of `main`; the `dev` build reports no warning. Failure evidence: the corridor case fails without the clearing steering, with grants alone (both movers still 840 and 875 mm from their goals after 5,000 ticks); with it both arrive at tick 2,018. The contact case fails on `main` (18 products, at least 28 required) and passes on the branch (35).
- `head-on.json` (40 runs of 300,000 ticks, 1,500 simulated seconds, 44 s), `main` → branch:

  | Floor | Products, mean | Runs ending with stuck movers | Safety stops | Waiting ticks per run |
  | --- | --- | --- | --- | --- |
  | `test-environment` | 87 → 106 | 3 → 1 | 114 → 177 | 229,083 → 45,721 |
  | `1680x960+` | 119 → 119 | 0 → 0 | 64 → 64 | 5,930 → 5,563 |
  | `3840x2400` | 417 → 423 | 1 → 0 | 375 → 414 | 53,926 → 23,409 |
  | `4320x2400` | 366 → 370 | 3 → 4 | 1,411 → 1,487 | 286,589 → 268,731 |

  No contact in any run.
- Seeds 11 to 40, 300,000 ticks, the same mode: `test-environment` 85 → 102 products, movers stuck at the end 27 → 5; `1680x960+` 119 → 119; `3840x2400` 422 → 423.
- Runs that stop producing for good (no product in the last 50,000 of 300,000 ticks), `test-environment`, the 40 seeds above: 7 on `main`, 2 on the branch (seeds 20 and 21, neither head-on: [open points](#open-points)).
- Standard sweep (400 runs of 50,000 ticks) compared run by run with `main`: only `reciprocal-relief`, the one mode with RIGHT OF WAY, changes (180 differences in 50 runs); products 48.0 → 48.5, safety stops 1,875 → 1,727, movers stuck at the end 1 → 2. Every other mode equals `main` but for the times. Wall time 74.8 s on `main`, 71.1 to 73.2 s on the branch.
- Rejected variants, `head-on.json`: the grant alone, without clearing steering: `test-environment` 94, stuck movers at the end in six of ten runs; a step straight across instead of aside and back: `test-environment` 96, seed 4 only 11 products; the first route recovery one tick past the threshold: `1680x960+` 119 → 98, four runs locked with a stall of reason `unknown`.
- Improved, which RIGHT OF WAY's default leaves alone: with recovery, MAKE WAY and RIGHT OF WAY on `test-environment` and `1680x960+`, seeds as above, 95 → 98 and 87 → 87 products; its defaults unchanged.
- After merging Lab `main` at `975ae90` ([#189](https://github.com/SMB-M87/Kinetra-Lab/pull/189), the physical time step; Kinetra pointer unchanged): i4sim 234 of 234 in `release`; `head-on.json`, now 1,500 simulated seconds per run, gives every run of the table above, compared run by run, and `main` the base's; the standard sweep against that `main` again changes only `reciprocal-relief`, with the same figures. No capture shows RIGHT OF WAY, so no media changes.
- `clang-format`, `check_docs.py`, `check_copies.py` in both repositories.

## Pull request

**fix(i4sim): unlock head-on standstills with RIGHT OF WAY**, `ccr-dcbb67f3-iguyi8` → `main`, with Kinetra `feat/right-of-way-head-on` → `main`, which merges first.

```markdown
## Summary

Under Reciprocal two movers nose to nose, each bound for the place behind the other, locked for good: RIGHT OF WAY granted only a mover pushed back. Now one of a head-on pair gets the right of way, and the other steps aside and back off the holder's leg. Over 300,000 ticks under the fullest configuration, test-environment completes 106 products instead of 87 on average, and runs that stop producing fall from 7 to 2 of 40 seeds.

## Changes

- **Kinetra** ([SMB-M87/Kinetra#92](https://github.com/SMB-M87/Kinetra/pull/92), merges first): `RightOfWay` grants one of a head-on pair (the first to reach the threshold, then each in turn); `opposing_neighbor()` shares the detector's head-on test; `clearing_direction()`; `RightOfWay::grant()` and `RightOfWayEvent::neighbor`/`reason` replace `pusher`.
- **i4sim**: the neighbor of a head-on holder steers along `clearing_direction()` while it blocks the holder's leg. Off by default with RIGHT OF WAY.
- **Tests**: the corridor fixture's head-on standstill now ends; test-environment, seed 5, no longer stops producing (soak).
- **Sweep**: `labs/i4sim/sweeps/head-on.json`, the reproduction.
- **Docs**: i4sim README (right of way, open points), test guide, roadmap (item removed, two follow-ups).

## Design

[i4sim head-on standstills](docs/design/2026-11-29-i4sim-head-on-standstills.md)

## Verification

See the design's Verification: Kinetra 402/402, Lab i4sim 226/226, failure evidence for each new case, the head-on sweep and 30 more seeds against main, the standard sweep run by run (only the RIGHT OF WAY mode changes), clang-format and the docs checks. CI runs Full.

## Review notes

The recovery-threshold fix the roadmap item proposed was measured and left out: it locked 1680x960+ in four of ten seeds.

## Dependencies and merge order

[Kinetra#92](https://github.com/SMB-M87/Kinetra/pull/92) merges first, with a merge commit; this pull request records its branch commit. Kinetra's `lab-pointer` workflow then moves the pointer to the merge commit.

## Follow-up

Roadmap: *Unlock i4sim MAKE WAY and parked standstills*, *Improved beside parked neighbors under SAFETY STOP*.
```

## Open points

- Two of 40 `test-environment` runs still stop producing, for other reasons. Seed 20: a mover making way waits for its way to clear while the mover it yields for waits for its place; the stall reads `unknown`, since a mover under MAKE WAY is busy and opposes nobody. Seed 21: two movers each stand behind a parked mover (`stationary_blocker`) that MAKE WAY cannot move (`make_way_unavailable`). Seed 4 also stood still for 80,000 ticks with a stall of reason `unknown` before a head-on right of way freed it.
- RIGHT OF WAY still sees a mover's first stall only after the first route recovery; making it see the first one locked `1680x960+` more often, through stalls of reason `unknown`.
- Under SAFETY STOP, Improved locks more often on the tight floors, beside parked neighbors it used to touch; RIGHT OF WAY changes little there (95 → 98 products on `test-environment` with recovery and MAKE WAY).
