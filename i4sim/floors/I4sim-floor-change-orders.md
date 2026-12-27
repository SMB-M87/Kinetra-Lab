# What orders do when the floor of an i4sim run changes

You delete a station while three movers wait at it with a product. Those products are half made, and nobody wants to lose them. So an order always outlives the piece it was with. This page tells where such an order goes, how the factory avoids getting stuck on it, and how the code can say beforehand what a deletion will do.

## Table of contents

- [Where an order goes](#where-an-order-goes)
- [A place in the queue only with a mover](#a-place-in-the-queue-only-with-a-mover)
- [Only stations in reach](#only-stations-in-reach)
- [What a deletion will do](#what-a-deletion-will-do)
- [Invariants and contracts](#invariants-and-contracts)
- [Known limits](#known-limits)
- [Tests](#tests)

[Changing the floor of a run](I4sim-floor-change) · [From order to product](I4sim-production) · [i4sim](I4sim) · [Documentation index](Home)

## Where an order goes

| You delete | The order |
| --- | --- |
| Its station | Keeps its mover and looks for another station |
| Its mover | Leaves the queue and waits for the next free mover |
| The last station that can do its next step | Waits with its mover until there is one again |

*Takeaway:* the steps that were finished stay finished; only a step under way is done again.

Orders without a mover come before new ones: nothing new is ordered while there are as many open orders as movers. Of the waiting orders, a rushed one gets the first free mover, and then the oldest.

## A place in the queue only with a mover

In a run that never changed, an order [reserves its place](I4sim-production#choosing-a-station) at a station and then gets a mover. Normally that is a matter of the same moment. After a deletion it is not. An order without a mover could stand first in the queue while every mover waits behind it with a product of its own, and then nobody ever moves again.

So a changed run has a stricter rule: **an order holds a place only while its mover can bring it.** The mover works, has a way to the stop, and has room there beside any broken mover. An order that no longer meets this leaves the queue at once, also from the middle, and looks for another station. Two cases are left alone: a step that is under way, and a factory in which every mover is broken.

A run without a change keeps the old rule, and so gives exactly the same result as before.

## Only stations in reach

The best station on paper may lie behind the wall you just drew. In a changed run an order therefore takes the cheapest station *that a mover can reach*:

```mermaid
flowchart TD
    Best["Take the cheapest<br/>station with room"] --> Reach{"Can a mover<br/>get there?"}
    Reach -->|yes| Join["Join its queue"]
    Reach -->|no| Skip["Skip that station"]
    Skip --> More{"Another one, and<br/>searches left?"}
    More -->|yes| Best
    More -->|no| Later["Wait, and<br/>look again later"]
```

*Takeaway:* a station that is cut off costs an order some time, but does not hold it forever.

Looking for a route is expensive, and most of all when there is none: the search then visits everything it can get to before it gives up. One new wall can cause that for hundreds of orders at once. Two things keep it cheap.

- **Look up before you search.** The floor is divided into *regions*: groups of cells between which a mover of a certain size can drive. A place outside the mover's region is ruled out without a search. That holds for a station, and also for the [place where a mover waits](I4sim-parking#waiting-for-a-producer). The code is `PlacesInReach` in [reach.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/reach.h).
- **Do not keep trying.** The number of failed searches in a tick is limited, and an order or station that failed is left alone for half a second.

An order that is already on a mover searches the floor once, for all stops together. That says which stops are in reach, but other movers can still be in the way of the route itself. When the second choice fails for that reason, the order tries the remaining stations in turn, two at each look, and starts at another one each time. Without that it would choose the same blocked station again and again.

## What a deletion will do

Before you delete a busy station you want to know what happens to its products. `deletion_forecast` ([deletion_forecast.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/deletion_forecast.h)) answers that for each order at the piece: it goes to a certain station, waits for a station, a repair or the next free mover, or finds nothing that can take it.

It does not reason this out. It makes the change on a copy of the run and lets the copy go on until every order has its answer, for at most one and a half simulated seconds. So the answer comes from the same code that decides in the real run, and the run itself notices nothing. An order that is still undecided then counts as waiting for a station.

`FloorDraft::forecast` asks it for the selected piece, and the editor [puts the answer on its card](I4sim-editor-paused-run#what-a-deletion-does).

## Invariants and contracts

- **No order is lost.** Every order that was open at a change is still open after it, or finished.
- **No forecast is not an empty forecast.** Without a value the piece cannot be deleted. An empty list means that no order of the paused run is at it.
- **A forecast is about the orders at the piece in the paused run,** not about those that earlier edits of the same draft would send there.
- **`station_for` may name a station out of reach** in a changed run, unless you pass the stations to skip.
- **A region only rules out.** It can be slightly too large, never too small, so a place inside it still needs a search to confirm the route.
- **Regions depend on the walls and the mover's size alone,** not on other movers or closed aisles. `FloorPlan` works them out at the first question for each size, and drops them when a restored state replaces the walls.
- **A change to the rules for reach or room** in [production.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/src/simulation/production.cpp) needs a look at `deletion_forecast.cpp`, which asks some of the same questions itself.

## Known limits

- **An old order can wait without end while newer ones are served.** A station that is full at the moment the order looks for one is passed over.
- **With route planning off** a straight line counts as a way, even where a wall stops the mover. Its order can then keep a place and never arrive.
- **A change that cuts off every station still costs a moment** on a large floor. With 700 movers and 175 stations, building the changed floor takes about half a second and the first tick after it about 0.08 seconds. The [motion benchmark](I4sim-tests-experiments#the-motion-benchmark) measures both with `--cut-off`.

## Tests

`floor_change_orders_tests.cpp` has a case for each rule above. `floor_change_rooms_tests.cpp` cuts floors into rooms and checks that no order waits for a station that it can reach. `reach_tests.cpp` compares the regions with a real search on random halls. The soak suite deletes movers and a station from the floors that come with i4sim, and requires every open order to be finished.

```sh
ctest --preset dev -R '^kinetra_i4sim_floor_change:'
```
