# i4sim rejected manual goals

Status: implemented · Branch: `fix/i4sim-rejected-goal` · Related: [roadmap item](../roadmap.md), [HUD errors](2026-11-27-hud-error-style.md)

On `1680x960-` the user could not send `APM4330_3` to a manual goal, and the HUD named four causes at once. A reproduction through the controller shows that the goal was refused because the click lay within half a mover of the wall: the cell was free, but the mover's center could not stand at the clicked point. Such a goal now moves to the nearest point of its cell where the mover fits, and a goal that is still refused names its one reason.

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

`SimulationCore::send_manual` (`labs/i4sim/src/simulation/simulation_core.cpp`) took the clicked point as the mover's new center and refused it when the mover was held or loaded, when the point's cell was blocked, or when `WeightedGrid::path` returned no route. `path` also returns nothing when the footprint at the goal leaves the grid or overlaps a blocked cell. The controller showed one message for all of them: `GOAL REJECTED: MOVER BUSY, BLOCKED OR GOAL UNREACHABLE` (`labs/i4sim/src/controller.cpp`).

A headless sweep on `1680x960-` at seed 42 (temporary doctest case, not committed) tested every mover against points 40 mm apart over the floor, and recorded the first reason that applied:

- `APM4330_3` parks at (1007.5, 877.5) mm with half extents of 77.5 mm. The floor is 960 mm high, so every click above y = 882.5 mm, 5 mm above its own center, was refused because the footprint left the floor. The same band of 77.5 mm runs along every wall and around the four producer cells. For the APM4220 movers it is 56.5 mm.
- With the workload running for the full 10,000-tick cap at seeds 42, 1 and 7, `APM4330_3` was never held and never carried a product, its start footprint was always clear, and the route to (840, 480) mm always existed.

So the refusal the user met was a click on free floor near a wall, which the message described as "blocked or unreachable".

## Goals and non-goals

Goals:

- A manual goal in a free cell is accepted wherever the mover fits somewhere in that cell, at the point nearest to the click, including the shuttle's far end and a scene's goals.
- A refused goal names one reason in the HUD: held, carrying a product, blocked cell or off the floor, no room in the cell, or no route.

Non-goals:

- Searching neighbor cells for room when the clicked cell has none; only cells smaller than a mover can have none.
- Changing automatic goals, parking or MAKE WAY, which choose their own fitting places.

## Decisions

| Decision | Choice | Why |
| --- | --- | --- |
| A click in a free cell where the mover does not fit | Moves to the nearest point of the same cell where the footprint fits | Settled with the user on 2026-11-28. The operator means "go there"; the cell is free, so refusing it read as a fault |
| The HUD message of a refused goal | One specific reason per refusal | Settled with the user on 2026-11-28. The old combined message did not tell the operator whether to release the mover, wait or pick another place |
| How the reason leaves the simulation | `move_to` and `shuttle` return `GoalResult`, which is true when accepted and otherwise holds a `GoalRejection` | Callers that test the result as a bool keep working; the reason is not computed twice |

## Design

`send_manual` checks, in this order: held, carrying, the target's cell blocked or off the floor, room for the footprint, and the route. For room, `fitting_goal` tries at most four points in the target's cell: each axis keeps the target's coordinate or clamps it to the cell's inner box, half a footprint from the cell's sides. Of the points where `WeightedGrid::clear` accepts the footprint, it takes the one nearest to the target. A footprint that touches only a wall or one blocked neighbor therefore moves along one axis, and a diagonal blocked neighbor moves it along the shorter axis. The inner box always fits in a free cell at least as large as the mover; a cell smaller than the mover keeps its center on that axis and fits only if its neighbors leave room. `shuttle` records the fitted point as its far end.

`FactoryController::handle_pointer` shows `goal_rejection_message(rejection)` for four seconds, as before.

## Affected areas

- `labs/i4sim/include/i4sim/simulation/simulation.h`: `GoalRejection`, `GoalResult`, and the contracts of `move_to` and `shuttle`.
- `labs/i4sim/src/simulation/simulation_core.cpp`, `detail/simulation_core.h`, `simulation.cpp`: the fitted goal and the reasons.
- `labs/i4sim/include/i4sim/controller.h`, `src/controller.cpp`: `goal_rejection_message` and its use.
- `labs/i4sim/src/blueprint/scenario.cpp`: takes the result as `auto`.
- Tests and READMEs of i4sim.

## Test plan

| Behavior | Check |
| --- | --- |
| Each reason, held before carrying, and nothing changes on refusal | `kinetra_i4sim:a manual goal names the reason it is refused, held first, and changes nothing` |
| A goal near a wall, beside and diagonal to a blocked cell moves to the nearest fitting point; a shuttle turns at it | `kinetra_i4sim:a manual goal where the mover does not fit moves to the nearest point of its cell that fits` |
| The reported click through the controller on `1680x960-` | `kinetra_i4sim_controller:a shift-click above APM4330_3's parking place on 1680x960- sends it to where it fits` |
| Each reason's HUD text, and the held message after a right click | `kinetra_i4sim_controller:each goal rejection has its own message`, the existing shift-click case |
| A footprint outside the world moves inside it | The changed check in `movers return to their reservations beside walls and in corners and between neighbors` |
| Existing runs and scenes are unchanged | The golden, pressure and contact suites, and the scenario cases |

## Review

Own review, see [Verification](#verification) for the runs:

- Every caller of `move_to` and `shuttle` (controller, scenario loader, tests) compiles against `GoalResult`; the scenario loader still throws on a refusal.
- The shuttle's turn uses its recorded far end, which is the fitted point, so the second leg does not refit or drift.
- The mutation that keeps only the clicked point fails both new fitting cases: the simulation case refuses (1100, 20) and the controller case keeps `APM4330_3` at y = 877.5 with a message.

## Verification

- Targeted level for `labs/i4sim/` logic: `cmake --build --preset dev --target kinetra_i4sim_tests kinetra_i4sim_golden_tests kinetra_i4sim_pressure_tests kinetra_i4sim_contact_tests kinetra_i4sim_controller_tests kinetra_i4sim kinetra_i4sim_motion_benchmark` and `ctest --preset dev -R '^kinetra_i4sim'`: 210 tests, 209 passed in the first run; the one failure was the old check that a footprint outside the world is refused, which the fit now accepts inside it. After that check was updated, `ctest --preset dev -R '^kinetra_i4sim(_controller)?:'` passed all 179. After merging `main` with #175 (pointer at Kinetra `8515179`), `ctest --preset dev -R '^kinetra_i4sim'` passed all 212. The golden, pressure and contact suites passed unchanged.
- `presentation_tests.cpp` (graphics, not changed) checks only the `GOAL REJECTED` prefix, which every new message keeps; CI runs it.
- `python3 external/Kinetra/tools/check_docs.py`: all links resolve. `check_copies.py --term 'BUSY, BLOCKED' --term 'goal unreachable' --term 'footprint does not fit is rejected' --term 'rejected goal'`: the remaining hits in `labs/i4sim/tests/README.md` describe the new behavior.
- Mutation: `fitting_goal` with only the target as candidate fails `a manual goal where the mover does not fit…` (REQUIRE at (1100, 20)) and the `APM4330_3` controller case (destination y 877.5 instead of 882.5, message shown).

## Pull request

Title: `fix(i4sim): fit manual goals near walls and name the rejection reason`

Summary: a shift-click on free floor within half a mover of a wall or a blocked cell sends the mover to the nearest point of that cell where it fits, instead of refusing it; a goal that is still refused shows its one reason in the HUD. Reproduced for `APM4330_3` on `1680x960-`, whose clicks above its own parking row were refused.

## Open points

- None.
