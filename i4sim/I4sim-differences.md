# How i4sim differs from its original, and open points

i4sim began as a translation of an existing factory simulation, written in C#. It has gone its own way since. This page tells what comes from the original, where the two differ and why, and what is still missing or known to be imperfect.

## Table of contents

- [Where it comes from](#where-it-comes-from)
- [What is different](#what-is-different)
- [Finding your way from the C# code](#finding-your-way-from-the-c-code)
- [What counts as a contact](#what-counts-as-a-contact)
- [Open points](#open-points)

[i4sim](I4sim) · [Documentation index](Home)

## Where it comes from

The original is [SMB-M87/i4sim](https://github.com/SMB-M87/i4sim), at revision `47230111b69c535d59fda4fe8af90fb7aaa80787`. Five of its floors are included, with only the time cap changed: it is given in seconds now, not in ticks. A sixth, `MAS-demonstrator`, is used by the tests under the name `test-environment`. A seventh, `H`, became one of the showcase scenes.

The original has an MIT license, and i4sim keeps its [attribution](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/LICENSE). Algorithms that moved into the engine fall under [Kinetra's license](https://github.com/SMB-M87/Kinetra/blob/main/LICENSE).

## What is different

The original was a distributed system: every product and every machine was a separate actor, and they sent each other messages over a network. That resembles a real factory, but such messages need not arrive in the same order twice, so a run cannot be repeated exactly. i4sim is made for comparing, so it gives up the network and gets repeatability in return.

- **Fixed ticks** replace the actors and the messages. Everything happens in one process, in a fixed order.
- **Routes are straight pieces** between points; the original drove along Bezier curves.
- **Every mover has a parking place of its own.**
- **A contact is an episode** with a beginning and an end. The original counted one and then ignored the pair for a while.
- **One file with results**, `summary.json`, replaces the text logs.
- **The original's `RVODeadlock` steering** lives on as the RVO experiment. Steering along rounded walls was not carried over.

So the numbers of the two cannot be compared one to one. Neither the same trajectories nor the same number of products per hour is promised.

Both recipes of the original are there: the trimmer with four steps and the personalized trimmer with six, five seconds each.

## Finding your way from the C# code

If you know the original, this is where its parts went:

| In the C# version | Here |
| --- | --- |
| Blueprint, groups of movers and producers, model tables | The [blueprint loader](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/src/blueprint/blueprint.cpp) |
| Basic steering, border repulsion, collision detection and avoidance | Kinetra's [priority steering](https://github.com/SMB-M87/Kinetra/blob/main/src/simulation/priority_steering.cpp) |
| A* with the heatmap | Kinetra's [weighted grid](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/simulation/weighted_grid.h) |
| Product actors, allocation managers, queues | [Production](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/src/simulation/production.cpp) |
| Loading screen, drawing, mouse and keyboard | The [session](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/src/presentation/session.cpp) and the [controller](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/controller.h) |
| Dumps and metrics | The [run report](I4sim-run-report) |
| MQTT, the actor framework, Windows only | Gone |

## What counts as a contact

Contacts are counted before the simulation pushes touching bodies apart, or there would be none left to count. A contact belongs to a pair: two movers, or a mover and a piece of wall. It counts once, when the two begin to touch; how long it lasts is counted separately, in ticks.

Standing flush against a wall is not a contact. A wall is given a thickness of 0.001 millimeters in the calculation, and touching only that is ignored.

## Open points

**What the policies cannot do yet**

- A parked mover can still close off an exit that [make way](I4sim-stalls#make-way) cannot open. The [departure check](I4sim-parking#departure-check) only postpones driving into it.
- A free mover whose own parking place is shut in waits in the aisle, up to 150 seconds ([standstills](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-make-way-standstills#open-points)). [Parking by demand](I4sim-parking-demand), a switch that is off by default, is made for this. Right of way notices a first standstill only after a route has been planned anew.
- Passing and right of way stay off by default. The first gives mixed results under improved steering; the second costs a few products ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-27-stall-remedies-in-the-engine)).

**What still depends on the length of a tick**

- The waiting time under original and reciprocal steering, and the contacts of improved steering without the safety stop, still change a little when the steps get smaller ([convergence](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-convergence-checks#open-points)). Reciprocal waits half as long at the default step as at finer ones, and why is only partly known.
- The RVO experiment finishes no products at 100 steps per second and fewer, because its movers never come to rest at their goal ([why](I4sim-changing-seconds#when-a-step-is-longer-than-the-time)). The other three profiles work at every STEP the menu offers.

**What depends on the direction of the floor**

- On which side two movers pass each other depends on how the floor is turned. With only two that makes no difference. If a third crosses their lanes, it can change the outcome. In long runs, turning the floor `8640x4800` half around costs it 1.9 % of its products. A switch that is off by default [removes most of this](I4sim-tests-metamorphic#ties-by-the-direction-of-travel).

**On screen**

- With every layer on, the debug menu needs about 700 pixels of height, or 810 with the parts of AIDS.
- The strip does not show how often the safety stop acted, nor which systems are switched off.

**Where no test would notice a change**

- Two orders within a motion tick could be swapped without any result changing today: planning routes before or after the picture is taken, and measuring progress before or after the arrival.
- The golden lines do not reach the refresh moment of the heatmap, nor a passing plan that is cancelled because both stand still. The scenes that put traffic under pressure do not reach five settings: the stall time, a plan's retry and progress distance, the sample time of the lane check, and the reaction time of traffic.
- The check that no product disappears cannot be tested with a built-in fault, because no setting of a run can make it fail.
