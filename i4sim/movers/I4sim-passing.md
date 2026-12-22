# How i4sim's movers pass head-on

Two people walk toward each other in a wide hallway. Without a word, one moves a little left and the other a little right. Movers cannot do that by themselves: they drive on, brake in front of each other, and lose time. *Predictive passing* lets two movers agree on a side while they are still apart. It is one of i4sim's traffic policies and is off by default.

## Table of contents

- [The agreement](#the-agreement)
- [When a lane is good enough](#when-a-lane-is-good-enough)
- [When something gets in between](#when-something-gets-in-between)
- [How a plan ends](#how-a-plan-ends)
- [Who does what in the code](#who-does-what-in-the-code)

[i4sim](I4sim) · [Traffic policies](I4sim-traffic) · [Documentation index](Home)

## The agreement

Every tick the policy looks for pairs that are heading for each other in almost opposite directions and will meet soon. When it finds one early enough, it makes a *plan* for the two. The plan gives each a lane, side by side, and has two stages:

1. **Take your place.** Both drive to the beginning of their own lane and stand still there.
2. **Cross.** Both drive to the end of their lane, past each other.

After that each plans a new route to its own goal and goes on.

The second stage begins only when both are ready: within 0.1 millimeters of their place and slower than 10 millimeters per second. Otherwise one would already be driving while the other is still crossing its lane.

A mover takes part in one plan at a time. Its goal and its product do not change; for a moment it only heads for another point. If several pairs are possible, the one that would meet first goes first, and then the lowest numbers. That makes the choice the same in every run.

Movers that are already too close get no plan. There has to be room for both to get into their lanes, so the distance has to be at least twice their combined half length, plus 32 millimeters.

## When a lane is good enough

The policy tries both sides, and for each side three positions across the floor, so that a pair can also pass close to a wall. A lane is as wide as the mover plus 8 millimeters. For each candidate the whole path of both movers is checked, over both stages. It must be free of:

- walls, with 2 millimeters to spare;
- every other mover, where it stands now;
- junctions and corridors, also when the [policies](I4sim-traffic) for them are off;
- the lanes of pairs that are already passing.

If nothing fits, there is no plan, and both simply steer as usual.

## When something gets in between

A floor does not stand still while two movers pass. So every tick a guard looks again at the part of the lane that remains.

- **Somebody stands in it**, or drives toward the mover along the same lane: the plan ends.
- **Somebody is about to cross it**: the mover stops before that point and waits. When the lane has been free for 0.1 seconds it goes on. After 1.2 seconds of waiting the plan ends.

Movers in a plan give way to everyone who is not in one, and to older plans. They ignore whoever is behind them.

The guard assumes that everybody keeps going as they are going now. That is a prediction and no certainty, so the ordinary steering and the [safety stop](I4sim-safety) stay on during a plan.

## How a plan ends

The best end is that both have crossed. A plan also ends when the policy is turned off, when one of the two is stopped or broken, when corridor recovery takes one of them, when the lane is obstructed, when there is no progress for 1.2 seconds, or when one gets a new goal. If several apply at once, the first in this list is recorded:

disabled, participant stopped, participant held, corridor recovery, obstructed, no progress, completed, new goal.

After a plan that failed, both wait 0.6 seconds before they try again. Otherwise they would make the same plan in the next tick and fail again. After a plan that succeeded, or that ended because of a new goal, they may start a new one at once.

With the event log on, the simulation records when a plan is made, with all four points, when the crossing begins, and why it ended. A contact between movers is marked if one of them was in a plan. Recording never changes a decision.

## Who does what in the code

Kinetra knows how two bodies pass each other. i4sim knows what a factory is. The division follows from that:

- Kinetra's [`PassingCoordinator`](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation#predictive-passing) predicts the meeting, proposes lanes, guards them, and keeps the plans, the waiting times and the retries.
- i4sim tells it for each mover whether it is free, under another policy, or standing. It checks lanes against its floor and its zones, and gives the movers their route back ([predictive_passing.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/src/simulation/predictive_passing.cpp)).

The policy works with the improved and the reciprocal profile. Under reciprocal steering it raises the number of products; under improved steering the result differs per floor. That is why it stays off by default. The [pressure tests](I4sim-tests-golden#passing-under-pressure) put pairs in awkward situations, such as a third mover that drives through the lane, and require that everybody still arrives without a contact.
