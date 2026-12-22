# Smoother paths and shared routes in Demo

Agents in Demo walk from point to point along a net with a distance of one unit. You can see that: their path has corners. And if forty of them go to the same place, forty routes are planned that are almost the same. This page describes three improvements, how each was measured, and what came out. All three are built and off by default; only an experiment turns them on.

## Table of contents

- [Smoother paths](#smoother-paths)
- [Flow fields](#flow-fields)
- [Formation slots](#formation-slots)

[Demo's tests](Demo-tests) · [Running Demo's experiments](Demo-tests-experiments) · [Documentation index](Home)

The full tables are in the [measurement history](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-demo-measurements), the reasoning beforehand in the [design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-paths-smoothing). The words for the verdicts are those of the [gates](Tools-bench#gates).

## Smoother paths

**The idea.** After a route has been planned, a second step pulls it straight and rounds its corners. Kinetra has [several methods](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation) for that. The one chosen for Demo first pulls the route tight like a string around the obstacles, and then draws a flowing curve through what is left. The agent also follows it differently: it does not walk to the next point, but keeps its eyes on a spot two units further along the route (*pursuit*).

A curve may cut a corner that has a rock in it. So each piece is checked, and a piece that does not fit falls back to the straight line of the old route. `smoothing_fallbacks` counts how often that happens.

An agent that has been pushed against a wall first gets away from it in a straight line; only after that does the curve begin. Without that rule agents in Corridor stayed along the wall, where they could not give way.

**How to turn it on.** In a variant: `"paths": {"pathSmoothing": "funnel_catmull_rom", "pathFollowing": "pursuit"}`. The other methods are `none`, `shortcut`, `funnel`, `catmull_rom`, `chaikin` and `fillet`; the other way of following is `visible`.

**What is measured.** How smooth is a path? Three numbers say it:

- `turning_per_unit`: how much an agent turns, all told, per unit it walks;
- `peak_curvature`: how sharp its sharp turns are, leaving out the very sharpest 5 %;
- `path_length_ratio`: how long its path is, compared with a straight line.

Only agents on a route count. Someone who strolls turns for other reasons.

**The requirements** in `paths.json`: more than 5 % less turning, more than 10 % less sharp turns, and nothing else worse: not longer, not fewer trips, not more contacts.

**The result** (2026-12-04, thirty seeds of a minute): it passes all of them.

| | Change |
| --- | --- |
| Turning per unit | −8.7 % [−9.3, −8.2] |
| Sharpness of the sharp turns | −12.4 % [−13.1, −11.7] |
| Trips per minute | +6.5 % [+5.9, +7.0] |

The gain in trips is a bonus: smoother paths are also quicker ones. `paths-methods.json` compares all the methods.

## Flow fields

**The idea.** Forty people leave a hall by the same door. They do not each need a route. It is enough if every spot in the hall has an arrow toward the door. Such a map of arrows is a *flow field*: it is computed once and serves everybody.

**How it works.** The first agent on its way to a goal starts a group, and whoever has a goal within 4 units of it joins. From two agents on, the group gets a field, computed from all their goals at once. An agent follows the arrows until it is near the goals, and from there it plans a route of its own to its exact place. While it follows the field it also has to watch the walls itself, because it has no route that keeps clear of them. The field lasts as long as members are arriving, and is computed again when the terrain changes. The code is in [flow_fields.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/include/demo/world/flow_fields.h).

**How to turn it on.** `"flowFields": true`, and if you like `flowFieldAgents` for the smallest group and `flowFieldRadius` for the distance between goals. With a radius of zero only agents with exactly the same goal share a field.

**The requirements.** More than 10 % fewer planned routes, and nobody going through anybody. Besides, in Bottleneck no fewer trips, and in Rally no more contacts. For Rally the number of trips is only reported. Its crowd walks between pillars, and a field sends everybody through the same few gaps, where separate routes spread over more of them. That costs trips by its nature.

**The result** (2026-12-05):

| | Rally | Bottleneck |
| --- | --- | --- |
| Planned routes per minute | −67 % | −55 % |
| Trips per minute | −14.9 % (reported) | +16.0 % |

Contacts almost disappear in both. But the time to compute a tick goes *up* by 8 to 13 %. In scenes this small, a field and following its arrows cost more than the routes they replace. So a flow field pays where many want to go to one place through one opening, and not automatically everywhere.

## Formation slots

**The idea.** In Fleet and Swarm every agent has a fixed place in the formation. If the formation starts on the other side, everybody walks across to their own place, past places that are nearer. Why not simply take the nearest free one?

**How it works.** Three things change:

- **Places are divided.** Each time, all places around a lure are divided among its agents so that together they have the least far to go. A new division counts only if it saves more than 10 %. Otherwise two agents would keep swapping over a trifle. An agent never goes to another lure, so the two arrows of Fleet stay two.
- **Agents drive along instead of chasing.** Normally an agent gets a new goal every quarter of a second, a little ahead of its place. Now it takes over the *speed* of its place, plus a correction for how far it is off. It no longer has a route, so it watches the walls itself.
- **With legacy avoidance** only the division changes, because that method cannot follow a speed.

If you send an agent away yourself, it leaves the formation until it has arrived, as before.

**How to turn it on.** `"slotAssignment": true`.

**What is measured.** `slot_error`, the distance between an agent and its place at this moment. There is also the older `formation_error`, but it measures the distance to a point half a second *ahead* of the place. An agent that stands exactly right is still 1.25 units away from that point in Fleet. So it cannot judge this improvement and is only reported.

**The requirements** in `formation-slots.json`: more than 10 % less error, nobody going through anybody, and no more contacts.

**The result** (2026-12-05): the error is halved, −49.4 % [−52.0, −46.9], and there are 67.1 % fewer contacts.

Do not be alarmed by the number of trips per minute, which collapses. An agent that drives along makes no trips, so there is hardly anything left to count.
