# Parking and leaving in i4sim

Every mover has a parking place of its own and goes there when it has no work. The places lie close together, often in a block. Getting out of such a block is harder than it sounds: a mover in the middle can leave only when its neighbors are not there. This page explains how i4sim keeps movers from locking each other in.

## Table of contents

- [Shut in by the neighbors](#shut-in-by-the-neighbors)
- [Waiting for a producer](#waiting-for-a-producer)
- [Leaving a parking place](#leaving-a-parking-place)
- [Departure check](#departure-check)
- [Parking traffic](#parking-traffic)
- [Parking by demand](#parking-by-demand)

[Sharing the parking places](I4sim-parking-demand) · [i4sim](I4sim) · [Traffic policies](I4sim-traffic) · [Documentation index](Home)

## Shut in by the neighbors

Picture a block of parked movers, three by three. The one in the middle gets a job. All its neighbors are at home, so there is no way out, and its product waits until somebody happens to leave.

i4sim calls such a place *enclosed* (`Fleet::enclosed`): a parking place without a way out past the other parked movers. Two rules follow from it.

- When a job is handed out, a mover in an enclosed place counts as one mover length further away. Its neighbor on the outside is then chosen first, and once that is gone the place is no longer enclosed.
- A mover from an enclosed place does not go home to wait. It waits somewhere else, as the next section explains.

## Waiting for a producer

A product may have to wait until its station is free. The simplest is to let its mover wait at home. For a mover from an enclosed place that goes wrong. While it waits, the neighbors come home and park around it. Then its turn comes, the station is free, and it cannot get out. The station waits for the mover, the others wait for the station, and the whole factory stands still.

So such a mover waits at a *holding place*: the free cell nearest to the station that is not in anyone's way. It is not the station's own processing place, not a spot where another mover stands or is going, and not a passage one cell wide, such as the aisle between two stations. There the waiting mover would shut off the way through for everyone.

A disadvantage remains. A mover whose own place is shut in while it has no work waits in the aisle, sometimes for minutes. [Parking by demand](#parking-by-demand) is made for that.

## Leaving a parking place

The [route planner](I4sim-motion#planning-the-route) looks at cells and walls, not at parked movers. A route out of a block can therefore run straight through a neighbor. So a route that crosses a mover standing still is refined: Kinetra's `route_around_boxes` looks for a way around the exact rectangles, with 2 millimeters to spare. That fits through gaps that would be too narrow if every mover were treated as a circle.

The same refinement is done for a mover that has made no progress for half a second.

What happens if no such route exists depends on the moment:

- **When a job is handed out**, the mover is skipped and the next one is tried.
- **When a mover already has a product** and its turn comes at the station, it leaves along the ordinary route all the same, and hopes the neighbor will move.

The search is limited to 256 points. If it runs out of them, that counts as "no route".

## Departure check

That last case is where a mover can drive into its parked neighbor and get stuck. With the policy DEPARTURE CHECK on, it does not leave without a refined route. It stays at its holding place and tries again, for at most six seconds. Then it leaves after all, as before.

Those seconds give the neighbors time to go. They also help another policy: a mover that is waiting can still move freely, so [make way](I4sim-stalls#make-way) can see the problem and solve it.

The check is off by default. Pooled over all floors it changes the number of products by next to nothing, because the other remedies already prevent most of these jams. What it does is spare the improved steering its worst ones, and leave fewer movers stuck at the end. The [measurement](I4sim-tests-checks#departure-check) has the figures.

It postpones a departure and does not open a way. A mover can still end up in front of a parked neighbor that no policy gets out of the way.

## Parking traffic

The other side of the problem is arriving. A mover comes home and parks exactly on the route of another that is about to leave.

With the policy PARKING TRAFFIC on, a mover that wants to park first checks whether its place lies on the route of a mover on its way. If so, it waits at a free cell nearby until that route is clear, and then parks. Meanwhile it keeps its own parking place, and it gets no new product. New work or a goal from you ends the waiting. A mover whose route is blocked no longer counts as one that is leaving, so it does not hold others up.

If there is no free cell to wait at, the mover parks as usual.

It works only for movers that are on their way home. A mover that is already parked, or that you sent somewhere, is not moved. `Park wait` on the [status strip](I4sim-playing#the-status-strip) counts the movers that wait. On the bundled floors the policy is no gain everywhere: sometimes the waiting costs more than it saves.

Both policies are in [goals.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/goals.h) and [routing.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/routing.h).

## Parking by demand

With the switch `demandParking` a mover whose place is shut takes one whose owner is away, and that one gets the mover's own in return. The switch is off by default and not on `main` yet. [How i4sim's movers share their parking places](I4sim-parking-demand) tells how they choose, what it gives and where it still falls short.
