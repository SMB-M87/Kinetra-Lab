# Smoother paths and shared routes in Demo

Agents in Demo walk from point to point along a net with a distance of one unit. You can see that: their path has corners. And if forty of them go to the same place, forty routes are planned that are almost the same. This page describes three improvements, how each was measured, and what came out. Each brings something, but only the third, which keeps formations together, passed every limit set for a new default and is on. The other two are off, and only an experiment turns them on.

## Table of contents

- [Smoother paths](#smoother-paths)
- [Flow fields](#flow-fields)
- [Formation slots](#formation-slots)

[Demo's tests](Demo-tests) · [Running Demo's experiments](Demo-tests-experiments) · [Documentation index](Home)

The full tables are in the [measurement history](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-demo-measurements), the reasoning beforehand in the [design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-paths-smoothing). The words for the verdicts are those of the [gates](Tools-bench#gates).

## Smoother paths

**The idea.** After a route has been planned, a second step pulls it straight and rounds its corners. Kinetra has [several methods](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation) for that. The one chosen for Demo first pulls the route tight like a string around the obstacles, and then draws a flowing curve through what is left. The agent also follows it differently: it does not walk to the next point, but keeps its eyes on a spot two units further along the route (*pursuit*).

A curve may cut a corner that has a rock in it. So each piece is checked, and a piece that does not fit falls back to the straight line of the old route. `smoothing_fallbacks` counts how often that happens.

An agent that has been pushed against a wall first gets away from it in a straight line; only after that does the curve begin. Without that rule agents in Corridor stayed along the wall, where they could not give way. While it follows the curve, it drops a point only when the way on is clear for its whole body, so it does not steer through a wall.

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

**Why it is off.** Before it could become the default, it was judged together with [formation slots](#formation-slots) on seeds that nothing had been chosen on (2026-12-23, `verdict-motion.json`, `verdict-motion-paths.json` and `verdict-motion-rally.json`). Turning fell by 4.7 % [−5.3, −4.0] and the sharp turns by 10.4 % [−11.5, −9.4]. Neither certainly clears its limit of 5 and 10 %, so Demo keeps its old routes. The other limits held, but contacts in Rally, which had no limit, rose from 7.9 to 11.5 per run.

## Flow fields

**The idea.** Forty people leave a hall by the same door. They do not each need a route. It is enough if every spot in the hall has an arrow toward the door. Such a map of arrows is a *flow field*: it is computed once and serves everybody.

**How it works.** The first agent on its way to a goal starts a group, and whoever has a goal within 3 units of it joins. From two agents on, the group gets a field, computed from all their goals at once, as soon as one of them steers by it. An agent looks 3 units ahead along the arrows and aims at the farthest point it can see there, so it does not brake before every bend. As soon as it sees its own goal it leaves the field and walks there. A field leads to the *nearest* goal of the group, and without that rule agents ended up in each other's places. While it follows the field it also has to watch the walls itself, because it has no route that keeps clear of them. The code is in [flow_fields.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/include/demo/world/flow_fields.h).

**How to turn it on.** `"flowFields": true`, and if you like `flowFieldAgents` for the smallest group, `flowFieldRadius` for the distance between goals and `flowFieldWalk` for how far an agent looks ahead. With a radius of zero only agents with exactly the same goal share a field.

**The requirements.** In `flow-fields-rally.json`: more than 10 % fewer routes that need a search, and no more contacts. A route to a goal in sight is a straight line and does not count (`route_searches_per_min`). In `flow-fields-all.json`: in no scene more than 5 % fewer trips, and nobody going through anybody.

**The result** (2026-12-23):

| | Change |
| --- | --- |
| Searched routes in Rally | −56.2 % [−57.1, −55.3] |
| Trips in Bottleneck | +18.3 % |
| Trips in Rally | −3.5 % [−7.6, +0.3] |
| Ticks per second in Rally | −13.9 % |

Contacts almost disappear in both scenes. But in Rally a loss of more than 5 % is not ruled out, so the fields stay off. They also cost time: in scenes this small, a field and following its arrows cost more than the routes they replace. So a flow field pays where many want to go to one place through one opening, and not automatically everywhere.

## Formation slots

**The idea.** In Fleet and Swarm the agents move in formation, each in a place of its own: its *slot*. If those places were fixed and the formation started on the other side, everybody would walk across to their own place, past places that are nearer. So the agents divide the places among themselves.

**How it works.** Two things keep a formation together:

- **Places are divided.** Every quarter of a second, all places around a lure are divided among its agents so that together they have the least far to go. A new division counts only if it saves more than 10 %. Otherwise two agents would keep swapping over a trifle. An agent never goes to another lure, so the two arrows of Fleet stay two.
- **Agents drive along instead of chasing.** Once an agent has reached its place, it takes over the *speed* of that place, plus a correction for how far it is off. It has no route then, so it watches the walls itself.

With legacy avoidance only the division applies, because that method cannot follow a speed. An agent then gets a new goal every quarter of a second, a little ahead of its place.

If you send an agent away yourself, it leaves the formation until it has arrived.

**How to turn it off.** `"slotAssignment": false`. Every agent then keeps the place it started with and chases it from goal to goal. An experiment about routes or flow fields needs this in Fleet and Swarm, because agents that drive along use neither. `paths.json`, `paths-methods.json` and `flow-fields-all.json` have it in every variant.

**What is measured.** `slot_error`, the distance between an agent and its place at this moment. The older `formation_error` is only reported: it measures to a point half a second *ahead* of the place, and in Fleet an agent that stands exactly right is still 1.25 units away from that.

**The requirements** in `formation-slots.json`: more than 10 % less error, nobody going through anybody, and no more contacts.

**The result** (2026-12-30, sixty new seeds of a minute): it passes all of them, so it is the default.

| | Fleet | Swarm |
| --- | --- | --- |
| Distance to the place, in units | 0.38 → 0.30, −21.6 % | 1.03 → 0.45, −56.6 % [−59.9, −53.5] |
| Contacts per run | None in either | 8.98 → 2.65, −70.5 % [−77.6, −63.6] |

Nobody went through anybody. Fleet hardly varies with the seed, so its figure does not promise as much for other formations. With legacy avoidance the division has not been measured.

Do not be alarmed by the number of trips per minute, which collapses, from thousands to 12 in Fleet and 30 in Swarm. An agent that drives along makes no trips, so judge these two scenes by `slot_error`.
